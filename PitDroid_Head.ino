// PitDroid Head v2.4.0
// Controle de servos + LEDs NeoPixel + audio DFPlayer da cabeca do PitDroid
// via gamepad BT em ESP32.
// Requer: ESP32Servo + Bluepad32 >= 4.0 + Adafruit_NeoPixel + DFRobotDFPlayerMini
//
// v2.4.0 adiciona audio via DFPlayer Mini com padrao modular:
//   - config.h: constantes centralizadas
//   - audio.h/.cpp: AudioController encapsula o DFPlayer, degrada gracioso
//     se hardware nao estiver ligado
//   - audioTask: quarta task FreeRTOS, consome audioEventQueue
//   - Mapeamento de botoes: L1 e modifier (L1+A/B/X/Y = som), D-Pad e outros
//     botoes disparam sons directos; A/B/X/Y sozinhos continuam a mudar LED.

#include <ESP32Servo.h>
#include <Bluepad32.h>
#include <Adafruit_NeoPixel.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

#include "config.h"
#include "audio.h"

// ---- Tipos ------------------------------------------------------------------
enum ControlMode : uint8_t { MODE_ABSOLUTE = 0, MODE_INCREMENTAL = 1 };
enum LedMode     : uint8_t { LED_OFF = 0, LED_FIRE = 1, LED_RED = 2, LED_STATIC = 3 };

enum EventType : uint8_t {
  EVT_STICK,          // a=axisX, b=axisY -> servoStickQueue
  EVT_BUTTON_PRESS,   // a=button id (0..3 para A/B/X/Y) -> ledEventQueue
  EVT_MODE_TOGGLE,    // -> servoControlQueue
  EVT_LED_CYCLE,      // -> ledEventQueue
  EVT_PLAY_TRACK,     // a=track (1..N) -> audioEventQueue
  EVT_PLAY_LOOP,      // a=track (1..N) -> audioEventQueue
  EVT_STOP_AUDIO,     // -> audioEventQueue
  EVT_SET_VOLUME,     // a=volume (0..30) -> audioEventQueue
};

struct Event {
  EventType type;
  int32_t   a;
  int32_t   b;
};

struct SharedState {
  volatile float       angleV;
  volatile float       angleH;
  volatile ControlMode controlMode;
  volatile LedMode     ledMode;
  volatile uint8_t     volume;
  volatile bool        audioReady;
} sharedState = { 90.0f, 90.0f, MODE_ABSOLUTE, LED_FIRE, audioDefaultVolume, false };

// ---- Globais ----------------------------------------------------------------
Servo servoVertical;
Servo servoHorizontal;

Adafruit_NeoPixel stripRing(ledCountRing, ledPinRing, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel stripCenter(1, ledPinCenter, NEO_GRB + NEO_KHZ800);

ControllerPtr myControllers[BP32_MAX_GAMEPADS];

QueueHandle_t servoStickQueue;
QueueHandle_t servoControlQueue;
QueueHandle_t ledEventQueue;
QueueHandle_t audioEventQueue;

// ---- Mapeamento de botoes ---------------------------------------------------
// Ordem consistente com o buttons[] em inputTask:
//   0..3   A, B, X, Y
//   4..7   D-Pad Up, Down, Left, Right
//   8..9   L1 (modifier), R1
//   10..11 L2, R2
//   12..13 Select, Start
//   14..15 L3 (thumbL), R3 (thumbR)
constexpr int BTN_COUNT = 16;
constexpr int BTN_L1    = 8;   // modifier

// Tracks associados ao "direct-fire" (indice do botao -> track no SD).
// track = 0 significa sem binding directo (A/B/X/Y sao especiais).
// Baseia-se em docs/reference/wiring-ascii.txt.
struct AudioBinding {
  uint16_t track;
  bool     loop;
};
static const AudioBinding directBindings[BTN_COUNT] = {
  {0, false}, {0, false}, {0, false}, {0, false},  // 0..3 A/B/X/Y (via modifier)
  {5, false}, {6, false}, {7, false}, {8, false},  // 4..7 D-Pad U/D/L/R
  {0, false},                                       // 8  L1 = modifier
  {10, false},                                      // 9  R1 = Confirmacao
  {11, false}, {12, false},                         // 10..11 L2=Erro, R2=Sucesso
  {13, false}, {14, false},                         // 12..13 Select=Startup, Start=Shutdown
  {15, true},  {16, true},                          // 14..15 L3=Combate loop, R3=Patrulha loop
};
// L1 + A/B/X/Y toca tracks 1..4 (Beep Curto/Longo/R2D2 Feliz/Triste).
constexpr uint16_t abxyModifiedTracks[4] = { 1, 2, 3, 4 };

// -----------------------------------------------------------------------------
// SmoothDamp criticamente amortecido (Game Programming Gems 4).
static float smoothDamp(float current, float target, float& vel, float smoothT, float step) {
  float omega = 2.0f / smoothT;
  float x = omega * step;
  float exp_ = 1.0f / (1.0f + x + 0.48f*x*x + 0.235f*x*x*x);
  float change = current - target;
  float temp = (vel + omega * change) * step;
  vel = (vel - omega * temp) * exp_;
  return target + (change + temp) * exp_;
}

static float stickToAngle(int stick) {
  float center = (maxAngle + minAngle) * 0.5f;
  if (abs(stick) <= deadZone) return center;
  float sign = (stick > 0) ? 1.0f : -1.0f;
  float norm = (stick - sign * deadZone) / (512.0f - deadZone);
  norm = constrain(norm, -1.0f, 1.0f);
  return center + norm * (maxAngle - center);
}

static float stickToVelocity(int stick) {
  if (abs(stick) <= deadZone) return 0.0f;
  float normalized = stick / 512.0f;
  float eased = normalized * fabsf(normalized);
  return eased * (maxAngle - minAngle) * speedFactor * (1000.0f / servoTickMs);
}

// -----------------------------------------------------------------------------
// Bluepad32 callbacks
void onConnectedController(ControllerPtr ctl) {
  for (int i = 0; i < BP32_MAX_GAMEPADS; i++) {
    if (myControllers[i] == nullptr) {
      myControllers[i] = ctl;
      ctl->setPlayerLEDs(1 << i);
      Serial.printf("Controle %d conectado.\n", i + 1);
      return;
    }
  }
  Serial.println("Slots de controle cheios; nova conexao ignorada.");
}

static volatile bool controllerStateStale = false;

void onDisconnectedController(ControllerPtr ctl) {
  for (int i = 0; i < BP32_MAX_GAMEPADS; i++) {
    if (myControllers[i] == ctl) {
      myControllers[i] = nullptr;
      controllerStateStale = true;
      Serial.printf("Controle %d desconectado.\n", i + 1);
      return;
    }
  }
}

// =============================================================================
// inputTask - le gamepad, edge detection, publica eventos
// =============================================================================
void inputTask(void*) {
  TickType_t wake = xTaskGetTickCount();
  bool prevBtn[BTN_COUNT] = { false };

  for (;;) {
    if (controllerStateStale) {
      for (int j = 0; j < BTN_COUNT; j++) prevBtn[j] = false;
      controllerStateStale = false;
    }

    if (BP32.update()) {
      for (int i = 0; i < BP32_MAX_GAMEPADS; i++) {
        ControllerPtr ctl = myControllers[i];
        if (!ctl || !ctl->isConnected() || !ctl->hasData()) continue;

        // Sticks
        Event stickEvt = { EVT_STICK, ctl->axisX(), ctl->axisY() };
        xQueueOverwrite(servoStickQueue, &stickEvt);

        // Botoes
        uint8_t dp = ctl->dpad();
        bool buttons[BTN_COUNT] = {
          ctl->a(), ctl->b(), ctl->x(), ctl->y(),           // 0..3
          (bool)(dp & 0x01), (bool)(dp & 0x02),             // 4..5 up, down
          (bool)(dp & 0x08), (bool)(dp & 0x04),             // 6..7 left, right
          ctl->l1(), ctl->r1(),                             // 8..9
          ctl->l2() > 0, ctl->r2() > 0,                     // 10..11 (triggers analogicos)
          ctl->miscBack(), ctl->miscHome(),                 // 12..13
          ctl->thumbL(), ctl->thumbR(),                     // 14..15
        };

        bool l1Held = buttons[BTN_L1];

        for (int j = 0; j < BTN_COUNT; j++) {
          bool edge = buttons[j] && !prevBtn[j];
          prevBtn[j] = buttons[j];
          if (!edge) continue;

          if (j < 4) {
            // A/B/X/Y: com L1 = audio, sozinho = LED
            if (l1Held) {
              Event evt = { EVT_PLAY_TRACK, (int32_t)abxyModifiedTracks[j], 0 };
              xQueueSend(audioEventQueue, &evt, 0);
            } else {
              Event evt = { EVT_BUTTON_PRESS, j, 0 };
              xQueueSend(ledEventQueue, &evt, 0);
            }
          } else if (j == BTN_L1) {
            // L1 sozinho nao faz nada (e modifier).
          } else {
            // Botoes de audio directos
            const AudioBinding& b = directBindings[j];
            if (b.track > 0) {
              Event evt = {
                b.loop ? EVT_PLAY_LOOP : EVT_PLAY_TRACK,
                (int32_t)b.track, 0
              };
              xQueueSend(audioEventQueue, &evt, 0);
            }
          }
        }

        break;  // primeiro slot activo pilota
      }
    }

    // Dead-hand on disconnect: se nao ha controle conectado, forca stick=0
    bool anyConnected = false;
    for (int i = 0; i < BP32_MAX_GAMEPADS; i++) {
      if (myControllers[i] && myControllers[i]->isConnected()) {
        anyConnected = true;
        break;
      }
    }
    if (!anyConnected) {
      Event zeroStick = { EVT_STICK, 0, 0 };
      xQueueOverwrite(servoStickQueue, &zeroStick);
    }

    vTaskDelayUntil(&wake, pdMS_TO_TICKS(inputTickMs));
  }
}

// =============================================================================
// servoTask
// =============================================================================
void servoTask(void*) {
  TickType_t wake = xTaskGetTickCount();

  int16_t stickX = 0, stickY = 0;
  ControlMode mode = MODE_ABSOLUTE;

  float angleV = 90.0f, angleH = 90.0f;
  float posDampVelV = 0.0f, posDampVelH = 0.0f;
  float velV = 0.0f, velH = 0.0f;
  float velDampVelV = 0.0f, velDampVelH = 0.0f;

  Event evt;
  for (;;) {
    if (xQueueReceive(servoStickQueue, &evt, 0) == pdTRUE) {
      if (evt.type == EVT_STICK) {
        stickX = evt.a;
        stickY = evt.b;
      }
    }
    while (xQueueReceive(servoControlQueue, &evt, 0) == pdTRUE) {
      if (evt.type == EVT_MODE_TOGGLE) {
        mode = (mode == MODE_ABSOLUTE) ? MODE_INCREMENTAL : MODE_ABSOLUTE;
        posDampVelV = posDampVelH = 0.0f;
        velDampVelV = velDampVelH = 0.0f;
        velV = velH = 0.0f;
        Serial.printf("Modo -> %s\n",
                      mode == MODE_ABSOLUTE ? "ABSOLUTO (Bottango-like)" : "INCREMENTAL");
      }
    }

    if (mode == MODE_ABSOLUTE) {
      float targetV = stickToAngle(stickY);
      float targetH = stickToAngle(stickX);
      angleV = smoothDamp(angleV, targetV, posDampVelV, smoothTime, servoDt);
      angleH = smoothDamp(angleH, targetH, posDampVelH, smoothTime, servoDt);
    } else {
      float targetVelV = stickToVelocity(stickY);
      float targetVelH = stickToVelocity(stickX);
      velV = smoothDamp(velV, targetVelV, velDampVelV, smoothTime, servoDt);
      velH = smoothDamp(velH, targetVelH, velDampVelH, smoothTime, servoDt);
      angleV = constrain(angleV + velV * servoDt, minAngle, maxAngle);
      angleH = constrain(angleH + velH * servoDt, minAngle, maxAngle);
    }

    servoVertical.write((int)roundf(angleV));
    servoHorizontal.write((int)roundf(angleH));

    sharedState.angleV      = angleV;
    sharedState.angleH      = angleH;
    sharedState.controlMode = mode;

    vTaskDelayUntil(&wake, pdMS_TO_TICKS(servoTickMs));
  }
}

// =============================================================================
// ledTask
// =============================================================================
static uint32_t ledLastRingUpdateMs  = 0;
static uint32_t ledLastPulseUpdateMs = 0;
static int      ledFireCurrentIdx    = 0;
static bool     ledPulseIncreasing   = true;
static int      ledPulseBrightness   = 0;

static void ledResetState() {
  ledFireCurrentIdx    = 0;
  ledPulseBrightness   = 0;
  ledPulseIncreasing   = true;
  ledLastRingUpdateMs  = 0;
  ledLastPulseUpdateMs = 0;
}

static void ledEffectFire() {
  uint32_t now = millis();
  if (now - ledLastRingUpdateMs >= 50) {
    stripRing.clear();
    stripRing.setPixelColor(ledFireCurrentIdx, stripRing.Color(255, 100, 0));
    for (int i = 1; i <= 2; i++) {
      int trail = (ledFireCurrentIdx - i + ledCountRing) % ledCountRing;
      stripRing.setPixelColor(trail, stripRing.Color(255/(i+1), 100/(i+1), 0));
    }
    ledFireCurrentIdx = (ledFireCurrentIdx + 1) % ledCountRing;
    stripRing.show();
    ledLastRingUpdateMs = now;
  }
  if (now - ledLastPulseUpdateMs >= 15) {
    if (ledPulseIncreasing) {
      ledPulseBrightness += 5;
      if (ledPulseBrightness >= 255) { ledPulseBrightness = 255; ledPulseIncreasing = false; }
    } else {
      ledPulseBrightness -= 5;
      if (ledPulseBrightness <= 0)   { ledPulseBrightness = 0;   ledPulseIncreasing = true;  }
    }
    uint8_t r = (uint16_t)255 * ledPulseBrightness / 255;
    uint8_t g = (uint16_t) 69 * ledPulseBrightness / 255;
    stripCenter.setPixelColor(0, stripCenter.Color(r, g, 0));
    stripCenter.show();
    ledLastPulseUpdateMs = now;
  }
}

static void ledEffectRedPulse() {
  uint32_t now = millis();
  if (now - ledLastPulseUpdateMs < 30) return;
  if (ledPulseIncreasing) {
    ledPulseBrightness += 3;
    if (ledPulseBrightness >= 255) { ledPulseBrightness = 255; ledPulseIncreasing = false; }
  } else {
    ledPulseBrightness -= 3;
    if (ledPulseBrightness <= 0)   { ledPulseBrightness = 0;   ledPulseIncreasing = true;  }
  }
  uint32_t c = stripRing.Color(ledPulseBrightness, 0, 0);
  for (int i = 0; i < ledCountRing; i++) stripRing.setPixelColor(i, c);
  stripCenter.setPixelColor(0, c);
  stripRing.show();
  stripCenter.show();
  ledLastPulseUpdateMs = now;
}

static void ledEffectStatic(uint32_t color) {
  for (int i = 0; i < ledCountRing; i++) stripRing.setPixelColor(i, color);
  stripCenter.setPixelColor(0, color);
  stripRing.show();
  stripCenter.show();
}

static void ledEffectOff() {
  stripRing.clear();
  stripCenter.clear();
  stripRing.show();
  stripCenter.show();
}

void ledTask(void*) {
  TickType_t wake = xTaskGetTickCount();

  LedMode mode = LED_FIRE;
  LedMode lastMode = (LedMode)255;

  Event evt;
  for (;;) {
    while (xQueueReceive(ledEventQueue, &evt, 0) == pdTRUE) {
      if (evt.type == EVT_BUTTON_PRESS) {
        LedMode newMode = mode;
        switch (evt.a) {
          case 0: newMode = LED_OFF;    break;
          case 1: newMode = LED_FIRE;   break;
          case 2: newMode = LED_RED;    break;
          case 3: newMode = LED_STATIC; break;
        }
        if (newMode != mode) {
          mode = newMode;
          ledResetState();
          Serial.printf("LED mode -> %u\n", (unsigned)mode);
        }
      } else if (evt.type == EVT_LED_CYCLE) {
        mode = (LedMode)((mode + 1) % 4);
        ledResetState();
        Serial.printf("LED mode -> %u\n", (unsigned)mode);
      }
    }

    bool modeChanged = (mode != lastMode);
    lastMode = mode;
    switch (mode) {
      case LED_OFF:    if (modeChanged) ledEffectOff(); break;
      case LED_FIRE:   ledEffectFire(); break;
      case LED_RED:    ledEffectRedPulse(); break;
      case LED_STATIC: if (modeChanged) ledEffectStatic(stripRing.Color(0, 255, 0)); break;
    }

    sharedState.ledMode = mode;

    vTaskDelayUntil(&wake, pdMS_TO_TICKS(ledTickMs));
  }
}

// =============================================================================
// audioTask - drena eventos e invoca o AudioController
// =============================================================================
void audioTask(void*) {
  TickType_t wake = xTaskGetTickCount();
  Event evt;
  for (;;) {
    while (xQueueReceive(audioEventQueue, &evt, 0) == pdTRUE) {
      switch (evt.type) {
        case EVT_PLAY_TRACK:
          audio.playTrack((uint16_t)evt.a);
          Serial.printf("audio: play(%ld)\n", (long)evt.a);
          break;
        case EVT_PLAY_LOOP:
          audio.playLoop((uint16_t)evt.a);
          Serial.printf("audio: loop(%ld)\n", (long)evt.a);
          break;
        case EVT_STOP_AUDIO:
          audio.stop();
          Serial.println("audio: stop");
          break;
        case EVT_SET_VOLUME: {
          uint8_t v = audio.setVolume((uint8_t)evt.a);
          sharedState.volume = v;
          Serial.printf("audio: volume=%u\n", (unsigned)v);
          break;
        }
        default: break;
      }
    }
    sharedState.audioReady = audio.isReady();
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(audioTickMs));
  }
}

// =============================================================================
// Serial commands + stats (loopTask)
// =============================================================================
void printCpuStats() {
#if (configUSE_TRACE_FACILITY == 1) && (configGENERATE_RUN_TIME_STATS == 1)
  constexpr UBaseType_t MAX_TASKS = 24;
  TaskStatus_t tasks[MAX_TASKS];
  uint32_t totalRuntime = 0;
  UBaseType_t count = uxTaskGetSystemState(tasks, MAX_TASKS, &totalRuntime);
  if (count == 0 || totalRuntime == 0) {
    Serial.println("Stats indisponiveis (contador de runtime = 0).");
    return;
  }
  uint32_t divisor = totalRuntime / 100UL;
  if (divisor == 0) divisor = 1;

  Serial.println("---- CPU stats ----");
  Serial.println("Task              Prio  StackFree  CPU%");
  for (UBaseType_t i = 0; i < count; i++) {
    uint32_t pct = tasks[i].ulRunTimeCounter / divisor;
    Serial.printf("%-17s %-5u %-10u %lu%%\n",
                  tasks[i].pcTaskName,
                  (unsigned)tasks[i].uxCurrentPriority,
                  (unsigned)tasks[i].usStackHighWaterMark,
                  (unsigned long)pct);
  }
  Serial.printf("Heap livre: %u bytes (min historico: %u)\n",
                (unsigned)ESP.getFreeHeap(),
                (unsigned)ESP.getMinFreeHeap());
  Serial.println("-------------------");
#else
  Serial.println("Runtime stats desactivadas em FreeRTOSConfig.h.");
#endif
}

// Serial:
//   f          apaga chaves BT
//   c          imprime estado
//   m          troca modo servos
//   l          cicla LED mode
//   s          stats CPU
//   +/-        volume +/- audioVolumeStep
//   .          stop audio
//   1..9,a..g  toca tracks 1..16 (a=10, b=11, c=12, d=13, e=14, f=15, g=16)
void handleSerialCommands() {
  if (!Serial.available()) return;
  char c = Serial.read();
  if (c == 'f' || c == 'F') {
    // 'f' e ambiguo com track 15; interpretamos 'f' minusculo como forgetBT
    // por historia. Track 15 = 'f' maiusculo? Nao. Vamos com F=forget, f=forget.
    // Para track 15 usar 'F' seria confuso; deixamos so via botao L3.
    Serial.println("A apagar chaves BT armazenadas...");
    BP32.forgetBluetoothKeys();
    Serial.println("Feito. Poe o controle em modo pareamento.");
    return;
  }
  if (c == 'C' || c == 'c') {
    static const char* ledNames[4] = { "OFF", "FIRE", "RED_PULSE", "STATIC" };
    Serial.printf("Modo=%s  V=%.1f  H=%.1f  LED=%s  AUDIO=%s  vol=%u\n",
                  sharedState.controlMode == MODE_ABSOLUTE ? "ABSOLUTO" : "INCREMENTAL",
                  sharedState.angleV, sharedState.angleH,
                  ledNames[sharedState.ledMode],
                  sharedState.audioReady ? "READY" : "OFFLINE",
                  (unsigned)sharedState.volume);
    return;
  }
  if (c == 'M' || c == 'm') {
    Event evt = { EVT_MODE_TOGGLE, 0, 0 };
    xQueueSend(servoControlQueue, &evt, 0);
    return;
  }
  if (c == 'S' || c == 's') { printCpuStats(); return; }
  if (c == 'L' || c == 'l') {
    Event evt = { EVT_LED_CYCLE, 0, 0 };
    xQueueSend(ledEventQueue, &evt, 0);
    return;
  }
  if (c == '+') {
    int newVol = (int)sharedState.volume + audioVolumeStep;
    if (newVol > audioVolumeMax) newVol = audioVolumeMax;
    Event evt = { EVT_SET_VOLUME, newVol, 0 };
    xQueueSend(audioEventQueue, &evt, 0);
    return;
  }
  if (c == '-') {
    int newVol = (int)sharedState.volume - audioVolumeStep;
    if (newVol < 0) newVol = 0;
    Event evt = { EVT_SET_VOLUME, newVol, 0 };
    xQueueSend(audioEventQueue, &evt, 0);
    return;
  }
  if (c == '.') {
    Event evt = { EVT_STOP_AUDIO, 0, 0 };
    xQueueSend(audioEventQueue, &evt, 0);
    return;
  }
  // Digitos 1..9 tocam tracks 1..9
  if (c >= '1' && c <= '9') {
    Event evt = { EVT_PLAY_TRACK, c - '0', 0 };
    xQueueSend(audioEventQueue, &evt, 0);
    return;
  }
  // 'A'..'G' (ou 'a'..'g') tocam tracks 10..16 (excepto 'c'/'C', 'f'/'F' que
  // sao comandos acima). Para 'c'/'f', use os botoes fisicos.
  if (c == 'A' || c == 'a') { Event e = {EVT_PLAY_TRACK,10,0}; xQueueSend(audioEventQueue,&e,0); return; }
  if (c == 'B' || c == 'b') { Event e = {EVT_PLAY_TRACK,11,0}; xQueueSend(audioEventQueue,&e,0); return; }
  if (c == 'D' || c == 'd') { Event e = {EVT_PLAY_TRACK,13,0}; xQueueSend(audioEventQueue,&e,0); return; }
  if (c == 'E' || c == 'e') { Event e = {EVT_PLAY_TRACK,14,0}; xQueueSend(audioEventQueue,&e,0); return; }
  if (c == 'G' || c == 'g') { Event e = {EVT_PLAY_TRACK,16,0}; xQueueSend(audioEventQueue,&e,0); return; }
  // Tracks 12 e 15 acessiveis pelos botoes fisicos (L2 e L3-loop).
}

// =============================================================================
// setup + loop
// =============================================================================
void setup() {
  Serial.begin(115200);
  delay(200);

  BP32.setup(&onConnectedController, &onDisconnectedController);

  servoVertical.attach(servoPinVertical,   servoMinPulseUs, servoMaxPulseUs);
  servoHorizontal.attach(servoPinHorizontal, servoMinPulseUs, servoMaxPulseUs);
  servoVertical.write(90);
  servoHorizontal.write(90);

  stripRing.begin();
  stripRing.setBrightness(ledBrightness);
  stripRing.show();
  stripCenter.begin();
  stripCenter.setBrightness(ledBrightness);
  stripCenter.show();

  // Audio: falha nao aborta o sketch (degradacao graciosa).
  if (audio.begin()) {
    Serial.printf("Audio pronto. Volume inicial: %u\n", (unsigned)audio.volume());
    sharedState.audioReady = true;
    sharedState.volume     = audio.volume();
  } else {
    Serial.printf("Audio OFFLINE: %s\n", audio.lastError());
    sharedState.audioReady = false;
  }

  servoStickQueue   = xQueueCreate(1, sizeof(Event));   // overwrite
  servoControlQueue = xQueueCreate(4, sizeof(Event));
  ledEventQueue     = xQueueCreate(8, sizeof(Event));
  audioEventQueue   = xQueueCreate(8, sizeof(Event));
  if (!servoStickQueue || !servoControlQueue || !ledEventQueue || !audioEventQueue) {
    Serial.println("ERRO: falha a criar queues; heap insuficiente. Halted.");
    while (true) delay(1000);
  }

  BaseType_t r1 = xTaskCreatePinnedToCore(inputTask, "inputTask", 4096, nullptr, 3, nullptr, 1);
  BaseType_t r2 = xTaskCreatePinnedToCore(servoTask, "servoTask", 4096, nullptr, 3, nullptr, 1);
  BaseType_t r3 = xTaskCreatePinnedToCore(ledTask,   "ledTask",   4096, nullptr, 2, nullptr, 1);
  BaseType_t r4 = xTaskCreatePinnedToCore(audioTask, "audioTask", 4096, nullptr, 2, nullptr, 1);
  if (r1 != pdPASS || r2 != pdPASS || r3 != pdPASS || r4 != pdPASS) {
    Serial.printf("ERRO: falha a criar tasks (input=%ld servo=%ld led=%ld audio=%ld). Halted.\n",
                  (long)r1, (long)r2, (long)r3, (long)r4);
    while (true) delay(1000);
  }

  Serial.println("PitDroid v2.4.0 pronto. Aguardando controle BT...");
  Serial.println("Serial: 'f' BT, 'c' estado, 'm' modo servos, 'l' LED cycle, 's' stats");
  Serial.println("Audio Serial: '1'..'9','a','b','d','e','g' tocam tracks; '.' stop; '+/-' volume");
  Serial.println("Botoes LED: A=OFF  B=FIRE  X=RED_PULSE  Y=STATIC_GREEN");
  Serial.println("Botoes Audio: L1+A/B/X/Y=tracks 1-4; D-Pad=5-8; R1=10; L2=11; R2=12;");
  Serial.println("              Select=13; Start=14; L3=loop 15; R3=loop 16");
}

void loop() {
  handleSerialCommands();
  delay(50);
}

// PitDroid Head v2.3.3
// Controle de servos + LEDs NeoPixel dos olhos do PitDroid via gamepad BT em ESP32.
// Requer: ESP32Servo + Bluepad32 >= 4.0 + Adafruit_NeoPixel
//
// v2.3.2 = mais dois bugs corrigidos (descoberto em 2a ronda de code review):
//   - dead-hand on disconnect: se o gamepad desconectava com stick empurrado,
//     servoTask continuava a usar o ultimo valor -> cabeca ficava presa na
//     posicao/direccao. Fix: inputTask forca EVT_STICK(0,0) quando nao ha
//     controle conectado.
//   - verificacao de erro de xTaskCreate estava efectivamente desactivada:
//     ok &= (retorno -1) mantinha ok em pdPASS por AND bit-a-bit. Fix:
//     comparacao explicita com pdPASS por task.

#include <ESP32Servo.h>
#include <Bluepad32.h>
#include <Adafruit_NeoPixel.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

// ---- Pinos ------------------------------------------------------------------
constexpr int servoPinVertical   = 23;
constexpr int servoPinHorizontal = 22;
constexpr int ledPinRing         = 4;
constexpr int ledPinCenter       = 5;   // era 7 ate v2.2.0 (conflito flash SPI WROOM)
constexpr int ledCountRing       = 13;
constexpr uint8_t ledBrightness  = 150;

constexpr int servoMinPulseUs = 500;
constexpr int servoMaxPulseUs = 2500;

// ---- Tuning -----------------------------------------------------------------
constexpr int   deadZone     = 50;
constexpr float maxAngle     = 135.0f;
constexpr float minAngle     = 45.0f;
constexpr float speedFactor  = 0.05f;
constexpr float smoothTime   = 0.35f;

// ---- Cadencias das tasks ----------------------------------------------------
constexpr uint32_t inputTickMs  = 20;   // 50 Hz gamepad + fan-out
constexpr uint32_t servoTickMs  = 20;   // 50 Hz servos
constexpr uint32_t ledTickMs    = 16;   // ~60 Hz LEDs
constexpr float    servoDt      = servoTickMs / 1000.0f;

// ---- Tipos ------------------------------------------------------------------
enum ControlMode : uint8_t { MODE_ABSOLUTE = 0, MODE_INCREMENTAL = 1 };
enum LedMode     : uint8_t { LED_OFF = 0, LED_FIRE = 1, LED_RED = 2, LED_STATIC = 3 };

enum EventType : uint8_t {
  EVT_STICK,          // a=axisX, b=axisY
  EVT_BUTTON_PRESS,   // a=button id (0=A, 1=B, 2=X, 3=Y)
  EVT_MODE_TOGGLE,    // sem params (toggle MODE_ABSOLUTE <-> MODE_INCREMENTAL)
  EVT_LED_CYCLE,      // sem params (cicla OFF->FIRE->RED->STATIC->OFF)
};

struct Event {
  EventType type;
  int32_t   a;
  int32_t   b;
};

// Estado partilhado (updated by tasks, read by loopTask para 'c' command).
// Enums sao byte-sized; volatile e suficiente no ESP32.
struct SharedState {
  volatile float       angleV;
  volatile float       angleH;
  volatile ControlMode controlMode;
  volatile LedMode     ledMode;
} sharedState = { 90.0f, 90.0f, MODE_ABSOLUTE, LED_FIRE };

// ---- Globais ----------------------------------------------------------------
Servo servoVertical;
Servo servoHorizontal;

Adafruit_NeoPixel stripRing(ledCountRing, ledPinRing, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel stripCenter(1, ledPinCenter, NEO_GRB + NEO_KHZ800);

ControllerPtr myControllers[BP32_MAX_GAMEPADS];

// Duas queues separadas para o servoTask evitam o bug em que MODE_TOGGLE era
// perdido pelo overwrite. Stick queue e depth-1 overwrite (so o valor mais
// recente interessa); control queue e FIFO depth 4 para eventos discretos.
QueueHandle_t servoStickQueue;   // profundidade 1, overwrite
QueueHandle_t servoControlQueue; // profundidade 4, FIFO
QueueHandle_t ledEventQueue;     // profundidade 8, FIFO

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

// Dead zone e inclusiva: |stick| <= deadZone conta como zona morta.
// (v2.3.1 usava <, mas stickToAngle dava centro por coincidencia algebrica e
// stickToVelocity dava um degrau de ~2 graus/s exactamente no deadZone. Agora
// ambos zero-em na fronteira.)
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
// Bluepad32 callbacks (rodam no contexto do inputTask, dado que so ai chamamos
// BP32.update()).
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

// Flag sinalizada pelos callbacks; inputTask limpa prevBtn na sua proxima
// iteracao para nao arrastar estado entre controllers.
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
// inputTask - le gamepad, faz edge detection, publica eventos
// =============================================================================
void inputTask(void*) {
  TickType_t wake = xTaskGetTickCount();
  bool prevBtn[4] = { false, false, false, false };

  for (;;) {
    // Se um controller desconectou desde o ultimo tick, apaga edges pendentes
    // para nao arrastar estado entre pareamentos.
    if (controllerStateStale) {
      for (int j = 0; j < 4; j++) prevBtn[j] = false;
      controllerStateStale = false;
    }

    if (BP32.update()) {
      for (int i = 0; i < BP32_MAX_GAMEPADS; i++) {
        ControllerPtr ctl = myControllers[i];
        if (!ctl || !ctl->isConnected() || !ctl->hasData()) continue;

        // Sticks -> servoStickQueue (overwrite: so o valor mais recente interessa)
        Event stickEvt = { EVT_STICK, ctl->axisX(), ctl->axisY() };
        xQueueOverwrite(servoStickQueue, &stickEvt);

        // Botoes A/B/X/Y -> ledEventQueue (edge de subida)
        bool btn[4] = { ctl->a(), ctl->b(), ctl->x(), ctl->y() };
        for (int j = 0; j < 4; j++) {
          if (btn[j] && !prevBtn[j]) {
            Event btnEvt = { EVT_BUTTON_PRESS, j, 0 };
            xQueueSend(ledEventQueue, &btnEvt, 0);
          }
          prevBtn[j] = btn[j];
        }
        break;  // so o primeiro slot activo pilota
      }
    }

    // Fix dead-hand on disconnect: verifica activamente se ha algum controle
    // conectado, independente de BP32.update() ter dados novos. Se nao ha,
    // forca stick neutro -> cabeca regressa ao centro (MODE_ABSOLUTE) ou para
    // (MODE_INCREMENTAL).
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
// servoTask - consome sticks, corre SmoothDamp, escreve servos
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
    // Drena stick (depth 1, so o mais recente interessa)
    if (xQueueReceive(servoStickQueue, &evt, 0) == pdTRUE) {
      if (evt.type == EVT_STICK) {
        stickX = evt.a;
        stickY = evt.b;
      }
    }
    // Drena todos os eventos de controlo (mode toggle etc)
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
// ledTask - consome eventos de botao, corre state machine de animacao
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

void handleSerialCommands() {
  if (!Serial.available()) return;
  char c = Serial.read();
  if (c == 'f' || c == 'F') {
    Serial.println("A apagar chaves BT armazenadas...");
    BP32.forgetBluetoothKeys();
    Serial.println("Feito. Poe o controle em modo pareamento.");
  } else if (c == 'c' || c == 'C') {
    static const char* ledNames[4] = { "OFF", "FIRE", "RED_PULSE", "STATIC" };
    Serial.printf("Modo=%s  V=%.1f  H=%.1f  LED=%s\n",
                  sharedState.controlMode == MODE_ABSOLUTE ? "ABSOLUTO" : "INCREMENTAL",
                  sharedState.angleV, sharedState.angleH,
                  ledNames[sharedState.ledMode]);
  } else if (c == 'm' || c == 'M') {
    Event evt = { EVT_MODE_TOGGLE, 0, 0 };
    xQueueSend(servoControlQueue, &evt, 0);
  } else if (c == 's' || c == 'S') {
    printCpuStats();
  } else if (c == 'l' || c == 'L') {
    Event evt = { EVT_LED_CYCLE, 0, 0 };
    xQueueSend(ledEventQueue, &evt, 0);
  }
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

  servoStickQueue   = xQueueCreate(1, sizeof(Event));   // overwrite: so o mais recente
  servoControlQueue = xQueueCreate(4, sizeof(Event));
  ledEventQueue     = xQueueCreate(8, sizeof(Event));
  if (!servoStickQueue || !servoControlQueue || !ledEventQueue) {
    Serial.println("ERRO: falha a criar queues; heap insuficiente. Halted.");
    while (true) delay(1000);
  }

  // Todas as tasks no Core 1; Core 0 fica com o stack BT do Bluepad32.
  // NOTA: xTaskCreatePinnedToCore devolve pdPASS (1) ou -1 em falha; um AND
  // bit-a-bit nao os distingue (-1 tem todos os bits a 1). Comparar cada
  // retorno explicitamente com pdPASS.
  BaseType_t r1 = xTaskCreatePinnedToCore(inputTask, "inputTask", 4096, nullptr, 3, nullptr, 1);
  BaseType_t r2 = xTaskCreatePinnedToCore(servoTask, "servoTask", 4096, nullptr, 3, nullptr, 1);
  BaseType_t r3 = xTaskCreatePinnedToCore(ledTask,   "ledTask",   4096, nullptr, 2, nullptr, 1);
  if (r1 != pdPASS || r2 != pdPASS || r3 != pdPASS) {
    Serial.printf("ERRO: falha a criar tasks (input=%ld servo=%ld led=%ld). Halted.\n",
                  (long)r1, (long)r2, (long)r3);
    while (true) delay(1000);
  }

  Serial.println("PitDroid v2.3.3 pronto. Aguardando controle BT...");
  Serial.println("Serial: 'f' BT, 'c' estado, 'm' modo servos, 'l' cicla LED, 's' stats");
  Serial.println("Botoes: A=OFF  B=FIRE  X=RED_PULSE  Y=STATIC_GREEN");
}

void loop() {
  handleSerialCommands();
  delay(50);   // loopTask prio 1; cede aos workers.
}

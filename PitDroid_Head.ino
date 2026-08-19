// PitDroid Head v2.2.1
// Controle de servos + LEDs NeoPixel dos olhos do PitDroid via gamepad BT em ESP32.
// Requer: ESP32Servo + Bluepad32 >= 4.0 + Adafruit_NeoPixel
//
// v2.2.1 muda o pino do LED central de GPIO 7 (conflitava com flash SPI em
// modulos ESP32-WROOM-32) para GPIO 5 (safe em todas as variantes comuns).

#include <ESP32Servo.h>
#include <Bluepad32.h>
#include <Adafruit_NeoPixel.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// ---- Pinos servos -----------------------------------------------------------
constexpr int servoPinVertical   = 23;
constexpr int servoPinHorizontal = 22;

// ---- Pinos LEDs NeoPixel ----------------------------------------------------
constexpr int     ledPinRing     = 4;
// GPIO 5 e safe em ESP32-WROOM-32 (evita o conflito de GPIO 7 com flash SPI
// que os diagramas legacy tinham). Alternativa igualmente safe: GPIO 19.
constexpr int     ledPinCenter   = 5;
constexpr int     ledCountRing   = 13;
constexpr uint8_t ledBrightness  = 150;

// ---- Limites de pulso PWM (us). Ajustar conforme datasheet do servo ---------
constexpr int servoMinPulseUs = 500;
constexpr int servoMaxPulseUs = 2500;

// ---- Zona morta e limites angulares -----------------------------------------
constexpr int   deadZone     = 50;
constexpr float maxAngle     = 135.0f;
constexpr float minAngle     = 45.0f;
constexpr float speedFactor  = 0.05f;

// ---- Suavizacao (SmoothDamp) ------------------------------------------------
constexpr float smoothTime   = 0.35f;

// ---- Cadencia do loop -------------------------------------------------------
constexpr uint32_t loopIntervalMs = 20;
constexpr float    dt             = loopIntervalMs / 1000.0f;

// ---- Modos de controlo ------------------------------------------------------
enum ControlMode : uint8_t {
  MODE_ABSOLUTE    = 0,
  MODE_INCREMENTAL = 1,
};
ControlMode controlMode = MODE_ABSOLUTE;

// ---- Modos de LED (mapeados aos botoes A B X Y) -----------------------------
enum LedMode : uint8_t {
  LED_OFF    = 0,  // A: apagado
  LED_FIRE   = 1,  // B: anel de fogo + pulse laranja no centro (default)
  LED_RED    = 2,  // X: pulse vermelho em todos os LEDs
  LED_STATIC = 3,  // Y: cor estatica (verde)
};
LedMode ledMode = LED_FIRE;

// -----------------------------------------------------------------------------
Servo servoVertical;
Servo servoHorizontal;

Adafruit_NeoPixel stripRing(ledCountRing, ledPinRing, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel stripCenter(1, ledPinCenter, NEO_GRB + NEO_KHZ800);

float currentAngleVertical   = 90.0f;
float currentAngleHorizontal = 90.0f;

float posDampVelV = 0.0f, posDampVelH = 0.0f;
float currentVelV = 0.0f, currentVelH = 0.0f;
float velDampVelV = 0.0f, velDampVelH = 0.0f;

uint32_t ledLastRingUpdateMs  = 0;
uint32_t ledLastPulseUpdateMs = 0;
int      ledFireCurrentIdx    = 0;
bool     ledPulseIncreasing   = true;
int      ledPulseBrightness   = 0;

bool prevBtnA = false, prevBtnB = false, prevBtnX = false, prevBtnY = false;

ControllerPtr myControllers[BP32_MAX_GAMEPADS];

// -----------------------------------------------------------------------------
// SmoothDamp criticamente amortecido (Game Programming Gems 4).
float smoothDamp(float current, float target, float& vel, float smoothT, float step) {
  float omega = 2.0f / smoothT;
  float x = omega * step;
  float exp_ = 1.0f / (1.0f + x + 0.48f*x*x + 0.235f*x*x*x);
  float change = current - target;
  float temp = (vel + omega * change) * step;
  vel = (vel - omega * temp) * exp_;
  return target + (change + temp) * exp_;
}

float stickToAngle(int stick) {
  float center = (maxAngle + minAngle) * 0.5f;
  if (abs(stick) < deadZone) return center;
  float sign = (stick > 0) ? 1.0f : -1.0f;
  float norm = (stick - sign * deadZone) / (512.0f - deadZone);
  norm = constrain(norm, -1.0f, 1.0f);
  return center + norm * (maxAngle - center);
}

float stickToVelocity(int stick) {
  if (abs(stick) < deadZone) return 0.0f;
  float normalized = stick / 512.0f;
  float eased = normalized * fabsf(normalized);
  return eased * (maxAngle - minAngle) * speedFactor * (1000.0f / loopIntervalMs);
}

// ---- LED effects ------------------------------------------------------------
void ledEffectFire() {
  uint32_t now = millis();
  if (now - ledLastRingUpdateMs >= 50) {
    stripRing.clear();
    uint32_t base = stripRing.Color(255, 100, 0);
    stripRing.setPixelColor(ledFireCurrentIdx, base);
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
    // Laranja (FF4500) modulado
    uint8_t r = (uint16_t)255 * ledPulseBrightness / 255;
    uint8_t g = (uint16_t) 69 * ledPulseBrightness / 255;
    stripCenter.setPixelColor(0, stripCenter.Color(r, g, 0));
    stripCenter.show();
    ledLastPulseUpdateMs = now;
  }
}

void ledEffectRedPulse() {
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

void ledEffectStatic(uint32_t color) {
  for (int i = 0; i < ledCountRing; i++) stripRing.setPixelColor(i, color);
  stripCenter.setPixelColor(0, color);
  stripRing.show();
  stripCenter.show();
}

void ledEffectOff() {
  stripRing.clear();
  stripCenter.clear();
  stripRing.show();
  stripCenter.show();
}

void resetLedState() {
  ledFireCurrentIdx    = 0;
  ledPulseBrightness   = 0;
  ledPulseIncreasing   = true;
  ledLastRingUpdateMs  = 0;
  ledLastPulseUpdateMs = 0;
}

void updateLeds() {
  static LedMode lastMode = (LedMode)255;
  bool modeChanged = (ledMode != lastMode);
  lastMode = ledMode;
  switch (ledMode) {
    case LED_OFF:    if (modeChanged) ledEffectOff(); break;
    case LED_FIRE:   ledEffectFire(); break;
    case LED_RED:    ledEffectRedPulse(); break;
    case LED_STATIC: if (modeChanged) ledEffectStatic(stripRing.Color(0, 255, 0)); break;
  }
}

// ---- Bluepad32 callbacks ----------------------------------------------------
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

void onDisconnectedController(ControllerPtr ctl) {
  for (int i = 0; i < BP32_MAX_GAMEPADS; i++) {
    if (myControllers[i] == ctl) {
      myControllers[i] = nullptr;
      Serial.printf("Controle %d desconectado.\n", i + 1);
      return;
    }
  }
}

// ---- Loop de controlo -------------------------------------------------------
void processControllers() {
  for (int i = 0; i < BP32_MAX_GAMEPADS; i++) {
    ControllerPtr ctl = myControllers[i];
    if (!ctl || !ctl->isConnected() || !ctl->hasData()) continue;

    // Botoes -> modo de LED (deteccao de borda de subida)
    bool btnA = ctl->a();
    bool btnB = ctl->b();
    bool btnX = ctl->x();
    bool btnY = ctl->y();
    LedMode newMode = ledMode;
    if (btnA && !prevBtnA) newMode = LED_OFF;
    if (btnB && !prevBtnB) newMode = LED_FIRE;
    if (btnX && !prevBtnX) newMode = LED_RED;
    if (btnY && !prevBtnY) newMode = LED_STATIC;
    if (newMode != ledMode) {
      ledMode = newMode;
      resetLedState();
      Serial.printf("LED mode -> %u\n", (unsigned)ledMode);
    }
    prevBtnA = btnA; prevBtnB = btnB; prevBtnX = btnX; prevBtnY = btnY;

    // Sticks -> servos
    int stickV = ctl->axisY();
    int stickH = ctl->axisX();

    if (controlMode == MODE_ABSOLUTE) {
      float targetV = stickToAngle(stickV);
      float targetH = stickToAngle(stickH);
      currentAngleVertical   = smoothDamp(currentAngleVertical,   targetV, posDampVelV, smoothTime, dt);
      currentAngleHorizontal = smoothDamp(currentAngleHorizontal, targetH, posDampVelH, smoothTime, dt);
    } else {
      float targetVelV = stickToVelocity(stickV);
      float targetVelH = stickToVelocity(stickH);
      currentVelV = smoothDamp(currentVelV, targetVelV, velDampVelV, smoothTime, dt);
      currentVelH = smoothDamp(currentVelH, targetVelH, velDampVelH, smoothTime, dt);
      currentAngleVertical   += currentVelV * dt;
      currentAngleHorizontal += currentVelH * dt;
      currentAngleVertical   = constrain(currentAngleVertical,   minAngle, maxAngle);
      currentAngleHorizontal = constrain(currentAngleHorizontal, minAngle, maxAngle);
    }
    servoVertical.write((int)roundf(currentAngleVertical));
    servoHorizontal.write((int)roundf(currentAngleHorizontal));
    return;
  }
}

// ---- Estatisticas de CPU/tasks (FreeRTOS) -----------------------------------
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

// ---- Comandos Serial --------------------------------------------------------
// 'f' apaga chaves BT; 'c' estado; 'm' troca modo servos; 's' stats CPU
// 'l' cicla modo LED (0->1->2->3->0)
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
                  controlMode == MODE_ABSOLUTE ? "ABSOLUTO" : "INCREMENTAL",
                  currentAngleVertical, currentAngleHorizontal,
                  ledNames[ledMode]);
  } else if (c == 'm' || c == 'M') {
    controlMode = (controlMode == MODE_ABSOLUTE) ? MODE_INCREMENTAL : MODE_ABSOLUTE;
    posDampVelV = posDampVelH = 0.0f;
    velDampVelV = velDampVelH = 0.0f;
    currentVelV = currentVelH = 0.0f;
    Serial.printf("Modo -> %s\n", controlMode == MODE_ABSOLUTE ? "ABSOLUTO (Bottango-like)" : "INCREMENTAL");
  } else if (c == 's' || c == 'S') {
    printCpuStats();
  } else if (c == 'l' || c == 'L') {
    ledMode = (LedMode)((ledMode + 1) % 4);
    resetLedState();
    Serial.printf("LED mode -> %u\n", (unsigned)ledMode);
  }
}

void setup() {
  Serial.begin(115200);

  BP32.setup(&onConnectedController, &onDisconnectedController);

  servoVertical.attach(servoPinVertical,   servoMinPulseUs, servoMaxPulseUs);
  servoHorizontal.attach(servoPinHorizontal, servoMinPulseUs, servoMaxPulseUs);
  servoVertical.write((int)currentAngleVertical);
  servoHorizontal.write((int)currentAngleHorizontal);

  stripRing.begin();
  stripRing.setBrightness(ledBrightness);
  stripRing.show();
  stripCenter.begin();
  stripCenter.setBrightness(ledBrightness);
  stripCenter.show();

  Serial.println("PitDroid v2.2.1 pronto. Aguardando controle BT...");
  Serial.println("Serial: 'f' BT, 'c' estado, 'm' modo servos, 'l' cicla LED, 's' stats");
  Serial.println("Botoes: A=OFF  B=FIRE  X=RED_PULSE  Y=STATIC_GREEN");
}

void loop() {
  handleSerialCommands();
  if (BP32.update()) processControllers();
  updateLeds();

  // Cede o CPU ao scheduler FreeRTOS (fix v2.1.1).
  delay(loopIntervalMs);
}

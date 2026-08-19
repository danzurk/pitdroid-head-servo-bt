// PitDroid Head v2.1.1
// Controle de 2 servos (X, Y) da cabeca do PitDroid via gamepad BT em ESP32.
// Requer: ESP32Servo + Bluepad32 >= 4.0
//
// v2.1.1 corrige busy-wait no loop principal (regressao introduzida na v2.0.0)
// e adiciona comando Serial 's' para imprimir stats de CPU/tasks/heap.

#include <ESP32Servo.h>
#include <Bluepad32.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// ---- Pinos ------------------------------------------------------------------
constexpr int servoPinVertical   = 23;
constexpr int servoPinHorizontal = 22;

// ---- Limites de pulso PWM (us). Ajustar conforme datasheet do servo ---------
constexpr int servoMinPulseUs = 500;
constexpr int servoMaxPulseUs = 2500;

// ---- Zona morta e limites angulares -----------------------------------------
constexpr int   deadZone     = 50;       // 0..512
constexpr float maxAngle     = 135.0f;
constexpr float minAngle     = 45.0f;
constexpr float speedFactor  = 0.05f;    // usado apenas em MODE_INCREMENTAL

// ---- Suavizacao (SmoothDamp, criticamente amortecido) -----------------------
// Tempo aproximado para o alvo. Menor = mais nervoso, maior = mais teatral.
constexpr float smoothTime   = 0.35f;

// ---- Cadencia do loop (nao bloqueante) --------------------------------------
constexpr uint32_t loopIntervalMs = 20;
constexpr float    dt             = loopIntervalMs / 1000.0f;

// ---- Modos de controlo ------------------------------------------------------
enum ControlMode : uint8_t {
  MODE_ABSOLUTE    = 0,  // stick = posicao alvo; cabeca persegue com SmoothDamp
  MODE_INCREMENTAL = 1,  // stick = velocidade filtrada; cabeca fica onde parou
};
ControlMode controlMode = MODE_ABSOLUTE;

// -----------------------------------------------------------------------------
Servo servoVertical;
Servo servoHorizontal;

// Posicao actual dos servos (float para nao truncar pequenos passos)
float currentAngleVertical   = 90.0f;
float currentAngleHorizontal = 90.0f;

// Estado do filtro de posicao (SmoothDamp em MODE_ABSOLUTE)
float posDampVelV = 0.0f;
float posDampVelH = 0.0f;

// Estado do filtro de velocidade (SmoothDamp em MODE_INCREMENTAL)
float currentVelV = 0.0f;   // velocidade actual filtrada (graus/s)
float currentVelH = 0.0f;
float velDampVelV = 0.0f;
float velDampVelH = 0.0f;

ControllerPtr myControllers[BP32_MAX_GAMEPADS];

// -----------------------------------------------------------------------------
// SmoothDamp: filtro de 2a ordem criticamente amortecido (Game Programming Gems 4).
// Segue `target` a partir de `current` mantendo `vel` como estado. Sem overshoot,
// aceleracao continua, comportamento identico ao easing de keyframes do Bottango.
float smoothDamp(float current, float target, float& vel, float smoothT, float step) {
  float omega = 2.0f / smoothT;
  float x = omega * step;
  float exp_ = 1.0f / (1.0f + x + 0.48f*x*x + 0.235f*x*x*x);
  float change = current - target;
  float temp = (vel + omega * change) * step;
  vel = (vel - omega * temp) * exp_;
  return target + (change + temp) * exp_;
}

// Mapeia (-512..511) com deadZone linear -> [minAngle..maxAngle]. Centro no meio.
float stickToAngle(int stick) {
  float center = (maxAngle + minAngle) * 0.5f;
  if (abs(stick) < deadZone) return center;
  float sign = (stick > 0) ? 1.0f : -1.0f;
  float norm = (stick - sign * deadZone) / (512.0f - deadZone);
  norm = constrain(norm, -1.0f, 1.0f);
  return center + norm * (maxAngle - center);
}

// Mapeia (-512..511) com easing quadratico -> velocidade em graus/s.
float stickToVelocity(int stick) {
  if (abs(stick) < deadZone) return 0.0f;
  float normalized = stick / 512.0f;
  float eased = normalized * fabsf(normalized);
  return eased * (maxAngle - minAngle) * speedFactor * (1000.0f / loopIntervalMs);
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
// 'f' apaga chaves BT (forcar novo pareamento)
// 'c' imprime estado (modo + angulos)
// 'm' alterna modo de controlo (absoluto <-> incremental)
// 's' imprime stats de CPU/tasks/heap
void handleSerialCommands() {
  if (!Serial.available()) return;
  char c = Serial.read();
  if (c == 'f' || c == 'F') {
    Serial.println("A apagar chaves BT armazenadas...");
    BP32.forgetBluetoothKeys();
    Serial.println("Feito. Poe o controle em modo pareamento.");
  } else if (c == 'c' || c == 'C') {
    Serial.printf("Modo=%s  V=%.1f  H=%.1f\n",
                  controlMode == MODE_ABSOLUTE ? "ABSOLUTO" : "INCREMENTAL",
                  currentAngleVertical, currentAngleHorizontal);
  } else if (c == 'm' || c == 'M') {
    controlMode = (controlMode == MODE_ABSOLUTE) ? MODE_INCREMENTAL : MODE_ABSOLUTE;
    posDampVelV = posDampVelH = 0.0f;
    velDampVelV = velDampVelH = 0.0f;
    currentVelV = currentVelH = 0.0f;
    Serial.printf("Modo -> %s\n", controlMode == MODE_ABSOLUTE ? "ABSOLUTO (Bottango-like)" : "INCREMENTAL");
  } else if (c == 's' || c == 'S') {
    printCpuStats();
  }
}

void setup() {
  Serial.begin(115200);

  BP32.setup(&onConnectedController, &onDisconnectedController);

  servoVertical.attach(servoPinVertical,   servoMinPulseUs, servoMaxPulseUs);
  servoHorizontal.attach(servoPinHorizontal, servoMinPulseUs, servoMaxPulseUs);
  servoVertical.write((int)currentAngleVertical);
  servoHorizontal.write((int)currentAngleHorizontal);

  Serial.println("PitDroid v2.1.1 pronto. Aguardando controle BT...");
  Serial.println("Comandos: 'f' limpa BT, 'c' estado, 'm' troca modo, 's' stats CPU");
  Serial.printf("Modo inicial: %s\n", controlMode == MODE_ABSOLUTE ? "ABSOLUTO (Bottango-like)" : "INCREMENTAL");
}

void loop() {
  handleSerialCommands();

  if (BP32.update()) {
    processControllers();
  }

  // Cede o CPU ao scheduler FreeRTOS: em ESP32 Arduino, delay() traduz para
  // vTaskDelay() e permite a idle task correr (poupanca de energia + liberta
  // ciclos para BT/outros). Sem isto, este core fica em spin loop.
  delay(loopIntervalMs);
}

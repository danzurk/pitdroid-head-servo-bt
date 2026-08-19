// PitDroid Head v2.0.0
// Controle de 2 servos (X, Y) da cabeca do PitDroid via gamepad BT em ESP32.
// Requer: ESP32Servo + Bluepad32 >= 4.0

#include <ESP32Servo.h>
#include <Bluepad32.h>

// ---- Pinos ------------------------------------------------------------------
constexpr int servoPinVertical   = 23;
constexpr int servoPinHorizontal = 22;

// ---- Limites de pulso PWM (us). Ajustar conforme datasheet do servo ---------
constexpr int servoMinPulseUs = 500;
constexpr int servoMaxPulseUs = 2500;

// ---- Zona morta e limites angulares -----------------------------------------
constexpr int   deadZone    = 50;      // 0..512
constexpr float maxAngle    = 135.0f;
constexpr float minAngle    = 45.0f;
constexpr float speedFactor = 0.05f;   // fracao do range por tick

// ---- Cadencia do loop (nao bloqueante) --------------------------------------
constexpr uint32_t loopIntervalMs = 20;

// -----------------------------------------------------------------------------
Servo servoVertical;
Servo servoHorizontal;

// Angulos mantidos em float para nao perder pequenos incrementos por truncagem.
float currentAngleVertical   = 90.0f;
float currentAngleHorizontal = 90.0f;

ControllerPtr myControllers[BP32_MAX_GAMEPADS];
uint32_t lastTickMs = 0;

// Mapeia joystick (-512..511) para incremento angular com easing quadratico.
float joystickToIncrement(int joystickValue) {
  if (abs(joystickValue) < deadZone) return 0.0f;
  float normalized = joystickValue / 512.0f;      // -1.0 .. 1.0
  float eased = normalized * fabsf(normalized);   // preserva sinal
  return eased * (maxAngle - minAngle) * speedFactor;
}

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

void processControllers() {
  // Usa o primeiro slot ativo como piloto; os restantes ficam em standby.
  for (int i = 0; i < BP32_MAX_GAMEPADS; i++) {
    ControllerPtr ctl = myControllers[i];
    if (!ctl || !ctl->isConnected() || !ctl->hasData()) continue;

    currentAngleVertical   += joystickToIncrement(ctl->axisY());
    currentAngleHorizontal += joystickToIncrement(ctl->axisX());

    currentAngleVertical   = constrain(currentAngleVertical,   minAngle, maxAngle);
    currentAngleHorizontal = constrain(currentAngleHorizontal, minAngle, maxAngle);

    servoVertical.write((int)roundf(currentAngleVertical));
    servoHorizontal.write((int)roundf(currentAngleHorizontal));
    return;
  }
}

// Comandos via Serial (115200):
//   'f' -> apaga chaves BT armazenadas (forcar novo pareamento)
//   'c' -> imprime estado atual
void handleSerialCommands() {
  if (!Serial.available()) return;
  char c = Serial.read();
  if (c == 'f' || c == 'F') {
    Serial.println("A apagar chaves BT armazenadas...");
    BP32.forgetBluetoothKeys();
    Serial.println("Feito. Poe o controle em modo pareamento.");
  } else if (c == 'c' || c == 'C') {
    Serial.printf("V=%.1f  H=%.1f\n", currentAngleVertical, currentAngleHorizontal);
  }
}

void setup() {
  Serial.begin(115200);

  BP32.setup(&onConnectedController, &onDisconnectedController);
  // NOTA: forgetBluetoothKeys() NAO e chamado no boot (v1.x fazia isso e obrigava
  // a reparear a cada reset). Envia 'f' pelo Serial quando precisares limpar.

  servoVertical.attach(servoPinVertical,   servoMinPulseUs, servoMaxPulseUs);
  servoHorizontal.attach(servoPinHorizontal, servoMinPulseUs, servoMaxPulseUs);
  servoVertical.write((int)currentAngleVertical);
  servoHorizontal.write((int)currentAngleHorizontal);

  Serial.println("PitDroid v2.0.0 pronto. Aguardando controle BT... ('f' limpa pareamentos)");
}

void loop() {
  handleSerialCommands();

  uint32_t now = millis();
  if (now - lastTickMs < loopIntervalMs) return;
  lastTickMs = now;

  if (BP32.update()) {
    processControllers();
  }
}

#include <ESP32Servo.h>
#include <Bluepad32.h>

Servo servoVertical;
Servo servoHorizontal;
const int servoPinVertical   = 23;
const int servoPinHorizontal = 22;
int currentAngleVertical   = 90;
int currentAngleHorizontal = 90;

const int deadZone    = 50;
const int maxAngle    = 135;
const int minAngle    = 45;
const float speedFactor = 0.05f;

GamepadPtr connectedGamepad = nullptr;

// Mapeia joystick (-512..512) para incremento de angulo com easing
int joystickToIncrement(int joystickValue) {
  if (abs(joystickValue) < deadZone) return 0;

  float normalized = joystickValue / 512.0f;      // -1.0 .. 1.0
  float eased = normalized * abs(normalized);      // preserva sinal, suaviza
  return (int)(eased * (maxAngle - minAngle) * speedFactor);
}

void onControllerConnected(GamepadPtr gp) {
  Serial.println("Controle conectado!");
  connectedGamepad = gp;
  gp->setPlayerLEDs(0b0001);
}

void onControllerDisconnected(GamepadPtr gp) {
  Serial.println("Controle desconectado!");
  if (connectedGamepad == gp) connectedGamepad = nullptr;
}

void processControllerInputs() {
  if (!connectedGamepad || !connectedGamepad->isConnected()) return;

  int incV = joystickToIncrement(connectedGamepad->axisY());
  int incH = joystickToIncrement(connectedGamepad->axisX());

  currentAngleVertical   = constrain(currentAngleVertical   + incV, minAngle, maxAngle);
  currentAngleHorizontal = constrain(currentAngleHorizontal + incH, minAngle, maxAngle);

  servoVertical.write(currentAngleVertical);
  servoHorizontal.write(currentAngleHorizontal);
}

void setup() {
  Serial.begin(115200);

  BP32.setup(&onControllerConnected, &onControllerDisconnected);
  BP32.forgetBluetoothKeys();

  servoVertical.attach(servoPinVertical);
  servoHorizontal.attach(servoPinHorizontal);
  servoVertical.write(currentAngleVertical);
  servoHorizontal.write(currentAngleHorizontal);

  Serial.println("PitDroid pronto. Aguardando controle BT...");
}

void loop() {
  BP32.update();
  processControllerInputs();
  delay(20);
}

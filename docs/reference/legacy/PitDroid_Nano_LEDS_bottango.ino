#include "BottangoCore.h"
#include "BasicCommands.h"
#include <ESP32Servo.h>

// Configuração dos Servos
Servo servoVertical;
Servo servoHorizontal;
const int servoPinVertical = 23;
const int servoPinHorizontal = 22;
int currentAngleVertical = 90;
int currentAngleHorizontal = 90;

// Configuração de Incremento, Limites e Suavização
const int deadZone = 50;        // Zona morta para evitar pequenos movimentos
const int maxAngle = 135;       // Ângulo máximo permitido
const int minAngle = 45;        // Ângulo mínimo permitido

// Ponteiro para o controle conectado
GamepadPtr connectedGamepad = nullptr;

// Função de Easing para Movimento Suave
float easeInOutQuad(float t) {
  return t < 0.5 ? 2 * t * t : -1 + (4 - 2 * t) * t;
}

// Aplica Easing ao Movimento Incremental
int applyEasingToIncrement(int currentAngle, int joystickValue) {
  // Normaliza o valor do joystick para um intervalo de 0 a 1
  float normalizedInput = (joystickValue + 512.0) / 1024.0;
  normalizedInput = constrain(normalizedInput, 0.0, 1.0);

  // Aplica a função de easing
  float easedValue = easeInOutQuad(normalizedInput);

  // Calcula o incremento
  int increment = easedValue * (maxAngle - minAngle) * 0.05;

  // Atualiza o ângulo
  int newAngle = currentAngle + increment;
  return constrain(newAngle, minAngle, maxAngle); // Garante que o ângulo esteja nos limites
}

// Callback quando um controle é conectado
void onControllerConnected(GamepadPtr gp) {
  Serial.println("Controle conectado!");
  connectedGamepad = gp;
  connectedGamepad->setPlayerLEDs(0b0001); // Define o LED do jogador 1
}

// Callback quando um controle é desconectado
void onControllerDisconnected(GamepadPtr gp) {
  Serial.println("Controle desconectado!");
  if (connectedGamepad == gp) {
    connectedGamepad = nullptr;
  }
}

// Processa as Entradas do Controle Conectado
void processControllerInputs() {
  if (connectedGamepad && connectedGamepad->isConnected()) {
    // Lê os eixos analógicos do joystick esquerdo
    int joystickY = connectedGamepad->axisY(); // Vertical
    int joystickX = connectedGamepad->axisX(); // Horizontal

    // Aplica zona morta
    joystickY = (abs(joystickY) < deadZone) ? 0 : joystickY;
    joystickX = (abs(joystickX) < deadZone) ? 0 : joystickX;

    // Aplica easing e atualiza os ângulos
    int newAngleVertical = applyEasingToIncrement(currentAngleVertical, joystickY);
    int newAngleHorizontal = applyEasingToIncrement(currentAngleHorizontal, joystickX);

    // Atualiza os ângulos dos servos
    if (newAngleVertical != currentAngleVertical) {
      currentAngleVertical = newAngleVertical;
      servoVertical.write(currentAngleVertical);
      Serial.printf("Joystick Y: %d, Servo Vertical Angle: %d\n", joystickY, currentAngleVertical);
    }
    if (newAngleHorizontal != currentAngleHorizontal) {
      currentAngleHorizontal = newAngleHorizontal;
      servoHorizontal.write(currentAngleHorizontal);
      Serial.printf("Joystick X: %d, Servo Horizontal Angle: %d\n", joystickX, currentAngleHorizontal);
    }
  }
}

// Configuração Inicial
void setup() {
  Serial.begin(115200);
  Serial.println("Iniciando BottangoCore e controle de servos!");

  // Inicializa o Bottango
  BottangoCore::bottangoSetup();

  // Inicializa os servos
  servoVertical.attach(servoPinVertical);
  servoHorizontal.attach(servoPinHorizontal);
  servoVertical.write(currentAngleVertical);
  servoHorizontal.write(currentAngleHorizontal);
}

// Loop Principal
void loop() {
  BottangoCore::bottangoLoop();   // Atualiza o BottangoCore
  processControllerInputs();      // Processa entradas do joystick
}

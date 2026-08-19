/*
 * PitDroid Integrated Controller
 * Controle integrado para cabeça de Pit Droid com ESP32
 * 
 * Funcionalidades:
 * - Controle Bluetooth (Bluepad32)
 * - Servos X/Y com movimento suavizado
 * - LEDs NeoPixel para os olhos
 * - Preparação para áudio MP3/WAV
 * - Uso de múltiplos núcleos do ESP32
 */

#include <Bluepad32.h>
#include <ESP32Servo.h>
#include <Adafruit_NeoPixel.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

// ==================== CONFIGURAÇÕES GERAIS ====================

// Configuração dos Servos
#define SERVO_PIN_VERTICAL   23
#define SERVO_PIN_HORIZONTAL 22
#define SERVO_MIN_ANGLE      45
#define SERVO_MAX_ANGLE      135
#define SERVO_CENTER_ANGLE   90

// Configuração dos LEDs
#define LED_STRIP1_PIN       4
#define LED_STRIP1_COUNT     13
#define LED_STRIP2_PIN       7
#define LED_STRIP2_COUNT     1
#define LED_BRIGHTNESS       150

// Configuração do Controle
#define JOYSTICK_DEADZONE    50
#define CONTROLLER_UPDATE_MS 20

// Configuração de Áudio (preparação futura)
#define AUDIO_PIN_TX         17
#define AUDIO_PIN_RX         16

// ==================== CLASSES MODULARES ====================

#include "ServoController_Enhanced.h"
#include "AudioController.h"

// Usar a classe melhorada de controle de servos
typedef ServoControllerEnhanced ServoController;

// Classe para gerenciar LEDs dos olhos
class EyeLEDController {
private:
  Adafruit_NeoPixel strip1;
  Adafruit_NeoPixel strip2;
  
  // Estados dos efeitos
  int currentMode;
  unsigned long lastUpdate;
  float colorProgress;
  int currentLED;
  bool increasing;
  int currentBrightness;
  
  // Cores para diferentes modos
  uint32_t modeColors[4] = {
    0x000000, // Modo 0: Apagado
    0xFF4500, // Modo 1: Laranja (fogo)
    0xFF0000, // Modo 2: Vermelho
    0x00FF00  // Modo 3: Verde
  };

public:
  EyeLEDController() : 
    strip1(LED_STRIP1_COUNT, LED_STRIP1_PIN, NEO_GRB + NEO_KHZ800),
    strip2(LED_STRIP2_COUNT, LED_STRIP2_PIN, NEO_GRB + NEO_KHZ800) {
    currentMode = 1;
    lastUpdate = 0;
    colorProgress = 0;
    currentLED = 0;
    increasing = true;
    currentBrightness = 0;
  }
  
  void init() {
    strip1.begin();
    strip1.setBrightness(LED_BRIGHTNESS);
    strip1.show();
    
    strip2.begin();
    strip2.setBrightness(LED_BRIGHTNESS);
    strip2.show();
  }
  
  void setMode(int mode) {
    if (mode >= 0 && mode <= 3) {
      currentMode = mode;
    }
  }
  
  void update() {
    unsigned long currentMillis = millis();
    
    switch (currentMode) {
      case 0:
        // Modo apagado
        strip1.clear();
        strip2.clear();
        break;
        
      case 1:
        // Modo anel de fogo
        fireRingEffect(currentMillis);
        pulseEffect(currentMillis, modeColors[1]);
        break;
        
      case 2:
        // Modo pulsação vermelha
        pulseAllRed(currentMillis);
        break;
        
      case 3:
        // Modo cor estática
        staticColor(modeColors[3]);
        break;
    }
    
    strip1.show();
    strip2.show();
  }

private:
  void fireRingEffect(unsigned long currentMillis) {
    if (currentMillis - lastUpdate >= 50) {
      uint32_t fireColor = strip1.Color(255, 100, 0);
      
      strip1.setPixelColor(currentLED, fireColor);
      
      // Rastro
      for (int i = 1; i <= 2; i++) {
        int trailLED = (currentLED - i + LED_STRIP1_COUNT) % LED_STRIP1_COUNT;
        uint32_t trailColor = strip1.Color(255 / (i + 1), 100 / (i + 1), 0);
        strip1.setPixelColor(trailLED, trailColor);
      }
      
      currentLED = (currentLED + 1) % LED_STRIP1_COUNT;
      lastUpdate = currentMillis;
    }
  }
  
  void pulseEffect(unsigned long currentMillis, uint32_t color) {
    static unsigned long lastPulse = 0;
    
    if (currentMillis - lastPulse >= 15) {
      if (increasing) {
        currentBrightness += 5;
        if (currentBrightness >= 255) {
          increasing = false;
        }
      } else {
        currentBrightness -= 5;
        if (currentBrightness <= 0) {
          increasing = true;
        }
      }
      
      uint8_t red = ((color >> 16) & 0xFF) * currentBrightness / 255;
      uint8_t green = ((color >> 8) & 0xFF) * currentBrightness / 255;
      uint8_t blue = (color & 0xFF) * currentBrightness / 255;
      
      strip2.setPixelColor(0, strip2.Color(red, green, blue));
      lastPulse = currentMillis;
    }
  }
  
  void pulseAllRed(unsigned long currentMillis) {
    static unsigned long lastPulse = 0;
    
    if (currentMillis - lastPulse >= 30) {
      if (increasing) {
        currentBrightness += 3;
        if (currentBrightness >= 255) {
          increasing = false;
        }
      } else {
        currentBrightness -= 3;
        if (currentBrightness <= 0) {
          increasing = true;
        }
      }
      
      uint32_t redColor = strip1.Color(currentBrightness, 0, 0);
      
      for (int i = 0; i < LED_STRIP1_COUNT; i++) {
        strip1.setPixelColor(i, redColor);
      }
      strip2.setPixelColor(0, redColor);
      
      lastPulse = currentMillis;
    }
  }
  
  void staticColor(uint32_t color) {
    for (int i = 0; i < LED_STRIP1_COUNT; i++) {
      strip1.setPixelColor(i, color);
    }
    strip2.setPixelColor(0, color);
  }
};

// Classe para gerenciar controle Bluetooth
class BluetoothController {
private:
  GamepadPtr connectedGamepad;
  
public:
  BluetoothController() {
    connectedGamepad = nullptr;
  }
  
  void init() {
    BP32.setup(&onControllerConnected, &onControllerDisconnected);
  }
  
  static void onControllerConnected(GamepadPtr gp) {
    Serial.println("Controle conectado!");
    // Acesso à instância será feito via ponteiro global
  }
  
  static void onControllerDisconnected(GamepadPtr gp) {
    Serial.println("Controle desconectado!");
  }
  
  void setGamepad(GamepadPtr gp) {
    connectedGamepad = gp;
    if (connectedGamepad) {
      connectedGamepad->setPlayerLEDs(0b0001);
    }
  }
  
  GamepadPtr getGamepad() {
    return connectedGamepad;
  }
  
  bool isConnected() {
    return connectedGamepad && connectedGamepad->isConnected();
  }
  
  void getJoystickInput(int &x, int &y) {
    if (isConnected()) {
      x = connectedGamepad->axisX();
      y = connectedGamepad->axisY();
      
      // Aplica zona morta
      x = (abs(x) < JOYSTICK_DEADZONE) ? 0 : x;
      y = (abs(y) < JOYSTICK_DEADZONE) ? 0 : y;
    } else {
      x = 0;
      y = 0;
    }
  }
  
  bool getButtonState(int button) {
    if (isConnected()) {
      switch (button) {
        case 0: return connectedGamepad->a();
        case 1: return connectedGamepad->b();
        case 2: return connectedGamepad->x();
        case 3: return connectedGamepad->y();
        default: return false;
      }
    }
    return false;
  }
  
  void update() {
    BP32.update();
  }
};

// ==================== INSTÂNCIAS GLOBAIS ====================

ServoController servoController;
EyeLEDController eyeLEDController;
BluetoothController bluetoothController;
AudioController audioController;

// Semáforos para sincronização entre tarefas
SemaphoreHandle_t servoSemaphore;
SemaphoreHandle_t ledSemaphore;
SemaphoreHandle_t audioSemaphore;

// ==================== TAREFAS FREERTOS ====================

// Tarefa para controle de servos (Núcleo 0)
void servoTask(void *parameter) {
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xFrequency = pdMS_TO_TICKS(20); // 50Hz
  
  while (true) {
    if (xSemaphoreTake(servoSemaphore, portMAX_DELAY)) {
      servoController.update();
      xSemaphoreGive(servoSemaphore);
    }
    
    vTaskDelayUntil(&xLastWakeTime, xFrequency);
  }
}

// Tarefa para controle de LEDs (Núcleo 1)
void ledTask(void *parameter) {
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xFrequency = pdMS_TO_TICKS(16); // ~60Hz
  
  while (true) {
    if (xSemaphoreTake(ledSemaphore, portMAX_DELAY)) {
      eyeLEDController.update();
      xSemaphoreGive(ledSemaphore);
    }
    
    vTaskDelayUntil(&xLastWakeTime, xFrequency);
  }
}

// Tarefa principal de controle (Núcleo 1)
void controlTask(void *parameter) {
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xFrequency = pdMS_TO_TICKS(CONTROLLER_UPDATE_MS);
  
  // Estados anteriores dos botões para detecção de borda
  bool lastButtonStates[16] = {false}; // A, B, X, Y, D-Pad(4), L1, R1, L2, R2, Select, Start, L3, R3
  
  while (true) {
    // Atualiza Bluetooth
    bluetoothController.update();
    
    // Processa entrada do joystick
    int joystickX, joystickY;
    bluetoothController.getJoystickInput(joystickX, joystickY);
    
    // Converte para ângulos dos servos
    if (joystickX != 0 || joystickY != 0) {
      float targetVertical = map(joystickY, -512, 512, SERVO_MIN_ANGLE, SERVO_MAX_ANGLE);
      float targetHorizontal = map(joystickX, -512, 512, SERVO_MIN_ANGLE, SERVO_MAX_ANGLE);
      
      if (xSemaphoreTake(servoSemaphore, pdMS_TO_TICKS(5))) {
        servoController.setTarget(targetVertical, targetHorizontal);
        xSemaphoreGive(servoSemaphore);
      }
    }
    
    if (bluetoothController.isConnected()) {
      GamepadPtr gp = bluetoothController.getGamepad();
      
      // Array de funções para ler botões
      bool currentButtonStates[16] = {
        gp->a(),           // 0: A
        gp->b(),           // 1: B  
        gp->x(),           // 2: X
        gp->y(),           // 3: Y
        gp->dpad() == 0x01, // 4: D-Pad Up
        gp->dpad() == 0x02, // 5: D-Pad Down
        gp->dpad() == 0x08, // 6: D-Pad Left
        gp->dpad() == 0x04, // 7: D-Pad Right
        gp->l1(),          // 8: L1
        gp->r1(),          // 9: R1
        gp->l2(),          // 10: L2
        gp->r2(),          // 11: R2
        gp->miscBack(),    // 12: Select/Back
        gp->miscHome(),    // 13: Start/Home
        gp->thumbL(),      // 14: L3 (Left stick button)
        gp->thumbR()       // 15: R3 (Right stick button)
      };
      
      // Processa botões para efeitos sonoros (detecção de borda de subida)
      for (int i = 0; i < 16; i++) {
        if (currentButtonStates[i] && !lastButtonStates[i]) {
          // Botão pressionado (borda de subida)
          if (xSemaphoreTake(audioSemaphore, pdMS_TO_TICKS(5))) {
            audioController.playButtonSound(i);
            xSemaphoreGive(audioSemaphore);
          }
        }
        lastButtonStates[i] = currentButtonStates[i];
      }
      
      // Processa botões para controle de LEDs (apenas A, B, X, Y)
      static bool lastLEDButtonStates[4] = {false, false, false, false};
      for (int i = 0; i < 4; i++) {
        if (currentButtonStates[i] && !lastLEDButtonStates[i]) {
          if (xSemaphoreTake(ledSemaphore, pdMS_TO_TICKS(5))) {
            eyeLEDController.setMode(i);
            xSemaphoreGive(ledSemaphore);
          }
        }
        lastLEDButtonStates[i] = currentButtonStates[i];
      }
    }
    
    vTaskDelayUntil(&xLastWakeTime, xFrequency);
  }
}

// ==================== SETUP E LOOP PRINCIPAL ====================

void setup() {
  Serial.begin(115200);
  Serial.println("Iniciando PitDroid Integrated Controller...");
  
  // Inicializa componentes
  servoController.init();
  eyeLEDController.init();
  bluetoothController.init();
  
  // Inicializa áudio (pode falhar se módulo não estiver conectado)
  if (audioController.init(AUDIO_PIN_RX, AUDIO_PIN_TX)) {
    audioController.playStartupSound();
    audioController.listSoundEffects();
  } else {
    Serial.println("Aviso: Módulo de áudio não detectado - continuando sem áudio");
  }
  
  // Cria semáforos
  servoSemaphore = xSemaphoreCreateMutex();
  ledSemaphore = xSemaphoreCreateMutex();
  audioSemaphore = xSemaphoreCreateMutex();
  
  // Cria tarefas em núcleos específicos
  xTaskCreatePinnedToCore(
    servoTask,      // Função da tarefa
    "ServoTask",    // Nome da tarefa
    4096,           // Tamanho da pilha
    NULL,           // Parâmetro
    2,              // Prioridade
    NULL,           // Handle da tarefa
    0               // Núcleo 0
  );
  
  xTaskCreatePinnedToCore(
    ledTask,        // Função da tarefa
    "LEDTask",      // Nome da tarefa
    4096,           // Tamanho da pilha
    NULL,           // Parâmetro
    1,              // Prioridade
    NULL,           // Handle da tarefa
    1               // Núcleo 1
  );
  
  xTaskCreatePinnedToCore(
    controlTask,    // Função da tarefa
    "ControlTask",  // Nome da tarefa
    8192,           // Tamanho da pilha
    NULL,           // Parâmetro
    3,              // Prioridade alta
    NULL,           // Handle da tarefa
    1               // Núcleo 1
  );
  
  Serial.println("Sistema inicializado com sucesso!");
}

void loop() {
  // Loop principal vazio - tudo é gerenciado pelas tarefas FreeRTOS
  vTaskDelay(pdMS_TO_TICKS(1000));
}


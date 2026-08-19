#include <Adafruit_NeoPixel.h>

#define NUM_LEDS_STRIP1 13 // Número de LEDs na fita 1
#define DATA_PIN_STRIP1 4  // Pino de dados para a fita 1 no Arduino Nano
#define NUM_LEDS_STRIP2 1  // Número de LEDs na fita 2
#define DATA_PIN_STRIP2 7  // Pino de dados para a fita 2 no Arduino Nano
#define BRIGHTNESS 150     // Brilho geral dos LEDs
#define MIN_DELAY 15       // Delay mínimo para velocidade máxima ajustada
#define MAX_DELAY 100      // Delay máximo para velocidade mínima

Adafruit_NeoPixel strip1 = Adafruit_NeoPixel(NUM_LEDS_STRIP1, DATA_PIN_STRIP1, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel strip2 = Adafruit_NeoPixel(NUM_LEDS_STRIP2, DATA_PIN_STRIP2, NEO_GRB + NEO_KHZ800);

// Variáveis globais
float colorProgress = 0.0;
unsigned long lastUpdateStrip1 = 0;
unsigned long lastUpdateStrip2 = 0;
unsigned long fireRingStartTime = 0;
unsigned long fireRingLastMillis = 0;
int currentLED = 0;
int fireRingPhase = 0; // 0: Aceleração, 1: Estabilização, 2: Desaceleração

// Variável de cor para a fita 2
uint32_t strip2Color = Adafruit_NeoPixel::Color(255, 255, 255); // Cor inicial (branco)
uint32_t staticColor = Adafruit_NeoPixel::Color(0, 255, 0);    // Cor inicial para o modo 3 (verde)

// Variável para selecionar o modo
int mode = 1; // Modo inicial

void setup() {
  strip1.begin();
  strip1.setBrightness(BRIGHTNESS); // Define o brilho geral para a fita 1
  strip1.show(); // Inicializa todos os LEDs da fita 1 apagados

  strip2.begin();
  strip2.setBrightness(BRIGHTNESS); // Define o brilho geral para a fita 2
  strip2.show(); // Inicializa todos os LEDs da fita 2 apagados

  fireRingStartTime = millis();
}

void loop() {
  unsigned long currentMillis = millis();

  switch (mode) {
    case 1:
      // Modo 1: Anel de Fogo e Pulsação
      fireRingMode(strip1, NUM_LEDS_STRIP1, currentMillis);
      if (currentMillis - lastUpdateStrip2 >= 15) {
        pulseColor(strip2, NUM_LEDS_STRIP2, 40, currentMillis, strip2Color);
        lastUpdateStrip2 = currentMillis;
      }
      break;

    case 2:
      // Modo 2: Todos os LEDs pulsando em vermelho
      pulseAllRedSync(currentMillis);
      break;

    case 3:
      // Modo 3: Todos os LEDs estáveis em uma cor
      setStaticColor(staticColor);
      break;

    default:
      // Caso padrão: Todos os LEDs apagados
      strip1.clear();
      strip1.show();
      strip2.clear();
      strip2.show();
      break;
  }
}

void fireRingMode(Adafruit_NeoPixel &strip, int numLeds, unsigned long currentMillis) {
  unsigned long phaseDuration = 5000; // Duração de cada fase em milissegundos
  unsigned long elapsed = currentMillis - fireRingStartTime;

  // Determina a fase atual com base no tempo
  if (elapsed < phaseDuration) {
    fireRingPhase = 0; // Aceleração
  } else if (elapsed < 3 * phaseDuration) {
    fireRingPhase = 1; // Estabilização
  } else if (elapsed < 4 * phaseDuration) {
    fireRingPhase = 2; // Desaceleração
  } else {
    fireRingStartTime = currentMillis; // Reinicia o ciclo
    fireRingPhase = 0;
  }

  // Configura o atraso com base na fase
  int delayMs;
  switch (fireRingPhase) {
    case 0:
      delayMs = map(elapsed, 0, phaseDuration, MAX_DELAY, MIN_DELAY);
      colorProgress = (float)elapsed / phaseDuration;
      break;
    case 1:
      delayMs = MIN_DELAY;
      colorProgress = 1.0;
      break;
    case 2:
      delayMs = map(elapsed - 3 * phaseDuration, 0, phaseDuration, MIN_DELAY, MAX_DELAY);
      colorProgress = 1.0 - (float)(elapsed - 3 * phaseDuration) / phaseDuration;
      break;
  }

  // Atualiza o LED ativo e o rastro, respeitando o delay calculado
  if (currentMillis - fireRingLastMillis >= delayMs) {
    uint32_t currentColor = getEvolvingColor(strip, colorProgress);
    strip.setPixelColor(currentLED, currentColor);

    for (int i = 1; i <= 2; i++) {
      int trailLED = (currentLED - i + numLeds) % numLeds;
      uint32_t trailColor = strip.Color(
          (uint8_t)(Red(currentColor) * (0.6 / i)),
          (uint8_t)(Green(currentColor) * (0.6 / i)),
          (uint8_t)(Blue(currentColor) * (0.6 / i)));
      strip.setPixelColor(trailLED, trailColor);
    }

    strip.show();
    currentLED = (currentLED + 1) % numLeds;
    fireRingLastMillis = currentMillis;
  }
}

void pulseColor(Adafruit_NeoPixel &strip, int numLeds, int bpm, unsigned long currentMillis, uint32_t color) {
  static unsigned long lastPulseMillis = 0;
  static bool increasing = true;
  static int currentBrightness = 0;

  int pulseDuration = 60000 / bpm;
  int stepDuration = pulseDuration / 510;

  if (currentMillis - lastPulseMillis >= stepDuration) {
    if (increasing) {
      currentBrightness++;
      if (currentBrightness >= 255) {
        increasing = false;
      }
    } else {
      currentBrightness--;
      if (currentBrightness <= 0) {
        increasing = true;
      }
    }

    uint8_t red = (Red(color) * currentBrightness) / 255;
    uint8_t green = (Green(color) * currentBrightness) / 255;
    uint8_t blue = (Blue(color) * currentBrightness) / 255;
    uint32_t pulsingColor = strip.Color(red, green, blue);

    for (int i = 0; i < numLeds; i++) {
      strip.setPixelColor(i, pulsingColor);
    }
    strip.show();

    lastPulseMillis = currentMillis;
  }
}

void pulseAllRedSync(unsigned long currentMillis) {
  static unsigned long lastPulseMillis = 0;
  static bool increasing = true;
  static int currentBrightness = 0;

  int bpm = 40;
  int pulseDuration = 60000 / bpm;
  int stepDuration = pulseDuration / 510;

  if (currentMillis - lastPulseMillis >= stepDuration) {
    if (increasing) {
      currentBrightness++;
      if (currentBrightness >= 255) {
        increasing = false;
      }
    } else {
      currentBrightness--;
      if (currentBrightness <= 0) {
        increasing = true;
      }
    }

    uint8_t red = (255 * currentBrightness) / 255;
    uint8_t green = 0;
    uint8_t blue = 0;
    uint32_t pulsingColor = strip1.Color(red, green, blue);

    // Atualiza fita 1
    for (int i = 0; i < NUM_LEDS_STRIP1; i++) {
      strip1.setPixelColor(i, pulsingColor);
    }
    strip1.show();

    // Atualiza fita 2
    strip2.setPixelColor(0, pulsingColor);
    strip2.show();

    lastPulseMillis = currentMillis;
  }
}

void setStaticColor(uint32_t color) {
  for (int i = 0; i < NUM_LEDS_STRIP1; i++) {
    strip1.setPixelColor(i, color);
  }
  strip1.show();

  for (int i = 0; i < NUM_LEDS_STRIP2; i++) {
    strip2.setPixelColor(i, color);
  }
  strip2.show();
}

uint8_t Red(uint32_t color) {
  return (color >> 16) & 0xFF;
}
uint8_t Green(uint32_t color) {
  return (color >> 8) & 0xFF;
}
uint8_t Blue(uint32_t color) {
  return color & 0xFF;
}

uint32_t getEvolvingColor(Adafruit_NeoPixel &strip, float progress) {
  uint8_t red, green, blue;

  if (progress < 0.5) {
    red = lerp(200, 255, progress * 2);
    green = lerp(200, 240, progress * 2);
    blue = lerp(255, 200, progress * 2);
  } else {
    red = lerp(255, 255, (progress - 0.5) * 2);
    green = lerp(240, 100, (progress - 0.5) * 2);
    blue = lerp(200, 0, (progress - 0.5) * 2);
  }

  return strip.Color(red, green, blue);
}

uint8_t lerp(uint8_t start, uint8_t end, float t) {
  return start + (end - start) * t;
}

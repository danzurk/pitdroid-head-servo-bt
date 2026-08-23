// audio.h - Wrapper modular sobre o DFPlayer Mini.
//
// Isola a biblioteca DFRobotDFPlayerMini para o resto do sketch nao precisar
// de a conhecer. Degradacao graciosa: se begin() falhar (hardware nao ligado
// ou SD sem MP3s), todas as chamadas ficam no-op e isReady() retorna false.
//
// A instancia global "audio" e usada pelo audioTask; nunca chamar directamente
// de outra task para nao serializar contra a UART (a audioTask e que consome
// a queue).

#pragma once
#include <Arduino.h>

class AudioController {
public:
  // Inicializa UART2 + handshake DFPlayer. Retorna true em sucesso.
  // Em caso de falha, lastError() descreve a razao e o modulo fica em
  // modo passivo (todas as chamadas de reproducao sao no-op).
  bool begin();

  bool isReady() const { return _ready; }
  const char* lastError() const { return _lastError; }

  // Reproducao. track = numero do ficheiro (1..N). track=0 e ignorado.
  void playTrack(uint16_t track);
  void playLoop(uint16_t track);
  void stop();

  // Volume 0..30 (clampado). Devolve o valor efectivamente aplicado.
  uint8_t setVolume(uint8_t volume);
  uint8_t volume() const { return _volume; }

  // Estatisticas simples.
  uint32_t tracksPlayed() const { return _tracksPlayed; }

private:
  bool         _ready        = false;
  const char*  _lastError    = "nao inicializado";
  uint8_t      _volume       = 0;
  uint32_t     _tracksPlayed = 0;
};

extern AudioController audio;

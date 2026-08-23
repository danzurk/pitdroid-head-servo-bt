// audio.cpp - Implementacao do AudioController.

#include "audio.h"
#include "config.h"
#include <DFRobotDFPlayerMini.h>

AudioController audio;

// UART2 hardware; DFPlayer trabalha a 9600 8N1.
static HardwareSerial dfSerial(audioUartNum);
static DFRobotDFPlayerMini dfPlayer;

bool AudioController::begin() {
  dfSerial.begin(audioBaud, SERIAL_8N1, audioRxPin, audioTxPin);

  // dfPlayer.begin() bloqueia ate handshake ou timeout (~1s tipico).
  // Se o modulo nao esta ligado ou o SD nao tem media valido, falha.
  if (!dfPlayer.begin(dfSerial, /*isACK=*/true, /*doReset=*/true)) {
    _lastError = "DFPlayer sem resposta (cablagem TX/RX/GND ou SD invalido)";
    _ready = false;
    return false;
  }

  dfPlayer.setTimeOut(500);
  dfPlayer.EQ(DFPLAYER_EQ_NORMAL);
  dfPlayer.outputDevice(DFPLAYER_DEVICE_SD);

  _volume = audioDefaultVolume;
  dfPlayer.volume(_volume);

  _ready = true;
  _lastError = "";
  return true;
}

void AudioController::playTrack(uint16_t track) {
  if (!_ready || track == 0) return;
  dfPlayer.play(track);
  _tracksPlayed++;
}

void AudioController::playLoop(uint16_t track) {
  if (!_ready || track == 0) return;
  dfPlayer.loop(track);
  _tracksPlayed++;
}

void AudioController::stop() {
  if (!_ready) return;
  dfPlayer.stop();
}

uint8_t AudioController::setVolume(uint8_t v) {
  if (v > audioVolumeMax) v = audioVolumeMax;
  _volume = v;
  if (_ready) dfPlayer.volume(_volume);
  return _volume;
}

// config.h - Constantes de configuracao centralizadas.
// Header partilhado por PitDroid_Head.ino e pelos modulos (audio.*).
// Alterar valores aqui e a unica fonte de verdade.
//
// NOTA: se alterares os valores usados em stickToAngle/stickToVelocity/smoothDamp
// (deadZone, maxAngle, minAngle, speedFactor, smoothTime, servoTickMs), tens de
// actualizar tambem tests/pure_math.py e correr `python tests/run_tests.py`.

#pragma once
#include <Arduino.h>

// ---- Pinos servos -----------------------------------------------------------
constexpr int servoPinVertical   = 23;
constexpr int servoPinHorizontal = 22;

// ---- Pinos LEDs NeoPixel ----------------------------------------------------
constexpr int     ledPinRing     = 4;
constexpr int     ledPinCenter   = 5;   // era 7 ate v2.2.0 (conflito flash SPI WROOM)
constexpr int     ledCountRing   = 13;
constexpr uint8_t ledBrightness  = 150;

// ---- Audio (DFPlayer Mini via UART2) ----------------------------------------
constexpr int      audioRxPin        = 16;   // ESP32 RX <- DFPlayer TX
constexpr int      audioTxPin        = 17;   // ESP32 TX -> DFPlayer RX (via 1k)
constexpr uint8_t  audioUartNum      = 2;    // UART2 hardware
constexpr uint32_t audioBaud         = 9600; // fixo por spec do DFPlayer
constexpr uint8_t  audioDefaultVolume = 15;  // 0..30 (metade)
constexpr uint8_t  audioVolumeMax    = 30;
constexpr uint8_t  audioVolumeStep   = 2;    // '+'/'-' no Serial

// ---- Limites de pulso PWM (us) ---------------------------------------------
constexpr int servoMinPulseUs = 500;
constexpr int servoMaxPulseUs = 2500;

// ---- Tuning do controlo -----------------------------------------------------
constexpr int   deadZone     = 50;
constexpr float maxAngle     = 135.0f;
constexpr float minAngle     = 45.0f;
constexpr float speedFactor  = 0.05f;
constexpr float smoothTime   = 0.35f;

// ---- Cadencias das tasks ----------------------------------------------------
constexpr uint32_t inputTickMs = 20;    // 50 Hz gamepad + fan-out
constexpr uint32_t servoTickMs = 20;    // 50 Hz servos
constexpr uint32_t ledTickMs   = 16;    // ~60 Hz LEDs
constexpr uint32_t audioTickMs = 50;    // 20 Hz audio (eventos raros)
constexpr float    servoDt     = servoTickMs / 1000.0f;

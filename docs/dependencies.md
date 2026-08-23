# Dependências de compilação

Toolchain e bibliotecas necessárias para compilar e fazer upload do sketch `PitDroid_Head.ino` (v2.4.0).

## Ambiente

| Item | Versão recomendada | Notas |
|---|---|---|
| **Arduino IDE** | 2.x (2.3+) | https://www.arduino.cc/en/software |
| **Sistema operativo** | Qualquer suportado pelo Arduino IDE | Windows/macOS/Linux |

## Core ESP32 (via Bluepad32)

O Bluepad32 substitui o core padrão do ESP32; **não instalar os dois** em paralelo.

### Board manager URL

`File → Preferences → Additional boards manager URLs`:

```
https://raw.githubusercontent.com/ricardoquesada/esp32-arduino-lib-builder/master/bluepad32_files/package_esp32_bluepad32_index.json
```

### Instalação

`Tools → Board → Boards Manager` → procurar `esp32 bluepad32` → instalar **ESP32 + Bluepad32** de Ricardo Quesada.

| Package | Versão mínima | Notas |
|---|---|---|
| **ESP32 + Bluepad32** | **4.0 ou superior** | Exige a API nova (`ControllerPtr`). Versões < 4.0 usam `GamepadPtr` e **não compilam** este sketch. |

### Selecção da board

`Tools → Board → ESP32 Bluepad32 Arduino → ESP32 Dev Module`

### Configurações de upload

| Parâmetro | Valor |
|---|---|
| Board | ESP32 Dev Module |
| Upload Speed | 115200 |
| CPU Frequency | 240MHz |
| Flash Size | 4MB |
| Partition Scheme | Default 4MB with spiffs |
| Port | COMx (porta do teu ESP32) |

## Bibliotecas

Instalar via `Sketch → Include Library → Manage Libraries` (`Ctrl+Shift+I`).

| Biblioteca | Autor | Versão testada | Necessária desde | Propósito |
|---|---|---|---|---|
| **ESP32Servo** | Kevin Harrington / John K. Bennett | 3.0.x (testado 3.0.5) | v1.0.0 | Controlo PWM dos servos horizontal/vertical |
| **Adafruit NeoPixel** | Adafruit | 1.12.x (testado 1.12.3) | v2.2.0 | Anel + centro do olho (WS2812B) |
| **Bluepad32** | Ricardo Quesada | 4.x (vem com o core) | v2.0.0 | Gamepad Bluetooth (PS4/PS5/Xbox/Switch/genéricos) |
| **DFRobotDFPlayerMini** | DFRobot | 1.0.5 ou superior | v2.4.0 | Reprodução MP3 do cartão SD via módulo DFPlayer Mini |

### FreeRTOS

Vem incluído no core ESP32 (é o RTOS que corre por baixo do Arduino no ESP32). Nenhuma instalação separada. Usado directamente via `<freertos/FreeRTOS.h>`, `<freertos/task.h>` e `<freertos/queue.h>`.

## Compatibilidade de versões

### Bluepad32 4.x → 5.x

Se sair uma versão 5.x do core, verificar release notes antes de actualizar. O sketch usa:
- `ControllerPtr` (introduzido em 4.0)
- `BP32.setup(&onConnectedController, &onDisconnectedController)`
- `BP32.update()`, `BP32.forgetBluetoothKeys()`
- `ctl->axisX()`, `ctl->axisY()`, `ctl->a()`, `ctl->b()`, `ctl->x()`, `ctl->y()`, `ctl->l1()`, `ctl->r1()`, `ctl->l2()`, `ctl->r2()`, `ctl->miscBack()`, `ctl->miscHome()`, `ctl->thumbL()`, `ctl->thumbR()`, `ctl->dpad()`, `ctl->hasData()`, `ctl->isConnected()`, `ctl->setPlayerLEDs()`

Se estas APIs mudarem, actualizar o `inputTask` e callbacks em `PitDroid_Head.ino`.

### ESP32Servo 3.x

API estável há vários anos. Sketch usa:
- `Servo::attach(pin, minPulseUs, maxPulseUs)` (assinatura com limites de pulso, presente desde 0.7+)
- `Servo::write(angle)`

### Adafruit NeoPixel 1.12.x

API estável. Sketch usa:
- Construtor: `Adafruit_NeoPixel(numLeds, pin, NEO_GRB + NEO_KHZ800)`
- `begin()`, `setBrightness()`, `show()`, `clear()`, `setPixelColor()`, `Color()`

Se actualizares para 2.x (quando/se aparecer), verificar breaking changes.

### DFRobotDFPlayerMini 1.0.5+

Sketch usa:
- `DFRobotDFPlayerMini::begin(HardwareSerial&, isACK=true, doReset=true)`
- `play(track)`, `loop(track)`, `stop()`
- `volume(0..30)`, `EQ(DFPLAYER_EQ_NORMAL)`, `outputDevice(DFPLAYER_DEVICE_SD)`
- `setTimeOut(ms)`

Existem forks e alternativas (`DFPlayerMini_Fast`) — para os trocar tens de mexer só em `audio.cpp` (isolamento modular; ver [`../audio.h`](../audio.h)).

## Verificar instalação

Antes de compilar pela primeira vez:

1. Board seleccionada em `Tools → Board`: `ESP32 Bluepad32 Arduino → ESP32 Dev Module`.
2. Todas as bibliotecas da tabela acima instaladas.
3. Nenhuma versão de "ESP32 by Espressif" a competir com o Bluepad32 (se ambas instaladas, remover a de Espressif).
4. Porta COM visível em `Tools → Port` com o ESP32 ligado.

Compilar (`Sketch → Verify/Compile`) deve terminar sem erros. Se aparecer:

| Erro típico | Causa provável | Solução |
|---|---|---|
| `ControllerPtr does not name a type` | Bluepad32 < 4.0 instalado | Actualizar core Bluepad32 |
| `DFRobotDFPlayerMini.h: No such file or directory` | Biblioteca não instalada | Library Manager → instalar |
| `Adafruit_NeoPixel.h: No such file or directory` | Idem | Idem |
| `ESP32Servo.h: No such file or directory` | Idem | Idem |
| `undefined reference to loop`/`setup` | Board errada seleccionada | Escolher `ESP32 Dev Module` no menu Bluepad32 |

Ver também [`../README.md`](../README.md) para o guia de instalação passo-a-passo.

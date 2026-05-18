# PitDroid Head Servo BT — Guia de Instalação

Controle de 2 servos (eixo X e Y) via controle de videogame Bluetooth, rodando em ESP32.

---

## 1. Arduino IDE

Baixe e instale o Arduino IDE 2.x:
https://www.arduino.cc/en/software

---

## 2. Adicionar suporte ao ESP32 com Bluepad32

O Bluepad32 substitui o core padrão do ESP32, por isso é instalado como uma placa separada — não pelo gerenciador de bibliotecas comum.

### 2.1 Abrir preferências

`File → Preferences` (ou `Ctrl + ,`)

### 2.2 Adicionar URL do board manager

No campo **Additional boards manager URLs**, adicione:

```
https://raw.githubusercontent.com/ricardoquesada/esp32-arduino-lib-builder/master/bluepad32_files/package_esp32_bluepad32_index.json
```

Se já existir outra URL, separe com vírgula.

Clique em **OK**.

### 2.3 Instalar a placa

`Tools → Board → Boards Manager`

Busque: `esp32 bluepad32`

Instale: **ESP32 + Bluepad32** (de Ricardo Quesada)

> Não instale o "ESP32 by Espressif" junto — use apenas o Bluepad32 para este projeto.

### 2.4 Selecionar a placa correta

`Tools → Board → ESP32 Bluepad32 Arduino → ESP32 Dev Module`

---

## 3. Instalar biblioteca ESP32Servo

`Sketch → Include Library → Manage Libraries` (ou `Ctrl + Shift + I`)

Busque: `ESP32Servo`

Instale: **ESP32Servo** de Kevin Harrington / John K. Bennett

---

## 4. Configurações de upload

| Parâmetro | Valor |
|---|---|
| Board | ESP32 Dev Module |
| Upload Speed | 115200 |
| CPU Frequency | 240MHz |
| Flash Size | 4MB |
| Partition Scheme | Default 4MB with spiffs |
| Port | COMx (porta do seu ESP32) |

Para descobrir a porta: conecte o ESP32 e veja qual COM aparece em `Tools → Port`.

---

## 5. Conexão dos servos

| Servo | Pino ESP32 |
|---|---|
| Vertical (eixo Y) | GPIO 23 |
| Horizontal (eixo X) | GPIO 22 |

Alimentação dos servos: use fonte externa 5V com GND comum ao ESP32. Não alimente servos direto pelo pino 3.3V/5V do ESP32.

---

## 6. Primeiro upload

1. Abra `PitDroid_Nano_LEDS.ino` no Arduino IDE
2. Conecte o ESP32 via USB
3. Selecione a porta em `Tools → Port`
4. Clique em **Upload** (→)
5. Abra o Serial Monitor (`Ctrl + Shift + M`) em **115200 baud**
6. Você verá: `PitDroid pronto. Aguardando controle BT...`

---

## 7. Parear o controle

O Bluepad32 suporta controles PS4, PS5, Xbox, Nintendo Switch Pro e genéricos BT.

1. Coloque o controle em modo de pareamento
2. O ESP32 detecta automaticamente — sem necessidade de pareamento manual pelo celular
3. Ao conectar, o Serial Monitor exibe: `Controle conectado!`
4. LED do jogador 1 acende no controle

> Na primeira conexão após ligar o ESP32, o pareamento pode levar alguns segundos.

---

## 8. Ajustes de comportamento

No arquivo `.ino`, as constantes abaixo controlam o movimento:

```cpp
const int deadZone    = 50;    // zona morta do joystick (0–512)
const int maxAngle    = 135;   // limite máximo dos servos em graus
const int minAngle    = 45;    // limite mínimo dos servos em graus
const float speedFactor = 0.05f; // velocidade de resposta (0.01 = lento, 0.1 = rápido)
```

---

## 9. Solução de problemas

| Sintoma | Causa provável | Solução |
|---|---|---|
| Erro de compilação `GamepadPtr` | Bluepad32 não instalado como core | Refazer passo 2 |
| Servo oscilando sem tocar no joystick | `deadZone` baixo | Aumentar para 80–100 |
| Servo não chega ao limite desejado | `maxAngle`/`minAngle` incorretos | Ajustar conforme o servo físico |
| Controle não conecta | Cache BT antigo | `BP32.forgetBluetoothKeys()` já está no código — religar o ESP32 |
| Porta COM não aparece | Driver ausente | Instalar driver CP210x ou CH340 conforme o chip USB do seu ESP32 |

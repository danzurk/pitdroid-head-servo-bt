# PitDroid Head Servo BT

Controle de 2 servos (eixo X e Y) da cabeça do PitDroid via gamepad Bluetooth, rodando em ESP32.

**Versão atual: 2.3.2** (ver [CHANGELOG.md](CHANGELOG.md)). Patch: fix do "dead-hand on disconnect" (cabeça ficava presa se o gamepad desconectasse com stick empurrado), fix da verificação de erro de `xTaskCreate` que estava efectivamente desactivada, e alinhamento da fronteira da dead zone entre `stickToAngle` e `stickToVelocity`. 41 testes unitários no total (ver [tests/](tests/)).

A **2.0.0** (base desta série) tem alterações **breaking** face à 1.x: migrou para a API nova do Bluepad32 (≥ 4.0), o ficheiro `.ino` foi renomeado, e `forgetBluetoothKeys()` deixou de ser chamado no boot. Se vinhas da 1.x, atualiza o core Bluepad32 no Boards Manager antes de compilar.

---

## 1. Arduino IDE

Baixa e instala o Arduino IDE 2.x: https://www.arduino.cc/en/software

---

## 2. Adicionar suporte ao ESP32 com Bluepad32

O Bluepad32 substitui o core padrão do ESP32; instala-se como placa separada, não pelo gestor de bibliotecas comum.

### 2.1 Abrir preferências

`File → Preferences` (ou `Ctrl + ,`)

### 2.2 Adicionar URL do board manager

No campo **Additional boards manager URLs**, adiciona:

```
https://raw.githubusercontent.com/ricardoquesada/esp32-arduino-lib-builder/master/bluepad32_files/package_esp32_bluepad32_index.json
```

Se já existir outra URL, separa com vírgula. Clica em **OK**.

### 2.3 Instalar a placa

`Tools → Board → Boards Manager`

Procura: `esp32 bluepad32`

Instala: **ESP32 + Bluepad32** de Ricardo Quesada, **versão 4.0 ou superior** (a v2.0.0 deste projeto exige a API nova, `ControllerPtr`).

> Não instales o "ESP32 by Espressif" em conjunto; usa apenas o Bluepad32 para este projeto.

### 2.4 Selecionar a placa correta

`Tools → Board → ESP32 Bluepad32 Arduino → ESP32 Dev Module`

---

## 3. Instalar bibliotecas

`Sketch → Include Library → Manage Libraries` (ou `Ctrl + Shift + I`)

Instala:

| Biblioteca | Autor | Necessária desde |
|---|---|---|
| **ESP32Servo** | Kevin Harrington / John K. Bennett | v1.0.0 |
| **Adafruit NeoPixel** | Adafruit | v2.2.0 |

---

## 4. Configurações de upload

| Parâmetro | Valor |
|---|---|
| Board | ESP32 Dev Module |
| Upload Speed | 115200 |
| CPU Frequency | 240MHz |
| Flash Size | 4MB |
| Partition Scheme | Default 4MB with spiffs |
| Port | COMx (porta do teu ESP32) |

Para descobrir a porta: liga o ESP32 e vê qual COM aparece em `Tools → Port`.

---

## 5. Conexão

### Pinos activos (v2.2.1)

| Componente | Pino ESP32 |
|---|---|
| Servo Vertical (eixo Y) | GPIO 23 |
| Servo Horizontal (eixo X) | GPIO 22 |
| NeoPixel anel do olho (13 LEDs) | GPIO 4 |
| NeoPixel centro do olho (1 LED) | GPIO 5 |

### Pinos reservados para funcionalidades planeadas

| Componente | Pino ESP32 | Estado |
|---|---|---|
| DFPlayer Mini TX | GPIO 17 | futuro |
| DFPlayer Mini RX | GPIO 16 | futuro |

> **Nota histórica**: os diagramas originais em [`docs/reference/hardware-pinout.md`](docs/reference/hardware-pinout.md) usam GPIO 7 para o LED central. Isso conflita com a flash SPI em módulos ESP32-WROOM-32 comuns e a v2.2.1 mudou o default para GPIO 5. Se o teu hardware físico já está soldado a GPIO 7 e usas um módulo em que 7 é utilizável (ex.: ESP32-PICO), edita `ledPinCenter` no sketch de volta para `7`.

### Alimentação

Fonte externa 5V com GND comum ao ESP32 (2A mínimo só para servos; 3A recomendado quando os LEDs forem adicionados). **Não alimentes servos ou LEDs directamente pelo pino 3.3V/5V do ESP32.**

Ver [`docs/reference/hardware-pinout.md`](docs/reference/hardware-pinout.md) para o diagrama completo com áudio, cálculo de consumo e resolução de problemas.

---

## 6. Primeiro upload

1. Abre `PitDroid_Head.ino` no Arduino IDE (na v1.x o ficheiro chamava-se `PitDroid_Nano_LEDS.ino`).
2. Liga o ESP32 via USB.
3. Seleciona a porta em `Tools → Port`.
4. Clica em **Upload** (→).
5. Abre o Serial Monitor (`Ctrl + Shift + M`) em **115200 baud**.
6. Vais ver: `PitDroid v2.0.0 pronto. Aguardando controle BT... ('f' limpa pareamentos)`

> O nome da pasta que contém o `.ino` tem de coincidir com o nome do próprio `.ino` (regra do Arduino IDE). Se clonaste este repositório com o nome padrão (`pitdroid-head-servo-bt`), o IDE vai pedir para criar uma pasta chamada `PitDroid_Head`; aceita e move o ficheiro.

---

## 7. Parear o controle

O Bluepad32 suporta PS4, PS5, Xbox, Nintendo Switch Pro e genéricos BT.

1. Põe o controle em modo de pareamento.
2. O ESP32 deteta automaticamente; não precisas de parear pelo telemóvel.
3. Ao conectar, o Serial Monitor mostra: `Controle 1 conectado.`
4. LED do jogador 1 acende no controle.

> Na primeira ligação após arrancar o ESP32, o pareamento pode demorar alguns segundos.
>
> A partir da v2.0.0 o pareamento é **persistido** entre reinícios. Para forçar novo pareamento (ex.: trocar de comando), envia `f` pelo Serial Monitor.

---

## 8. Comandos via Serial

| Tecla | Ação |
|---|---|
| `f` | Apaga chaves BT armazenadas; obriga a novo pareamento. |
| `c` | Imprime o modo activo, ângulos actuais e modo de LED. |
| `m` | Alterna entre `MODE_ABSOLUTE` (Bottango-like, default) e `MODE_INCREMENTAL`. |
| `s` | Imprime estatísticas de CPU por task, stack watermark e heap livre. |
| `l` | Cicla o modo de LED (`OFF` → `FIRE` → `RED_PULSE` → `STATIC` → ...). |

### Botões do gamepad (v2.2.0+)

| Botão | Modo de LED |
|---|---|
| `A` | `OFF` (apagado) |
| `B` | `FIRE` (anel de fogo + pulse laranja no centro) — default ao arrancar |
| `X` | `RED_PULSE` (pulse vermelho em todos, modo alerta) |
| `Y` | `STATIC` (verde estático) |

### Modos de controlo (v2.1.0+)

| Modo | Stick significa | Ao soltar |
|---|---|---|
| `MODE_ABSOLUTE` (default) | posição alvo da cabeça | cabeça regressa suavemente ao centro |
| `MODE_INCREMENTAL` | velocidade de movimento | cabeça fica onde estava |

Ambos os modos usam `smoothDamp()` (filtro de 2ª ordem criticamente amortecido) para produzir curvas de aceleração e desaceleração contínuas, ao estilo do easing bezier das keyframes do Bottango. Isto elimina o efeito "mola" que ocorre quando a cabeça (com massa) sofre paragens/arranques bruscos.

---

## 9. Ajustes de comportamento

No ficheiro `.ino`, as constantes abaixo controlam o movimento:

```cpp
constexpr int   deadZone     = 50;      // zona morta do joystick (0..512)
constexpr float maxAngle     = 135.0f;  // limite máximo em graus
constexpr float minAngle     = 45.0f;   // limite mínimo em graus
constexpr float speedFactor  = 0.05f;   // apenas MODE_INCREMENTAL
constexpr float smoothTime   = 0.35f;   // Bottango-like; 0.2 nervoso, 0.5 teatral
constexpr int   servoMinPulseUs = 500;  // ajustar conforme datasheet
constexpr int   servoMaxPulseUs = 2500;
```

Nota: na v1.x os ângulos eram inteiros, o que criava uma "zona morta escondida" perto do limite (movimentos pequenos truncavam para zero). Na v2.0.0 são mantidos em `float` internamente e só arredondados na escrita ao servo.

---

## 10. Solução de problemas

| Sintoma | Causa provável | Solução |
|---|---|---|
| Erro `ControllerPtr does not name a type` | Bluepad32 desatualizado (< 4.0) | Atualizar core Bluepad32 no Boards Manager. |
| Erro `GamepadPtr does not name a type` | Estás a usar código v1.x com Bluepad32 novo | Faz `git pull`; usa `PitDroid_Head.ino` da v2.0.0. |
| Servo oscila sem tocar no joystick | `deadZone` demasiado baixo | Aumenta para 80..100. |
| Servo não chega ao limite desejado | `maxAngle`/`minAngle` incorretos | Ajusta aos limites físicos do teu servo. |
| Servo bate no fim de curso ou faz jitter | Pulsos fora do range do servo | Reduz `servoMinPulseUs`/`servoMaxPulseUs` conforme datasheet (ex.: 1000..2000). |
| Controle não conecta | Cache BT antigo | Envia `f` pelo Serial Monitor para limpar chaves BT. |
| Porta COM não aparece | Driver ausente | Instalar driver CP210x ou CH340 conforme o chip USB do ESP32. |

---

## Créditos e licença

Autor: [danzurk](https://github.com/danzurk). Repositório: [pitdroid-head-servo-bt](https://github.com/danzurk/pitdroid-head-servo-bt).

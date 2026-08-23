# Changelog

Formato baseado em [Keep a Changelog](https://keepachangelog.com/), versionamento [SemVer](https://semver.org/).

## [2.4.0] : 2026-08-19

Feature: **áudio via DFPlayer Mini** com padrão modular. Baseline em v2.3.3 (limpa, testada, 71 unit tests).

### Adicionado
- **Módulo `audio.h` / `audio.cpp`**: encapsula a lib `DFRobotDFPlayerMini` numa classe `AudioController`. Degradação graciosa: se `begin()` falhar (hardware não ligado ou SD sem MP3s), todas as chamadas ficam no-op e o resto do sketch continua a correr normalmente. Padrão pronto a replicar para futuros subsistemas (sensores, comms, etc).
- **`config.h`**: constantes de configuração centralizadas (pinos, tuning, cadências). Fonte única de verdade partilhada pelo `.ino` e pelo módulo de áudio. Comment no topo lembra de sincronizar com `tests/pure_math.py`.
- **`audioTask`** (Core 1, prio 2, 20 Hz): quarta task FreeRTOS, drena `audioEventQueue` e chama o `AudioController`.
- **Nova queue** `audioEventQueue` (depth 8, FIFO) para `EVT_PLAY_TRACK`, `EVT_PLAY_LOOP`, `EVT_STOP_AUDIO`, `EVT_SET_VOLUME`.
- **Mapeamento de 16 botões**:
  - `A/B/X/Y` sozinhos → LED (como antes).
  - `L1 + A/B/X/Y` → tracks 1-4 (Beep Curto, Beep Longo, R2D2 Feliz, R2D2 Triste).
  - `D-Pad Up/Down/Left/Right` → tracks 5-8 (Movimento *).
  - `R1` → track 10 (Confirmação); `L2` → 11 (Erro); `R2` → 12 (Sucesso).
  - `Select` → 13 (Startup); `Start` → 14 (Shutdown).
  - `L3` → loop 15 (Combate); `R3` → loop 16 (Patrulha).
- **Novos comandos Serial** para bench-testing sem gamepad:
  - `1`..`9`, `a`, `b`, `d`, `e`, `g` → toca tracks 1..16.
  - `.` (ponto) → stop audio.
  - `+` / `-` → volume ±2 (clampado a 0..30).
- `printCpuStats` (`s`) agora inclui `audioTask`.
- `c` inclui estado do áudio (READY/OFFLINE) e volume actual.

### Dependência nova
- **`DFRobotDFPlayerMini`** (instalar via Library Manager antes de compilar).

### Notas
- Volume default é 15/30 (metade). Bench-testing começa razoável; ajustar com `+/-` no Serial.
- Se o DFPlayer não estiver fisicamente ligado ou o SD não tiver os MP3s numerados (`0001.mp3` a `0016.mp3` na pasta `/mp3/`), o sketch arranca com log "Audio OFFLINE" e continua a funcionar como v2.3.3 (só servos + LEDs).
- Aplicar as lições do Radiation King antes de ligar (ver `docs/lessons-learned.md`):
  - Fonte 5V/3A dedicada.
  - Bulk cap 470-1000 µF + 10 µF + 100 nF no DFPlayer.
  - VCC do DFPlayer em **5V** (não 3.3V), apesar do diagrama legacy.
  - Resistor 1kΩ no TX ESP32 → RX DFPlayer.

## [2.3.3] : 2026-08-19

Terceira ronda de code review + expansão da suite de testes. **Nenhum bug funcional novo encontrado** — sinal de convergência do baseline.

### Adicionado
- 30 testes unitários adicionais (71 no total):
  - **Matemática do fire ring**: cálculo do trail (2 pixels atrás com cores decrescentes), wrap-around ao contornar o índice 0, ciclo completo cobre todos os 13 índices.
  - **Pulse breathing state machine**: incremento/decremento com clamping em 0 e 255, inversão de direção, deltas de 5 (fire) e 3 (red) validados, ausência de overflow ao longo de 1000 iterações.
  - **Cores modulated**: laranja (FF4500) escalado por brilho — monotonia, extremos, cor exacta a meio brilho.
  - **Cycling de modos LED**: `(mode + 1) % 4` cobre todos os 4 modos ciclicamente.
  - **Invariantes do SmoothDamp**: determinismo (mesmo input = mesmo output), velocidade máxima limitada por bound teórico, ausência de NaN/Inf mesmo com inputs extremos (1e6, 1e-6), continuidade de trajetória entre chamadas.
  - **Comportamento de boot**: input zero mantém cabeça em 90° exactamente sem drift; recuperação do dead-hand converge ao mesmo estado de boot.

### Notas
- Cobertura das funções puras agora essencialmente completa.
- O que continua não testável em Python (sem hardware): timing das tasks, comportamento real dos servos, resposta física dos NeoPixel, latência BT.
- Validação final tem de ser no ESP32 real. Comando `s` no Serial reporta CPU e stack de cada task; usar para confirmar `loopTask` ≈ 0% e workers < 5%.

## [2.3.2] : 2026-08-19

Segunda ronda de code review descobriu dois bugs adicionais e uma inconsistência subtil apanhada pela suite de testes.

### Corrigido
- **Dead-hand on disconnect** (medio): `servoTask` mantinha os últimos `stickX`/`stickY` como estado local. Se o gamepad desconectasse com o stick empurrado (`BP32.update()` deixa de gerar novos EVT_STICK), a cabeça ficava presa na última posição alvo (MODE_ABSOLUTE) ou continuava a rodar até saturar (MODE_INCREMENTAL). Fix: `inputTask` verifica activamente `myControllers[]` a cada tick; se nenhum estiver conectado, publica `EVT_STICK(0,0)` → cabeça regressa ao centro / pára.
- **Verificação de erro de `xTaskCreate` estava efectivamente desactivada** (medio, ironicamente introduzida na v2.3.1 *como* fix de hardening): `BaseType_t ok &= xTaskCreate...` fazia AND bit-a-bit; `errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY = -1` (todos os bits a 1) não zerava `ok`. Fix: comparação explícita `!= pdPASS` por retorno, com mensagem de erro identificando qual task falhou.
- **Inconsistência de dead zone entre `stickToAngle` e `stickToVelocity`** (baixo, apanhado pelos testes): ambas usavam `abs(stick) < deadZone`, mas `stickToAngle` retornava centro em `|stick| == deadZone` por coincidência algébrica enquanto `stickToVelocity` já tinha um degrau de ~2.15°/s exactamente na fronteira. Alinhado para `<=` em ambos.

### Adicionado
- 14 testes unitários adicionais (41 no total). Nova cobertura:
  - Fronteiras exactas da dead zone em ambas as funções de mapeamento.
  - Ausência de NaN/Inf em toda a gama de entrada.
  - `smoothDamp` com transição de negativo para positivo, alvos minúsculos, steps grandes, alvos móveis.
  - Interpolação linear-ish sem descontinuidades entre deadzone e ±512.
  - Cenário completo de recuperação do "dead-hand" após publicar stick=0.

## [2.3.1] : 2026-08-19

Patch de correcção. Descoberto por code review + suite de testes que veio junto.

### Corrigido
- **Comando Serial `m` era fiavel apenas por sorte.** `EVT_MODE_TOGGLE` era enviado para a mesma queue que `EVT_STICK` (depth 1, semantica de overwrite). A 50 Hz de sticks, o toggle era quase sempre sobrescrito antes de o `servoTask` o ler. Fix: separar em duas queues:
  - `servoStickQueue` (depth 1, overwrite) para sticks.
  - `servoControlQueue` (depth 4, FIFO) para MODE_TOGGLE e eventos discretos futuros.
- **Estado de botões arrastava entre pareamentos.** Se um botão fosse largado só depois do controle desconectar, o `prevBtn[]` do `inputTask` mantinha o estado pressionado; na reconexão, a primeira pressão desse botão não gerava edge. Fix: `onDisconnectedController` sinaliza `controllerStateStale`; `inputTask` limpa `prevBtn[]` na iteração seguinte.

### Adicionado
- **Verificação de erro** na criação de queues e tasks no `setup()`. Em RAM baixa, antes falhava silenciosamente; agora halta com mensagem no Serial.
- **Suite de testes unitários** em Python (`tests/`) para as funções matemáticas puras (`smooth_damp`, `stick_to_angle`, `stick_to_velocity`). 27 testes cobrindo continuidade, monotonia, saturação, simetria, convergência sem overshoot, cenários integrados. Correr:
  ```
  python tests/run_tests.py
  ```
  A portagem Python é mantida em sincronia manual com o `.ino` (nota no topo dos ficheiros).

## [2.3.0] : 2026-08-19

Refactor arquitectural. Comportamento externo idêntico à v2.2.1; baseline limpa para adicionar áudio na v2.4.0.

### Alterado
- **Loop monolítico substituído por 3 tasks FreeRTOS** (todas em Core 1; Core 0 fica com o stack BT do Bluepad32):
  - `inputTask` (prio 3, 50 Hz): lê gamepad, faz edge detection nos botões, publica eventos.
  - `servoTask` (prio 3, 50 Hz): consome sticks e comandos de modo, corre SmoothDamp, escreve servos.
  - `ledTask`   (prio 2, 60 Hz): consome eventos de botão e ciclos, corre state machine de animação.
- **Comunicação por queues de eventos** em vez de estado global partilhado:
  - `servoEventQueue` (depth 1, overwrite): último `EVT_STICK` + `EVT_MODE_TOGGLE`.
  - `ledEventQueue`   (depth 8): `EVT_BUTTON_PRESS` e `EVT_LED_CYCLE`.
- `loop()` reduzido a `handleSerialCommands()` + `delay(50)`. Toda a lógica passou para as tasks.
- Comandos Serial `m` e `l` passaram a emitir eventos em vez de mutar estado directamente.

### Adicionado
- `struct SharedState` (volatile): snapshot legível pelo comando `c` sem precisar de mutex.
- [`docs/lessons-learned.md`](docs/lessons-learned.md): consolidação de decisões arquitecturais e regras práticas (raízes no Radiation King).

### Notas
- **Novas entradas no output de `s`**: `inputTask`, `servoTask`, `ledTask`. Espera-se `loopTask` perto de 0%.
- Base pronta para v2.4.0: adicionar `audioEventQueue` + `audioTask` no mesmo padrão.

## [2.2.1] : 2026-08-19

### Corrigido
- **Pino do LED central mudado de GPIO 7 para GPIO 5.** GPIO 7 conflita com a flash SPI interna dos módulos ESP32-WROOM-32 (os mais comuns em kits Dev Kit C); usar esse pino causava reset no boot ou impedia os LEDs de acender. GPIO 5 é livre em todas as variantes comuns do ESP32.

### Alterado
- `README.md`: tabela de pinos activos actualizada; aviso substituído por nota histórica explicando a diferença face aos diagramas legacy.
- `docs/reference/README.md`: nota do conflito de pinos marcada como *resolvida em v2.2.1*, com apontador para este entry.

### Notas
- Os documentos em `docs/reference/` (`hardware-pinout.md`, `wiring-ascii.txt`) foram mantidos **inalterados** para preservar a fidelidade histórica. Reflectem o pinout original do protótipo pré-GitHub, não o código actual.
- Se o teu hardware já está soldado a GPIO 7 e o teu módulo é do tipo que suporta esse pino (ex.: ESP32-PICO), edita `ledPinCenter` no sketch de volta para `7`.

## [2.2.0] : 2026-08-19

### Adicionado
- **LEDs NeoPixel dos olhos** de volta ao código activo, portados de [`docs/reference/legacy/PitDroidExample_1.ino`](docs/reference/legacy/PitDroidExample_1.ino). Dois strips independentes:
  - Anel (GPIO 4, 13 LEDs): efeito principal.
  - Centro (GPIO 7, 1 LED): pulse sincronizado.
- **4 modos de LED**, mapeados aos botões A/B/X/Y do gamepad (edge detection):
  - `A` → `LED_OFF`: apagado.
  - `B` → `LED_FIRE` (default): anel de fogo a rodar + pulse laranja no centro.
  - `X` → `LED_RED`: pulse vermelho em todos os LEDs (modo alerta).
  - `Y` → `LED_STATIC`: cor estática (verde).
- Comando Serial `l`: cicla entre os 4 modos (útil para testar sem gamepad).
- Dependência nova: **Adafruit_NeoPixel** (`Sketch → Include Library → Manage Libraries`).

### Alterado
- Comando Serial `c` passa a mostrar também o modo activo dos LEDs.

### Notas
- **GPIO 7 pode não funcionar em ESP32-WROOM-32**: conflito com flash SPI. Se o módulo reset no boot ou os LEDs do centro não acendem, troca `ledPinCenter` para `5` ou `19`. Ver [`docs/reference/README.md`](docs/reference/README.md).
- Efeitos usam state machine não bloqueante (millis-based) e não interferem com o loop de servos.
- Consumo eléctrico sobe com os LEDs; usa fonte externa 5V/3A conforme [`docs/reference/hardware-pinout.md`](docs/reference/hardware-pinout.md).

## [2.1.2] : 2026-08-19

Versão só de documentação. Nenhuma alteração de código funcional.

### Adicionado
- Nova pasta `docs/reference/` com material pré-GitHub que descreve o PitDroid **alvo completo** (não apenas a fatia de servos + BT que a série 1.x/2.x implementou):
  - `hardware-pinout.md`: diagrama detalhado de conexões (servos, 2 fitas NeoPixel, DFPlayer Mini, alto-falante), cálculo de consumo, resolução de problemas.
  - `wiring-ascii.txt`: mesma informação em ASCII, com mapeamento de botões do gamepad para áudio e estrutura do SD.
  - `legacy/PitDroidExample_1.ino`: sketch autónomo das animações NeoPixel (fire ring, pulse, cor estática). Base para a v2.2.0.
  - `legacy/PitDroid_Integrated.ino`: sketch integrado com FreeRTOS multi-core, LEDs, áudio prep. Não compila standalone (headers em falta); mantido como referência arquitectural.
  - `legacy/PitDroid_Nano_LEDS_bottango.ino`: variante com BottangoCore em vez de Bluepad32. Preservado para contexto (partilha nome com o ficheiro histórico do repo mas é código diferente).
  - `README.md` da pasta com contexto e notas técnicas.

### Notas
- Reconhecimento explícito: a v1.0.0 deste repo foi um subconjunto reduzido do protótipo pré-GitHub (só servos + BT). LEDs e áudio faziam parte do desenho original e regressam a partir da v2.2.0.
- Conflito de pinos detectado nos docs originais: GPIO 7 aparece listado como reservado (SPI flash) e simultaneamente como pino de dados da segunda fita LED. Anotado em `docs/reference/README.md`.

## [2.1.1] : 2026-08-19

### Corrigido
- **Busy-wait no loop principal** (regressão introduzida na v2.0.0): `loop()` deixou de fazer `delay(20)` e passou a comparar `millis()` com early-return. Como `return` de `loop()` não cede o CPU no Arduino ESP32, o Core 1 ficava em spin loop a ~100% entre os ticks úteis de 20 ms. Solução: `delay(loopIntervalMs)` no fim do loop, que traduz para `vTaskDelay()` e liberta o core para a idle task.

### Adicionado
- Comando Serial `s`: imprime estatísticas em tempo real (uso de CPU por task, stack watermark, heap livre + mínimo histórico) via `uxTaskGetSystemState()`. Depende de `configGENERATE_RUN_TIME_STATS=1` (default no ESP32-Arduino recente); mensagem informativa se estiver desactivado.

### Notas
- Sem alterações funcionais no controlo dos servos.
- Espera-se ver, na saída de `s`, `IDLE1` perto de 99% em vez dos ~3% da v2.1.0 quando ninguém está a mexer.

## [2.1.0] : 2026-08-19

### Adicionado
- **Suavização Bottango-like** via `smoothDamp()` (filtro de 2ª ordem criticamente amortecido, mesma família dos easings cúbicos que o Bottango usa entre keyframes). Elimina o efeito "mola" causado pela paragem/arranque bruscos do modo v2.0.0.
- **Dois modos de controlo**, alternáveis em runtime pelo comando Serial `m`:
  - `MODE_ABSOLUTE` (default): stick indica a **posição alvo**; a cabeça persegue essa posição com curva suave. Soltar o stick faz a cabeça regressar ao centro.
  - `MODE_INCREMENTAL`: mantém a UX da v2.0.0 (stick = velocidade), mas com a mesma suavização aplicada à velocidade em vez de à posição. A cabeça fica onde a deixares, sem tirões nas engrenagens.
- Constante `smoothTime` (default `0.35s`) para calibrar a resposta. Menor = mais nervoso, maior = mais teatral.
- Comando Serial `m` para alternar modo em runtime; `c` passa a mostrar também o modo activo.

### Alterado
- `processControllers()` reestruturado em torno dos dois modos; `stickToAngle()` (novo) e `stickToVelocity()` (refactor de `joystickToIncrement`).
- Reset dos estados de filtro ao trocar de modo, para evitar arrastar velocidade residual.

### Notas
- Sem breaking changes face à 2.0.0. Se preferires o comportamento antigo, envia `m` uma vez após arrancar para ir para `MODE_INCREMENTAL`.
- Se depois disto ainda houver oscilação residual, provavelmente é folga mecânica ou binário insuficiente do servo; software só evita *acionar* a mola, não *dissipa* massa em movimento.

## [2.0.0] : 2026-08-19

### ⚠ BREAKING CHANGES

Esta versão migra para a **API nova do Bluepad32 (≥ 4.0)**. Sketches assentes na v1.x (`GamepadPtr`) deixam de compilar sem os ajustes aqui aplicados. Exige reinstalar/atualizar o core "ESP32 + Bluepad32" no Boards Manager.

O ficheiro `PitDroid_Nano_LEDS.ino` foi **renomeado** para `PitDroid_Head.ino`. Quem tinha clone antigo precisa `git pull` e abrir o novo ficheiro (o Arduino IDE vai pedir para criar pasta com o mesmo nome; aceitar).

### Adicionado
- Suporte a múltiplos comandos BT em simultâneo (o primeiro slot ativo pilota).
- Comandos via Serial: `f` limpa chaves BT armazenadas; `c` imprime ângulos atuais.
- `CHANGELOG.md`.

### Alterado
- Migração para `ControllerPtr` / `onConnectedController` / `onDisconnectedController` (Bluepad32 ≥ 4.0).
- Ângulos passam a ser mantidos em `float` internamente; corrige "zona morta escondida" causada pela truncagem inteira no easing.
- `Servo::attach()` agora usa limites de pulso explícitos (500 : 2500 µs) para evitar bater no stop mecânico e reduzir jitter.
- `loop()` deixa de usar `delay(20)` bloqueante; passa a cadência não bloqueante via `millis()`.
- Ficheiro renomeado para `PitDroid_Head.ino` (o nome antigo sugeria LEDs e "Nano" inexistentes).
- README atualizado para refletir tudo isto.

### Removido
- Chamada automática a `BP32.forgetBluetoothKeys()` no `setup()`. Fazia com que o ESP32 esquecesse o pareamento a cada boot, obrigando a reparear sempre. Agora é opt-in via comando Serial `f`.

## [1.0.0] : versão inicial

Primeira release. `GamepadPtr`, um único gamepad, `delay(20)` no loop, ângulos inteiros, `forgetBluetoothKeys()` no boot.

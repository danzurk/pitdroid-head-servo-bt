# Changelog

Formato baseado em [Keep a Changelog](https://keepachangelog.com/), versionamento [SemVer](https://semver.org/).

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

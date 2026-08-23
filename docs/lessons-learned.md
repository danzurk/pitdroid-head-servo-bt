# Lições transversais

Este documento consolida decisões arquitecturais e regras práticas aplicadas ao PitDroid, com origem sobretudo na experiência do projeto irmão [Radiation King Radio](https://github.com/danzurk/radiation-king). Serve como memória viva para não repetir erros nem re-derivar decisões.

## Arquitectura de software

### FreeRTOS com tarefa por subsistema, comunicação por queues

Aplicada na **v2.3.0**. Justificação:

- Loop monolítico não escala: à medida que se somam responsabilidades (BT, servos, LEDs, áudio, sensores), qualquer bloqueio numa parte atrasa todas as outras.
- FreeRTOS no ESP32 tem dois cores + priorização + `vTaskDelayUntil` para cadências jitter-free.
- Queues de eventos desacoplam produtores de consumidores: adicionar `audioTask` na v2.4.0 é adicionar mais uma fila + mais um consumidor, sem tocar em código existente.
- Padrão testado em `PitDroid_Integrated.ino` legacy (`docs/reference/legacy/`), agora limpo.

**Regra prática:** cada subsistema com hardware I/O ou timing próprio ganha a sua task. Serial commands ficam no `loopTask` porque não têm hardware crítico.

### Nunca bloquear o loop principal

Aplicada desde a **v2.1.1** (fix do busy-wait). Vem do incidente do Radiation King onde `SD.exists()` num handler síncrono bloqueou o `loopTask` e disparou o watchdog. Corolários:

- `delay()` no ESP32 Arduino traduz para `vTaskDelay()` e cede o CPU (bom).
- `while (millis() - t < N)` NÃO cede (mau) — deixa o core em spin.
- Bibliotecas com timeouts síncronos internos (ex.: `DFRobotDFPlayerMini`) precisam de ficar isoladas na sua própria task, para que o timeout não afecte o resto.

## Hardware

### Rail 5V é o gargalo, não o CPU

No Radiation King, praticamente todos os sintomas obscuros (hiss, distorção, SD que não monta, resets no boot) apontavam para uma raiz: sag do 5V quando o amp puxava corrente. Traduzido para o PitDroid:

- **Fonte externa 5V/3A dedicada.** 2A é o mínimo teórico com margem zero.
- **Bulk cap 470–1000 µF** no rail principal, próximo dos maiores consumidores.
- **Cap de desacoplamento local (10 µF + 100 nF em paralelo)** junto aos pinos VCC/GND de cada módulo activo (servos, DFPlayer, tira LED).
- **GND comum bem dimensionado.** Ground loops silenciosos são difíceis de diagnosticar.

### VCC do módulo microSD/DFPlayer em 5V

Contra-intuitivo: os módulos ditos "3.3V compatíveis" muitas vezes têm LDO on-board e são mais fiáveis a 5V. Foi assim que o Radiation King rádio #2 passou a montar SD de forma consistente. Aplicar ao DFPlayer Mini: alimentar a **5V**, não 3.3V como alguns diagramas legacy indicam.

### Nível lógico entre ESP32 (3.3V) e módulos 5V

- **RX do DFPlayer:** série com resistor 1 kΩ entre TX do ESP32 e RX do DFPlayer. Limita corrente para os diodos de protecção internos. Standard no ecossistema.
- **NeoPixel WS2812B a 5V:** o data pin 3.3V do ESP32 é marginal. Funciona na maioria dos casos; se houver glitches, adicionar level shifter (74HCT125 ou 74AHCT125).
- **GPIO 6-11 do ESP32-WROOM-32:** reservados para flash SPI interna. Ignorar diagramas que os usem para I/O externo (aprendido a duro na v2.2.0 → v2.2.1 quando se herdou GPIO 7 do diagrama do Arduino Nano legacy).

## Formatos e bibliotecas

### DFPlayer Mini: MP3 é OK aqui

No Radiation King, MP3 causou watchdog panics porque a decodificação em software no ESP32 bloqueava o core. **No PitDroid é diferente**: o DFPlayer decodifica no chip próprio (YX5300 ou similar), o ESP32 apenas envia comandos UART. Zero carga de decodificação no ESP32. MP3 dá espaço e simplicidade.

### Padrão de commits

- Bump de versão semântico (major/minor/patch) por commit funcional.
- CHANGELOG.md sempre actualizado antes do tag.
- Tag anotada com resumo apontando ao CHANGELOG.
- Push + release no GitHub com notas em PT.

## Anti-padrões a evitar

1. **"Arranjo rápido" com `delay()` grande no meio da lógica.** Bloqueia tudo. Se precisas de esperar, é `vTaskDelay` numa task própria.
2. **Contornar warnings do compilador.** No embedded, warnings são quase sempre bugs latentes.
3. **Alterar diagramas legacy retroactivamente.** Preservar como estão em `docs/reference/`; as correcções vão para o README + CHANGELOG da versão actual, com nota histórica a apontar para o registo.
4. **Adicionar features novas na mesma versão em que se refactora.** v2.3.0 = refactor puro; v2.4.0 = áudio. Nunca misturar (torna impossível bisect quando algo parte).
5. **Alterar mais que um subsistema por commit funcional.** Se estás a mexer nos servos e nos LEDs, são dois commits.

## Fluxo recomendado para nova feature

1. Verificar se o rail 5V aguenta (mais consumidor = recalcular).
2. Escolher pinos evitando os reservados (`0`, `1`, `2`, `6-11`, `12`, `15` conforme função).
3. Se o novo subsistema tem I/O ou timing próprio, criar `xTask` dedicada.
4. Definir eventos que o subsistema consome/emite.
5. Adicionar queue e conectar `inputTask` (produtor) ao novo consumidor.
6. Expor snapshot em `SharedState` para o comando `c`.
7. Bump minor, CHANGELOG, tag, push, release.

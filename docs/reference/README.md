# Referência histórica e de hardware

Esta pasta preserva material que existe **antes** deste repositório e que descreve o PitDroid alvo completo (não apenas a fatia de servos + BT que a série 1.x/2.x veio a implementar).

## Ficheiros

| Ficheiro | O que é |
|---|---|
| [`hardware-pinout.md`](hardware-pinout.md) | Diagrama detalhado de conexões: servos, 2 fitas NeoPixel, DFPlayer Mini, alto-falante, cálculo de consumo, resolução de problemas. **A verdade de hardware do PitDroid alvo.** |
| [`wiring-ascii.txt`](wiring-ascii.txt) | Mesma informação em ASCII art, com mapeamento dos botões do gamepad para efeitos sonoros e estrutura do cartão SD. |
| [`legacy/PitDroidExample_1.ino`](legacy/PitDroidExample_1.ino) | Sketch autónomo só de LEDs NeoPixel: fire ring, pulse, cor estática. Base para portar as animações para o código actual. Sem BT, sem servos. |
| [`legacy/PitDroid_Integrated.ino`](legacy/PitDroid_Integrated.ino) | Sketch integrado completo (BT + servos + LEDs + prep de áudio) com FreeRTOS multi-core. **Não compila standalone**: depende de `ServoController_Enhanced.h` e `AudioController.h` que não foram preservados. Usa a API v1 do Bluepad32 (`GamepadPtr`). Referência arquitectural. |
| [`legacy/PitDroid_Nano_LEDS_bottango.ino`](legacy/PitDroid_Nano_LEDS_bottango.ino) | Variante alternativa da mesma época: servos + BT + integração com **BottangoCore** em vez de Bluepad32 puro. Nome do ficheiro contém "LEDS" mas na realidade não tem código de LEDs (herança de nome que confundiu o histórico do repo). Preservado para contexto. |

## Contexto

O commit inicial deste repositório (v1.0.0) foi um subconjunto muito reduzido do que já existia como protótipo pré-GitHub: **apenas o controlo dos dois servos por gamepad**. LEDs NeoPixel, áudio via DFPlayer e efeitos sonoros mapeados a botões estavam no protótipo original mas nunca chegaram a ser commitados.

A série 2.x traz de volta essa funcionalidade em fases:
- **2.0.0**: consolidação da fatia de servos + BT (migração para Bluepad32 4.x, cleanup).
- **2.1.x**: qualidade do movimento (SmoothDamp) e eficiência (fix do busy-wait).
- **2.1.2**: esta preservação de referências.
- **2.2.0** (planeado): NeoPixel de volta ao código activo, portados de `PitDroidExample_1.ino`.
- Futuro: DFPlayer + mapeamento de botões para áudio.

## Notas técnicas encontradas

**Conflito de pinos (resolvido em v2.2.1)**: o `hardware-pinout.md` lista GPIO 6-11 como reservados para SPI flash, mas o mesmo documento atribui GPIO 7 à fita LED 2. Em módulos ESP32-WROOM-32 comuns, usar GPIO 7 causa reset ou brick temporário. O código actual (v2.2.1+) usa **GPIO 5** por default, que é safe em todas as variantes comuns. Os documentos legacy foram mantidos como estão para preservar a fidelidade histórica; a decisão está registada no [CHANGELOG.md](../../CHANGELOG.md) da v2.2.1.

**Headers em falta**: `PitDroid_Integrated.ino` referencia `ServoController_Enhanced.h` e `AudioController.h` que não foram encontrados. A porta para v2.2.0+ vai partir do zero em vez de tentar reconstruir esses módulos.

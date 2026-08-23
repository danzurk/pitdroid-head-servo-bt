# Testes unitários

Suite de testes das funções matemáticas puras do sketch principal (`smooth_damp`, `stick_to_angle`, `stick_to_velocity`).

## Correr

Da raiz do repositório:

```bash
python tests/run_tests.py
```

Saída esperada (v2.3.1): `Ran 27 tests in 0.00Xs OK`.

## Como funciona

O sketch Arduino não corre em host (depende de `ESP32Servo`, `Adafruit_NeoPixel`, FreeRTOS). Para poder testar as funções matemáticas em CI/localmente sem hardware nem toolchain ESP32, elas estão **portadas em Python** em [`pure_math.py`](pure_math.py).

A portagem é linha-a-linha equivalente ao C++ em `PitDroid_Head.ino` e deve ser mantida em sincronia manual sempre que essas funções mudem no sketch.

## O que os testes cobrem

- **`stick_to_angle`**: continuidade na dead zone, saturação em ±512, simetria centro-a-±, monotonia, limites nunca excedidos.
- **`stick_to_velocity`**: dead zone, easing quadrático (metade do stick → um quarto da velocidade), simetria, sinal preservado, valor pico (225°/s).
- **`smooth_damp`**: convergência ao alvo, estabilidade quando já lá está, ausência de overshoot (propriedade fundamental do amortecimento crítico), simetria da trajectória, `smoothTime` menor converge mais depressa.
- **Cenários integrados**: modo absoluto solta stick → cabeça volta ao centro; modo incremental full stick → satura em `maxAngle`; dead zone com stick parado → cabeça não se move.

## Adicionar testes

Novos testes vão para `test_*.py` no mesmo diretório; o `run_tests.py` descobre-os automaticamente via `unittest.TestLoader().discover()`.

Para testar comportamento que depende de `millis()` (state machines dos LEDs, cadência de tasks), seria preciso mockar `millis` — não está feito. As animações LED continuam a ser validadas visualmente no ESP32 real.

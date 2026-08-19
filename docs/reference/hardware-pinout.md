# Diagrama de Conexões - PitDroid ESP32

Este documento apresenta o diagrama completo de conexões para o projeto PitDroid integrado, mostrando como conectar todos os componentes ao ESP32.

## Visão Geral dos Componentes

- **1x ESP32 Dev Kit C** (microcontrolador principal)
- **2x Servos** (eixos X e Y para movimento da cabeça)
- **2x Fitas LED NeoPixel** (olhos do droid)
- **1x Módulo DFPlayer Mini** (reprodução de áudio)
- **1x Alto-falante** (8Ω, 1W)
- **1x Cartão MicroSD** (armazenamento de áudio)
- **Resistores e capacitores** (componentes auxiliares)

## Mapa de Pinos do ESP32

### Pinos Utilizados

| Pino GPIO | Função | Componente | Observações |
|-----------|--------|------------|-------------|
| **GPIO 23** | PWM | Servo Vertical (Eixo Y) | Sinal de controle PWM |
| **GPIO 22** | PWM | Servo Horizontal (Eixo X) | Sinal de controle PWM |
| **GPIO 4** | Digital Out | Fita LED 1 (Anel do Olho) | Dados NeoPixel - 13 LEDs |
| **GPIO 7** | Digital Out | Fita LED 2 (Centro do Olho) | Dados NeoPixel - 1 LED |
| **GPIO 17** | UART2 TX | DFPlayer Mini RX | Comunicação serial |
| **GPIO 16** | UART2 RX | DFPlayer Mini TX | Comunicação serial |
| **5V** | Alimentação | Servos + LEDs | Fonte externa obrigatória |
| **3.3V** | Alimentação | DFPlayer Mini | Alimentação do módulo |
| **GND** | Terra | Todos os componentes | Referência comum |

### Pinos Reservados (Não Usar)

| Pino GPIO | Motivo |
|-----------|--------|
| GPIO 0 | Boot/Flash - usado para programação |
| GPIO 2 | LED interno - pode interferir |
| GPIO 6-11 | Flash SPI - reservados para memória |
| GPIO 12 | Boot voltage - pode afetar inicialização |

## Diagrama de Conexões Detalhado

### 1. Servos (Movimento da Cabeça)

```
ESP32                    SERVO VERTICAL (Eixo Y)
┌─────────────┐         ┌─────────────────┐
│   GPIO 23   │────────▶│ Sinal (Amarelo) │
│             │         │                 │
│     5V      │────────▶│ VCC (Vermelho)  │ ◄── Fonte Externa 5V
│             │         │                 │
│    GND      │────────▶│ GND (Marrom)    │
└─────────────┘         └─────────────────┘

ESP32                    SERVO HORIZONTAL (Eixo X)
┌─────────────┐         ┌─────────────────┐
│   GPIO 22   │────────▶│ Sinal (Amarelo) │
│             │         │                 │
│     5V      │────────▶│ VCC (Vermelho)  │ ◄── Fonte Externa 5V
│             │         │                 │
│    GND      │────────▶│ GND (Marrom)    │
└─────────────┘         └─────────────────┘
```

**⚠️ IMPORTANTE:** Os servos consomem muita corrente. Use uma fonte externa de 5V/2A ou mais.

### 2. Fitas LED NeoPixel (Olhos)

```
ESP32                    FITA LED 1 (Anel - 13 LEDs)
┌─────────────┐         ┌─────────────────┐
│   GPIO 4    │────────▶│ DIN (Dados)     │
│             │         │                 │
│     5V      │────────▶│ VCC (+5V)       │ ◄── Fonte Externa 5V
│             │         │                 │
│    GND      │────────▶│ GND (Terra)     │
└─────────────┘         └─────────────────┘

ESP32                    FITA LED 2 (Centro - 1 LED)
┌─────────────┐         ┌─────────────────┐
│   GPIO 7    │────────▶│ DIN (Dados)     │
│             │         │                 │
│     5V      │────────▶│ VCC (+5V)       │ ◄── Fonte Externa 5V
│             │         │                 │
│    GND      │────────▶│ GND (Terra)     │
└─────────────┘         └─────────────────┘
```

**Dica:** Adicione um capacitor de 1000µF entre VCC e GND das fitas LED para estabilizar a alimentação.

### 3. Módulo de Áudio DFPlayer Mini

```
ESP32                    DFPlayer Mini
┌─────────────┐         ┌─────────────────┐
│  GPIO 17    │────[1kΩ]─▶│ RX (Pino 2)     │
│             │         │                 │
│  GPIO 16    │────────▶│ TX (Pino 3)     │
│             │         │                 │
│   3.3V      │────────▶│ VCC (Pino 1)    │
│             │         │                 │
│   GND       │────────▶│ GND (Pino 7,10) │
└─────────────┘         └─────────────────┘
                                │
                        ┌─────────────────┐
                        │   Alto-falante  │
                        │     8Ω 1W       │
                        │                 │
                        │ SPK1 ◄──────────┤ Pino 6
                        │ SPK2 ◄──────────┤ Pino 8
                        └─────────────────┘
```

**⚠️ IMPORTANTE:** Use um resistor de 1kΩ entre GPIO 17 e RX do DFPlayer para proteção.

## Esquema Completo de Alimentação

```
FONTE EXTERNA 5V/3A
        │
        ├─── ESP32 (VIN) ──── Regulador interno ──── 3.3V
        │
        ├─── Servo Vertical (VCC)
        │
        ├─── Servo Horizontal (VCC)
        │
        ├─── Fita LED 1 (VCC)
        │
        └─── Fita LED 2 (VCC)

DFPlayer Mini ◄──── 3.3V do ESP32

TERRA COMUM (GND)
        │
        ├─── ESP32 (GND)
        │
        ├─── Fonte Externa (GND)
        │
        ├─── Servos (GND)
        │
        ├─── Fitas LED (GND)
        │
        └─── DFPlayer Mini (GND)
```

## Lista de Materiais Detalhada

### Componentes Principais

| Quantidade | Componente | Especificação | Observações |
|------------|------------|---------------|-------------|
| 1 | ESP32 Dev Kit C | 30 pinos | Qualquer versão compatível |
| 2 | Servo Motor | SG90 ou similar | Torque mínimo 1.8kg/cm |
| 1 | Fita LED NeoPixel | WS2812B - 13 LEDs | Para o anel do olho |
| 1 | LED NeoPixel | WS2812B - Individual | Para o centro do olho |
| 1 | DFPlayer Mini | Módulo MP3 | Com slot para microSD |
| 1 | Alto-falante | 8Ω, 1W | Tamanho compacto |
| 1 | Cartão MicroSD | 1GB ou mais | Classe 10 recomendada |

### Componentes Auxiliares

| Quantidade | Componente | Valor | Função |
|------------|------------|-------|--------|
| 1 | Resistor | 1kΩ | Proteção UART DFPlayer |
| 2 | Capacitor Eletrolítico | 1000µF/16V | Estabilização LEDs |
| 1 | Fonte de Alimentação | 5V/3A | Alimentação geral |
| 1 | Protoboard | 830 pontos | Montagem temporária |
| - | Jumpers | Macho-Macho | Conexões |

## Cálculo de Consumo de Corrente

| Componente | Consumo Típico | Consumo Máximo |
|------------|----------------|----------------|
| ESP32 | 80mA | 240mA |
| Servo (cada) | 100mA | 500mA |
| LED NeoPixel (cada) | 20mA | 60mA |
| DFPlayer Mini | 15mA | 24mA |
| **TOTAL ESTIMADO** | **375mA** | **1.9A** |

**Recomendação:** Use uma fonte de 5V/3A para ter margem de segurança.

## Instruções de Montagem

### Passo 1: Preparação
1. Desconecte todos os componentes da alimentação
2. Organize os componentes conforme o diagrama
3. Prepare os jumpers nas medidas necessárias

### Passo 2: Conexões de Sinal
1. Conecte os pinos de sinal dos servos (GPIO 22 e 23)
2. Conecte os pinos de dados das fitas LED (GPIO 4 e 7)
3. Conecte a comunicação serial do DFPlayer (GPIO 16 e 17 com resistor)

### Passo 3: Alimentação
1. Conecte todos os GNDs em um ponto comum
2. Conecte a fonte externa de 5V aos servos e LEDs
3. Conecte o 3.3V do ESP32 ao DFPlayer Mini
4. **VERIFIQUE TODAS AS CONEXÕES ANTES DE LIGAR**

### Passo 4: Teste
1. Carregue o código no ESP32
2. Ligue a fonte externa
3. Monitore o Serial para verificar inicialização
4. Teste cada componente individualmente

## Solução de Problemas

### Servos não se movem
- Verifique a alimentação de 5V
- Confirme as conexões dos pinos de sinal
- Teste com código simples de servo

### LEDs não acendem
- Verifique a alimentação de 5V
- Confirme a conexão do pino de dados
- Teste com exemplo básico do NeoPixel

### Áudio não funciona
- Verifique o cartão SD e formatação
- Confirme as conexões UART
- Teste se o resistor de 1kΩ está presente

### ESP32 não inicia
- Verifique se não há curto-circuito
- Confirme a alimentação do ESP32
- Teste sem os outros componentes conectados

## Melhorias Futuras

### Opcionais para Expansão

| Pino Disponível | Possível Uso |
|-----------------|--------------|
| GPIO 5 | Sensor de movimento (PIR) |
| GPIO 18 | Botão físico de emergência |
| GPIO 19 | LED de status adicional |
| GPIO 21 | Sensor de distância (Trigger) |
| GPIO 25 | Sensor de distância (Echo) |
| GPIO 26 | Potenciômetro para ajuste de volume |
| GPIO 27 | Entrada analógica para bateria |

### Sugestões de Melhorias
- Adicionar sensor PIR para ativação automática
- Implementar controle de volume por potenciômetro
- Adicionar LEDs de status para debug
- Incluir sensor de bateria para monitoramento
- Implementar modo de economia de energia

---

**⚠️ AVISOS IMPORTANTES:**
- Sempre desligue a alimentação antes de fazer alterações nas conexões
- Use fonte externa para servos e LEDs - nunca alimente pelo ESP32
- Mantenha o terra comum entre todos os componentes
- Teste cada componente individualmente antes da montagem final
- Mantenha backup do código antes de fazer modificações


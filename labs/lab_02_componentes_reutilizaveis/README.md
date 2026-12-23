# Lab 02 — Criação de Componentes Reutilizáveis (`components/`)

## Objetivo

Aprender a organizar código reutilizável no ESP-IDF v6.x isolando **driver de hardware** e **regra de negócio** em componentes próprios, cada um com:

- `CMakeLists.txt` declarando fontes, headers públicos e dependências (`REQUIRES`/`PRIV_REQUIRES`).
- `include/` com a API pública e implementação privada no `.c`.
- `Kconfig` com parâmetros ajustáveis via `menuconfig`.
- `idf_component.yml` com metadados e versão mínima do IDF.

O lab cria dois componentes compartilhados na raiz (`components/`):

- `led_driver`: encapsula GPIO, polaridade e estado do LED.
- `heartbeat`: regra de negócio não bloqueante que gera um padrão de pulsos no LED, dependendo de `led_driver`.

O projeto em `labs/lab_02_componentes_reutilizaveis/` apenas inicializa o heartbeat e chama `heartbeat_process()` periodicamente, sem conhecer detalhes de GPIO.

## Hardware e esquema de pinagem

Material necessário:

- 1× ESP32 DevKit V1 de **30 pinos** (DOIT / ESP32-D0WD, 4 MB de flash).
- 1× LED onboard no GPIO2 (presente na maioria das DevKits) **ou** 1× LED externo + resistor de 220 Ω a 330 Ω em GPIO4 ligado ao GND.
- 1× cabo USB para alimentação, gravação e monitor serial.

O esquema abaixo segue a placa **ESP32 DevKit V1 de 30 pinos**, com o conector USB para baixo e a antena para cima. A numeração física considerada é: coluna esquerda de cima para baixo = pinos 1–15; coluna direita de cima para baixo = pinos 16–30. Alguns fabricantes imprimem os rótulos apenas com o nome do GPIO (ex.: `D2`) — confira o silkscreen da sua placa, pois pode haver variações de layout.

```text
                        [ antena Wi-Fi ]
                   +----------------------+
            EN   1 |                      | 16  D23 (GPIO23)
          VP/36  2 |                      | 17  D22 (GPIO22)
          VN/39  3 |                      | 18  TX0 (GPIO1)
          D34    4 |                      | 19  RX0 (GPIO3)
          D35    5 |    ESP32 DevKit V1   | 20  D21 (GPIO21)
          D32    6 |    WROOM-32 (30 pin) | 21  D19 (GPIO19)
          D33    7 |                      | 22  D18 (GPIO18)
          D25    8 |                      | 23  D5  (GPIO5)
          D26    9 |                      | 24  TX2 (GPIO17)
          D27   10 |                      | 25  RX2 (GPIO16)
          D14   11 |                      | 26  D4  (GPIO4)
          D12   12 |                      | 27  D2  (GPIO2 / LED onboard*)
          D13   13 |                      | 28  D15 (GPIO15)
          GND   14 |                      | 29  GND
          VIN   15 |                      | 30  3V3
                   +----------------------+
       * LED onboard presente na maioria das DevKits V1; GPIO2 e pino de strapping
         (deve estar baixo ou flutuando no boot; LED para GND nao interfere).
```

Pinos relevantes para este lab:

| Pino físico | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação 5 V (USB ou fonte externa) | Entrada do regulador onboard |
| 30 | 3V3 | — | Saída do regulador de 3,3 V | Não usar para cargas externas pesadas |
| 27 | D2 | 2 | LED onboard (padrão do `LED_DRIVER_GPIO`) | Pino de strapping; LED para GND não puxa para alto |
| 26 | D4 | 4 | LED externo opcional (LED + resistor 220–330 Ω para GND) | Alternativa configurável no `menuconfig` |
| 18 | TX0 | 1 | UART0 TX (ponte USB-serial) | Usado para logs/monitor |
| 19 | RX0 | 3 | UART0 RX (ponte USB-serial) | Programação e monitor |
| — | BOOT | 0 | Botão de boot/download | Não é usado pelo firmware |
| — | USB | — | Alimentação, gravação e monitor serial | — |

Notas de segurança elétrica:

- Todos os GPIOs são **3,3 V**; não aplicar 5 V em GPIOs.
- Em placas em que o LED onboard está ligado ao 3V3 (ativo baixo), desmarque `LED_DRIVER_ACTIVE_HIGH` no `menuconfig`.
- Se usar LED externo, sempre inclua resistor limitador de corrente em série.

## Estrutura de arquivos

```text
components/
├── led_driver/
│   ├── CMakeLists.txt          # Registra led_driver.c, include/ e REQUIRES esp_driver_gpio
│   ├── Kconfig                 # LED_DRIVER_GPIO e LED_DRIVER_ACTIVE_HIGH
│   ├── idf_component.yml       # Versao 0.1.0 e dependencia idf >= 6.1
│   ├── include/
│   │   └── led_driver.h        # API publica do driver
│   └── led_driver.c            # Implementacao (TAG "LED_DRIVER")
└── heartbeat/
    ├── CMakeLists.txt          # REQUIRES led_driver e PRIV_REQUIRES freertos
    ├── Kconfig                 # HEARTBEAT_PERIOD_MS, HEARTBEAT_PULSE_MS e HEARTBEAT_PULSES
    ├── idf_component.yml       # Versao 0.1.0 e dependencia idf >= 6.1
    ├── include/
    │   └── heartbeat.h         # API publica: heartbeat_init e heartbeat_process
    └── heartbeat.c             # Maquina de estados nao bloqueante (TAG "HEARTBEAT")

labs/lab_02_componentes_reutilizaveis/
├── CMakeLists.txt              # EXTRA_COMPONENT_DIRS aponta para ../../components
├── sdkconfig.defaults          # Flash 4 MB/DIO/40 MHz e niveis de log
├── dependencies.lock           # Lock gerado pelo Component Manager (versionado)
├── README.md
└── main/
    ├── CMakeLists.txt          # PRIV_REQUIRES heartbeat led_driver
    ├── board_config.h          # APP_TAG e APP_LOOP_INTERVAL_MS
    └── app_main.c              # Inicializa heartbeat e roda o laco principal
```

## Como os componentes funcionam

### Arquitetura de dependências

```text
main/app_main.c
   └── heartbeat  (regra de negocio)
          └── led_driver  (driver de hardware)
                 └── esp_driver_gpio  (componente do ESP-IDF)
```

`main` conhece apenas `heartbeat.h` (e inclui `led_driver` em `PRIV_REQUIRES` apenas para visibilidade explícita da cadeia). `heartbeat` depende de `led_driver` e do `freertos` para consultar `xTaskGetTickCount()`. O `led_driver` é o único código que chama APIs de GPIO.

### `CMakeLists.txt` e `EXTRA_COMPONENT_DIRS`

Os componentes ficam na pasta `components/` da raiz do repositório, fora do lab. No `CMakeLists.txt` do projeto, antes de `project()`:

```cmake
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../components")
```

Isso faz o build encontrar `led_driver` e `heartbeat`. Cada componente registra suas fontes e headers públicos:

```cmake
idf_component_register(
    SRCS "led_driver.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_gpio
)
```

- `INCLUDE_DIRS "include"` expõe somente a API pública aos consumidores.
- `REQUIRES esp_driver_gpio` declara a dependência específica do driver de GPIO (não o componente legado `driver`).
- `heartbeat` usa `REQUIRES led_driver` (include público disponível) e `PRIV_REQUIRES freertos` (dependência usada apenas na implementação).

### `idf_component.yml`

Cada componente tem um manifesto com metadados:

```yaml
version: "0.1.0"
description: Driver GPIO basico para LED de status com polaridade configuravel
dependencies:
  idf:
    version: ">=6.1"
```

O Component Manager valida a versão do IDF e registra a resolução em `dependencies.lock` no projeto (arquivo versionado no Git). Para publicar o componente no Component Registry no futuro, basta completar `url`, `repository` e `license` e versioná-lo com tags.

### `Kconfig` e `menuconfig`

Todos os parâmetros estão em `menuconfig`:

| Símbolo | Componente | Padrão | Faixa/Valores | Descrição |
|---|---|---|---|---|
| `CONFIG_LED_DRIVER_GPIO` | `led_driver` | `2` | `0`–`39` | GPIO conectado ao LED |
| `CONFIG_LED_DRIVER_ACTIVE_HIGH` | `led_driver` | `y` | `y`/`n` | `y`: acende com nível alto; `n`: acende com nível baixo |
| `CONFIG_HEARTBEAT_PERIOD_MS` | `heartbeat` | `2000` | `200`–`60000` | Duração total de um ciclo de batimento |
| `CONFIG_HEARTBEAT_PULSE_MS` | `heartbeat` | `120` | `20`–`2000` | Tempo aceso de cada pulso (e pausa entre pulsos) |
| `CONFIG_HEARTBEAT_PULSES` | `heartbeat` | `2` | `1`–`10` | Quantidade de pulsos por ciclo |

O código gera os macros em `sdkconfig.h` com o prefixo `CONFIG_`. Os símbolos usam prefixo do componente para evitar colisão entre componentes.

Validação em runtime: `heartbeat_init()` recusa a inicialização com `ESP_ERR_INVALID_ARG` se `2 * HEARTBEAT_PULSE_MS * HEARTBEAT_PULSES` exceder `HEARTBEAT_PERIOD_MS`.

### API do `led_driver`

```c
esp_err_t led_driver_init(void);      // configura GPIO e apaga o LED
esp_err_t led_driver_set(bool on);    // true = aceso (converte para nivel eletrico)
esp_err_t led_driver_on(void);
esp_err_t led_driver_off(void);
esp_err_t led_driver_toggle(void);
bool led_driver_get_state(void);      // ultimo estado logico aplicado
```

- O driver mantém um estado lógico (`s_state`) e só altera o pino em `gpio_set_level()`.
- Chamar `set`/`on`/`off`/`toggle` antes de `init` retorna `ESP_ERR_INVALID_STATE`.
- Falhas de GPIO são registradas com `ESP_LOGE` e propagadas como `esp_err_t`.

### Regra do `heartbeat`

```c
esp_err_t heartbeat_init(void);   // valida Kconfig e inicializa o LED
void heartbeat_process(void);     // avanca a maquina de estados (nao bloqueia)
```

O padrão é calculado dentro de cada ciclo de `HEARTBEAT_PERIOD_MS`:

- `slot_ms = 2 * HEARTBEAT_PULSE_MS` (tempo aceso + tempo apagado).
- Enquanto `elapsed < HEARTBEAT_PULSES * slot_ms`, o LED fica aceso na primeira metade de cada `slot_ms` e apagado na segunda.
- Após os pulsos, o LED permanece apagado até completar o período e o ciclo recomeça.

`heartbeat_process()` consulta `xTaskGetTickCount()`, calcula o tempo decorrido e só chama `led_driver_set()` quando o estado muda. Não há alocação dinâmica, `vTaskDelay` nem espera ativa dentro do componente.

Para reutilizar os componentes em outro projeto, aponte `EXTRA_COMPONENT_DIRS` para `components/` e inclua `heartbeat.h` no `main`. O código do app não precisa de nada específico do LED.

## Build, flash e monitor

A partir da raiz do repositório, ativando o EIM no mesmo comando:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis set-target esp32
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis build
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis -p /dev/ttyUSB0 flash monitor
```

Se a placa usar outro dispositivo serial, troque `/dev/ttyUSB0` (ex.: `/dev/ttyUSB1` ou `/dev/ttyACM0`).

Para inspecionar o tamanho dos componentes:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis size-components
```

## Tarefas, núcleos e memória

- **Tasks**: apenas a `main_task` criada pelo ESP-IDF, executando `app_main()` no **Core 0**. Nenhuma task adicional é criada pelos componentes.
- **Laço**: `heartbeat_process()` é chamado a cada `APP_LOOP_INTERVAL_MS` (10 ms) com `vTaskDelay(pdMS_TO_TICKS(...))`.
- **Filas/ISRs**: nenhuma fila, semáforo ou interrupção é usada; o estado do heartbeat é estático e acessado somente pela `main_task`.
- **Resolução de tempo**: o padrão usa `xTaskGetTickCount()`, portanto respeita o tick do FreeRTOS (padrão 100 Hz = 10 ms por tick). Os pulsos têm precisão de poucos ticks.
- **Memória** (build padrão em `esp32`): sem alocação dinâmica nos componentes; estado estático total de poucos bytes. O binário da aplicação tem cerca de 134 KiB (`0x21a30`, ~13% da partição `factory` de 1 MiB), com ~52 KB de código em flash e ~13 KB de DRAM estática no total do firmware (incluindo o IDF). A stack padrão da `main_task` é de 3584 bytes e é suficiente.

## Resultado esperado no monitor

```text
I (262) LAB02: Lab 02 iniciado: componentes reutilizaveis
I (272) LED_DRIVER: LED inicializado no GPIO2 (ativo alto)
I (272) HEARTBEAT: Heartbeat iniciado: periodo=2000 ms, pulso=120 ms, pulsos=2
I (282) LAB02: Heartbeat configurado: periodo=2000 ms, pulso=120 ms, pulsos=2
```

Comportamento visual: dois flashes curtos (~120 ms aceso / ~120 ms apagado cada) no LED onboard a cada ~2 s. Os tempos exatos podem variar alguns milissegundos conforme o tick do FreeRTOS e o escalonamento.

Para testar as opções de `Kconfig`:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis menuconfig
```

Altere, por exemplo, `LED Driver → GPIO connected to the LED` para `4` (com LED externo em GPIO4) ou `Heartbeat → Number of pulses per heartbeat cycle` para `3`, regrave e observe. Restaure os defaults antes de commitar (edite os componentes ou apague o `sdkconfig` gerado para voltar aos valores padrão de `sdkconfig.defaults`/`Kconfig`).

## `sdkconfig.defaults` e `menuconfig`

`labs/lab_02_componentes_reutilizaveis/sdkconfig.defaults`:

```ini
CONFIG_IDF_TARGET="esp32"
CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y
CONFIG_ESPTOOLPY_FLASHMODE_DIO=y
CONFIG_ESPTOOLPY_FLASHFREQ_40M=y
CONFIG_LOG_DEFAULT_LEVEL_INFO=y
CONFIG_LOG_MAXIMUM_LEVEL_VERBOSE=y
```

- `FLASHMODE_DIO`/`FLASHFREQ_40M` garantem compatibilidade com módulos WROOM-32 comuns (a placa detectada neste ambiente usa flash genérica que pede 40 MHz/DIO).
- `LOG_DEFAULT_LEVEL_INFO` mantém o monitor limpo; `LOG_MAXIMUM_LEVEL_VERBOSE` permite subir o nível em runtime em experimentos.
- Não há `partitions.csv` neste lab: a tabela padrão do IDF (NVS, PHY e `factory` de 1 MB) é suficiente.
- Um `sdkconfig` existente prevalece sobre `sdkconfig.defaults` e `Kconfig`; para reproduzir os defaults, apague o `sdkconfig` e rode `set-target esp32` novamente.

## Armadilhas de produção

- **Dependências faltando no CMake**: usar `gpio_set_level` sem `esp_driver_gpio` em `REQUIRES` gera erro de link/include; usar o componente legado `driver` mistura dependências desnecessárias.
- **Headers públicos**: só coloque em `include/` o que é API pública; detalhes internos devem ficar no `.c` do componente.
- **Colisão de Kconfig**: sempre prefixe os símbolos (`LED_DRIVER_*`, `HEARTBEAT_*`); dois componentes com o mesmo símbolo causam conflito no build.
- **`sdkconfig` obsoleto**: mudanças no `Kconfig` só aparecem se o `sdkconfig` for regenerado (apague-o em builds limpos/CI).
- **Polaridade do LED**: LED ativo baixo com `ACTIVE_HIGH=y` inverte todo o padrão; teste com `menuconfig` antes de depurar a lógica.
- **Pino de strapping (GPIO2)**: deve estar baixo/flutuando no boot; LED para GND é seguro, mas não ligue cargas que puxem o pino para alto no reset.
- **Tempo e tick**: o padrão depende de `xTaskGetTickCount()` e do laço do chamador; se a task principal atrasar ou for bloqueada por muito tempo, os pulsos ficam irregulares. Em produtos críticos use `esp_timer`/GPTimer ou ISR dedicada (labs futuros).
- **Componente não thread-safe**: o estado do LED e do heartbeat é acessado sem mutex; chame a API sempre de uma mesma task ou adicione sincronização antes de compartilhar entre tasks.
- **Versionamento**: alterações de API pública devem atualizar `version` no `idf_component.yml`; dependências entre componentes locais devem ser declaradas também no CMake para o build.

## Notas de portabilidade (ESP32-C3/C6/S3/P4)

- **GPIO e LED onboard**: o número do LED onboard varia por placa (muitas C3/C6/S3 usam GPIO não strapping ou LED RGB endereçável); ajuste `LED_DRIVER_GPIO` e a polaridade no `menuconfig`. Confira o datasheet da sua placa.
- **Pinos de strapping**: C3/C6/S3 têm pinos de strapping diferentes do ESP32 clássico; evite escolher um deles como LED padrão sem verificar o efeito no boot.
- **Núcleos**: ESP32/S3 têm 2 núcleos; C3/C6/P4 são geralmente single-core (P4 dual-core em algumas variantes). O lab usa apenas a `main_task`, então não há dependência de afinidade, mas o conceito será importante nos labs de FreeRTOS.
- **Memória**: o consumo estático e o heap variam por chip (C3 tem menos SRAM interna); os números exibidos mudam, mas o código dos componentes e as APIs são os mesmos.
- **Console/USB**: C3/C6/S3 podem usar USB Serial/JTAG nativo em vez de ponte USB-UART; ajuste a porta (`/dev/ttyACM*`) e `CONFIG_ESP_CONSOLE_*` se os logs não aparecerem.
- **Flash**: ajuste `CONFIG_ESPTOOLPY_FLASHSIZE_*` e rode `idf.py set-target esp32c3|esp32c6|esp32s3|esp32p4` ao trocar o alvo.

## Referências

- [ESP-IDF v6.1 — Build System (`EXTRA_COMPONENT_DIRS`, `idf_component_register`)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/build-system.html)
- [ESP-IDF v6.1 — Kconfig Reference](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/kconfig-reference.html)
- [ESP-IDF v6.1 — GPIO Driver](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/gpio.html)
- [ESP-IDF v6.1 — FreeRTOS (IDF)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/freertos_idf.html)
- [ESP-IDF v6.1 — IDF Component Manager](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/tools/idf-component-manager.html)

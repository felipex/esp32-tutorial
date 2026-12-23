# Lab 02 — Criação de Componentes Reutilizáveis (`components/`)

## Objetivo

Aprender a organizar código reutilizável no ESP-IDF v6.x isolando **driver de hardware** e **regra de negócio** em componentes próprios, cada um com:

- `CMakeLists.txt` declarando fontes, headers públicos e dependências (`REQUIRES`/`PRIV_REQUIRES`).
- `include/` com a API pública e implementação privada no `.c`.
- `Kconfig` com parâmetros ajustáveis via `menuconfig`.
- `idf_component.yml` com metadados e versão mínima do IDF.

O lab cria dois componentes compartilhados na raiz (`components/`):

- `led_driver`: encapsula GPIO, polaridade e estado de um LED, com API baseada em **handle** (vários LEDs ao mesmo tempo).
- `heartbeat`: regra de negócio não bloqueante que gera um padrão de pulsos num LED recebido por parâmetro. A lógica do padrão fica numa função pura, **testada no PC** (target `linux`).

O projeto em `labs/lab_02_componentes_reutilizaveis/` cria o LED e o heartbeat com as configurações padrão do Kconfig e dorme exatamente até a próxima troca do LED, sem conhecer detalhes de GPIO.

Também mostra:

- a diferença entre `REQUIRES` (dependência pública) e `PRIV_REQUIRES` (privada);
- validação de configuração **em tempo de compilação** (`_Static_assert`);
- liberação de recursos (`*_delete()`);
- versionamento semântico e manifesto `idf_component.yml` pronto para o Registry.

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
          D25    8 |                      | 23  D5  (GPIO5 / strapping)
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
| 26 | D4 | 4 | LED externo opcional (LED + resistor 220–330 Ω para GND) | Alternativa configurável no `menuconfig` (não é strapping) |
| 18 | TX0 | 1 | UART0 TX (ponte USB-serial) | Usado para logs/monitor |
| 19 | RX0 | 3 | UART0 RX (ponte USB-serial) | Programação e monitor |
| — | BOOT | 0 | Botão de boot/download | Não é usado pelo firmware |
| — | USB | — | Alimentação, gravação e monitor serial | — |

Notas de segurança elétrica:

- Todos os GPIOs são **3,3 V**; não aplicar 5 V em GPIOs.
- Em placas em que o LED onboard está ligado ao 3V3 (ativo baixo), desmarque `LED_DRIVER_ACTIVE_HIGH` no `menuconfig`.
- Se usar LED externo, sempre inclua resistor limitador de corrente em série.
- Pinos de strapping do ESP32: **GPIO0, 2, 5, 12 e 15**. GPIO6–11 são da flash e GPIO34–39 só funcionam como entrada; o `Kconfig` limita `LED_DRIVER_GPIO` a 0–33 e `led_driver_new()` recusa GPIOs que não servem como saída.

## Estrutura de arquivos

```text
components/
├── led_driver/
│   ├── CMakeLists.txt          # PRIV_REQUIRES esp_driver_gpio
│   ├── Kconfig                 # LED_DRIVER_GPIO e LED_DRIVER_ACTIVE_HIGH (defaults)
│   ├── idf_component.yml       # v0.2.0, licenca, repositorio, idf >= 6.1
│   ├── include/
│   │   └── led_driver.h        # API publica com handle
│   └── led_driver.c            # Implementacao (TAG "LED_DRIVER")
└── heartbeat/
    ├── CMakeLists.txt          # REQUIRES led_driver; no target linux so a logica pura
    ├── Kconfig                 # HEARTBEAT_PERIOD_MS, HEARTBEAT_PULSE_MS e HEARTBEAT_PULSES (defaults)
    ├── idf_component.yml       # v0.2.0 e dependencia led_driver (path local, exceto linux)
    ├── include/
    │   ├── heartbeat.h         # API com handle: new/process/delete
    │   └── heartbeat_pattern.h # Logica pura: config, validacao e avaliacao do padrao
    ├── heartbeat.c             # Integra padrao + LED + tempo do FreeRTOS (TAG "HEARTBEAT")
    ├── heartbeat_pattern.c     # Sem hardware nem FreeRTOS
    └── test_apps/host/         # Testes Unity no target linux (README proprio)

labs/lab_02_componentes_reutilizaveis/
├── CMakeLists.txt              # EXTRA_COMPONENT_DIRS aponta para ../../components
├── sdkconfig.defaults          # Flash 4 MB/DIO/40 MHz e niveis de log
├── dependencies.lock           # Lock do Component Manager (inclui led_driver local), versionado
├── README.md
└── main/
    ├── CMakeLists.txt          # PRIV_REQUIRES heartbeat led_driver
    ├── board_config.h          # APP_TAG
    └── app_main.c              # Cria LED e heartbeat, dorme ate a proxima troca
```

## Como os componentes funcionam

### Arquitetura de dependências

```text
main/app_main.c  ── cria o LED e o heartbeat
   ├── heartbeat   (regra de negocio)  ── REQUIRES led_driver   (publico)
   │      └── heartbeat_pattern (logica pura, testada no host)
   └── led_driver  (driver de hardware) ── PRIV_REQUIRES esp_driver_gpio (privado)
                 └── esp_driver_gpio (componente do ESP-IDF)
```

O `led_driver` é o único código que chama APIs de GPIO. O `heartbeat` não sabe qual pino usa: recebe um `led_driver_handle_t` pronto (*injeção de dependência*). Por isso o mesmo heartbeat pode controlar o LED onboard, um LED externo ou, no futuro, um LED simulado.

### `REQUIRES` x `PRIV_REQUIRES`

A regra é olhar o **header público** do componente:

- Se o header público inclui o header de outro componente, a dependência é **pública** → `REQUIRES`. Quem usa o seu componente também precisa enxergar esse header.
- Se o outro componente só é usado no `.c`, a dependência é **privada** → `PRIV_REQUIRES`. Ela não vaza para quem usa o seu componente.

Os dois componentes do lab mostram os dois casos:

| Componente | Dependência | Tipo | Por quê |
|---|---|---|---|
| `led_driver` | `esp_driver_gpio` | `PRIV_REQUIRES` | `led_driver.h` usa `int gpio_num`, não `gpio_num_t`; `driver/gpio.h` só aparece em `led_driver.c` |
| `heartbeat` | `led_driver` | `REQUIRES` | `heartbeat.h` inclui `led_driver.h`, porque `heartbeat_new()` recebe um `led_driver_handle_t` |
| `main` | `heartbeat`, `led_driver` | `PRIV_REQUIRES` | `app_main.c` cria os dois; `main` não tem header público |

Componentes comuns do IDF (`freertos`, `log`, `esp_common`, `heap`) entram em todo componente e não precisam ser declarados. Com `idf_build_set_property(MINIMAL_BUILD ON)` no projeto, só entram no build os componentes alcançados a partir de `main`, então uma dependência esquecida aparece logo como erro de include.

### `CMakeLists.txt` e `EXTRA_COMPONENT_DIRS`

Os componentes ficam na pasta `components/` da raiz do repositório, fora do lab. No `CMakeLists.txt` do projeto, antes de `include(project.cmake)`:

```cmake
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../components")
```

Cada componente registra fontes, headers públicos e dependências:

```cmake
# components/led_driver/CMakeLists.txt
idf_component_register(
    SRCS "led_driver.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_driver_gpio
)
```

```cmake
# components/heartbeat/CMakeLists.txt
if(IDF_TARGET STREQUAL "linux")
    idf_component_register(SRCS "heartbeat_pattern.c" INCLUDE_DIRS "include")
else()
    idf_component_register(
        SRCS "heartbeat.c" "heartbeat_pattern.c"
        INCLUDE_DIRS "include"
        REQUIRES led_driver
    )
endif()
```

O `if(IDF_TARGET STREQUAL "linux")` permite compilar a lógica pura no PC para os testes de unidade, sem o driver de GPIO.

### `idf_component.yml` e versionamento

```yaml
# components/heartbeat/idf_component.yml
version: "0.2.0"
description: Padrao de heartbeat nao bloqueante para LED de status, com handle e logica testavel no host
license: "GPL-3.0-or-later"
repository: "https://github.com/felipex/esp32-tutorial.git"
dependencies:
  idf:
    version: ">=6.1"
  led_driver:
    version: ">=0.2.0"
    path: "../led_driver"
    rules:
      - if: "target != linux"
```

- **Versão semântica**: a API mudou de forma incompatível (funções passaram a receber handle), por isso os dois componentes foram de `0.1.0` para `0.2.0`. Em versões `0.x`, mudar o MINOR sinaliza quebra; a partir de `1.0.0`, quebra exige novo MAJOR.
- **Dependência entre componentes no manifesto**: o CMake (`REQUIRES`) resolve o build; o manifesto descreve a dependência para o Component Manager e para o Registry. `path` aponta para o componente local, e `rules` evita puxar o `led_driver` no target `linux`.
- `license` segue a licença do repositório (GPL-3.0). Para publicar no Component Registry, o caminho local (`path`) seria trocado pelo nome publicado (ex.: `<namespace>/led_driver`) e cada versão seria marcada com uma tag Git.
- O Component Manager registra a resolução em `dependencies.lock` (versionado). Neste lab o lock passa a listar `led_driver` com `type: local`.

### `Kconfig` e `menuconfig`

Os valores do `Kconfig` agora são **padrões**: viram as macros `LED_DRIVER_DEFAULT_CONFIG()` e `HEARTBEAT_DEFAULT_CONFIG()`. O código pode usar os padrões ou montar outra configuração em runtime (ex.: um segundo LED em outro GPIO).

| Símbolo | Menu | Padrão | Faixa/Valores | Descrição |
|---|---|---|---|---|
| `CONFIG_LED_DRIVER_GPIO` | LED Driver → GPIO padrao do LED | `2` | `0`–`SOC_GPIO_OUT_RANGE_MAX` (33 no ESP32) | GPIO de saída ligado ao LED |
| `CONFIG_LED_DRIVER_ACTIVE_HIGH` | LED Driver → LED acende com nivel alto | `y` | `y`/`n` | `y`: acende com nível alto; `n`: com nível baixo |
| `CONFIG_HEARTBEAT_PERIOD_MS` | Heartbeat → Duracao de um ciclo | `2000` | `200`–`60000` | Duração total de um ciclo |
| `CONFIG_HEARTBEAT_PULSE_MS` | Heartbeat → Duracao de cada pulso | `120` | `20`–`2000` | Tempo aceso de cada pulso (e pausa entre pulsos) |
| `CONFIG_HEARTBEAT_PULSES` | Heartbeat → Pulsos por ciclo | `2` | `1`–`10` | Quantidade de pulsos por ciclo |

- `range 0 SOC_GPIO_OUT_RANGE_MAX` usa um símbolo do próprio IDF que muda conforme o alvo: o componente continua correto num ESP32-C3 ou S3 sem editar o `Kconfig`.
- Prefixe sempre os símbolos com o nome do componente (`LED_DRIVER_*`, `HEARTBEAT_*`) para evitar colisão.

### Validação: compilação x runtime

A regra "os pulsos e suas pausas cabem no período" (`2 × pulso × pulsos ≤ período`) é verificada em dois lugares:

1. **Na compilação**, para os valores do Kconfig, com `_Static_assert` em `heartbeat.c`. Um valor inválido no `menuconfig` (ex.: 10 pulsos de 120 ms num ciclo de 2000 ms) interrompe o build:

   ```text
   components/heartbeat/heartbeat.c:15:1: error: static assertion failed: "Heartbeat: 2 * HEARTBEAT_PULSE_MS * HEARTBEAT_PULSES deve caber em HEARTBEAT_PERIOD_MS"
   ```

2. **Em runtime**, em `heartbeat_new()` via `heartbeat_config_validate()`, para configurações montadas pelo código. Nesse caso a função retorna `ESP_ERR_INVALID_ARG`.

Pegar o erro no build é melhor: o firmware errado nunca chega à placa.

### API do `led_driver`

```c
led_driver_config_t cfg = LED_DRIVER_DEFAULT_CONFIG();   // ou { .gpio_num = 4, .active_high = true }
led_driver_handle_t led;
esp_err_t led_driver_new(const led_driver_config_t *cfg, led_driver_handle_t *ret_led);
esp_err_t led_driver_set(led_driver_handle_t led, bool on);
esp_err_t led_driver_on(led_driver_handle_t led);
esp_err_t led_driver_off(led_driver_handle_t led);
esp_err_t led_driver_toggle(led_driver_handle_t led);
esp_err_t led_driver_get_state(led_driver_handle_t led, bool *ret_on);
esp_err_t led_driver_delete(led_driver_handle_t led);   // apaga, gpio_reset_pin() e libera
```

- Segue o padrão dos drivers do IDF v6 (`gpio_new_*`, `i2c_new_master_bus`…): **config struct → `*_new()` → handle opaco → `*_delete()`**. A struct interna (`struct led_driver`) só existe no `.c`.
- A instância é alocada com `calloc` **apenas** em `led_driver_new()`. `set`/`toggle` não alocam nem bloqueiam.
- `led_driver_new()` define o nível "apagado" antes de configurar o pino como saída, evitando um pulso espúrio no LED.
- Argumentos inválidos e GPIOs que não servem como saída retornam `ESP_ERR_INVALID_ARG` (macros `ESP_RETURN_ON_FALSE`/`ESP_RETURN_ON_ERROR` de `esp_check.h`, que já registram o erro com a `TAG`).

### Regra do `heartbeat`

```c
heartbeat_config_t cfg = HEARTBEAT_DEFAULT_CONFIG();
heartbeat_handle_t hb;
esp_err_t heartbeat_new(const heartbeat_config_t *cfg, led_driver_handle_t led, heartbeat_handle_t *ret_hb);
esp_err_t heartbeat_process(heartbeat_handle_t hb, uint32_t *ret_wait_ms);
esp_err_t heartbeat_delete(heartbeat_handle_t hb);       // apaga o LED; nao libera o LED
```

O cálculo do padrão fica em `heartbeat_pattern_eval(cfg, elapsed_ms, &ms_to_next)`, uma função pura:

- `slot = 2 × pulso` (tempo aceso + tempo apagado).
- Enquanto `t < pulsos × slot`, o LED fica aceso na primeira metade de cada slot.
- Depois dos pulsos, o LED fica apagado até o fim do período.
- `ms_to_next` diz quanto falta para a próxima troca de estado.

`heartbeat_process()` mede o tempo com `xTaskGetTickCount()`, chama a função pura, só escreve no LED quando o estado muda e devolve `ret_wait_ms`. O início do ciclo é reancorado a cada período, então a fase continua correta mesmo quando o contador de ms dá a volta (~49 dias).

**Propriedade dos recursos**: quem cria, libera. O `app_main` cria o LED e o heartbeat; `heartbeat_delete()` apaga o LED, mas não o libera, porque o LED não pertence ao heartbeat.

### Laço sem polling

Antes, o `app_main` acordava a cada 10 ms para perguntar ao heartbeat se algo tinha mudado: ~200 despertares por ciclo de 2 s, quase todos inúteis. Agora:

```c
uint32_t wait_ms = 0;
heartbeat_process(hb, &wait_ms);
TickType_t ticks = pdMS_TO_TICKS(wait_ms);
vTaskDelay(ticks > 0 ? ticks : 1);
```

Com os padrões (2 pulsos de 120 ms a cada 2000 ms), a task acorda **4 vezes por ciclo**, exatamente nas trocas do LED. A CPU fica livre (a task *idle* roda), o que também prepara o terreno para *light sleep* automático no Lab 19.

## Testes no host

A lógica do padrão (`heartbeat_pattern.c`) não depende de hardware nem de FreeRTOS, então é testada no PC com Unity, no target `linux` do ESP-IDF. O projeto de teste fica em `components/heartbeat/test_apps/host/` e tem [README próprio](../../components/heartbeat/test_apps/host/README.md).

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
cd components/heartbeat/test_apps/host
idf.py --preview set-target linux && idf.py build && ./build/heartbeat_host_test.elf
```

O target `linux` é *preview* no IDF v6.1 e exige `libbsd-dev` no sistema. Sem ela, o README do teste mostra como rodar dentro da imagem `espressif/idf:v6.1` (Docker).

São 8 casos: início do ciclo, bordas de cada pulso, intervalo apagado, tempo além do período, pulsos ocupando o período inteiro, `ms_to_next` opcional e validação de configs (incluindo estouro com valores enormes). Resultado validado em 2026-12-23: `8 Tests 0 Failures 0 Ignored`.

## Build, flash e monitor

A partir da raiz do repositório, ativando o EIM no mesmo comando:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis set-target esp32
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis build
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis -p /dev/ttyUSB0 flash monitor
```

Se a placa usar outro dispositivo serial, troque `/dev/ttyUSB0` (ex.: `/dev/ttyUSB1`).

Para inspecionar o tamanho dos componentes:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis size-components
```

## Tarefas, núcleos e memória

- **Tasks**: apenas a `main_task` criada pelo ESP-IDF, executando `app_main()` no **Core 0**. Nenhuma task adicional é criada pelos componentes.
- **Laço**: a `main_task` dorme até a próxima troca do LED (4 despertares por ciclo com os padrões), em vez de acordar a cada 10 ms.
- **Filas/ISRs**: nenhuma fila, semáforo ou interrupção; cada handle é usado só pela `main_task`.
- **Resolução de tempo**: o tempo vem de `xTaskGetTickCount()` e o atraso de `vTaskDelay()`, ambos com a granularidade do tick do FreeRTOS (padrão 100 Hz = 10 ms). As bordas do LED podem atrasar até um tick.
- **Memória**: duas alocações pequenas no heap, feitas uma única vez na inicialização (`struct led_driver` e `struct heartbeat`, poucas dezenas de bytes); nenhuma alocação no laço.
- **Binário** (build padrão em `esp32`, 2026-12-23): `0x21fe0` bytes (~136 KiB, 13% da partição `factory` de 1 MiB). `idf.py size`: Flash Code 53 134 B, Flash Data 32 356 B, IRAM 42 759 B, DRAM 13 325 B (total do firmware, incluindo o IDF). A pilha padrão da `main_task` (3584 bytes) é suficiente.
- Validação desta revisão: build do lab sem warnings e testes no host passando; sem placa conectada, o comportamento do LED não foi observado em hardware.

## Resultado esperado no monitor

```text
I (262) LAB02: Lab 02 iniciado: componentes reutilizaveis
I (272) LED_DRIVER: LED criado no GPIO2 (ativo alto)
I (272) HEARTBEAT: Heartbeat criado: periodo=2000 ms, pulso=120 ms, pulsos=2
```

Comportamento visual: dois flashes curtos (~120 ms aceso / ~120 ms apagado cada) no LED onboard a cada ~2 s. Os tempos podem variar até um tick (10 ms).

Para testar as opções de `Kconfig`:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis menuconfig
```

Altere, por exemplo, `LED Driver → GPIO padrao do LED` para `4` (com LED externo em GPIO4) ou `Heartbeat → Pulsos por ciclo` para `3`, regrave e observe. Para ver a validação em compilação, escolha `Pulsos por ciclo = 10` com os demais padrões: o build falha no `_Static_assert`. Restaure os padrões antes de commitar (apague o `sdkconfig` gerado para voltar aos valores de `sdkconfig.defaults`/`Kconfig`).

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

- `FLASHMODE_DIO` e `FLASHFREQ_40M` já são os padrões do ESP-IDF para o ESP32. Ficam no arquivo para deixar explícito o modo de flash usado pelos módulos WROOM-32 e impedir que mudem sem querer num `menuconfig`.
- `LOG_DEFAULT_LEVEL_INFO` mantém o monitor limpo; `LOG_MAXIMUM_LEVEL_VERBOSE` permite subir o nível em runtime em experimentos.
- Não há `partitions.csv` neste lab: a tabela padrão do IDF (NVS, PHY e `factory` de 1 MB) é suficiente.
- Os valores dos componentes (`LED_DRIVER_*`, `HEARTBEAT_*`) não estão aqui porque os padrões do `Kconfig` servem. Para um produto com outro pino, coloque `CONFIG_LED_DRIVER_GPIO=4` neste arquivo.
- Um `sdkconfig` existente prevalece sobre `sdkconfig.defaults` e `Kconfig`; para reproduzir os padrões, apague o `sdkconfig` e rode `set-target esp32` novamente.

## Armadilhas de produção

- **Dependência pública declarada como privada (ou o contrário)**: `PRIV_REQUIRES` onde o header público precisa da dependência quebra o build de quem usa o componente; `REQUIRES` sem necessidade vaza headers e acopla componentes. Aplique a regra do header público.
- **Dependências faltando no CMake**: usar `gpio_set_level` sem `esp_driver_gpio` gera erro de include/link; usar o componente legado `driver` mistura dependências desnecessárias.
- **Headers públicos**: só coloque em `include/` o que é API pública. Handles opacos (`typedef struct x *x_handle_t`) escondem a struct e permitem mudar a implementação sem quebrar quem usa.
- **Colisão de Kconfig**: sempre prefixe os símbolos (`LED_DRIVER_*`, `HEARTBEAT_*`).
- **`sdkconfig` obsoleto**: mudanças no `Kconfig` só aparecem se o `sdkconfig` for regenerado (apague-o em builds limpos/CI).
- **GPIO inválido**: GPIO6–11 (flash) passam na faixa do `Kconfig` e em `GPIO_IS_VALID_OUTPUT_GPIO()`, mas travam o chip se forem reconfigurados num módulo WROOM-32. Documente os pinos proibidos da sua placa.
- **Polaridade do LED**: LED ativo baixo com `ACTIVE_HIGH=y` inverte todo o padrão; teste com `menuconfig` antes de depurar a lógica.
- **Pino de strapping (GPIO2)**: deve estar baixo/flutuando no boot; LED para GND é seguro, mas não ligue cargas que puxem o pino para alto no reset.
- **Tempo e tick**: as bordas dependem do tick do FreeRTOS. Para precisão de microssegundos use `esp_timer`/GPTimer ou o periférico LEDC (Lab 05 e Lab 06).
- **Handles não thread-safe**: cada handle deve ser usado por uma única task. Para compartilhar, proteja com mutex (Lab 04) ou envie comandos por fila.
- **Vazamento de handles**: todo `*_new()` precisa de um `*_delete()` no caminho de erro; veja o `app_main`, que libera o LED se o heartbeat falhar.
- **Versionamento**: mudança incompatível de API pública exige nova versão no `idf_component.yml` (MINOR em `0.x`, MAJOR a partir de `1.0.0`) e atualização do `dependencies.lock` dos projetos que usam o componente.

## Notas de portabilidade (ESP32-C3/C6/S3/P4)

- **GPIO e LED onboard**: o número do LED onboard varia por placa (muitas C3/C6/S3 usam GPIO não strapping ou LED RGB endereçável); ajuste `LED_DRIVER_GPIO` e a polaridade no `menuconfig`. Confira o datasheet da sua placa.
- **Pinos de strapping**: C3/C6/S3 têm pinos de strapping diferentes do ESP32 clássico; evite escolher um deles como LED padrão sem verificar o efeito no boot.
- **GPIO válido**: `SOC_GPIO_OUT_RANGE_MAX` e `GPIO_IS_VALID_OUTPUT_GPIO()` acompanham o alvo, então a faixa do `Kconfig` e a checagem em runtime se ajustam sozinhas ao trocar o chip.
- **Núcleos**: ESP32 e S3 têm 2 núcleos Xtensa; C3 tem 1 núcleo RISC-V; C6 tem 1 núcleo RISC-V principal (HP) e 1 de baixo consumo (LP); P4 tem 2 núcleos RISC-V HP e 1 LP, sem rádio integrado. O lab usa apenas a `main_task`, então não depende de afinidade.
- **Memória**: o consumo estático e o heap variam por chip (C3 tem menos SRAM interna); os números exibidos mudam, mas o código dos componentes e as APIs são os mesmos.
- **Console/USB**: C3, C6, S3 e P4 têm USB Serial/JTAG nativo (C3: GPIO18/19; C6: GPIO12/13; S3: GPIO19/20), que aparece como `/dev/ttyACM*`. Placas que usam o USB nativo exigem `-p /dev/ttyACM0` e, se os logs não aparecerem, ajuste de `CONFIG_ESP_CONSOLE_*`.
- **Flash**: ajuste `CONFIG_ESPTOOLPY_FLASHSIZE_*` e rode `idf.py set-target esp32c3|esp32c6|esp32s3|esp32p4` ao trocar o alvo.

## Referências

- [ESP-IDF v6.1 — Build System (`EXTRA_COMPONENT_DIRS`, `idf_component_register`)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/build-system.html)
- [ESP-IDF v6.1 — Kconfig Reference](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/kconfig-reference.html)
- [ESP-IDF v6.1 — GPIO Driver](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/gpio.html)
- [ESP-IDF v6.1 — FreeRTOS (IDF)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/freertos_idf.html)
- [ESP-IDF v6.1 — IDF Component Manager](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/tools/idf-component-manager.html)
- [IDF Component Manager — Manifest file (`idf_component.yml`, `path`, `rules`)](https://docs.espressif.com/projects/idf-component-manager/en/latest/reference/manifest_file.html)
- [ESP-IDF v6.1 — Error Handling (`esp_check.h`, `ESP_RETURN_ON_ERROR`)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/error-handling.html)
- [ESP-IDF v6.1 — Running Applications on Host (target `linux`)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/host-apps.html)
- [ESP-IDF v6.1 — Unit Testing (Unity)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/unit-tests.html)
- [Semantic Versioning 2.0.0](https://semver.org/lang/pt-BR/)

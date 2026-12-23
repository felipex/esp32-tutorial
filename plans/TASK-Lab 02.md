# TASK-Lab 02 — Especificação

> **Status:** aprovada — implementada e build validada em `esp32` (2026-12-23)
> **Revisão 1 (2026-12-23):** aprovada — implementada; build em `esp32` e testes no host (Docker `espressif/idf:v6.1`) validados, sem placa — ver seção "Revisão 1".
> **Resumo:** componentes `led_driver`/`heartbeat` + `README.md`, build validado em `esp32` em 2026-12-23; revisão 1 com API por handle, `REQUIRES`/`PRIV_REQUIRES` corrigidos, `_Static_assert`, laço sem polling, componentes v0.2.0 e testes Unity no host, validada em 2026-12-23
> **Item do roteiro:** `plans/README.md` → Lab 02 — Criação de Componentes Reutilizáveis (`components/`)
> **Alvo:** ESP32 genérico (`esp32`, ESP32-D0WD / DevKit WROOM-32), ESP-IDF v6.x
> **Pasta prevista:** `labs/lab_02_componentes_reutilizaveis/` + componentes em `components/`

## 1. Objetivo didático

Demonstrar como estruturar código reutilizável no ESP-IDF, separando driver de hardware e regra de negócio em componentes independentes:

- Criar componentes fora de `main/` com `CMakeLists.txt`, `include/`, `Kconfig` e `idf_component.yml`.
- Registrar componentes compartilhados da raiz via `EXTRA_COMPONENT_DIRS`.
- Isolar um **driver** (`led_driver`) que encapsula GPIO, polaridade do LED e inicialização.
- Isolar uma **regra de negócio** (`heartbeat`) que produz um padrão de pulsos de LED sem bloquear o chamador.
- Consumir componentes entre si (`heartbeat` depende de `led_driver`) e expor parâmetros via `menuconfig` (`Kconfig`), sem números mágicos no código.
- Entender o ciclo de vida de um componente: API pública em `include/`, implementação privada, dependências declaradas em `REQUIRES`/`PRIV_REQUIRES`, versionamento no manifesto e inclusão automática pelo build system.

## 2. Escopo

**Dentro do escopo:**

- Componente `components/led_driver/`:
  - API pública para inicializar o GPIO do LED, ligar, desligar, alternar e consultar estado.
  - `Kconfig` com GPIO padrão, polaridade (ativo alto/baixo) e validação de configuração inválida.
  - Uso de `esp_err_t` em todas as operações e `TAG` própria.
- Componente `components/heartbeat/`:
  - API pública `heartbeat_init()` e `heartbeat_process()` (não bloqueante, chamada periodicamente pela task principal).
  - Regra de padrão: `N` pulsos curtos seguidos de pausa, configurável por `Kconfig`.
  - Dependência explícita de `led_driver`.
- Projeto `labs/lab_02_componentes_reutilizaveis/`:
  - `CMakeLists.txt` apontando para `components/` na raiz do repositório.
  - `main/app_main.c` mínimo: inicializa `heartbeat`, registra logs e chama `heartbeat_process()` em laço com `vTaskDelay`.
  - `main/board_config.h` com o intervalo do laço de aplicação.
- `README.md` completo em português com diagrama de pinagem, arquitetura de componentes, Kconfig, build/flash/monitor, uso de memória, armadilhas e referências.

**Fora do escopo:**

- FreeRTOS avançado (`xTaskCreate`, filas, semáforos, ISRs) — fica para Lab 04/Lab 05.
- `esp_timer`/GPTimer — o controle de tempo do padrão usa ticks do FreeRTOS consultados por polling no laço principal.
- Driver PWM/LEDC, LED endereçável (WS2812) ou múltiplos LEDs.
- Componentes publicados no Component Registry ou versionamento SemVer completo com tags/releases.
- Testes automatizados, Docker/CI ou OTA/NVS.

## 3. Hardware e pinagem proposta

Hardware mínimo:

- 1× ESP32 DevKit V1 de 30 pinos (ESP32-D0WD), 4 MB de flash.
- 1× cabo USB para alimentação, gravação e monitor serial.
- LED onboard em `GPIO2` (presente na maioria das DevKits V1) ou, opcionalmente, 1× LED externo + resistor de 220 Ω a 330 Ω em `GPIO4` ligado ao GND (para placas sem LED onboard ou com polaridade diferente).

Esquema previsto para o `README.md`:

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
          D14   11 |                      | 26  D4  (GPIO4 / LED externo opcional)
          D12   12 |                      | 27  D2  (GPIO2 / LED onboard*)
          D13   13 |                      | 28  D15 (GPIO15)
          GND   14 |                      | 29  GND
          VIN   15 |                      | 30  3V3
                   +----------------------+
                       [ USB micro-B ]
       * LED onboard presente na maioria das DevKits V1; GPIO2 é pino de strapping
         (deve estar baixo ou flutuando no boot; LED para GND não interfere).
```

Tabela de pinagem:

| Pino físico | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação 5 V | Entrada do regulador onboard |
| 30 | 3V3 | — | Saída 3,3 V | Não usar para cargas externas pesadas |
| 27 | D2 | 2 | LED onboard (padrão do `Kconfig`) | Pino de strapping; LED conectado ao GND não puxa para alto |
| 26 | D4 | 4 | LED externo opcional (LED + resistor 220–330 Ω para GND) | Alternativa configurável via `menuconfig` |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 para logs e monitor | — |
| — | BOOT | 0 | Botão de boot/download | Não é usado pelo firmware |
| — | USB | — | Alimentação, gravação e monitor serial | — |

Notas de segurança elétrica:

- Todos os GPIOs são 3,3 V; não aplicar 5 V em GPIOs.
- Em placas em que o LED onboard está ligado ao 3V3 (ativo baixo), desmarque `LED_DRIVER_ACTIVE_HIGH` no `menuconfig`.
- Se usar LED externo, sempre incluir resistor limitador de corrente em série.

## 4. Arquitetura proposta

- **Task única**: `main_task` do ESP-IDF (Core 0), que executa `app_main()`. Nenhuma task adicional, fila, semáforo ou ISR é criada neste lab.
- **Laço principal**: chama `heartbeat_process()` a cada `APP_LOOP_INTERVAL_MS` (padrão 10 ms) via `vTaskDelay(pdMS_TO_TICKS(...))`.
- **`heartbeat`**: máquina de estados simples baseada em `xTaskGetTickCount()`; a cada chamada verifica se é hora de acender/apagar o LED conforme o padrão (`CONFIG_HEARTBEAT_*`). Não bloqueia e não aloca memória.
- **`led_driver`**: encapsula `gpio_config()`, `gpio_set_level()` e o mapeamento lógico `on/off` para o nível elétrico correto conforme `CONFIG_LED_DRIVER_ACTIVE_HIGH`.
- **Tratamento de erro**: `led_driver_init()` e `heartbeat_init()` retornam `esp_err_t`; `app_main` registra erro com `ESP_LOGE` e interrompe a inicialização em caso de falha. `heartbeat_process()` retorna `void` e trata falha de driver sem panic.
- **Memória**: sem alocações dinâmicas; apenas estado estático pequeno em cada componente e a stack padrão da `main_task`.

## 5. Arquivos previstos

```text
components/
├── led_driver/
│   ├── CMakeLists.txt          # idf_component_register(SRCS led_driver.c INCLUDE_DIRS include REQUIRES esp_driver_gpio)
│   ├── Kconfig                 # GPIO padrão, polaridade ativa, menu "LED Driver"
│   ├── idf_component.yml       # version, description, dependency idf >= 6.1
│   ├── include/
│   │   └── led_driver.h        # API pública: init, set, on, off, toggle, get_state
│   └── led_driver.c            # implementação com TAG "LED_DRIVER"
└── heartbeat/
    ├── CMakeLists.txt          # REQUIRES led_driver freertos
    ├── Kconfig                 # período, duração do pulso, quantidade de pulsos
    ├── idf_component.yml       # version, description, dependency idf >= 6.1
    ├── include/
    │   └── heartbeat.h         # API pública: heartbeat_init, heartbeat_process
    └── heartbeat.c             # máquina de estados não bloqueante, TAG "HEARTBEAT"

labs/lab_02_componentes_reutilizaveis/
├── CMakeLists.txt              # EXTRA_COMPONENT_DIRS apontando para ../../components
├── sdkconfig.defaults          # flash 4 MB, DIO/40 MHz, níveis de log
├── README.md
└── main/
    ├── CMakeLists.txt          # PRIV_REQUIRES heartbeat led_driver
    ├── board_config.h          # APP_LOOP_INTERVAL_MS e tag do app
    └── app_main.c              # inicialização, logs e laço de heartbeat_process
```

Detalhamento das APIs previstas:

- `led_driver.h`:
  - `esp_err_t led_driver_init(void);`
  - `esp_err_t led_driver_set(bool on);`
  - `esp_err_t led_driver_on(void);`
  - `esp_err_t led_driver_off(void);`
  - `esp_err_t led_driver_toggle(void);`
  - `bool led_driver_get_state(void);`
- `heartbeat.h`:
  - `esp_err_t heartbeat_init(void);`
  - `void heartbeat_process(void);`

## 6. Configuração e build

`labs/lab_02_componentes_reutilizaveis/sdkconfig.defaults` previsto:

```ini
CONFIG_IDF_TARGET="esp32"
CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y
CONFIG_ESPTOOLPY_FLASHMODE_DIO=y
CONFIG_ESPTOOLPY_FLASHFREQ_40M=y
CONFIG_LOG_DEFAULT_LEVEL_INFO=y
CONFIG_LOG_MAXIMUM_LEVEL_VERBOSE=y
```

Kconfigs previstos:

- `components/led_driver/Kconfig`:
  - `LED_DRIVER_GPIO` (int, default 2, range 0–39, validação para não aceitar GPIO de entrada apenas? apenas range).
  - `LED_DRIVER_ACTIVE_HIGH` (bool, default y) — ativo alto; se desmarcado, ativo baixo.
- `components/heartbeat/Kconfig`:
  - `HEARTBEAT_PERIOD_MS` (int, default 2000, range 200–60000).
  - `HEARTBEAT_PULSE_MS` (int, default 120, range 20–2000).
  - `HEARTBEAT_PULSES` (int, default 2, range 1–10).

Validação de build: `source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_02_componentes_reutilizaveis set-target esp32 && idf.py -C labs/lab_02_componentes_reutilizaveis build`. Não há `partitions.csv` porque o lab usa a tabela padrão (sem NVS customizada, LittleFS ou OTA).

## 7. Plano de validação

1. Build limpo para `esp32` sem warnings.
2. Conferir em `build/` que `led_driver` e `heartbeat` foram compilados como componentes separados (ex.: `idf.py -C labs/lab_02_componentes_reutilizaveis size-components`).
3. Gravar e monitorar: verificar logs de inicialização (`HEARTBEAT`, `LED_DRIVER`) e o padrão de 2 pulsos curtos a cada ~2 s.
4. Testar `menuconfig` alterando (sem salvar como padrão do repo) `LED_DRIVER_GPIO` para 4 e/ou `HEARTBEAT_PULSES` para 3, regravar e observar mudança; restaurar defaults antes do commit.
5. Verificar que apagar `sdkconfig` e rodar `set-target esp32 && build` reproduz os defaults de `sdkconfig.defaults` e dos `Kconfig`.

## 8. Estrutura prevista do `README.md`

1. Objetivo didático.
2. Hardware e esquema de pinagem da placa (diagrama ASCII + tabela + notas de strapping/polaridade).
3. Estrutura de arquivos e visão geral dos componentes (diagrama de dependências `main → heartbeat → led_driver → esp_driver_gpio`).
4. Como cada peça funciona: `CMakeLists.txt`/`EXTRA_COMPONENT_DIRS`, `idf_component.yml`, `Kconfig`, API pública e regra do heartbeat.
5. Comandos de build, flash e monitor (`source ~/.espressif/tools/activate_idf_v6.1.sh`, `idf.py -C ...`).
6. Tarefas, núcleos e uso de memória.
7. Explicação de `sdkconfig.defaults` e das opções de `menuconfig`.
8. Resultado esperado no monitor e comportamento do LED.
9. Armadilhas de produção (prefixos de Kconfig, dependências em `REQUIRES`, include público vs privado, GPIO de strapping, polaridade do LED, não alocar na API de processo, versionamento de componentes).
10. Notas de portabilidade para ESP32-C3/C6/S3/P4.
11. Referências (documentação oficial ESP-IDF v6.1 sobre build system/components, Kconfig, GPIO, FreeRTOS e Component Manager).

## Revisão 1 — correções e melhorias (aprovada)

Revisão pedida após a conclusão do lab, com todas as melhorias propostas (A–G). Branch: `lab-02-revisao`. Os componentes `led_driver` e `heartbeat` só são usados pelo Lab 02, então a mudança de API não afeta outros labs.

### R1. Correções

1. **Dependências públicas x privadas.** Regra ensinada: `REQUIRES` apenas quando o header **público** inclui o header da dependência; caso contrário, `PRIV_REQUIRES`.
   - `led_driver`: `REQUIRES esp_driver_gpio` → `PRIV_REQUIRES esp_driver_gpio`. O header público usa `int` para o número do GPIO justamente para não expor `driver/gpio.h`.
   - `heartbeat`: passa a receber um `led_driver_handle_t` (item F), então `heartbeat.h` inclui `led_driver.h` e `REQUIRES led_driver` fica **justificado**. `PRIV_REQUIRES freertos` sai (é dependência comum do IDF).
   - `main`: `PRIV_REQUIRES heartbeat led_driver` continua, agora porque o `app_main` cria o LED e o heartbeat. O README remove a justificativa "visibilidade explícita da cadeia".
2. **`LED_DRIVER_GPIO`**: `range 0 SOC_GPIO_OUT_RANGE_MAX` (33 no ESP32, ajusta-se ao alvo) e help alertando para GPIO6–11 (flash) e pinos de strapping; `led_driver_new()` valida com `GPIO_IS_VALID_OUTPUT_GPIO()` e retorna `ESP_ERR_INVALID_ARG`.
3. README: `FLASHMODE_DIO`/`FLASHFREQ_40M` explicados como padrões do IDF fixados explicitamente (não "exigência da placa detectada").
4. Notas de portabilidade: núcleos (ESP32/S3 2 Xtensa; C3 1 RISC-V; C6 1 HP + 1 LP; P4 2 HP + 1 LP) e pinos do USB Serial/JTAG (C3 18/19, C6 12/13, S3 19/20), como no Lab 01.
5. `app_main`: remove o log de configuração duplicado.
6. README/`idf_component.yml`: publicação no Registry exige também declarar a dependência entre componentes no manifesto; licença do repositório é **GPL-3.0**.

### R2. Melhorias

**F — API com handle (multi-instância)**, no padrão dos drivers do IDF v6:

```c
// led_driver.h
typedef struct led_driver *led_driver_handle_t;
typedef struct { int gpio_num; bool active_high; } led_driver_config_t;
#define LED_DRIVER_DEFAULT_CONFIG() { .gpio_num = CONFIG_LED_DRIVER_GPIO, .active_high = <Kconfig> }
esp_err_t led_driver_new(const led_driver_config_t *cfg, led_driver_handle_t *ret_led);
esp_err_t led_driver_delete(led_driver_handle_t led);   // apaga o LED e gpio_reset_pin()
esp_err_t led_driver_set(led_driver_handle_t led, bool on);
esp_err_t led_driver_on/off/toggle(led_driver_handle_t led);
esp_err_t led_driver_get_state(led_driver_handle_t led, bool *ret_on);

// heartbeat_pattern.h (lógica pura, sem hardware nem FreeRTOS)
typedef struct { uint32_t period_ms, pulse_ms, pulses; } heartbeat_config_t;
#define HEARTBEAT_DEFAULT_CONFIG() { CONFIG_HEARTBEAT_PERIOD_MS, CONFIG_HEARTBEAT_PULSE_MS, CONFIG_HEARTBEAT_PULSES }
esp_err_t heartbeat_config_validate(const heartbeat_config_t *cfg);
bool heartbeat_pattern_eval(const heartbeat_config_t *cfg, uint32_t elapsed_ms, uint32_t *ret_ms_to_next);

// heartbeat.h
typedef struct heartbeat *heartbeat_handle_t;
esp_err_t heartbeat_new(const heartbeat_config_t *cfg, led_driver_handle_t led, heartbeat_handle_t *ret_hb);
esp_err_t heartbeat_delete(heartbeat_handle_t hb);       // apaga o LED; o LED pertence a quem o criou
esp_err_t heartbeat_process(heartbeat_handle_t hb, uint32_t *ret_wait_ms);
```

- Instâncias alocadas com `calloc` **somente** em `*_new()` (inicialização) e liberadas em `*_delete()`; nada de alocação em `process`/`set`.
- O Kconfig vira apenas o **valor padrão** via macros `*_DEFAULT_CONFIG()`.
- Documentar no header: cada handle deve ser usado por uma única task (não thread-safe).

**A — Validação em tempo de compilação**: `_Static_assert(2 * CONFIG_HEARTBEAT_PULSE_MS * CONFIG_HEARTBEAT_PULSES <= CONFIG_HEARTBEAT_PERIOD_MS, ...)` em `heartbeat.c`, para os defaults do Kconfig. `heartbeat_config_validate()` continua checando em runtime configs passadas pelo usuário.

**B — Sem polling**: `heartbeat_process()` devolve em `ret_wait_ms` o tempo até a próxima troca do LED; o `app_main` faz `vTaskDelay()` desse tempo (mínimo 1 tick) em vez de acordar a cada 10 ms. `APP_LOOP_INTERVAL_MS` sai de `board_config.h`. O README compara o número de despertares por ciclo (antes ~200, depois 4–5 por ciclo padrão).

**C — Liberação de recursos**: `heartbeat_delete()` e `led_driver_delete()` (com `gpio_reset_pin()`). O `app_main` libera tudo se a criação falhar no meio.

**D — Versionamento e manifesto**: ambos os componentes vão para `version: "0.2.0"` (API incompatível com 0.1.0; em `0.x` a mudança de MINOR sinaliza quebra), com `license: "GPL-3.0-or-later"`, `repository` do GitHub e, no `heartbeat`, `dependencies: led_driver` com `version: ">=0.2.0"` e `override_path: "../led_driver"` para resolver localmente. Conferir que o `dependencies.lock` do lab é regenerado e versionado.

**E — Kconfig em português**: prompts e help dos menus `LED Driver` e `Heartbeat` traduzidos; README atualizado com os novos nomes de menu.

**G — Teste de unidade no host**: 
- `heartbeat` compila no target `linux` registrando só `heartbeat_pattern.c` (`if(IDF_TARGET STREQUAL "linux")` no `CMakeLists.txt`), sem `led_driver`.
- Projeto de teste em `components/heartbeat/test_apps/host/` com Unity testando `heartbeat_pattern_eval()` (início do ciclo, bordas de pulso, intervalo apagado, `ms_to_next`, configs inválidas em `heartbeat_config_validate()`).
- Execução: `idf.py --preview set-target linux && idf.py build && ./build/heartbeat_host_test.elf`.
- README do lab ganha a seção "Testes no host"; o `test_apps/host/` ganha um `README.md` curto.

### R3. Arquivos

- `components/led_driver/`: `CMakeLists.txt`, `Kconfig`, `idf_component.yml`, `include/led_driver.h`, `led_driver.c`.
- `components/heartbeat/`: `CMakeLists.txt`, `Kconfig`, `idf_component.yml`, `include/heartbeat.h`, **novo** `include/heartbeat_pattern.h`, `heartbeat.c`, **novo** `heartbeat_pattern.c`, **novo** `test_apps/host/` (`CMakeLists.txt`, `main/CMakeLists.txt`, `main/test_heartbeat_pattern.c`, `sdkconfig.defaults`, `README.md`).
- `labs/lab_02_componentes_reutilizaveis/`: `main/app_main.c`, `main/board_config.h`, `main/CMakeLists.txt` (se preciso), `dependencies.lock`, `README.md`.
- `sdkconfig.defaults` do lab: sem mudança.

### R4. Validação

1. Lab: `rm -rf build sdkconfig && idf.py set-target esp32 && idf.py build` sem warnings; atualizar tamanho do binário no README.
2. Testar falha do `_Static_assert` com um valor inválido temporário (sem commitar) e registrar a mensagem no README.
3. Testes no host: build no target `linux` e execução com todos os testes passando; saída registrada no README.
4. Sem placa: validação apenas de build e teste no host, registrado no README.
5. Atualizar a linha do Lab 02 em "Progresso" (`plans/README.md`); commit `feat(lab-02): ...` e PR para `main`.


# Lab 05 — Interrupções (GPIO ISR) e Timers

## Objetivo

Aprender o padrão "ISR curta, trabalho na task" e escolher o timer certo no ESP-IDF v6.x:

- escrever ISRs em `IRAM_ATTR` que apenas registram o instante e despacham para uma task;
- usar as APIs `...FromISR` e forçar a troca de contexto na saída da ISR;
- comparar `esp_timer` (callback em uma task) com GPTimer (callback dentro da ISR);
- medir as latências borda → ISR e ISR → task, sem instrumentos;
- escolher em qual núcleo cada interrupção roda;
- manter as ISRs funcionando enquanto a cache da flash está desabilitada.

## Hardware e esquema de pinagem

- 1× ESP32 DevKit V1 de 30 pinos (ESP32-D0WD, 4 MB de flash) e 1× cabo USB.
- **Nenhuma ligação externa é obrigatória**: o botão é o BOOT da placa, e o teste de latência usa um único pino.
- Opcional: botão entre GPIO27 e GND, selecionado no `menuconfig`.

O USB fica para baixo e a antena para cima. Confira os rótulos da sua placa, pois o layout varia entre fabricantes.

```text
                        [ antena Wi-Fi ]
                   +----------------------+
            EN   1 |                      | 16  D23 (GPIO23)
          VP/36  2 |                      | 17  D22 (GPIO22)
          VN/39  3 |                      | 18  TX0 (GPIO1)
          D34    4 |                      | 19  RX0 (GPIO3)
          D35    5 |    ESP32 DevKit V1   | 20  D21 (GPIO21)
          D32    6 |    WROOM-32 (30 pin) | 21  D19 (GPIO19)
          D33    7 |                      | 22  D18 (GPIO18 / autoteste: deixar livre)
          D25    8 |                      | 23  D5  (GPIO5 / strapping)
          D26    9 |                      | 24  TX2 (GPIO17)
 botao    D27   10 |                      | 25  RX2 (GPIO16)
 opcional D14   11 |                      | 26  D4  (GPIO4)
 (->GND)  D12   12 |                      | 27  D2  (GPIO2 / LED onboard / strapping)
          D13   13 |                      | 28  D15 (GPIO15 / strapping)
          GND   14 |                      | 29  GND
          VIN   15 |                      | 30  3V3
                   +----------------------+
                 [BOOT = GPIO0]  [ USB ]  [EN]
```

| Pino físico | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| — | BOOT | 0 | Botão (padrão) | Strapping; pull-up interno habilitado |
| 10 | D27 | 27 | Botão externo opcional para GND | Não é strapping; pull-up interno habilitado |
| 22 | D18 | 18 | Autoteste de latência (entrada e saída) | Não ligar nada: o firmware aciona o pino |
| 27 | D2 | 2 | LED onboard (`led_driver`) | Strapping |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (logs) | — |
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação 5 V | Entrada do regulador |
| 30 | 3V3 | — | Saída 3,3 V | Não usar para cargas pesadas |

- Os GPIOs aceitam apenas **3,3 V**.
- Strapping no ESP32: GPIO0, 2, 5, 12 e 15. Com o BOOT pressionado durante o reset, o chip entra em modo download e o firmware não inicia.
- GPIO34–39 são só entrada e **não têm pull-up interno**: um botão neles precisa de resistor externo (ex.: 10 kΩ) para 3V3.
- GPIO6–11 são usados pela flash: não use.

## Estrutura de arquivos

```text
labs/lab_05_interrupcoes_timers/
├── CMakeLists.txt          # usa ../../components (led_driver)
├── sdkconfig.defaults
├── dependencies.lock
├── README.md
└── main/
    ├── CMakeLists.txt
    ├── Kconfig.projbuild   # menu "Lab 05"
    ├── board_config.h      # pinos, prioridades, nucleos e periodos
    ├── app_main.c          # inicializacao e relatorio
    ├── eventos.c / .h      # ISRs de GPIO, fila e tasks
    ├── timers.c / .h       # GPTimer e esp_timer
    └── estatistica.c / .h  # min/med/max protegido por spinlock
```

## Como funciona

```text
Core 1
  GPTimer (1 ms) ─ISR─> estatistica do intervalo
                   └─ a cada 100 alarmes: notificacao ─> task "gerador" ─> borda no GPIO18
  GPIO18 (autoteste) ─ISR─┐
  GPIO0  (botao) ─────ISR─┴─> fila ─> task "eventos" ─> LED e latencias
                               ^
Core 0                         │ "apagar LED"
  task esp_timer: one-shot de 200 ms ──┘
                  periodico de 1 ms ──> estatistica do intervalo
  main_task: relatorio a cada 5 s
```

### Da ISR para a task

A ISR do GPIO copia um evento pequeno para a fila e termina. LED, log e cálculos ficam na task `eventos`.

- `xQueueSendFromISR()` nunca bloqueia. Se a fila estiver cheia, a ISR só incrementa o contador de eventos perdidos.
- O parâmetro `acordou` indica se uma task mais prioritária ficou pronta. `portYIELD_FROM_ISR(acordou)` troca para ela já na saída da ISR; sem isso, ela poderia esperar até o próximo tick (10 ms com o tick padrão de 100 Hz).
- No GPTimer é o driver que faz o yield: basta o callback **retornar `true`**.
- Para apenas acordar uma task conhecida, a **notificação direta** (`vTaskNotifyGiveFromISR()`) é mais leve que uma fila. É assim que o GPTimer acorda `gerador`.

### Em qual núcleo a ISR roda

`gpio_install_isr_service()` e `gptimer_register_event_callbacks()` alocam a interrupção no núcleo de quem as chama. Por isso quem as chama é a task `eventos`, fixada no Core 1. Chamadas de `app_main`, as ISRs ficariam no Core 0.

### ISR com a cache da flash desabilitada

Durante uma gravação na flash (NVS, OTA), a cache é desligada, e só roda o que está na RAM interna. Três condições precisam valer juntas:

1. **Código em IRAM:** as ISRs e tudo o que elas chamam (`IRAM_ATTR`). As funções `...FromISR` do FreeRTOS e `esp_timer_get_time()` já ficam em IRAM.
2. **Dados em DRAM:** variáveis globais e `static` comuns servem; dados `const` ficam na flash.
3. **Interrupção registrada como segura:** `ESP_INTR_FLAG_IRAM` no serviço de GPIO e `CONFIG_GPTIMER_ISR_CACHE_SAFE=y` no GPTimer. Sem isso a interrupção não falha, mas espera a flash terminar.

### Autoteste sem jumper

O GPIO18 é `GPIO_MODE_INPUT_OUTPUT`: a borda que o firmware gera dispara a ISR do próprio pino. Os instantes vêm de `esp_cpu_get_cycle_count()` (6,25 ns por ciclo a 160 MHz). Esse contador é **por núcleo**, então a comparação só vale porque `gerador`, a ISR e `eventos` estão no mesmo núcleo.

A medida "borda → ISR" inclui a execução de `gpio_set_level()` e do despachante do serviço de GPIO.

### Qual timer usar

| | `esp_timer` | GPTimer | Timer de software do FreeRTOS |
|---|---|---|---|
| Callback roda em | task `esp_timer` (prioridade 22) | ISR | task de timers do FreeRTOS |
| Resolução | 1 µs | configurável (aqui, 1 µs) | 1 tick (10 ms por padrão) |
| Quantidade | limitada pela memória | 4 no ESP32 | limitada pela memória |
| Pode logar ou alocar no callback? | sim, com moderação | não | sim, com moderação |
| Atraso típico vem de | outros callbacks de `esp_timer` | outras ISRs e seções críticas | prioridade da task e tick |
| Use para | timeouts e tarefas periódicas em geral | período preciso ou reação imediata | períodos longos, sem precisão |

## Build, flash e monitor

Na raiz do repositório:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
idf.py -C labs/lab_05_interrupcoes_timers set-target esp32
idf.py -C labs/lab_05_interrupcoes_timers build
idf.py -C labs/lab_05_interrupcoes_timers -p /dev/ttyUSB0 flash monitor
```

Saia do monitor com `Ctrl+]`.

## Tarefas, núcleos e memória

| Contexto | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| ISRs de GPIO e GPTimer | 1 | interrupção | stack de ISR | Registrar e despachar |
| `eventos` | 1 | 10 | 3072 bytes | Instala as ISRs, consome a fila, controla o LED |
| `gerador` | 1 | 5 | 2048 bytes | Gera a borda do autoteste |
| `esp_timer` (IDF) | 0 | 22 | 3584 bytes | Callbacks de `esp_timer` |
| `main_task` | 0 | 1 | padrão | Relatório |

`eventos` tem prioridade maior que `gerador` para assumir a CPU assim que a ISR termina.

Memória estática (`idf.py size`, configuração padrão):

| Região | Uso |
|---|---|
| Binário (`.bin`) | 157.392 bytes |
| IRAM | 46.111 bytes (35 %) |
| DRAM estática | 13.713 bytes (7,6 %) |

Fila (16 eventos), tasks e timers são alocados no heap uma única vez, na inicialização.

## `sdkconfig.defaults` e `menuconfig`

| Opção | Valor | Motivo |
|---|---|---|
| `CONFIG_ESPTOOLPY_FLASHSIZE_4MB` | y | Flash da DevKit |
| `CONFIG_ESPTOOLPY_FLASHMODE_DIO` / `FLASHFREQ_40M` | y | Padrões do IDF, fixados explicitamente |
| `CONFIG_LOG_DEFAULT_LEVEL_INFO` / `LOG_MAXIMUM_LEVEL_VERBOSE` | y | Log INFO, com níveis mais altos disponíveis em runtime |
| `CONFIG_GPTIMER_ISR_CACHE_SAFE` | y | A ISR do GPTimer roda mesmo com a cache desabilitada |

Menu **Lab 05**:

| Opção | Padrão | Função |
|---|---|---|
| `LAB05_BOTAO_GPIO` | 0 | GPIO do botão (ativo baixo) |
| `LAB05_AUTOTESTE_GPIO` | 18 | GPIO do autoteste |
| `LAB05_BLOQUEIO_MS` | 50 | Tempo em que novas bordas do botão são ignoradas |
| `LAB05_CARGA_ESP_TIMER` | n | Callback de `esp_timer` que ocupa a CPU por 3 ms a cada 100 ms |

O GPIO e a polaridade do LED ficam no menu **LED Driver**. Usar o mesmo GPIO em duas funções interrompe o build (`_Static_assert`).

## Resultado esperado

Saída medida em um ESP32 rev. 3.0 a 160 MHz, em 2026-12-23. Os valores variam entre placas e versões.

```text
I (266) LAB05: Lab 05 iniciado: botao GPIO0, autoteste GPIO18, LED GPIO2
I (276) LED_DRIVER: LED criado no GPIO2 (ativo alto)
I (276) EVENTOS: ISRs de GPIO e GPTimer instaladas no Core 1
I (10296) LAB05: GPTimer    intervalo (us): min 999 | med 1000 | max 1001 | n=5020
I (10296) LAB05: esp_timer  intervalo (us): min 956 | med 1000 | max 1044 | n=5020
I (10296) LAB05: borda->ISR   latencia (us): min 3.00 | med 3.00 | max 3.03 | n=51
I (10306) LAB05: ISR->task    latencia (us): min 14.71 | med 14.71 | max 14.73 | n=50
I (10306) LAB05: Eventos perdidos (fila cheia): 0
```

No primeiro relatório, o máximo de borda → ISR foi de cerca de 23 µs. A causa provável é a primeira execução de código que ainda não estava na cache da flash.

A cada toque no BOOT, o LED deve acender por 200 ms e aparecer uma linha `EVENTOS: Toque N em ...`.

> **Validação:** build, inicialização, timers e autoteste foram verificados na placa. O toque no botão e o LED **não** foram testados fisicamente.

### Experimentos

1. **Callback lento.** Ative `LAB05_CARGA_ESP_TIMER` e regrave. Medido na mesma placa:

   | | mín. | méd. | máx. |
   |---|---|---|---|
   | GPTimer | 1000 µs | 1000 µs | 1000 µs |
   | `esp_timer` | 7 µs | 1000 µs | **3038 µs** |

   O callback de 3 ms segura todos os outros. Depois, os atrasados rodam em sequência, daí o mínimo de 7 µs. A média continua em 1000 µs e **esconde o problema**.
2. **Repique do botão.** Defina `LAB05_BLOQUEIO_MS` como 0 e veja quantos toques um único acionamento gera.
3. **Botão externo.** Ligue um botão entre GPIO27 e GND e mude `LAB05_BOTAO_GPIO`.

## Armadilhas de produção

- **Log, bloqueio ou alocação em ISR.** `ESP_LOGx`, `xQueueSend()` (sem `FromISR`), mutex e `malloc` não podem ser usados.
- **`const` e `switch` em ISR.** Dados `const` e tabelas de salto de um `switch` podem ir para a flash e travar o chip se a ISR rodar com a cache desabilitada. Por isso as ISRs daqui preenchem o evento campo a campo.
- **`IRAM_ATTR` sozinho não basta.** Toda função chamada também precisa estar em IRAM.
- **Fila cheia.** Conte os descartes. Uma perda silenciosa é difícil de diagnosticar.
- **Callback lento de `esp_timer`.** Atrasa todos os outros do sistema. Despache o trabalho para uma task.
- **Variáveis de 64 bits.** No ESP32 a leitura não é atômica. As estatísticas usam `portMUX_TYPE`, que também protege contra o outro núcleo.
- **Recursos com dono único.** `led_driver` não é thread-safe: o *one-shot* envia um evento em vez de acessar o LED.
- **ISR no núcleo errado.** Depende de quem a instalou. No Core 0, ela disputa tempo com o Wi-Fi.
- **O bloqueio por tempo não é debounce completo.** Soltar o botão após um toque longo pode gerar um evento falso. O Lab 06 trata disso.
- **Interrupção por nível.** Sem desabilitá-la na ISR, ela dispara de novo enquanto o nível durar. Este lab usa borda.
- **Latência ainda menor.** `ESP_TIMER_ISR` executa callbacks de `esp_timer` na ISR (exige `CONFIG_ESP_TIMER_SUPPORTS_ISR_DISPATCH_METHOD`). Interrupções de nível 4+ no Xtensa exigem assembly.

## Notas de portabilidade (ESP32-C3/C6/S3/P4)

| | ESP32 | C3 | C6 | S3 | P4 |
|---|---|---|---|---|---|
| Núcleos para a aplicação | 2 | 1 | 1 | 2 | 2 |
| GPTimers | 4 | 2 | 2 | 4 | 4 |
| Base do `esp_timer` | LAC (TIMG0) | SYSTIMER | SYSTIMER | SYSTIMER | SYSTIMER |
| Strapping | 0, 2, 5, 12, 15 | 2, 8, 9 | 4, 5, 8, 9, 15 | 0, 3, 45, 46 | 34–38 |
| USB-JTAG | — | 18, 19 | 12, 13 | 19, 20 | 24, 25 |

- **BOOT:** GPIO9 no C3 e no C6, GPIO0 no S3 e GPIO35 no P4. Ajuste `LAB05_BOTAO_GPIO`.
- **C3:** o GPIO18 é do USB-JTAG; escolha outro pino para o autoteste.
- **C3/C6:** com um só núcleo, `board_config.h` usa o Core 0, e a aplicação disputa CPU com o rádio.
- O LED onboard muda de pino, e em várias placas é endereçável (WS2812), que o `led_driver` não controla.

## Referências

- [ESP-IDF v6.1 — GPIO](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/gpio.html)
- [ESP-IDF v6.1 — GPTimer](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/gptimer.html)
- [ESP-IDF v6.1 — ESP Timer](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/esp_timer.html)
- [ESP-IDF v6.1 — Interrupt Allocation](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/intr_alloc.html)
- [ESP-IDF v6.1 — Memory Types](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/memory-types.html)
- [ESP-IDF v6.1 — FreeRTOS (IDF)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/freertos_idf.html)
- Exemplos do IDF v6.1: `examples/peripherals/gpio/generic_gpio`, `examples/peripherals/timer_group/gptimer` e `examples/system/esp_timer`

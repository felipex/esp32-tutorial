# Projeto 1.2 — Monitor de Saúde do Sistema

## Objetivo

Usar o componente reutilizável [`sys_monitor`](../../components/sys_monitor/) para acompanhar um firmware em execução e aprender a ler cada número do relatório:

- **heap:** livre, mínimo histórico e maior bloco contíguo;
- **stack:** menor folga já registrada por task (*high watermark*);
- **CPU:** uso aproximado por task e por núcleo, na última janela.

A demonstração cria cargas conhecidas de CPU, stack e heap, para que cada variação do relatório tenha uma causa identificável.

## Hardware e esquema de pinagem

- 1× ESP32 DevKit V1 de 30 pinos (ESP32-D0WD, 4 MB de flash) e 1× cabo USB.
- **Nenhuma ligação externa**: o projeto usa só a UART0, pelo USB.

O USB fica para baixo e a antena para cima. Confira os rótulos da sua placa, pois o layout varia entre fabricantes.

```text
                        [ antena Wi-Fi ]
                   +----------------------+
            EN   1 |                      | 16  D23 (GPIO23)
          VP/36  2 |                      | 17  D22 (GPIO22)
          VN/39  3 |                      | 18  TX0 (GPIO1 / logs)
          D34    4 |                      | 19  RX0 (GPIO3)
          D35    5 |    ESP32 DevKit V1   | 20  D21 (GPIO21)
          D32    6 |    WROOM-32 (30 pin) | 21  D19 (GPIO19)
          D33    7 |                      | 22  D18 (GPIO18)
          D25    8 |                      | 23  D5  (GPIO5 / strapping)
          D26    9 |                      | 24  TX2 (GPIO17)
          D27   10 |                      | 25  RX2 (GPIO16)
          D14   11 |                      | 26  D4  (GPIO4)
          D12   12 |                      | 27  D2  (GPIO2 / strapping)
          D13   13 |                      | 28  D15 (GPIO15 / strapping)
          GND   14 |                      | 29  GND
          VIN   15 |                      | 30  3V3
                   +----------------------+
                 [BOOT = GPIO0]  [ USB ]  [EN]
```

| Pino físico | Símbolo | GPIO | Uso | Observações |
|---|---|---|---|---|
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (logs) | Ligados ao conversor USB-UART da placa; não usar para outra função |
| 14 / 29 | GND | — | Referência | — |
| 15 / 30 | VIN / 3V3 | — | Alimentação 5 V / saída 3,3 V | A alimentação vem do USB |
| 12, 23, 27, 28 e BOOT | D12, D5, D2, D15, BOOT | 12, 5, 2, 15, 0 | Livres | Strapping: não forçar nível durante o reset |

- Os GPIOs aceitam apenas **3,3 V**. O projeto não configura nenhum GPIO, portanto não há pull-ups a prever.
- GPIO6–11 são usados pela flash: não use.

## Estrutura de arquivos

```text
components/sys_monitor/         # componente reutilizavel
├── CMakeLists.txt
├── Kconfig                     # menu "System Monitor"
├── idf_component.yml
├── include/sys_monitor.h       # API publica
├── include/sys_monitor_calc.h  # calculo puro
├── sys_monitor.c               # task, coleta, relatorio e avisos
├── sys_monitor_calc.c
└── test_apps/host/             # testes no PC

projects/proj_1_2_monitor_saude/
├── CMakeLists.txt              # usa ../../components
├── sdkconfig.defaults
├── dependencies.lock
├── README.md
└── main/
    ├── CMakeLists.txt
    ├── Kconfig.projbuild       # menu "Projeto 1.2"
    ├── board_config.h          # nucleos, prioridades, stacks e periodos
    ├── app_main.c
    └── cargas.c / .h           # tasks de demonstracao
```

## Usar o `sys_monitor` em outro projeto

1. No `CMakeLists.txt` raiz, **antes** do `include(project.cmake)`:
   ```cmake
   set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../components")
   ```
2. Em `main/CMakeLists.txt`: `PRIV_REQUIRES sys_monitor`.
3. No `sdkconfig.defaults`, as quatro opções `CONFIG_FREERTOS_*` deste projeto. Se já existir um `sdkconfig`, apague-o ou rode `set-target` de novo.
4. No código:
   ```c
   const sys_monitor_config_t config = SYS_MONITOR_DEFAULT_CONFIG();
   esp_err_t err = sys_monitor_start(&config);
   ```

Para enviar os dados por rede ou mostrá-los em um display, leia o último resumo com `sys_monitor_get_summary()`, de qualquer task. `sys_monitor_stop()` encerra a task e libera a memória; ela e `sys_monitor_start()` devem ser chamadas por uma única task de controle.

## Como funciona

```text
Core 1: carga_cpu, carga_stack        task "sys_monitor" (prio 1, qualquer nucleo)
Core 0: carga_heap, efemera             a cada periodo:
                                          1. uxTaskGetSystemState() + heap_caps_get_info()
                                          2. diferenca em relacao a coleta anterior
                                          3. relatorio e avisos (ESP_LOG)
qualquer task: sys_monitor_get_summary() <── 4. resumo protegido por mutex
```

- O FreeRTOS guarda, por task, o tempo de CPU acumulado **desde a criação**. O monitor compara duas coletas; por isso o uso se refere à última janela, e não à média desde o boot, como em `vTaskGetRunTimeStats()`.
- **100 % equivale a um núcleo.** Em um chip de dois núcleos, a soma de todas as tasks chega a 200 %.
- **Carga do núcleo** = 100 % menos o uso da task `IDLE` dele.
- As tasks são pareadas pelo número único (`xTaskNumber`). O handle é um endereço e pode ser reutilizado por outra task após um `vTaskDelete()`.
- A primeira coleta serve só de base: o primeiro relatório sai após uma janela completa.
- Os buffers são alocados uma única vez, para o monitor não alterar a cada relatório o heap que está medindo.

## Como ler o relatório

| Task | O que faz | O que observar |
|---|---|---|
| `carga_cpu` | 30 ms ocupados a cada 100 ms | Uso perto de 30 %, refletido na carga do Core 1 |
| `carga_stack` | A cada 10 s aprofunda o uso da stack em até 512 bytes | A folga cai em degraus e **não volta**, mesmo com a stack já devolvida; o aviso sai uma vez |
| `carga_heap` | Retém 4 kB por segundo e libera tudo após 12 s | O heap livre volta; o mínimo histórico, não |
| `efemera` | Vive 7 s em cada ciclo de 12 s | Aparece como `(nova)` e depois `(encerrada)` |
| `main` | Termina quando `app_main` retorna | Pode aparecer como `(encerrada)` no primeiro relatório |

- **Heap livre caindo a cada relatório**, sem voltar, sugere vazamento.
- **Maior bloco muito menor que o heap livre** indica fragmentação: um `malloc()` grande pode falhar mesmo com memória suficiente no total. No ESP32 os dois valores já diferem no boot, porque a RAM interna é dividida em regiões.
- **Dimensionar stack:** exercite os piores casos (erros, logs, TLS), veja a folga e só então reduza. A folga só mostra os caminhos que já foram executados.

## Build, flash e monitor

Na raiz do repositório:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
idf.py -C projects/proj_1_2_monitor_saude set-target esp32
idf.py -C projects/proj_1_2_monitor_saude build
idf.py -C projects/proj_1_2_monitor_saude -p /dev/ttyUSB0 flash monitor
```

Saia do monitor com `Ctrl+]`. Os testes do cálculo rodam no PC: veja [`test_apps/host`](../../components/sys_monitor/test_apps/host/README.md).

## Tarefas, núcleos e memória

| Task | Núcleo | Prioridade | Stack |
|---|---|---|---|
| `sys_monitor` | qualquer | 1 | 3072 bytes |
| `carga_cpu` | 1 | 3 | 2048 bytes |
| `carga_stack` | 1 | 2 | 4096 bytes |
| `carga_heap` | 0 | 2 | 3072 bytes |
| `efemera` | 0 | 2 | 2048 bytes |

O monitor tem a menor prioridade acima da `IDLE`: não atrasa a aplicação, mas o relatório atrasa se os dois núcleos ficarem saturados. O percentual continua válido, porque a janela usada é o tempo medido.

Memória estática (`idf.py size`), com as mesmas cargas:

| | Sem monitor | Com monitor | Diferença |
|---|---|---|---|
| Imagem | 126.155 bytes | 130.359 bytes | 4.204 bytes |
| IRAM | 42.063 bytes | 42.207 bytes | 144 bytes |
| DRAM estática | 12.890 bytes | 13.226 bytes | 336 bytes |

A diferença inclui as estatísticas do FreeRTOS, desligadas na versão sem monitor. No heap, o monitor ocupa cerca de 6,6 kB: 3072 bytes de stack e 144 bytes por task prevista em `SYS_MONITOR_MAX_TASKS`.

## `sdkconfig.defaults` e `menuconfig`

| Opção | Valor | Motivo |
|---|---|---|
| `CONFIG_ESPTOOLPY_FLASHSIZE_4MB` | y | Flash da DevKit |
| `CONFIG_ESPTOOLPY_FLASHMODE_DIO` / `FLASHFREQ_40M` | y | Padrões do IDF, fixados explicitamente |
| `CONFIG_LOG_DEFAULT_LEVEL_INFO` | y | Nível dos relatórios |
| `CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS` | y | Tempo de CPU por task; ativa também `USE_TRACE_FACILITY` |
| `CONFIG_FREERTOS_RUN_TIME_STATS_USING_ESP_TIMER` | y | Relógio de 1 MHz comum aos dois núcleos |
| `CONFIG_FREERTOS_RUN_TIME_COUNTER_TYPE_U64` | y | Com 32 bits, o contador estoura a cada 71 min |
| `CONFIG_FREERTOS_VTASKLIST_INCLUDE_COREID` | y | Núcleo de cada task; sem ela, a coluna mostra `-` |

Menu **System Monitor** (*Component config*):

| Opção | Padrão | Função |
|---|---|---|
| `SYS_MONITOR_PERIOD_MS` | 5000 | Intervalo entre relatórios (mínimo de 1000) |
| `SYS_MONITOR_MAX_TASKS` | 24 | Capacidade dos buffers |
| `SYS_MONITOR_TASK_PRIORITY` | 1 | Prioridade da task |
| `SYS_MONITOR_TASK_STACK` | 3072 | Stack da task, em bytes |
| `SYS_MONITOR_STACK_WARN_BYTES` | 512 | Aviso de folga de stack (0 desliga) |
| `SYS_MONITOR_HEAP_WARN_BYTES` | 20480 | Aviso de heap livre (0 desliga) |
| `SYS_MONITOR_CPU_USAGE` | y | Uso de CPU; só aparece com as três primeiras opções `CONFIG_FREERTOS_*` acima |

O componente não liga as opções do FreeRTOS sozinho, porque elas têm custo em toda troca de contexto. Só com `CONFIG_FREERTOS_USE_TRACE_FACILITY=y`, ele informa heap e stack; sem ela, o build falha com uma mensagem que indica a opção.

Menu **Projeto 1.2**: `PROJ12_CARGAS` (padrão `y`) cria as cargas. Desligue para ver o sistema em repouso.

## Resultado esperado

Saída medida em um ESP32 rev. 3.0 a 160 MHz, em 2026-12-23. Os valores variam entre placas e versões.

```text
I (71177) SYS_MONITOR: janela 5069 ms | coleta 573 us | tasks 8
I (71177) SYS_MONITOR: heap livre 246700 | minimo 242476 | maior bloco 118784
I (71177) SYS_MONITOR: carga Core 0: 1.4 %
I (71177) SYS_MONITOR: carga Core 1: 29.6 %
I (71177) SYS_MONITOR: task            nucleo prio  cpu %  folga stack
I (71187) SYS_MONITOR: carga_cpu            1    3   29.6         1592
I (71197) SYS_MONITOR: sys_monitor          -    1    1.4         1960
I (71197) SYS_MONITOR: IDLE0                0    0   98.6         1088
I (71207) SYS_MONITOR: IDLE1                1    0   70.4         1088
I (71217) SYS_MONITOR: carga_stack          1    2    0.0          376
I (71217) SYS_MONITOR: carga_heap           0    2    0.0         2488
I (71227) SYS_MONITOR: ipc1                 1   24    0.0          560
I (71227) SYS_MONITOR: ipc0                 0   24    0.0          560
I (71237) SYS_MONITOR: efemera         (encerrada)
W (71247) SYS_MONITOR: stack de carga_stack com folga de 376 bytes (limite 512)
```

Em 76 s de execução:

| Medida | Observado |
|---|---|
| Uso de `carga_cpu` | 29,6 % a 30,2 % |
| Uso do próprio `sys_monitor` | 1,4 % a 1,6 %, quase todo gasto com o log |
| Duração da coleta | 573 a 884 µs |
| Folga de `carga_stack` | de 3688 a 376 bytes; aviso emitido uma única vez |
| Heap livre | oscila entre 242.600 e 285.524 bytes; o mínimo para em 242.476 |

- A janela mede cerca de 5070 ms, e não 5000: a espera começa depois de imprimir o relatório.
- `sys_monitor_stop()` seguido de `sys_monitor_start()` foi testado em seis ciclos com um firmware temporário, sem perda de heap.

> **Validação:** build em `esp32`, testes do cálculo no host e execução em placa em 2026-12-23.

### Experimentos

1. **Sistema em repouso.** Desligue `PROJ12_CARGAS` e veja quanto o próprio monitor consome.
2. **Limite de tasks.** Defina `SYS_MONITOR_MAX_TASKS` como 8: o relatório passa a trazer só o heap e um aviso.
3. **Custo da folga.** Aumente `CARGA_STACK_STACK` para 16384 e compare a duração da coleta.

## Armadilhas de produção

- **A coleta bloqueia interrupções.** Nos chips de dois núcleos, `uxTaskGetSystemState()` percorre as tasks e varre a parte livre de cada stack dentro de uma seção crítica. Aqui a coleta levou de 0,6 a 0,9 ms. Stacks superdimensionadas a tornam mais lenta. O relatório mostra a duração; não use períodos curtos em firmware sensível a latência.
- **O contador só é atualizado quando a task sai da CPU.** Uma task que ocupa o outro núcleo sem pausa pode aparecer com menos uso numa janela e mais na seguinte, até acima de 100 %. Para saber se há CPU sobrando, use a carga do núcleo.
- **Tempo de ISR é somado à task interrompida.** Uso inexplicável em uma task pode ser de interrupções.
- **O log tem custo.** A 115200 baud, 1 kB leva cerca de 90 ms na UART. Esse tempo aparece na linha do `sys_monitor`; em produção, prefira o resumo e um período longo.
- **Folga não é tamanho.** O FreeRTOS não informa a stack total, por isso o aviso é em bytes. A stack das ISRs não aparece.
- **Task criada e encerrada na mesma janela não aparece**, embora seu uso de CPU conte na carga do núcleo.
- **Nome de task apagada.** O nome é um ponteiro para dentro da task. O monitor o copia logo após a coleta, mas uma task apagada nesse instante pode sair com nome incorreto.
- **O mínimo de heap é pessimista:** soma os mínimos de cada região, que podem ter ocorrido em momentos diferentes.
- **Monitorar não é proteger.** O aviso não reinicia nada; para tasks travadas, use o *task watchdog* (Lab 20).

## Notas de portabilidade (ESP32-C3/C6/S3/P4)

- **C3 e C6:** um só núcleo para a aplicação. `board_config.h` usa o Core 0, e a soma das tasks chega a 100 %. A coleta suspende o escalonador em vez de abrir uma seção crítica, então as interrupções continuam ativas.
- **S3 e P4:** dois núcleos, com o mesmo comportamento do ESP32.
- **Console:** nas placas em que o USB vai direto ao chip, selecione a saída USB Serial/JTAG no `menuconfig`.
- **PSRAM:** o relatório cobre só a RAM interna, a mais escassa. A PSRAM exige outra consulta, com `MALLOC_CAP_SPIRAM`.
- **Strapping:** 2, 8 e 9 no C3; 4, 5, 8, 9 e 15 no C6; 0, 3, 45 e 46 no S3; 34–38 no P4. O projeto não usa esses pinos.

## Referências

- [ESP-IDF v6.1 — FreeRTOS (IDF)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/freertos_idf.html)
- [ESP-IDF v6.1 — Heap Memory Allocation](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/mem_alloc.html)
- [ESP-IDF v6.1 — Minimizing RAM Usage](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/performance/ram-usage.html)
- [ESP-IDF v6.1 — Speed Optimization](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/performance/speed.html)
- [FreeRTOS — Run Time Statistics](https://www.freertos.org/rtos-run-time-stats.html)
- Exemplo do IDF v6.1: `examples/system/freertos/real_time_stats`

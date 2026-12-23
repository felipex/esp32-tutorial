# Lab 04 — FreeRTOS na Prática (Multitarefa e IPC)

## Objetivo

Construir um pipeline de telemetria, com sensor e rede **simulados**, em que cada mecanismo de comunicação entre tasks (IPC) resolve um problema real:

| Mecanismo | Use quando | Neste lab |
|---|---|---|
| `xTaskCreatePinnedToCore` | A task precisa rodar em um núcleo definido | Rede no Core 0, aplicação no Core 1 |
| Fila (`xQueue`) | Itens de tamanho fixo, copiados | Amostras do `sensor` para `processa` |
| Ring buffer | Itens de tamanho variável, lidos sem cópia extra | Quadros de texto para `net_tx` |
| Mutex | Dado compartilhado por várias tasks | Contadores do pipeline |
| Semáforo de contagem | Há N unidades de um recurso | Fichas que limitam a taxa de envio |
| Event group | Várias tasks esperam um **estado** | Largada (`START`) e enlace ativo (`LINK_UP`) |

Alternativas não usadas aqui: **notificação de task** (mais leve, para um único destinatário conhecido) e **stream/message buffer** (um só escritor e um só leitor).

O enlace cai de propósito durante 8 s a cada ciclo de 28 s. O ring buffer transborda nesse intervalo, para mostrar o descarte e a recuperação.

## Hardware e esquema de pinagem

- 1× ESP32 DevKit V1 de **30 pinos** (ESP32-D0WD, 4 MB de flash).
- 1× cabo USB. Nenhuma ligação externa.

```text
                        [ antena Wi-Fi ]
                   +----------------------+
   (reset)  EN   1 |                      | 16  D23 (GPIO23)
          VP/36  2 |                      | 17  D22 (GPIO22)
          VN/39  3 |                      | 18  TX0 (GPIO1)  <- logs
          D34    4 |                      | 19  RX0 (GPIO3)  <- monitor
          D35    5 |    ESP32 DevKit V1   | 20  D21 (GPIO21)
          D32    6 |    WROOM-32 (30 pin) | 21  D19 (GPIO19)
          D33    7 |                      | 22  D18 (GPIO18)
          D25    8 |                      | 23  D5  (GPIO5 / strapping)
          D26    9 |                      | 24  TX2 (GPIO17)
          D27   10 |                      | 25  RX2 (GPIO16)
          D14   11 |                      | 26  D4  (GPIO4)
          D12   12 | (strapping)          | 27  D2  (GPIO2 / strapping)
          D13   13 |                      | 28  D15 (GPIO15 / strapping)
          GND   14 |                      | 29  GND
          VIN   15 |                      | 30  3V3
                   +----------------------+
                       [ USB micro-B ]
```

| Pino físico | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação 5 V (via USB) | Não aplicar 5 V em GPIOs |
| 30 | 3V3 | — | Saída de 3,3 V | Sem uso externo |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0: logs e monitor | Não reutilizar |
| 1 | EN | — | Reset | Pull-up na placa |
| — | BOOT | 0 | Só para gravação | Strapping, pull-up |

Os pinos de strapping (GPIO0, 2, 5, 12 e 15) ficam livres. A posição dos pinos pode variar entre fabricantes: confira o silkscreen.

## Arquitetura

```text
 CORE 1 (aplicação)                             CORE 0 (rede)

 [sensor] --fila--> [processa] --ring buffer--> [net_tx] --> log "TX"
                                                 ^    ^
                             LINK_UP (event group)    ficha (semáforo)
                                                 |    |
 [relatorio]                                    [link_sim]

 Contadores (mutex): escritos por sensor, processa e net_tx; lidos por relatorio
```

| Task | Núcleo | Prio. | Stack | Função |
|---|---|---|---|---|
| `sensor` | 1 | 6 | 3072 B | Gera uma amostra a cada 50 ms |
| `processa` | 1 | 5 | 4096 B | Resume cada 10 amostras em um quadro (mín/méd/máx) |
| `relatorio` | 1 | 2 | 4096 B | Mostra contadores, buffers e stacks a cada 5 s |
| `net_tx` | 0 | 5 | 4096 B | Envia os quadros, se houver enlace e ficha |
| `link_sim` | 0 | 4 | 3072 B | Repõe uma ficha a cada 250 ms e alterna o enlace |

A prioridade segue a urgência: `sensor` tem período a cumprir e `relatorio` pode esperar. Todas ficam abaixo das tasks de Wi-Fi e lwIP do IDF, então o desenho continuaria válido com rede real.

### Arquivos

```text
main/
├── board_config.h   # núcleos, prioridades, stacks, períodos e tamanhos
├── app_main.c       # inicia o pipeline e trata a falha
├── pipeline.h/.c    # cria/libera os objetos e as tasks; contadores com mutex
├── tasks_app.c      # sensor, processa e relatorio
└── tasks_net.c      # net_tx e link_sim
```

## Como cada mecanismo funciona

### Tasks e largada segura

`pipeline_start()` cria os objetos, depois as tasks, e só então liga `START`. Cada task começa esperando esse bit, então nenhuma usa um handle ainda não criado. Se faltar memória, as tasks já criadas estão paradas, sem recurso tomado, e podem ser apagadas com segurança.

`xTaskDelayUntil()` mantém o período do sensor. Com `vTaskDelay()`, o tempo de execução se somaria à espera e o período derivaria.

### Fila: amostras de tamanho fixo

```c
bool sent = xQueueSend(p->samples, &sample, 0) == pdTRUE;
```

A fila **copia** a `sample_t`, por isso a variável local pode ser reutilizada. O timeout 0 é uma decisão: o sensor prefere perder uma amostra a atrasar o período. As 16 posições dão 800 ms de folga.

### Ring buffer: quadros de tamanho variável

```c
char *frame = xRingbufferReceive(p->frames, &len, portMAX_DELAY);
/* ... usa o quadro ... */
vRingbufferReturnItem(p->frames, frame);
```

O leitor recebe um ponteiro para **dentro** do buffer e precisa devolver o item. O tamanho vem à parte: o quadro não termina em `'\0'`, por isso o log usa `%.*s`.

No tipo `NOSPLIT`, cada item fica contíguo e custa 8 bytes de cabeçalho mais o alinhamento a 4. Dois detalhes:

- O maior item possível é pouco menos da metade do buffer: 376 bytes em 768.
- `xRingbufferGetCurFreeSize()` informa o **maior item aceito no momento**, não o total de bytes livres. Por isso o relatório mostra 376 com o buffer vazio.

### Mutex: contadores compartilhados

As funções `pipeline_stats_add()` e `pipeline_stats_get()` concentram o acesso. `relatorio` copia os contadores e só registra o log depois de liberar o mutex.

O mutex tem **herança de prioridade**: se `relatorio` (2) o segura e `sensor` (6) o espera, `relatorio` sobe temporariamente de prioridade. Assim `processa` (5) não prolonga a espera do sensor. Semáforos binários não têm isso.

### Semáforo de contagem: balde de fichas

Cada envio consome uma ficha e `link_sim` repõe uma a cada 250 ms, até o máximo de 3. O resultado é uma rajada de até 3 quadros, seguida de 4 quadros/s. Com o balde cheio, `xSemaphoreGive()` retorna `pdFALSE` e a ficha excedente é descartada, como desejado.

### Event group: estados

```c
xEventGroupWaitBits(p->events, EVT_LINK_UP, pdFALSE, pdTRUE, portMAX_DELAY);
```

O primeiro `pdFALSE` mantém o bit ligado após a leitura: o enlace continua ativo para quem mais perguntar. O bit guarda um estado, não conta ocorrências; para contar, use semáforo ou fila.

### Quando o buffer enche

A política é **descartar o item novo e contar**. O aviso "cheio" sai uma vez e só é rearmado quando o buffer esvazia até um limite (`QUEUE_REARM_SPACES`, `RING_REARM_BYTES`). Sem essa histerese, uma sobrecarga contínua inundaria a serial, com um aviso a cada vaga aberta.

## Build, flash e monitor

Na raiz do repositório:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
idf.py -C labs/lab_04_freertos_ipc set-target esp32
idf.py -C labs/lab_04_freertos_ipc build
idf.py -C labs/lab_04_freertos_ipc -p /dev/ttyUSB0 flash monitor
```

Para sair do monitor: `Ctrl+]`. Sem placa, o lab também roda no emulador, se o QEMU da Espressif estiver instalado: `idf.py -C labs/lab_04_freertos_ipc qemu monitor`.

## Uso de memória

Build para `esp32` com ESP-IDF v6.1:

| Item | Valor |
|---|---|
| Binário | 0x216e0 (136.928 bytes), 87% da partição livre |
| DRAM estática | 12.954 bytes |
| IRAM | 44.431 bytes |
| Stacks das 5 tasks (heap) | 18.432 bytes, mais o TCB de cada uma |
| Dados da fila (heap) | 384 bytes (16 × 24) |
| Dados do ring buffer (heap) | 768 bytes |

Menor stack livre observada na placa, em 60 s de execução:

| Task | Stack | Livre mínima |
|---|---|---|
| `sensor` | 3072 | 2528 |
| `processa` | 4096 | 3220 |
| `relatorio` | 4096 | 3176 |
| `net_tx` | 4096 | 3196 |
| `link_sim` | 3072 | 2384 |

Há sobra, mas exercite os caminhos de erro antes de reduzir. Depois da largada, o código do lab não aloca memória.

## `sdkconfig.defaults` e `menuconfig`

| Opção | Motivo |
|---|---|
| `CONFIG_ESPTOOLPY_FLASH*` | Flash de 4 MB, DIO, 40 MHz |
| `CONFIG_LOG_DEFAULT_LEVEL_INFO` | Nível de log do lab |
| `CONFIG_FREERTOS_HZ=100` | Tick de 10 ms; todos os períodos são múltiplos dele |
| `CONFIG_FREERTOS_CHECK_STACKOVERFLOW_CANARY` | Detecta estouro de stack na troca de contexto |
| `CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0/1` | Avisa se uma task monopolizar um núcleo |

As três últimas já são padrão do IDF e estão fixadas por serem relevantes ao lab. No `menuconfig`, ficam em *Component config → FreeRTOS → Kernel* e *Component config → ESP System Settings*. Se mudar os defaults, apague o `sdkconfig` gerado.

Os parâmetros do pipeline ficam em `main/board_config.h`.

## Resultado esperado no monitor

Trechos de uma execução no **QEMU**. Em uma placa ESP32-D0WDQ6-V3, o comportamento e as contagens de descarte foram os mesmos (6 quadros na primeira queda e 4 na segunda); só os instantes mudam.

**1. Enlace ativo:** um quadro a cada 500 ms, sem descartes.

```text
I (1677) PIPELINE: 5 tasks criadas; largada
I (1677) NET: Enlace ativo
I (2127) NET: TX dev=lab04 seq=0 t=483ms n=10 min=20000 med=20450 max=20900
I (2627) NET: TX dev=lab04 seq=1 t=983ms n=10 min=21000 med=21450 max=21900
```

**2. Enlace inativo:** `net_tx` retém um quadro e o ring buffer enche.

```text
W (21677) NET: Enlace inativo
I (26677) APP: amostras=501 (descartadas 0) quadros=50 (descartados 0, enviados 40)
I (26677) APP: enlace=inativo fila=0/16 ring_maior_item=0 B fichas=3/3
W (27127) APP: Ring buffer cheio: descartando quadros (seq=50)
```

**3. Retorno:** três quadros de uma vez, depois um a cada 250 ms. O salto de `seq=49` para `seq=56` são os 6 quadros descartados.

```text
I (29677) NET: Enlace ativo
I (29677) NET: TX dev=lab04 seq=40 t=20483ms n=10 min=20000 med=20450 max=20900
I (29677) NET: TX dev=lab04 seq=41 t=20983ms n=10 min=21000 med=21450 max=21900
I (29677) NET: TX dev=lab04 seq=42 t=21483ms n=10 min=22000 med=22450 max=22900
I (29927) NET: TX dev=lab04 seq=43 t=21983ms n=10 min=23000 med=23450 max=23900
...
I (31427) NET: TX dev=lab04 seq=49 t=24983ms n=10 min=20000 med=20450 max=20900
I (31677) NET: TX dev=lab04 seq=56 t=28483ms n=10 min=23000 med=23450 max=23900
```

O número de descartes varia entre as quedas, porque quadros com `seq` e `t` maiores ocupam mais espaço.

## Experimentos

Altere `main/board_config.h`, recompile e compare. Resultados obtidos no QEMU:

| Mudança | O que acontece |
|---|---|
| `PROCESSA_EXTRA_DELAY_MS 80` | O consumo (12,5/s) fica abaixo da produção (20/s): a fila enche em cerca de 2 s e amostras passam a ser descartadas |
| `FRAME_RING_BYTES 1536` | A queda de 8 s cabe no buffer: nenhum descarte |
| `TOKEN_PERIOD_MS 1000` | Sai 1 quadro/s e entram 2: há descartes mesmo com o enlace ativo |

O primeiro e o terceiro mostram que buffer maior só absorve **rajadas**. Se a produção média supera o consumo, qualquer buffer acaba enchendo.

## Armadilhas de produção

- **Stack em bytes**: no ESP-IDF, o tamanho passado a `xTaskCreate*` é em bytes, não em words como no FreeRTOS original.
- **Mutex x semáforo binário**: para exclusão mútua, use mutex (herança de prioridade e dono definido). Para sinalizar, use semáforo ou notificação. Mutex não pode ser usado em ISR.
- **Deadlock**: com mais de um mutex, tome-os sempre na mesma ordem. Não bloqueie nem escreva logs com o mutex tomado.
- **`pdMS_TO_TICKS()` trunca**: com tick de 10 ms, 5 ms viram 0 e `vTaskDelay(0)` não espera.
- **Watchdog**: uma task que nunca bloqueia impede a IDLE de rodar naquele núcleo e dispara o Task Watchdog.
- **Item não devolvido**: sem `vRingbufferReturnItem()`, o espaço nunca é liberado e o buffer trava cheio.
- **Dois núcleos, paralelismo real**: prioridade maior não protege dados contra uma task no outro núcleo. Use mutex ou seção crítica com spinlock.
- **Sinalizar pode causar preempção**: `xEventGroupSetBits()` pode ceder a CPU na hora. Por isso `link_sim` registra o log antes de ligar o bit.
- **FPU**: no ESP32, uma task sem afinidade que usa `float` passa a ficar fixa no núcleo em que está. O lab usa só inteiros.
- **Afinidade em excesso**: fixar tudo impede o escalonador de aproveitar o núcleo ocioso. Fixe quando houver motivo.
- **`portMAX_DELAY`**: serve para esperas intencionais, como as daqui. Com hardware ou rede real, prefira timeout e tratamento da falha.

## Notas de portabilidade (ESP32-C3/C6/S3/P4)

- **Núcleos**: S3 e P4 têm dois núcleos para a aplicação. C3 e C6 têm um; neles `board_config.h` usa o Core 0 para tudo, e as prioridades passam a decidir sozinhas a ordem de execução. O lab foi compilado e executado no QEMU também para `esp32c3`, com os mesmos descartes na primeira queda.
- **Rádio**: o P4 não tem Wi-Fi/Bluetooth integrado, então reservar o Core 0 para rede depende do projeto.
- **FPU**: C3 e C6 não têm; S3 e P4 têm.
- **Watchdog**: a opção que vigia a IDLE do Core 1 não existe em chips de um núcleo.
- **Console**: C3, C6, S3 e P4 têm USB Serial/JTAG, que costuma aparecer como `/dev/ttyACM0`.
- **Strapping**: os pinos mudam em cada chip. O lab não usa GPIO, mas confira o datasheet ao adicionar periféricos.

## Referências

- [ESP-IDF v6.1 — FreeRTOS (IDF)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/freertos_idf.html)
- [ESP-IDF v6.1 — FreeRTOS Additions (ring buffers)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/freertos_additions.html)
- [ESP-IDF v6.1 — Watchdogs](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/wdts.html)
- [ESP-IDF v6.1 — QEMU Emulator](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/tools/qemu.html)
- [Exemplo `basic_freertos_smp_usage`](https://github.com/espressif/esp-idf/tree/v6.1/examples/system/freertos/basic_freertos_smp_usage)
- [FreeRTOS — documentação do kernel](https://www.freertos.org/Documentation/00-Overview)

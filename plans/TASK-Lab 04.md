# TASK-Lab 04 — Especificação

> **Status:** aprovada — implementada; build validado em `esp32` e `esp32c3` e execução validada no QEMU e em placa ESP32-D0WDQ6-V3 (2026-12-23).
> **Resumo:** pipeline com fila, ring buffer, mutex, semáforo de contagem e event group + `README.md`, build validado em `esp32` e `esp32c3` e execução validada no QEMU e em placa em 2026-12-23
> **Item do roteiro:** `plans/README.md` → Lab 04 — FreeRTOS na Prática (Multitarefa e IPC)
> **Alvo:** ESP32 genérico (`esp32`, ESP32-D0WD / DevKit WROOM-32), ESP-IDF v6.1
> **Branch:** `lab-04-freertos-ipc` (a partir da `dev`)
> **Pasta prevista:** `labs/lab_04_freertos_ipc/`

## 1. Objetivo didático

Construir um único pipeline de telemetria (com sensor e rede simulados) em que cada mecanismo de IPC resolve um problema real, em vez de cinco demos isoladas:

| Mecanismo | Problema que resolve no lab |
|---|---|
| `xTaskCreatePinnedToCore` | Separar "rede" (Core 0) de aplicação/UI (Core 1), com prioridades justificadas |
| `xQueue` | Passar amostras de tamanho fixo, **por cópia**, do sensor ao processamento |
| Mutex | Proteger estatísticas lidas e escritas por várias tasks (com herança de prioridade) |
| Semáforo de contagem | Limitar a taxa de envio: balde de fichas (*token bucket*) |
| Event Group | Sinalizar **estados** a várias tasks: largada (`START`) e enlace ativo (`LINK_UP`) |
| Ring Buffer | Passar quadros de tamanho variável entre núcleos, absorvendo a queda do enlace |

Ao final, o aluno deve saber escolher o mecanismo adequado, dimensionar buffers e decidir o que fazer quando eles enchem (*backpressure*).

## 2. Escopo

**Dentro do escopo:**

- Cinco tasks fixadas em núcleos, com período preciso via `xTaskDelayUntil()`.
- Política explícita para buffer cheio: descartar o item novo e contar o descarte.
- Partida segura: todas as tasks esperam `START`, liberado só depois que tudo foi criado. Se uma criação falhar, o que já existe é liberado.
- Relatório periódico com contadores, ocupação dos buffers e *high watermark* de stack.
- Experimentos guiados no README, alterando constantes de `board_config.h`.

**Fora do escopo:**

- ISRs, APIs `...FromISR`, `esp_timer` com callback e GPTimer (Lab 05).
- Wi-Fi/rede real; o enlace e o envio são simulados.
- Uso de CPU por task e componente de monitoramento reutilizável (Projeto 1.2).
- Queue sets, stream/message buffers, alocação estática e notificações como mecanismo do pipeline: apenas citados no README como alternativas.
- Criação ou alteração de componentes em `components/`, e LED ou outros periféricos.

## 3. Hardware e pinagem proposta

Somente 1× ESP32 DevKit V1 (30 pinos, ESP32-D0WD, flash de 4 MB) e 1× cabo USB. Nenhuma ligação externa.

| Pino físico | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação 5 V (via USB) | Não aplicar 5 V em GPIOs |
| 30 | 3V3 | — | Saída 3,3 V | Sem uso externo |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0: logs e monitor | Não reutilizar |
| 1 | EN | — | Reset | Pull-up na placa |
| — | BOOT | 0 | Só para gravação | Strapping, pull-up |

O README terá o diagrama ASCII da placa, como no Lab 02, e indicará os pinos de strapping (GPIO0, 2, 5, 12 e 15), todos livres neste lab.

## 4. Arquitetura proposta

```text
            CORE 1 (aplicação/UI)            |            CORE 0 (rede)
                                             |
 [sensor] --xQueue(amostra)--> [processa] --Ring Buffer(quadro)--> [net_tx] --> log "TX"
     |                             |         |                      ^     ^
     | descartes                   | stats   |              LINK_UP |     | ficha
     v                             v         |        (Event Group) |     | (semáforo)
     +------ stats (Mutex) <-------+         |                      |     |
                  |        ^-----------------|-- enviados -- [net_tx]     |
                  v                          |                      |     |
             [relatorio]                     |                    [link_sim]
```

### Tasks

| Task | Núcleo | Prio. | Stack (bytes) | Função |
|---|---|---|---|---|
| `sensor` | 1 | 6 | 3072 | A cada 50 ms gera uma amostra sintética e a envia à fila com timeout 0 |
| `processa` | 1 | 5 | 4096 | Bloqueia na fila; a cada 10 amostras calcula mín/méd/máx e publica um quadro de texto |
| `relatorio` | 1 | 2 | 4096 | A cada 5 s copia as estatísticas sob mutex e as registra **fora** da seção protegida |
| `net_tx` | 0 | 5 | 4096 | Retira o quadro, espera `LINK_UP`, consome uma ficha, "envia" e devolve o item |
| `link_sim` | 0 | 4 | 3072 | Repõe uma ficha a cada 250 ms e alterna o enlace: 20 s ativo, 8 s inativo |

- As stacks são valores iniciais, a conferir pelo watermark em placa.
- As prioridades ficam abaixo das tasks de Wi-Fi/lwIP do IDF, para o desenho continuar válido com rede real.
- `app_main` (Core 0, prioridade 1) cria os objetos e as tasks, libera `START` e retorna; o IDF apaga a `main_task`.

### Objetos de IPC

| Objeto | Dimensão | Justificativa |
|---|---|---|
| Fila de amostras | 16 itens (seq, instante em µs, valor) | 800 ms de folga a 20 amostras/s |
| Ring buffer `RINGBUF_TYPE_NOSPLIT` | 768 bytes | Cabe em torno de 10 quadros (cabeçalho de 8 bytes por item, tamanho alinhado a 4). A queda de 8 s gera 16 quadros, portanto **o transbordo é proposital** |
| Semáforo de contagem | máx. 3, inicial 3 | Rajada de até 3 quadros e, depois, 4 quadros/s |
| Mutex | 1 | Protege `lab_stats_t`; seções curtas, sem log nem espera |
| Event group | bits `START` e `LINK_UP` | Estados persistentes, lidos sem limpar os bits |

### Comportamento esperado

1. Enlace ativo: 2 quadros/s produzidos e enviados, com buffers quase vazios.
2. Enlace inativo: `net_tx` retém um quadro, o ring buffer enche e os quadros novos passam a ser descartados e contados.
3. Retorno do enlace: rajada de 3 quadros e escoamento a 4 quadros/s, até alcançar a produção. O salto no `seq` dos quadros evidencia os descartes.

### Tratamento de erros

- `pipeline_start()` retorna `esp_err_t` (`ESP_ERR_NO_MEM` se uma criação falhar) e desfaz o que criou; `app_main` registra o erro.
- Buffer cheio em runtime não é erro fatal: conta e segue, com log de aviso apenas na transição para "cheio" e rearme por histerese, para não inundar a serial.
- Nenhuma alocação dinâmica após a partida. Os quadros são formatados em buffer local com `snprintf`, com verificação de truncamento.

## 5. Arquivos previstos

```text
labs/lab_04_freertos_ipc/
├── CMakeLists.txt          # MINIMAL_BUILD, como no Lab 02
├── sdkconfig.defaults
├── README.md
└── main/
    ├── CMakeLists.txt      # PRIV_REQUIRES esp_ringbuf esp_timer
    ├── board_config.h      # núcleos, prioridades, stacks, períodos e tamanhos
    ├── app_main.c          # chama pipeline_start() e trata a falha
    ├── pipeline.h          # tipos, contexto compartilhado e protótipos
    ├── pipeline.c          # cria/libera objetos de IPC e tasks; acesso às estatísticas
    ├── tasks_app.c         # sensor, processa, relatorio (Core 1)
    └── tasks_net.c         # net_tx, link_sim (Core 0)
```

- Um `TAG` por módulo.
- `board_config.h` define os dois núcleos como 0 quando `CONFIG_FREERTOS_UNICORE` estiver ativo, para compilar em chips de um núcleo.
- Sem `partitions.csv` (tabela padrão) e sem `idf_component.yml` (nenhuma dependência do Registry). O `dependencies.lock` será versionado se o build o gerar.

## 6. Configuração e build

`sdkconfig.defaults` previsto:

```ini
CONFIG_IDF_TARGET="esp32"
CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y
CONFIG_ESPTOOLPY_FLASHMODE_DIO=y
CONFIG_ESPTOOLPY_FLASHFREQ_40M=y
CONFIG_LOG_DEFAULT_LEVEL_INFO=y
# Tick de 10 ms (padrao do IDF, fixado): todos os periodos do lab sao multiplos dele
CONFIG_FREERTOS_HZ=100
# Deteccao de estouro de stack por canario (padrao do IDF, fixado)
CONFIG_FREERTOS_CHECK_STACKOVERFLOW_CANARY=y
# Task watchdog vigiando a IDLE dos dois nucleos (padrao do IDF, fixado)
CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0=y
CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1=y
```

Build:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/lab_04_freertos_ipc set-target esp32 && idf.py -C labs/lab_04_freertos_ipc build
```

## 7. Plano de validação

1. Build limpo para `esp32`, sem warnings; tamanho do binário registrado no README.
2. Build para `esp32c3` em diretório temporário, sem versionar nada, para comprovar o caminho de um núcleo.
3. Revisão do código: toda espera tem saída ou é intencional, todo item do ring buffer é devolvido e nenhum log ocorre com o mutex tomado.
4. Execução no QEMU (acrescentada na implementação): as três fases, os experimentos do README e a falha de criação de uma task.
5. Com placa (feito pelo usuário; se não ocorrer, o README informará que só o build foi validado): conferir as três fases da seção 4, os watermarks e a ausência de disparos do watchdog.
6. Conferir o README contra o código e atualizar o checkbox e o "Progresso" em `plans/README.md`.

## 8. Estrutura prevista do `README.md`

1. Objetivo e tabela "qual mecanismo usar quando", incluindo notificações e stream buffers como alternativas.
2. Hardware e esquema de pinagem.
3. Arquitetura: diagrama, tasks, núcleos e prioridades.
4. Cada mecanismo explicado com o trecho de código correspondente.
5. Build, flash e monitor.
6. Uso de memória: stacks, buffers e tamanho do binário.
7. `sdkconfig.defaults` e `menuconfig`.
8. Saída esperada nas três fases, identificada como ilustrativa se não houver teste em placa.
9. Experimentos: atrasar `processa` até encher a fila, aumentar o ring buffer até eliminar os descartes e mudar a reposição de fichas.
10. Armadilhas de produção: stack em **bytes** no IDF (não em words), mutex × semáforo binário, inversão de prioridade, deadlock, `pdMS_TO_TICKS` arredondando para 0, *starvation* da IDLE e watchdog, esquecer `vRingbufferReturnItem()`, FPU fixando a task ao núcleo e afinidade excessiva.
11. Portabilidade: C3 e C6 (um núcleo para a aplicação), S3 e P4 (dois núcleos).
12. Referências: FreeRTOS (IDF), FreeRTOS Additions, Task Watchdog e exemplo `basic_freertos_smp_usage`.

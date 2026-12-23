# TASK-Projeto 1.2 — Especificação

> **Status:** aprovada — implementada; build, testes no host e execução em placa `esp32` validados (2026-12-23)
> **Resumo:** componente `sys_monitor` (heap, folga de stack e uso de CPU por task e núcleo) + projeto de demonstração com cargas conhecidas + `README.md`; 9 testes no host, builds de variação e medições em placa em 2026-12-23
> **Item do roteiro:** `plans/README.md` → Projeto 1.2 — Monitor de Saúde do Sistema (Componente Reutilizável)
> **Alvo:** ESP32 genérico (`esp32`, ESP32-D0WD / DevKit WROOM-32), ESP-IDF v6.1
> **Branches (a partir da `dev`):** `proj-1-2-monitor-saude` (spec e projeto) e `proj-1-2-sys-monitor` (componente, em PR próprio — ver seção 9)
> **Pastas previstas:** `components/sys_monitor/` e `projects/proj_1_2_monitor_saude/`

## 1. Objetivo

Criar o componente `sys_monitor`, que qualquer lab ou projeto pode ligar com uma chamada para acompanhar a saúde do firmware:

- **Heap:** livre, mínimo histórico e maior bloco contíguo.
- **Stack:** menor folga já registrada (*high watermark*) de cada task.
- **CPU:** uso aproximado de cada task e de cada núcleo na última janela.

Um projeto de demonstração usa o componente e cria cargas conhecidas, para que cada número do relatório possa ser conferido com uma causa.

O projeto reúne o Lab 01 (heap), o Lab 02 (componente com `Kconfig` e lógica testável no PC) e o Lab 04 (tasks, núcleos e prioridades). Acrescenta três assuntos: estatísticas de execução do FreeRTOS, cálculo por diferença entre duas coletas e o custo de observar o próprio sistema.

## 2. Escopo

**Dentro do escopo:**

- Componente `sys_monitor` com task própria de baixa prioridade, `Kconfig` e API para iniciar, parar e ler o último resumo.
- Relatório periódico por `ESP_LOG` e avisos (`ESP_LOGW`) quando o heap ou a folga de stack ficam abaixo de limites configuráveis.
- Tasks criadas ou encerradas entre duas coletas.
- Medição do custo da própria coleta.
- Projeto de demonstração com cargas de CPU, stack, heap e uma task de vida curta.
- Testes de unidade no host (target `linux`) do cálculo de CPU.

**Fora do escopo:**

- Correção automática (reiniciar ou apagar tasks), *task watchdog* e *core dump*: Lab 20 e Projeto 6.2.
- Envio por rede e gravação em flash: módulos 3 e 4. A função de leitura do resumo é o ponto de integração para eles.
- Rastreamento de vazamento por origem (*heap tracing*) e SystemView: só citados no README.
- Uso de CPU por ISR e stack das ISRs (limitações na seção 4).
- Mudanças em `led_driver`, `heartbeat` ou labs concluídos.

## 3. Hardware e pinagem proposta

- 1× ESP32 DevKit V1 de 30 pinos (4 MB de flash) e 1× cabo USB. **Nenhuma ligação externa**: o projeto usa só a UART0, pelo USB.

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

## 4. Arquitetura proposta

```text
projects/proj_1_2_monitor_saude            components/sys_monitor
  Core 1: carga_cpu, carga_stack             task "sys_monitor" (prio 1, qualquer nucleo)
  Core 0: carga_heap, efemera                  a cada periodo:
  app_main: sys_monitor_start() ───────────>   1. coleta (FreeRTOS + heap)
            cria as cargas e retorna           2. calculo (funcao pura, testada no PC)
                                               3. relatorio e avisos (ESP_LOG)
  qualquer task: sys_monitor_get_summary() <── 4. resumo protegido por mutex
```

### API do componente

| Função | Papel |
|---|---|
| `sys_monitor_start(const sys_monitor_config_t *)` | Aloca os buffers e cria a task. `ESP_ERR_INVALID_STATE` se já estiver ativo |
| `sys_monitor_stop(void)` | Pede o término, espera a task sair e libera tudo. Não pode ser chamada pela própria task do monitor |
| `sys_monitor_get_summary(sys_monitor_summary_t *)` | Copia o último resumo: heap, carga por núcleo, task com menor folga de stack e custo da coleta. `ESP_ERR_INVALID_STATE` antes da primeira janela completa |

- `SYS_MONITOR_DEFAULT_CONFIG()` preenche a configuração a partir do `Kconfig`, como nos componentes existentes.
- **Sem handle**, ao contrário de `led_driver` e `heartbeat`: o monitor observa o sistema inteiro, e uma segunda instância só duplicaria o custo.
- `start` e `stop` são chamadas por uma única task de controle; `get_summary` pode ser chamada por qualquer task.
- A memória é alocada só em `start`. Assim o monitor não altera, a cada relatório, o heap que está medindo.

### Tasks

| Task | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| `sys_monitor` | qualquer | 1 | 3072 | Coleta, calcula e registra |
| `carga_cpu` | 1 | 3 | 2048 | Ocupa a CPU por 30 ms a cada 100 ms: cerca de 30 % do Core 1 |
| `carga_stack` | 1 | 2 | 4096 | Consome stack em degraus: a folga cai e **não volta** |
| `carga_heap` | 0 | 2 | 3072 | Retém blocos aos poucos e depois libera: o livre volta, o mínimo histórico não |
| `efemera` | 0 | 2 | 2048 | Criada por `carga_heap` a cada ciclo e encerra sozinha: aparece como nova ou encerrada |

- `app_main` retorna depois de criar as tasks, portanto a `main` também aparece como encerrada no início.
- Os tamanhos de stack são ponto de partida; serão ajustados pela folga medida pelo próprio monitor, se houver teste em placa.
- Com prioridade 1, o monitor atrasa se os dois núcleos ficarem saturados. O percentual continua válido porque a janela é o tempo **medido**, não o período nominal.

### Coleta e cálculo

- **Fonte:** `uxTaskGetSystemState()`, que devolve todas as tasks e o relógio de uma só vez. Não usa `vTaskList()` nem `vTaskGetRunTimeStats()`, que só formatam texto e mostram a média desde o boot.
- **CPU por task:** diferença do contador da task ÷ duração da janela. **100 % equivale a um núcleo.**
- **Carga do núcleo:** 100 % − uso da task `IDLE` daquele núcleo.
- **Identificação:** pelo número único da task (`xTaskNumber`), pois o handle pode ser reutilizado após um `vTaskDelete()`.
- **Primeira coleta:** serve só de base; o primeiro relatório sai após uma janela completa.
- **Limite de tasks:** se houver mais tasks que `SYS_MONITOR_MAX_TASKS`, a função do FreeRTOS não devolve nenhuma. O monitor avisa quantas existem, informa só o heap e refaz a base na coleta seguinte.
- **Heap:** `heap_caps_get_info()` com `MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT`.

### Limitações que o README explicará

- **Contador atrasado:** o FreeRTOS só atualiza o contador quando a task **sai** da CPU. Uma task que ocupa o outro núcleo sem pausa pode aparecer com menos uso numa janela e mais na seguinte, até acima de 100 %. A carga do núcleo não sofre isso de forma relevante, porque vem da `IDLE`. O valor é mostrado sem correção.
- **ISRs:** seu tempo é somado à task interrompida.
- **Custo da coleta:** no ESP32 de dois núcleos, `uxTaskGetSystemState()` percorre as tasks e varre a parte livre de cada stack dentro de uma **seção crítica**. Isso atrasa interrupções no núcleo que coleta; quanto maior a folga das stacks, maior o atraso. O relatório mostra a duração da coleta, e o período mínimo é de 1 s.
- **Custo do log:** a 115200 baud, um relatório de cerca de 1 kB leva perto de 90 ms na UART, ou cerca de 2 % de um núcleo com período de 5 s (estimativa). Esse tempo aparece na linha do próprio `sys_monitor`.
- **Stack:** o FreeRTOS informa a folga mínima, não o tamanho total. Por isso o aviso usa bytes, não percentual. No ESP-IDF o valor já vem em bytes.
- **Estado da task:** só a task do núcleo que coleta aparece como em execução; por isso o relatório não mostra estado.
- **Nome da task:** é um ponteiro para dentro da própria task. O monitor copia os nomes logo após a coleta, mas uma task apagada nesse intervalo pode sair com nome incorreto.
- **Mínimo de heap:** é a soma dos mínimos de cada região, que podem ter ocorrido em momentos diferentes.

### Formato do relatório (ilustrativo, não medido)

```text
I SYS_MONITOR: janela 5000 ms | coleta NNN us | tasks NN
I SYS_MONITOR: heap livre NNNNNN | minimo NNNNNN | maior bloco NNNNNN
I SYS_MONITOR: carga Core 0: N.N % | Core 1: NN.N %
I SYS_MONITOR: task             nucleo prio  cpu %  folga stack
I SYS_MONITOR: carga_cpu             1    3   NN.N         NNNN
I SYS_MONITOR: efemera (nova)        0    2     --         NNNN
W SYS_MONITOR: stack de carga_stack com folga de NNN bytes (limite 512)
```

O aviso de stack sai uma vez por task, já que a folga nunca aumenta. O aviso de heap é rearmado quando o valor volta a ficar acima do limite.

## 5. Arquivos previstos

```text
components/sys_monitor/
├── CMakeLists.txt              # no target linux compila so sys_monitor_calc.c
├── Kconfig                     # menu "System Monitor"
├── idf_component.yml           # versao 0.1.0, idf >= 6.1
├── include/sys_monitor.h       # API publica
├── include/sys_monitor_calc.h  # tipos e funcoes puras
├── sys_monitor.c               # task, coleta, relatorio e avisos
├── sys_monitor_calc.c          # diferenca entre coletas, sem FreeRTOS
└── test_apps/host/             # testes Unity, como em heartbeat

projects/proj_1_2_monitor_saude/
├── CMakeLists.txt              # EXTRA_COMPONENT_DIRS -> ../../components; MINIMAL_BUILD
├── sdkconfig.defaults
├── dependencies.lock           # gerado pelo build e versionado
├── README.md
└── main/
    ├── CMakeLists.txt          # PRIV_REQUIRES sys_monitor esp_timer
    ├── Kconfig.projbuild       # menu "Projeto 1.2"
    ├── board_config.h          # nucleos, prioridades, stacks e periodos das cargas
    ├── app_main.c
    └── cargas.c / .h
```

Não há `partitions.csv` (tabela padrão) nem `idf_component.yml` em `main/` (nada vem do Registry).

## 6. Configuração

`sdkconfig.defaults` do projeto: alvo `esp32`, flash de 4 MB, DIO, 40 MHz e nível de log INFO, como nos labs, mais:

```ini
# Contadores de tempo por task; ativa tambem uxTaskGetSystemState()
CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS=y
# Relogio de 1 MHz comum aos dois nucleos (padrao do IDF, fixado)
CONFIG_FREERTOS_RUN_TIME_STATS_USING_ESP_TIMER=y
# Com 32 bits o contador estoura a cada ~71 min
CONFIG_FREERTOS_RUN_TIME_COUNTER_TYPE_U64=y
# Inclui o nucleo de cada task na coleta
CONFIG_FREERTOS_VTASKLIST_INCLUDE_COREID=y
```

Menu "System Monitor" (componente):

| Opção | Padrão | Faixa | Função |
|---|---|---|---|
| `SYS_MONITOR_PERIOD_MS` | 5000 | 1000–3600000 | Intervalo entre relatórios |
| `SYS_MONITOR_MAX_TASKS` | 24 | 8–64 | Capacidade dos buffers |
| `SYS_MONITOR_TASK_PRIORITY` | 1 | 1–5 | Prioridade da task |
| `SYS_MONITOR_TASK_STACK` | 3072 | 2048–8192 | Stack da task, em bytes |
| `SYS_MONITOR_STACK_WARN_BYTES` | 512 | 0–4096 | Aviso de folga de stack (0 desliga) |
| `SYS_MONITOR_HEAP_WARN_BYTES` | 20480 | 0–262144 | Aviso de heap livre (0 desliga) |
| `SYS_MONITOR_CPU_USAGE` | y | — | Uso de CPU; só disponível com as três primeiras opções do FreeRTOS acima |

- O componente **não liga** as opções do FreeRTOS por conta própria (`select`), porque elas têm custo em toda troca de contexto. Sem as estatísticas de execução, ele informa só heap e stack. Sem `CONFIG_FREERTOS_USE_TRACE_FACILITY`, o build falha com uma mensagem que indica a opção.
- Menu "Projeto 1.2": `PROJ12_CARGAS` (padrão `y`) liga as cargas. Desligada, mostra o sistema em repouso, para comparação.

## 7. Plano de validação

1. **Testes no host** (Docker `espressif/idf:v6.1`, como no Lab 02): uso normal, dois núcleos, task nova, task encerrada, handle reutilizado com outro número, ordem diferente entre coletas, janela zero, contador atrasado (acima de 100 %) e valores acima de 32 bits.
2. **Build em `esp32`** sem warnings, a partir de `build/` e `sdkconfig` limpos.
3. **Builds de variação**, sem versionar a mudança: sem estatísticas de execução, com `PROJ12_CARGAS=n` e com `CONFIG_FREERTOS_UNICORE=y`.
4. **Regressão:** recompilar os Labs 02 e 05, que usam `components/`.
5. Registrar `idf.py size` no README, com e sem o monitor.
6. **Placa, se disponível** e livre (combinar com o Projeto 1.1, que está em andamento). Critérios:
   - `carga_cpu` perto de 30 %;
   - folga de `carga_stack` caindo em degraus, até gerar o aviso;
   - heap livre volta ao patamar inicial e o mínimo histórico não;
   - `efemera` aparece como nova ou encerrada;
   - soma das tasks de cada núcleo, com a `IDLE`, perto de 100 %, descontadas as tasks novas, encerradas ou sem núcleo fixo;
   - `sys_monitor_stop()` seguido de `sys_monitor_start()` não perde heap (teste temporário).

O build é o critério exigido pelo fluxo. Resultados não medidos não serão apresentados como medidos.

## 8. Estrutura prevista do `README.md`

1. Objetivo.
2. Hardware e esquema de pinagem.
3. Estrutura de arquivos.
4. Como usar o `sys_monitor` em outro projeto: `EXTRA_COMPONENT_DIRS`, `PRIV_REQUIRES`, `sdkconfig.defaults` e chamada.
5. Como funciona: coleta, diferença entre janelas e carga por núcleo.
6. Como ler o relatório: o que cada carga provoca, heap livre × mínimo × maior bloco (fragmentação) e como dimensionar stacks.
7. Build, flash e monitor; testes no host.
8. Tarefas, núcleos e uso de memória.
9. `sdkconfig.defaults` e `menuconfig`.
10. Resultado esperado e experimentos.
11. Armadilhas de produção: as limitações da seção 4, período curto demais e estatísticas ligadas sem necessidade.
12. Notas para ESP32-C3/C6/S3/P4: um ou dois núcleos, console por USB Serial/JTAG e PSRAM no heap.
13. Referências: IDF v6.1 (FreeRTOS, Heap Memory Allocation, uso de RAM e desempenho) e exemplo `system/freertos/real_time_stats`.

## 9. Conclusão da tarefa

O `AGENTS.md` pede que mudanças em `components/` entrem na `dev` antes dos projetos que dependem delas. Após a aprovação, serão dois PRs para `dev`:

1. **Componente:** branch `proj-1-2-sys-monitor`, com `components/sys_monitor/`, seus testes e o `dependencies.lock` dos Labs 02 e 05 (o novo componente altera o `manifest_hash`; atualização autorizada pelo usuário). Commit `feat(sys-monitor): ...`.
2. **Projeto:** depois do merge do primeiro, atualizar `proj-1-2-monitor-saude` com `origin/dev`, concluir o projeto, marcar só o checkbox do Projeto 1.2 em `plans/README.md` e preencher "Status" e "Resumo" nesta spec. Commit `feat(proj-1.2): ...`.

O projeto será desenvolvido junto com o componente, para validar a API antes de abrir o primeiro PR.

# TASK-Lab 05 — Especificação

> **Status:** aprovada — implementada; build, timers, autoteste, botão e LED validados em placa `esp32` (2026-12-23)
> **Resumo:** ISRs de GPIO em IRAM + fila, GPTimer × `esp_timer` com medição de intervalo e latência + `README.md`, build, medições, botão e LED validados em placa `esp32` em 2026-12-23
> **Item do roteiro:** `plans/README.md` → Lab 05 — Interrupções (GPIO ISR) e Timers
> **Alvo:** ESP32 genérico (`esp32`, ESP32-D0WD / DevKit WROOM-32), ESP-IDF v6.1
> **Pasta prevista:** `labs/lab_05_interrupcoes_timers/`
> **Branch:** `lab-05-interrupcoes-timers`

## 1. Objetivo didático

Mostrar o padrão "ISR curta, trabalho na task" e quando usar cada timer do ESP-IDF:

- Escrever uma ISR de GPIO em `IRAM_ATTR` que só registra o instante e despacha para uma task via fila.
- Usar as APIs `...FromISR` e entender `portYIELD_FROM_ISR()` (GPIO) e o retorno `bool` do callback do GPTimer.
- Comparar **`esp_timer`** (callback na task `esp_timer`) com **GPTimer** (callback dentro da ISR), medindo o intervalo real entre disparos.
- Medir a latência borda → ISR e ISR → task.
- Entender em qual núcleo a interrupção roda: no caso do GPTimer e do serviço de ISR do GPIO, o núcleo que fez a instalação.
- Entender o que torna uma ISR segura com a cache da flash desabilitada (`IRAM_ATTR`, dados em DRAM, `ESP_INTR_FLAG_IRAM`, `CONFIG_GPTIMER_ISR_CACHE_SAFE`).

## 2. Escopo

**Dentro do escopo:**

- **Botão** (BOOT/GPIO0 por padrão) com ISR na borda de descida → fila → task, que pisca o LED.
- **Autoteste sem fiação:** um GPIO configurado como `GPIO_MODE_INPUT_OUTPUT` gera a borda que dispara a sua própria ISR, para medir latência sem jumper nem instrumentos.
- **GPTimer** periódico (contador de 1 MHz, alarme com *auto-reload* a cada 1 ms), com callback em IRAM que acumula estatísticas e acorda uma task por notificação direta.
- **`esp_timer`** periódico de 1 ms (para a comparação) e *one-shot* (para apagar o LED).
- Relatório a cada 5 s com intervalo mínimo/médio/máximo dos dois timers, latências e eventos perdidos.
- Opção de `menuconfig` que simula um callback lento de `esp_timer`, para ver o atraso que ele causa nos demais callbacks.

**Fora do escopo:**

- *Debounce* completo (Lab 06). Aqui há só um bloqueio por tempo na task; repiques ao **soltar** o botão após um toque longo ainda podem gerar evento falso, e o README explica isso.
- Medição entre dois pinos externos, média e desvio padrão de tempos (Projeto 1.1).
- Demais mecanismos de IPC (Lab 04), PCNT/RMT/captura por hardware (Lab 10), *light sleep* e despertar por GPIO.
- Interrupções de nível alto (4+, em assembly) e `ESP_TIMER_ISR`: citados no README, sem código.
- Novos componentes em `components/`. O `led_driver` existente é reutilizado **sem alterações**.

## 3. Hardware e pinagem proposta

- 1× ESP32 DevKit V1 de 30 pinos (4 MB de flash) e 1× cabo USB. **Nenhuma ligação externa é obrigatória.**
- Opcional: botão externo entre GPIO27 e GND, selecionado no `menuconfig`.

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
| — | BOOT | 0 | Botão (padrão) | Strapping: pressionado durante o reset, entra em modo download; pull-up interno habilitado |
| 10 | D27 | 27 | Botão externo opcional para GND | Não é strapping; pull-up interno habilitado |
| 22 | D18 | 18 | Autoteste de latência (saída + entrada) | Não ligar nada: o firmware aciona o pino |
| 27 | D2 | 2 | LED onboard via `led_driver` | Strapping |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (logs) | — |
| 14 / 29 | GND | — | Referência comum | — |
| 15 / 30 | VIN / 3V3 | — | Alimentação 5 V / saída 3,3 V | GPIOs aceitam apenas 3,3 V |

O README também avisa que GPIO34–39 são só entrada e não têm pull-up interno, e que GPIO6–11 são da flash.

## 4. Arquitetura proposta

```text
Core 1
  GPTimer (1 ms) ─ISR─> estatistica do intervalo
                   └─ a cada 100 alarmes: notificacao ─> task "gerador" ─> borda no GPIO18
                                                                               │
  GPIO18 (autoteste) ─ISR─┐                                                    │
          ^───────────────┼────────────────────────────────────────────────────┘
  GPIO0  (botao) ────ISR──┴─> fila de eventos ─> task "eventos" ─> LED + latencias
                                    ^
Core 0                              │ evento "apagar LED"
  task esp_timer: one-shot 200 ms ──┘
                  periodico 1 ms ──> estatistica do intervalo
                  carga simulada (opcional, desligada por padrao)
  main_task: relatorio a cada 5 s
```

| Contexto | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| ISR do GPIO (serviço compartilhado) | 1 | nível baixo/médio | stack de ISR | Marca o instante e envia à fila |
| ISR do GPTimer | 1 | nível baixo/médio | stack de ISR | Acumula o intervalo e notifica `gerador` |
| `eventos` | 1 | 10 | 3072 | Inicializa as interrupções do Core 1; consome a fila; controla o LED |
| `gerador` | 1 | 5 | 2048 | Gera a borda do autoteste |
| `esp_timer` (do IDF) | 0 | 22 | 3584 (padrão) | Callbacks do `esp_timer` |
| `main_task` | 0 | 1 | padrão | Cria fila, tasks e timers; imprime o relatório |

Decisões:

- **Núcleo das ISRs:** `gpio_install_isr_service()` e `gptimer_register_event_callbacks()` são chamadas pela task `eventos`, fixada no Core 1. Chamá-las de `app_main` colocaria as ISRs no Core 0.
- **Evento da fila:** struct pequena copiada por valor (`tipo`, instante em µs e contagem de ciclos). Fila com 16 posições; se estiver cheia, a ISR incrementa um contador de perdidos e nunca bloqueia.
- **Latência:** medida com `esp_cpu_get_cycle_count()`, que é por núcleo; por isso `gerador`, ISR e `eventos` ficam todos no Core 1. `eventos` tem prioridade maior que `gerador`, então a troca de contexto ocorre na saída da ISR.
- **Intervalo dos timers:** `esp_timer_get_time()` nos dois callbacks, com resolução de 1 µs.
- **Estatísticas:** mínimo, máximo, soma e contagem protegidos por `portMUX_TYPE` (`portENTER_CRITICAL_ISR` nas ISRs). O relatório copia e zera dentro da seção crítica e só depois calcula e imprime.
- **LED:** só a task `eventos` usa o handle, porque `led_driver` não é thread-safe. O *one-shot* envia um evento em vez de acessar o LED.
- **Erros:** falha na inicialização é registrada e propagada (`ESP_ERROR_CHECK` só no que é indispensável); em runtime o erro é tratado e registrado fora da ISR.
- **ISRs:** sem log, alocação, ponto flutuante ou chamada a função em flash.

## 5. Arquivos previstos

```text
labs/lab_05_interrupcoes_timers/
├── CMakeLists.txt          # EXTRA_COMPONENT_DIRS -> ../../components; MINIMAL_BUILD
├── sdkconfig.defaults
├── dependencies.lock       # gerado pelo build e versionado
├── README.md
└── main/
    ├── CMakeLists.txt      # PRIV_REQUIRES esp_driver_gpio esp_driver_gptimer esp_timer led_driver
    ├── Kconfig.projbuild   # menu "Lab 05"
    ├── board_config.h      # pinos, prioridades, stacks, nucleos e periodos
    ├── app_main.c          # criacao dos recursos e relatorio
    ├── eventos.c / .h      # ISR de GPIO, fila, tasks "eventos" e "gerador"
    ├── timers.c / .h       # GPTimer e esp_timer
    └── estatistica.c / .h  # acumulador min/med/max protegido por spinlock
```

Não há `partitions.csv` (tabela padrão) nem `idf_component.yml` em `main/` (nenhuma dependência do Registry; `led_driver` vem de `components/`).

## 6. Configuração

`sdkconfig.defaults`:

```ini
CONFIG_IDF_TARGET="esp32"
CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y
CONFIG_ESPTOOLPY_FLASHMODE_DIO=y
CONFIG_ESPTOOLPY_FLASHFREQ_40M=y
CONFIG_LOG_DEFAULT_LEVEL_INFO=y
CONFIG_LOG_MAXIMUM_LEVEL_VERBOSE=y
# ISR do GPTimer continua rodando com a cache da flash desabilitada
CONFIG_GPTIMER_ISR_CACHE_SAFE=y
```

O serviço de GPIO usa `ESP_INTR_FLAG_IRAM`. `CONFIG_GPIO_CTRL_FUNC_IN_IRAM` não é necessário, pois as ISRs não chamam funções do driver de GPIO.

Menu "Lab 05" (`Kconfig.projbuild`):

| Opção | Padrão | Faixa | Função |
|---|---|---|---|
| `LAB05_BOTAO_GPIO` | 0 | 0–`SOC_GPIO_IN_RANGE_MAX` | GPIO do botão (ativo baixo) |
| `LAB05_AUTOTESTE_GPIO` | 18 | 0–`SOC_GPIO_OUT_RANGE_MAX` | GPIO do autoteste |
| `LAB05_BLOQUEIO_MS` | 50 | 0–500 | Tempo em que novas bordas do botão são ignoradas |
| `LAB05_CARGA_ESP_TIMER` | n | — | Callback de `esp_timer` que ocupa a CPU por 3 ms a cada 100 ms |

`_Static_assert` impede usar o mesmo GPIO para botão, autoteste e LED.

## 7. Plano de validação

1. `rm -rf build sdkconfig`, `idf.py set-target esp32` e `idf.py build` sem warnings.
2. Segundo build com `LAB05_CARGA_ESP_TIMER=y`, sem versionar a mudança, para garantir que a opção compila.
3. Conferir no `.map`/ELF que as ISRs e os callbacks próprios ficaram em IRAM.
4. Registrar no README o tamanho do binário e o uso de IRAM/DRAM (`idf.py size`).
5. **Com placa, se houver:** relatório a cada 5 s; LED pisca a cada toque no BOOT; nenhum evento perdido; com a carga ligada, o intervalo máximo do `esp_timer` sobe para cerca de 3 ms e o do GPTimer quase não muda.

O build é o critério exigido pelo fluxo. Sem teste em placa, o README dirá isso, e a saída do monitor aparecerá como **ilustrativa**, sem apresentar números como medidos.

## 8. Estrutura prevista do `README.md`

1. Objetivo.
2. Hardware e esquema de pinagem (diagrama, tabela, strapping e pull-ups).
3. Estrutura de arquivos.
4. Como funciona: caminho ISR → fila → task, notificação direta, `portYIELD_FROM_ISR`, IRAM/DRAM.
5. `esp_timer` × GPTimer × timer de software do FreeRTOS: tabela de quando usar cada um.
6. Build, flash e monitor.
7. Tarefas, núcleos e uso de memória.
8. `sdkconfig.defaults` e `menuconfig`.
9. Resultado esperado e experimentos (ligar a carga, trocar o botão, aumentar o bloqueio).
10. Armadilhas de produção: log ou bloqueio em ISR, dados `const` em flash, fila cheia, callback lento de `esp_timer`, variável de 64 bits lida sem proteção, ISR no núcleo errado, repique do botão, GPIO0 no reset.
11. Notas para ESP32-C3/C6/S3/P4: núcleos, quantidade de GPTimers, base do `esp_timer` (SYSTIMER em vez de LAC), pino do botão BOOT e strapping.
12. Referências: documentação do IDF v6.1 (GPIO, GPTimer, ESP Timer, alocação de interrupções, tipos de memória, FreeRTOS) e exemplos `gptimer`, `esp_timer` e `generic_gpio`.

## 9. Conclusão da tarefa

Após a aprovação: implementar, validar o build, marcar o Lab 05 em `plans/README.md` (checkbox e "Progresso"), fazer commit `feat(lab-05): ...` e abrir PR para `dev`. O Lab 04 está em outra branch; um conflito em "Progresso" é resolvido mantendo as duas linhas.

# Projeto 1.1 — Cronômetro de Bancada com Eventos e Estatística

## Objetivo

Medir, em µs, o tempo entre dois eventos elétricos externos (**início** e **fim**) e calcular média, desvio padrão, mínimo e máximo. Exemplos: tempo entre duas barreiras ópticas, atraso de um relé, tempo entre dois botões.

O projeto combina o que os labs do Módulo 1 mostraram:

- lógica pura em componente próprio, testada no PC (Lab 02);
- fila entre produtor e consumidor (Lab 04);
- ISR curta em IRAM, `esp_timer` como relógio e GPTimer como gerador (Lab 05).

## Hardware e esquema de pinagem

- 1× ESP32 DevKit V1 de 30 pinos (ESP32-D0WD, 4 MB de flash) e 1× cabo USB.
- Para medir: 2 botões, ou 2 sensores com saída em coletor/dreno aberto.
- Para o autoteste: só a placa.

O USB fica para baixo e a antena para cima. Confira os rótulos da sua placa, pois o layout varia.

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
 INICIO   D25    8 |                      | 23  D5  (GPIO5 / strapping)
 FIM      D26    9 |                      | 24  TX2 (GPIO17)
          D27   10 |                      | 25  RX2 (GPIO16)
          D14   11 |                      | 26  D4  (GPIO4)
          D12   12 |                      | 27  D2  (GPIO2 / strapping)
          D13   13 |                      | 28  D15 (GPIO15 / strapping)
 comum    GND   14 |                      | 29  GND
          VIN   15 |                      | 30  3V3
                   +----------------------+

 D25 ──[ botao/sensor INICIO ]── GND        D26 ──[ botao/sensor FIM ]── GND
```

| Pino físico | Símbolo | GPIO | Uso | Observações |
|---|---|---|---|---|
| 8 | D25 | 25 | Início (ativo baixo) | Pull-up interno habilitado; não é strapping |
| 9 | D26 | 26 | Fim (ativo baixo) | Pull-up interno habilitado; não é strapping |
| 14 / 29 | GND | — | Referência comum com os sensores | Obrigatória com fonte externa |
| 15 | VIN | — | Alimentação 5 V | Entrada do regulador |
| 30 | 3V3 | — | Pull-up externo opcional | — |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (logs) | — |

- Entradas de no máximo **3,3 V**. Sensor de 5 V só com coletor aberto ou conversor de nível.
- Com fios longos ou ambiente ruidoso, acrescente 10 kΩ de cada entrada para 3V3: o pull-up interno é fraco.
- Strapping no ESP32: GPIO0, 2, 5, 12 e 15. GPIO6–11 são da flash. GPIO34–39 são só entrada, sem pull-up interno.
- **Antes do autoteste, desconecte sensores com saída *push-pull*.** Botões e coletor aberto podem ficar: os pinos operam em dreno aberto e o ESP32 só puxa para GND.

## Estrutura de arquivos

```text
projects/proj_1_1_cronometro_bancada/
├── CMakeLists.txt
├── sdkconfig.defaults
├── dependencies.lock
├── README.md
├── components/medicao/         # logica pura, sem hardware nem FreeRTOS
│   ├── CMakeLists.txt
│   ├── idf_component.yml
│   ├── include/                # pareamento.h, estatistica.h
│   ├── pareamento.c            # maquina de estados inicio -> fim
│   ├── estatistica.c           # media e desvio incrementais
│   └── test_apps/host/         # testes Unity no target linux
└── main/
    ├── CMakeLists.txt
    ├── Kconfig.projbuild       # menu "Cronometro de Bancada"
    ├── board_config.h
    ├── app_main.c
    ├── cronometro.c / .h       # ISRs, fila, task e relatorio
    └── autoteste.c / .h        # gerador de bordas com GPTimer
```

## Como funciona

```text
Core 1
  GPIO25 (inicio) ─ISR─┐
                       ├─> fila de bordas ─> task "cronometro" ─> pareamento
  GPIO26 (fim) ────ISR─┘                                          ─> estatistica
     ^                                                            ─> ESP_LOG
     └── GPTimer ─ISR─ par de bordas (so no autoteste)
```

1. A ISR lê `esp_timer_get_time()` **antes de qualquer outra coisa** e envia a borda à fila.
2. A task pareia as bordas, atualiza a estatística e escreve o log.

A mesma ISR atende os dois pinos; o argumento do handler diz qual borda ocorreu.

### Pareamento

| Estado | Borda | Ação |
|---|---|---|
| Parado | Início | Começa a medir, salvo durante o rearme |
| Parado | Fim | Ignora (`fim_sem_inicio`) |
| Medindo | Início | Ignora (`repique`): vale a primeira borda |
| Medindo | Fim | Conclui a medida e inicia o rearme |
| Medindo | Nenhuma até o limite | Cancela (`expiradas`) |

A lógica fica na task, e não na ISR. Assim a ISR continua mínima e as regras são testadas no PC.

**Borda perdida invalida o par.** Se a fila encher, a ISR conta a perda. A task então descarta a medida em andamento **e o que restou na fila**, porque o que sobrou poderia formar um par errado com valor plausível.

### Média e desvio padrão

O algoritmo de Welford atualiza média e desvio a cada amostra, sem guardar as anteriores e sem somar quadrados enormes, que perderiam precisão. O desvio é o **amostral** (n − 1); com uma só medida, o log mostra `--`.

### Autoteste

O alarme do GPTimer avança uma sequência: baixa o início, baixa o fim, solta os dois e espera até completar 500 ms. O intervalo de referência é exatamente um período do alarme.

GPTimer e `esp_timer` usam o **mesmo cristal**. Por isso o autoteste verifica a cadeia de medição, mas não a exatidão absoluta do cristal.

## Exatidão e limites

- **Resolução:** 1 µs.
- **Latência:** início e fim passam pelo mesmo caminho, e o atraso das ISRs se cancela na diferença. Sobra a **variação** desse atraso.
- **Intervalos muito curtos:** a ISR do fim espera a do início terminar. O menor intervalo testado foi 100 µs; abaixo disso, o comportamento não foi verificado.
- **Bordas simultâneas:** o driver atende primeiro o GPIO de menor número, por isso o início precisa ter GPIO menor que o do fim (garantido no build).
- **Taxa máxima:** cada medida gera uma linha de log, cerca de 6 ms a 115200 baud. A taxa sustentada fica na ordem de 100 medidas por segundo; rajadas maiores enchem a fila.
- Para precisão abaixo de 1 µs, use captura por hardware (MCPWM ou RMT), que registra o instante sem depender de ISR.

## Build, flash e monitor

Na raiz do repositório:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
idf.py -C projects/proj_1_1_cronometro_bancada set-target esp32
idf.py -C projects/proj_1_1_cronometro_bancada build
idf.py -C projects/proj_1_1_cronometro_bancada -p /dev/ttyUSB0 flash monitor
```

Saia do monitor com `Ctrl+]`. Para o autoteste, rode `menuconfig` e marque **Cronometro de Bancada → Autoteste** antes do build.

### Testes no host

Sem placa e sem instalar `libbsd-dev`, usando Docker:

```bash
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp \
  -v "$PWD/projects/proj_1_1_cronometro_bancada/components:/components" \
  -w /components/medicao/test_apps/host \
  espressif/idf:v6.1 \
  bash -c 'idf.py --preview set-target linux && idf.py build && ./build/medicao_host_test.elf'
```

Resultado: `10 Tests 0 Failures 0 Ignored`. O executável retorna 0 em sucesso e 1 em falha.

## Tarefas, núcleos e memória

| Contexto | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| ISRs de GPIO | 1 | interrupção | stack de ISR | Instante e envio à fila |
| ISR do GPTimer (autoteste) | 1 | interrupção | stack de ISR | Gera as bordas |
| `cronometro` | 1 | 10 | 4096 bytes | Instala as ISRs, pareia, calcula e registra |
| `main_task` | 0 | 1 | padrão | Inicializa e termina |

As ISRs ficam no Core 1 porque é a task `cronometro`, fixada nele, que as instala. O Core 0 fica livre para Wi-Fi em projetos futuros.

Memória estática (`idf.py size`, configuração padrão):

| Região | Uso |
|---|---|
| Binário (`.bin`) | 142.752 bytes |
| IRAM | 43.635 bytes (33 %) |
| DRAM estática | 13.333 bytes (7,4 %) |

A fila (32 bordas) e a task são alocadas uma vez, na inicialização.

## `sdkconfig.defaults` e `menuconfig`

| Opção | Motivo |
|---|---|
| Flash 4 MB, DIO, 40 MHz | Flash da DevKit; DIO e 40 MHz são padrões do IDF, fixados explicitamente |
| `LOG_DEFAULT_LEVEL_INFO` / `LOG_MAXIMUM_LEVEL_VERBOSE` | Log INFO, com níveis mais altos disponíveis em runtime |
| `GPTIMER_ISR_CACHE_SAFE` | A ISR do autoteste roda com a cache da flash desabilitada |
| `GPIO_CTRL_FUNC_IN_IRAM` | Essa ISR chama `gpio_set_level()`, que precisa estar em IRAM |

Menu **Cronometro de Bancada**:

| Opção | Padrão | Função |
|---|---|---|
| `CRONO_INICIO_GPIO` | 25 | Entrada de início |
| `CRONO_FIM_GPIO` | 26 | Entrada de fim |
| `CRONO_REARME_MS` | 50 | Tempo após uma medida em que novos inícios são ignorados |
| `CRONO_LIMITE_S` | 60 | Duração máxima de uma medida |
| `CRONO_LOTE` | 10 | Medidas por lote (0 = acumula sempre) |
| `CRONO_AUTOTESTE` | n | Gera as bordas pelo próprio ESP32 |
| `CRONO_AUTOTESTE_US` | 10000 | Intervalo de referência |

O build recusa início com GPIO maior ou igual ao do fim, e autoteste em GPIO sem saída.

## Resultado esperado

Medido em um ESP32 rev. 3.0 a 160 MHz, em 2026-12-23, com autoteste de 10 ms:

```text
I (265) PROJ_1_1: Cronometro de bancada: lote de 10, limite de 60 s
W (275) AUTOTESTE: Autoteste ativo: bordas geradas a cada 10000 us de referencia
I (285) CRONOMETRO: Pronto no Core 1: inicio GPIO25, fim GPIO26
I (295) CRONOMETRO: Medida 1: 10000 us | media 10000.00 | desvio --
I (795) CRONOMETRO: Medida 2: 10000 us | media 10000.00 | desvio 0.00
...
I (4795) CRONOMETRO: === Lote: n=10 | media 10000.00 us | desvio 0.00 | min 10000 | max 10000 ===
I (4795) CRONOMETRO: Autoteste: referencia 10000 us | erro medio +0.00 us
I (4805) CRONOMETRO: Ignoradas: repique=0 fim_sem_inicio=0 | expiradas=0 descartadas=0 | bordas perdidas=0
```

Dois lotes de 10 medidas por referência:

| Referência | 1º lote (após o boot) | 2º lote |
|---|---|---|
| 100 µs | média 98,70, desvio 4,11 | média 100,00, desvio 0,00 |
| 10 ms | média 10000,00, desvio 0,00 | média 10000,00, desvio 0,00 |
| 100 ms | média 100000,00, desvio 0,00 | média 100000,00, desvio 0,00 |

O desvio do primeiro lote de 100 µs vem de **uma** medida: a primeira após o boot deu 87 µs. Ela coincide com o fim da inicialização, e a causa provável é a ISR do início ter atrasado enquanto o log era escrito. Descarte a primeira medida quando poucos µs importarem.

O desvio zero reflete um sistema ocioso, com gerador e relógio no mesmo cristal. Sinais externos, Wi-Fi e outras ISRs aumentam a variação.

> **Validação:** testes no host, build, autoteste em placa e medida com botões externos verificados em 2026-12-23. O teste com botões foi manual e funcional, sem registro de valores. Sensores **não** foram testados.

## Armadilhas de produção

- **Ler o relógio tarde.** Todo código antes de `esp_timer_get_time()` na ISR vira erro de medida.
- **Confiar só na média.** Uma medida ruim em dez mudou a média em 1,3 µs, mas o desvio e o mínimo a denunciaram.
- **Parear depois de perder bordas.** O valor sai errado e plausível. Descarte.
- **Repique ao soltar o botão.** Soltar o botão de início depois do rearme pode iniciar uma medida falsa, cancelada pelo limite. O debounce completo é tema do Lab 06.
- **Rearme com sensores rápidos.** Os 50 ms padrão descartam inícios próximos; use 0.
- **Entrada flutuante.** Sem pull-up, ruído vira borda. Atenção a GPIO34–39.
- **`gpio_set_level()` em ISR segura para cache.** Sem `GPIO_CTRL_FUNC_IN_IRAM`, ela fica na flash e pode travar o chip durante uma gravação.
- **Cristal.** O erro típico de dezenas de ppm equivale a dezenas de µs por segundo medido. Para medidas longas e exatas, calibre contra uma referência externa.

## Notas de portabilidade (ESP32-C3/C6/S3/P4)

| | ESP32 | C3 | C6 | S3 | P4 |
|---|---|---|---|---|---|
| Núcleos para a aplicação | 2 | 1 | 1 | 2 | 2 |
| Maior GPIO | 39 (33 com saída) | 21 | 30 | 48 | 54 |
| Strapping | 0, 2, 5, 12, 15 | 2, 8, 9 | 4, 5, 8, 9, 15 | 0, 3, 45, 46 | 34–38 |
| USB-JTAG | — | 18, 19 | 12, 13 | 19, 20 | 24, 25 |

- **C3:** GPIO25 e GPIO26 não existem. **C6, S3 e P4:** confira no datasheet se estão livres, pois podem ser da flash ou do USB.
- **C3/C6:** com um só núcleo, `board_config.h` usa o Core 0, e o rádio aumenta a variação da latência.
- Somente o alvo `esp32` foi compilado e testado.

## Referências

- [ESP-IDF v6.1 — GPIO](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/gpio.html)
- [ESP-IDF v6.1 — GPTimer](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/gptimer.html)
- [ESP-IDF v6.1 — ESP Timer](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/esp_timer.html)
- [ESP-IDF v6.1 — Interrupt Allocation](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/intr_alloc.html)
- [ESP-IDF v6.1 — FreeRTOS (IDF)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/freertos_idf.html)
- [ESP-IDF v6.1 — Running Applications on Host](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/host-apps.html)
- [Welford's online algorithm (Wikipedia)](https://en.wikipedia.org/wiki/Algorithms_for_calculating_variance#Welford's_online_algorithm)

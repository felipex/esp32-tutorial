# TASK-Lab 07 — Especificação

> **Status:** aprovada — implementada; testes no host, build e placa `esp32` com e sem jumper validados (2026-12-23)
> **Resumo:** oneshot × contínuo/DMA com sinal do DAC, calibração por Vref do eFuse + `README.md`; 6 testes no host, 40 kHz sem perdas, estouro provocado (45 a 46 blocos/s) e heap estável, em `esp32` rev. 3.0
> **Para o Projeto 2.2:** confirmado que o DMA entrega as amostras trocadas aos pares e que `adc_continuous_parse_data()` não corrige; a amostra `i` está na posição `i ^ 1`
> **Ajuste na implementação:** sem `dependencies.lock`, que o build não gera sem `idf_component.yml`
> **Item do roteiro:** `plans/README.md` → Lab 07 — Leituras Analógicas (ADC Oneshot e Contínuo/DMA)
> **Alvo:** ESP32 genérico (`esp32`, ESP32-D0WD / DevKit WROOM-32), ESP-IDF v6.1
> **Branch:** `lab-07-adc-oneshot-continuo` (a partir da `dev`)
> **Pasta prevista:** `labs/lab_07_adc_oneshot_continuo/`

## 1. Objetivo didático

Ler uma tensão das duas formas que o ESP-IDF oferece e saber quando usar cada uma. O próprio ESP32 gera o sinal medido, pelo DAC, e um jumper o leva ao ADC. Com isso, mostrar:

- **Oneshot:** uma leitura quando a aplicação pede, boa para potenciômetro, bateria e sensores lentos.
- **Contínuo:** o hardware amostra em ritmo fixo e o DMA enche a memória; a CPU só processa blocos prontos.
- Calibração: por que o valor bruto não serve como tensão e o que muda com `adc_cali`.
- Atenuação e faixa útil: o ADC do ESP32 não mede bem perto de 0 V nem acima de cerca de 2,5 a 3 V.
- Ruído e *multisampling*: quanto a média de várias leituras melhora o resultado.
- Perda de dados: o que acontece quando a aplicação não acompanha o ADC.

## 2. Escopo

**Dentro do escopo:**

- Um canal do **ADC1** no GPIO34, lido nos dois modos, um de cada vez.
- Sinal de teste no GPIO25: níveis fixos (`dac_oneshot`) e senoide de 1 kHz (`dac_cosine`).
- Comparação entre leitura única e média de 64 leituras: média, mínimo, máximo e dispersão.
- Amostragem a 40 kHz com DMA, taxa real medida e contagem de perdas.
- Detecção automática de jumper ausente.
- Opção de `menuconfig` que atrasa o consumidor, para provocar perda de dados.
- Testes de unidade no host (target `linux`) da lógica de estatística.

**Fora do escopo:**

- Pico a pico, RMS, *trigger*, vários canais e conversão de cada amostra para mV: Projeto 2.2, que parte deste lab.
- ADC2, que disputa o hardware com o Wi-Fi. O README explica a restrição.
- DAC como tema: ele é só a fonte de sinal.
- Filtros digitais, FFT, ULP e leitura de ADC em *deep sleep*.
- Calibração contra um multímetro (sugerida como experimento).
- Mudanças em `components/` da raiz.

## 3. Hardware e pinagem proposta

- 1× ESP32 DevKit V1 de 30 pinos (4 MB de flash) e 1× cabo USB.
- **1× jumper entre D25 e D34.** Sem ele o firmware funciona e avisa, mas a entrada fica solta e os valores não têm significado.
- Opcional: capacitor cerâmico de 100 nF entre D34 e GND, para o experimento de ruído. Retirar na fase da senoide se ela sair atenuada.
- Opcional: potenciômetro de 10 kΩ no lugar do jumper, entre 3V3 e GND, com o cursor em D34.

```text
                        [ antena Wi-Fi ]
                   +----------------------+
            EN   1 |                      | 16  D23 (GPIO23)
          VP/36  2 |                      | 17  D22 (GPIO22)
          VN/39  3 |                      | 18  TX0 (GPIO1)
 ADC  +-- D34    4 |                      | 19  RX0 (GPIO3)
      |   D35    5 |    ESP32 DevKit V1   | 20  D21 (GPIO21)
 jumper   D32    6 |    WROOM-32 (30 pin) | 21  D19 (GPIO19)
      |   D33    7 |                      | 22  D18 (GPIO18)
 DAC  +-- D25    8 |                      | 23  D5  (GPIO5 / strapping)
          D26    9 |                      | 24  TX2 (GPIO17)
          D27   10 |                      | 25  RX2 (GPIO16)
          D14   11 |                      | 26  D4  (GPIO4)
          D12   12 |                      | 27  D2  (GPIO2 / strapping)
          D13   13 |                      | 28  D15 (GPIO15 / strapping)
          GND   14 |                      | 29  GND
          VIN   15 |                      | 30  3V3
                   +----------------------+
```

| Pino físico | Símbolo | GPIO | Uso | Observações |
|---|---|---|---|---|
| 4 | D34 | 34 | Entrada analógica, ADC1 canal 6 | Só entrada, sem pull-up interno; não é strapping |
| 8 | D25 | 25 | Saída do DAC, canal 0 | Fonte de sinal do teste |
| 14 / 29 | GND | — | Referência comum | Obrigatória com sinal externo |
| 30 | 3V3 | — | Potenciômetro opcional | — |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (logs) | — |

- Tensão no GPIO34 sempre entre **0 e 3,3 V**. Para sinais maiores, usar divisor resistivo.
- Com sinal externo, retirar o jumper: a saída do DAC não pode ser ligada a outra fonte.
- ADC1 = GPIO32 a 39. ADC2 = GPIO0, 2, 4, 12 a 15 e 25 a 27, indisponível com o Wi-Fi ativo.

## 4. Arquitetura proposta

```text
                    jumper
 DAC (GPIO25) ─────────────────> ADC1 canal 6 (GPIO34)
   niveis fixos / seno 1 kHz              │
                                          ├─ fase 1: oneshot ──> 64 leituras por nivel
                                          │
                                          └─ fase 2: continuo ─> DMA (I2S0) ─> pool do driver
                                                                    │ ISR: bloco pronto
Core 1                                                              v
  task "aquisicao": alterna as fases, le os blocos, calcula e registra
Core 0
  main_task: cria a task e termina
```

| Contexto | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| ISR do ADC (do driver) | 1 | interrupção | stack de ISR | Callbacks: notifica bloco pronto e conta estouros |
| `aquisicao` | 1 | 10 | 4096 | Dona do ADC e do DAC |
| `main_task` | 0 | 1 | padrão | Inicialização; `app_main` retorna |

### 4.1 Por que fases alternadas

Uma unidade de ADC só opera em um modo por vez. A task cria a unidade *oneshot*, mede, libera e só então cria a contínua. O ciclo se repete e mostra também a liberação correta dos recursos.

### 4.2 Fase 1: oneshot

1. O DAC produz cinco níveis fixos, dentro da faixa útil do ADC.
2. Em cada nível, o firmware faz 64 leituras e compara a primeira com a média de todas, em valor bruto e em mV.
3. Se a leitura não acompanhar a mudança do DAC, avisa que o jumper está ausente.

A tensão teórica do DAC aparece só como referência: ele depende dos 3,3 V da placa e tem erro próprio. Ela **não** serve para avaliar a exatidão do ADC.

### 4.3 Fase 2: contínuo

- 40 kHz em um canal, 12 bits e atenuação de 12 dB. O driver aceita de 20 kHz a 2 MHz no ESP32.
- Bloco de 1024 bytes = 512 amostras = 12,8 ms. O pool guarda 8 blocos, cerca de 100 ms de folga.
- O callback de bloco pronto só notifica a task. O de estouro só incrementa um contador.
- A task lê com `adc_continuous_read()` e interpreta com `adc_continuous_parse_data()`, em buffers estáticos. `adc_continuous_read_parse()` seria mais curta, mas aloca memória a cada chamada.
- A cada segundo, registra média, mínimo e máximo em mV, quantidade de amostras, **taxa real** medida com `esp_timer` e estouros.
- A senoide vem do gerador de cosseno do DAC, que não usa DMA. O `dac_continuous` não serviria, porque disputa o **I2S0** com o ADC contínuo no ESP32.
- A frequência do gerador vem do oscilador RC interno, impreciso. Por isso ela não é usada para conferir a taxa do ADC.

### 4.4 Calibração

- Esquema *line fitting*, o único do ESP32. O firmware informa qual dado de fábrica encontrou no eFuse (dois pontos, Vref ou nenhum).
- Sem dado no eFuse, usa Vref padrão de 1100 mV e avisa que a exatidão cai: o valor real varia de 1000 a 1200 mV entre chips.

### 4.5 Erros

`ESP_ERROR_CHECK` só na criação da task. Falhas em uma fase são registradas, os recursos são liberados e a próxima fase é tentada. I2S0 ocupado (`ESP_ERR_NOT_FOUND`) tem mensagem própria.

## 5. Arquivos previstos

```text
labs/lab_07_adc_oneshot_continuo/
├── CMakeLists.txt              # PROJECT_VER fixo, MINIMAL_BUILD
├── sdkconfig.defaults
├── dependencies.lock           # versionado, se o build o gerar
├── README.md
├── components/
│   └── amostras/               # estatistica, sem hardware nem FreeRTOS
│       ├── CMakeLists.txt
│       ├── include/amostras.h
│       ├── amostras.c
│       └── test_apps/host/     # testes Unity no target linux
└── main/
    ├── CMakeLists.txt          # PRIV_REQUIRES esp_adc esp_driver_dac esp_timer amostras
    ├── Kconfig.projbuild       # menu "Lab 07"
    ├── board_config.h
    ├── app_main.c
    ├── aquisicao.c / .h        # task e sequencia das fases
    ├── leitura_oneshot.c / .h
    ├── leitura_continua.c / .h
    ├── calibracao.c / .h
    └── sinal_teste.c / .h      # DAC
```

O componente é local, então nenhum lock de outro projeto muda. Não há `partitions.csv` nem dependências do Registry.

## 6. Configuração

`sdkconfig.defaults`: alvo `esp32`, flash de 4 MB, DIO, 40 MHz e log INFO, como nos labs anteriores, mais:

```ini
# Callbacks do ADC continuo funcionam com a cache da flash desabilitada
CONFIG_ADC_CONTINUOUS_ISR_IRAM_SAFE=y
```

As opções de calibração do ESP32 (eFuse e tabela para 12 dB) já vêm ligadas por padrão.

| Opção | Padrão | Faixa | Função |
|---|---|---|---|
| `LAB07_ADC_GPIO` | 34 | 32–39 | Entrada, só ADC1 |
| `LAB07_TAXA_HZ` | 40000 | 20000–200000 | Taxa pedida no modo contínuo |
| `LAB07_SENO_HZ` | 1000 | 130–5000 | Frequência do sinal de teste |
| `LAB07_DURACAO_S` | 5 | 1–60 | Duração da fase contínua |
| `LAB07_SINAL_INTERNO` | y | — | Desligar para usar potenciômetro ou sinal externo; o GPIO25 fica livre |
| `LAB07_CONSUMIDOR_LENTO` | n | — | Atrasa a task para provocar estouro do pool |

## 7. Plano de validação

1. **Testes no host:** média, mínimo, máximo e dispersão com valores conhecidos; uma amostra; nenhuma amostra; amostras iguais; soma grande sem estouro.
2. **Build em `esp32`** sem warnings, na configuração padrão, com sinal externo e com consumidor lento; `idf.py size` no README.
3. `build_docker.sh` e `testar_host.sh`, os mesmos comandos do CI.
4. **Placa sem jumper**, se disponível e livre: aviso de jumper ausente, tipo de calibração, taxa real, nenhum estouro no padrão, estouros com o consumidor lento e memória livre estável após vários ciclos.
5. **Placa com o jumper D25–D34**, que depende de alguém na bancada: níveis acompanhados, efeito do *multisampling* e senoide coerente. Se não for feito, fica registrado como pendente.
6. Conferir na placa a **ordem das amostras** no buffer do DMA, que no ESP32 pode vir trocada aos pares. Isso não afeta as estatísticas deste lab, mas é essencial para o Projeto 2.2. O README registrará o que for observado.
7. CI verde no PR antes de marcar o checkbox.

Resultados não medidos não serão apresentados como medidos.

## 8. Estrutura prevista do `README.md`

1. Objetivo e quando usar cada modo.
2. Hardware, esquema de pinagem e jumper.
3. Estrutura de arquivos.
4. Conceitos: resolução, atenuação e faixa útil, calibração e *multisampling*.
5. Modo contínuo: bloco, pool, callbacks e cálculo de tamanho e folga.
6. Build, flash e monitor; testes no host.
7. Tarefas, núcleos e uso de memória.
8. `sdkconfig.defaults` e `menuconfig`.
9. Resultado esperado e experimentos.
10. Armadilhas de produção: ADC2 com Wi-Fi, I2S0 ocupado, dois modos na mesma unidade, fonte de sinal com impedância alta, tensão fora da faixa, *aliasing*, processamento lento, log dentro do laço e números aleatórios menos aleatórios durante o uso do ADC.
11. Notas para ESP32-C3/C6/S3/P4: calibração por *curve fitting*, taxa máxima de 83,3 kHz, resultado de 4 bytes, modo contínuo sem I2S, ADC2 instável no C3 e no S3, pinos diferentes e ausência de DAC (fonte de sinal externa).
12. Referências.

## 9. Conclusão da tarefa

Após a aprovação: implementar, validar, marcar só o checkbox do Lab 07 em `plans/README.md`, preencher "Status" e "Resumo" nesta spec, fazer commit `feat(lab-07): ...` e abrir PR para `dev`. O Lab 06 está em outra branch e altera arquivos diferentes; só o `plans/README.md` é comum, em linhas distintas.

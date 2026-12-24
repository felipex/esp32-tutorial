# Lab 07 — Leituras Analógicas (ADC Oneshot e Contínuo/DMA)

## Objetivo

Ler uma tensão das duas formas que o ESP-IDF oferece e saber quando usar cada uma. O próprio ESP32 gera o sinal, pelo DAC, e um jumper o leva ao ADC.

| | Oneshot | Contínuo (DMA) |
|---|---|---|
| Quem dispara a leitura | A aplicação, uma por vez | O hardware, em ritmo fixo |
| CPU durante a conversão | Espera cada leitura | Livre: só processa blocos prontos |
| Taxa no ESP32 | Depende do código | 20 kHz a 2 MHz, estável |
| Memória | Quase nenhuma | Buffers de DMA e pool |
| Use para | Potenciômetro, bateria, sensores lentos | Áudio, vibração, formas de onda |

O lab também mostra calibração em mV, atenuação, *multisampling* e perda de dados.

## Hardware e esquema de pinagem

- 1× ESP32 DevKit V1 de 30 pinos (ESP32-D0WD, 4 MB de flash) e 1× cabo USB.
- **1× jumper entre D25 e D34.** Sem ele, o firmware funciona e avisa, mas os valores não têm significado.
- Opcional: capacitor cerâmico de 100 nF entre D34 e GND, para o experimento de ruído.
- Opcional: potenciômetro de 10 kΩ **no lugar do jumper**, entre 3V3 e GND, com o cursor em D34.

O USB fica para baixo e a antena para cima. Confira os rótulos da sua placa, pois o layout varia entre fabricantes.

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

| Pino físico | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| 4 | D34 | 34 | Entrada analógica, ADC1 canal 6 | Só entrada, sem pull-up interno |
| 8 | D25 | 25 | Saída do DAC, canal 0 | Fonte do sinal de teste |
| 14 / 29 | GND | — | Referência comum | Obrigatória com sinal externo |
| 30 | 3V3 | — | Potenciômetro opcional | — |
| 15 | VIN | — | Alimentação 5 V | **Nunca** ligar ao ADC |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (logs) | — |

- A tensão no GPIO34 deve ficar sempre **entre 0 e 3,3 V**. Para sinais maiores, use um divisor resistivo.
- Com sinal externo, **retire o jumper** e desmarque `LAB07_SINAL_INTERNO`: a saída do DAC não pode ser ligada a outra fonte.
- Nenhum dos dois pinos é de strapping. Os de strapping no ESP32 são GPIO0, 2, 5, 12 e 15.
- **ADC1** = GPIO32 a 39. **ADC2** = GPIO0, 2, 4, 12 a 15 e 25 a 27, em conflito com o Wi-Fi.

## Estrutura de arquivos

```text
labs/lab_07_adc_oneshot_continuo/
├── CMakeLists.txt
├── sdkconfig.defaults
├── README.md
├── components/
│   └── amostras/               # estatistica, sem hardware nem FreeRTOS
│       ├── CMakeLists.txt
│       ├── include/amostras.h
│       ├── amostras.c
│       └── test_apps/host/     # testes Unity no target linux
└── main/
    ├── CMakeLists.txt
    ├── Kconfig.projbuild       # menu "Lab 07"
    ├── board_config.h          # pinos, atenuacao e tamanhos de buffer
    ├── app_main.c
    ├── aquisicao.c / .h        # task e sequencia das fases
    ├── leitura_oneshot.c / .h  # fase 1
    ├── leitura_continua.c / .h # fase 2
    ├── calibracao.c / .h       # bruto -> mV
    └── sinal_teste.c / .h      # DAC
```

Não há `dependencies.lock`: o lab não usa nenhum `idf_component.yml`, e o build não o gera.

## Conceitos

### Valor bruto, atenuação e calibração

O ADC tem 12 bits: o valor bruto vai de 0 a 4095. Ele **não é proporcional exato à tensão**, e a referência interna varia de 1000 a 1200 mV entre chips.

- **Atenuação:** define a faixa de entrada. Com 12 dB, a maior, a faixa útil vai de cerca de 0,15 V a 2,5 V. Acima disso, a leitura perde exatidão e satura.
- **Calibração:** `adc_cali` usa um dado gravado no eFuse para converter o bruto em mV. No ESP32, o esquema é o *line fitting*, com uma tabela para a parte curva em 12 dB.
- **Perto de 0 V o ADC não mede:** bruto 0 vira **142 mV** na placa testada. Leia como "142 mV ou menos".

O log informa qual dado de fábrica foi usado. Sem nenhum, a conversão usa 1100 mV e a exatidão cai.

### *Multisampling*

A média de várias leituras reduz o ruído aleatório. Ela não corrige erro de calibração nem interferência periódica. O lab compara a primeira de 64 leituras com a média de todas.

A tensão teórica do DAC aparece no log só como referência. Ele tem 8 bits e depende dos 3,3 V da placa, então **não serve para avaliar a exatidão do ADC**.

## Como funciona

```text
 DAC (GPIO25) ──jumper──> ADC1 canal 6 (GPIO34)
   niveis fixos / seno 1 kHz     │
                                 ├─ fase 1: oneshot ──> 64 leituras por nivel
                                 └─ fase 2: continuo ─> DMA (I2S0) ─> pool ─> task
                                                          └ ISR: bloco pronto
```

Uma unidade de ADC só aceita um modo por vez. A task `aquisicao` alterna as fases, e cada uma libera tudo o que criou.

### Blocos, pool e folga

| Item | Valor padrão | Tempo a 40 kHz |
|---|---|---|
| Amostra | 2 bytes | 25 µs |
| Bloco (`conv_frame_size`) | 1024 bytes = 512 amostras | 12,8 ms |
| Pool (`max_store_buf_size`) | 8 blocos | 102 ms |

O bloco define o ritmo das interrupções. O pool define **quanto tempo a task pode se atrasar** sem perder dados: ao dobrar a taxa, a folga cai pela metade.

- `on_conv_done` conta o bloco, guarda o instante e notifica a task.
- `on_pool_ovf` conta os blocos descartados. Sem esse callback, a perda passa despercebida.
- A task usa `adc_continuous_read()` e `adc_continuous_parse_data()` com buffers estáticos. `adc_continuous_read_parse()` é mais curta, mas aloca memória a cada chamada.
- A taxa real vem dos instantes da ISR, e não de quando a task lê os blocos.

A senoide vem de `dac_cosine`, que não usa DMA. O `dac_continuous` disputaria o **I2S0** com o ADC contínuo. A frequência da senoide deriva de um oscilador RC impreciso, então ela não serve para conferir a taxa do ADC.

## Build, flash e monitor

Na raiz do repositório:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
idf.py -C labs/lab_07_adc_oneshot_continuo set-target esp32
idf.py -C labs/lab_07_adc_oneshot_continuo build
idf.py -C labs/lab_07_adc_oneshot_continuo -p /dev/ttyUSB0 flash monitor
```

Saia do monitor com `Ctrl+]`.

Testes da estatística no PC, em Docker (os mesmos do CI):

```bash
projects/proj_1_3_build_ci/scripts/testar_host.sh labs/lab_07_adc_oneshot_continuo/components/amostras/test_apps/host
```

## Tarefas, núcleos e memória

| Contexto | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| ISR do ADC/I2S0 (do driver) | 1 | interrupção | stack de ISR | Copia o bloco para o pool e chama os callbacks |
| `aquisicao` | 1 | 10 | 4096 bytes | Dona do ADC e do DAC |
| `main_task` | 0 | 1 | padrão | Cria a task; `app_main` retorna |

A interrupção fica no Core 1 porque é a task quem cria o ADC contínuo.

Memória estática (`idf.py size`, configuração padrão):

| Região | Uso |
|---|---|
| Binário (`.bin`) | 170.112 bytes |
| IRAM | 47.335 bytes (36 %) |
| DRAM estática | 22.829 bytes (12,6 %) |

Da DRAM, 9 KB são os buffers do bloco e das amostras interpretadas (16 bytes cada). O pool de 8 KB e os buffers de DMA são alocados no heap a cada fase contínua e liberados no fim. Na placa, o heap livre ficou idêntico entre os ciclos.

## `sdkconfig.defaults` e `menuconfig`

| Opção | Valor | Motivo |
|---|---|---|
| `CONFIG_ADC_CONTINUOUS_ISR_IRAM_SAFE` | y | A ISR do ADC roda mesmo com a cache da flash desabilitada |
| `CONFIG_ESPTOOLPY_FLASHSIZE_4MB` | y | Flash da DevKit |
| `CONFIG_ESPTOOLPY_FLASHMODE_DIO` / `FLASHFREQ_40M` | y | Padrões do IDF, fixados explicitamente |
| `CONFIG_LOG_DEFAULT_LEVEL_INFO` / `LOG_MAXIMUM_LEVEL_VERBOSE` | y | Log INFO, com níveis mais altos disponíveis em runtime |

Menu **Lab 07**:

| Opção | Padrão | Função |
|---|---|---|
| `LAB07_ADC_GPIO` | 34 | Entrada, só ADC1 (32 a 39) |
| `LAB07_TAXA_HZ` | 40000 | Taxa do modo contínuo |
| `LAB07_DURACAO_S` | 5 | Duração da fase contínua |
| `LAB07_SINAL_INTERNO` | y | Usa o DAC. Desmarque para sinal externo |
| `LAB07_SENO_HZ` | 1000 | Frequência da senoide |
| `LAB07_CONSUMIDOR_LENTO` | n | Atrasa a task para provocar perda de dados |

## Resultado esperado

Saída medida em um ESP32 rev. 3.0 com o jumper, em 2026-12-23 (trecho). Os valores variam entre placas.

```text
I (282) CALIBRACAO: Usando o Vref gravado no eFuse
I (322) ONESHOT: DAC em 112 (cerca de 1449 mV)
I (322) ONESHOT: 1 leitura: 1713 (1496 mV) | media de 64: 1709 (1493 mV) | min 1673, max 1739, desvio 8.5
I (352) ONESHOT: Jumper GPIO25-GPIO34 detectado
I (2402) CONTINUO: 40448 amostras | 40000 Hz | media 1674 mV, min 865 mV, max 2461 mV | blocos perdidos: 0
I (5432) LAB07: Heap interno livre: 294172 bytes | folga da stack: 3044 bytes
```

| DAC | Teórico | Média de 64 leituras |
|---|---|---|
| 32 | 414 mV | 511 mV |
| 72 | 931 mV | 1003 mV |
| 112 | 1449 mV | 1493 mV |
| 152 | 1967 mV | 1964 mV |
| 192 | 2484 mV | 2452 mV |

- **Ruído:** em um mesmo nível, as leituras variaram de 20 a 66 contagens entre o mínimo e o máximo, com desvio de 3 a 9. Uma leitura isolada pode cair em qualquer ponto dessa faixa; a média repetiu entre ciclos com diferença de até 2 contagens.
- **Diferença para o teórico:** soma os erros do DAC, da alimentação e do ADC. Sem um multímetro, não dá para separá-los.
- **Senoide:** centro em 1674 mV e extremos perto de 865 e 2460 mV. O previsto era 1650 ± 825 mV.
- **Taxa:** 40.000 Hz. O ADC e o `esp_timer` derivam do mesmo cristal, então a medida confirma a configuração, e não a precisão absoluta.

> **Validação (2026-12-23):** testes no host, build local e em Docker, e placa com e sem jumper, na configuração padrão, com consumidor lento e com sinal externo (entrada solta).

### Amostras trocadas aos pares

No ESP32, o DMA entrega as amostras do modo contínuo com cada par invertido: 1, 0, 3, 2, 5, 4… `adc_continuous_parse_data()` **não corrige** isso. Um trecho da subida da senoide, medido na placa:

```text
Como chega:     1151 1076 1360 1258 1649 1507 1950 1810
Pares trocados: 1076 1151 1258 1360 1507 1649 1810 1950
```

Média, mínimo, máximo e desvio não dependem da ordem, por isso este lab não a corrige. Para desenhar a forma de onda, detectar bordas ou medir frequência, troque os pares antes: a amostra `i` está na posição `i ^ 1`.

### Experimentos

1. **Perca dados de propósito.** Ative `LAB07_CONSUMIDOR_LENTO`. Medido na placa a 40 kHz, com 30 ms de atraso por bloco:

   | | Amostras lidas por segundo | Blocos perdidos por segundo |
   |---|---|---|
   | Normal | cerca de 40 mil | 0 |
   | Consumidor lento | cerca de 17 mil | 45 a 46 |

   O pool cheio só adia o problema: se o consumo médio é menor que a produção, nenhum tamanho de pool resolve.
2. **Filtre o ruído.** Ligue 100 nF entre D34 e GND e compare o desvio na fase oneshot. Retire o capacitor na fase da senoide se ela sair atenuada.
3. **Use um potenciômetro.** Retire o jumper, desmarque `LAB07_SINAL_INTERNO` e observe a saturação perto de 3,3 V.

## Armadilhas de produção

- **ADC2 com Wi-Fi.** Os dois disputam o hardware, e a leitura falha com `ESP_ERR_TIMEOUT`. Prefira o ADC1.
- **I2S0 ocupado.** No ESP32, o ADC contínuo usa o I2S0. Áudio pelo I2S0 e ADC contínuo não funcionam juntos.
- **Dois modos na mesma unidade.** Libere a unidade oneshot antes de iniciar o modo contínuo.
- **Fonte de alta impedância.** Um divisor com resistores de centenas de kΩ não carrega o capacitor de amostragem a tempo. Use valores menores, um capacitor de 100 nF ou um amplificador.
- **Tensão fora da faixa.** Acima de 3,3 V ou abaixo de 0 V danifica o pino.
- ***Aliasing*.** Sinais acima de metade da taxa aparecem como frequências falsas. O filtro precisa ser analógico, **antes** do ADC.
- **Processamento lento ou log por amostra.** Causa estouro do pool. Conte as perdas em produção.
- **Média de valores convertidos ou brutos?** Aqui se converte a média dos brutos, bem mais barato. Na parte curva da escala, o resultado difere um pouco.
- **Números aleatórios.** Sem rádio ligado, `esp_random()` depende de uma fonte de entropia que usa o ADC. Não a habilite junto com as leituras.

## Notas de portabilidade (ESP32-C3/C6/S3/P4)

| | ESP32 | C3 | C6 | S3 | P4 |
|---|---|---|---|---|---|
| Calibração | *line fitting* | *curve fitting* | *curve fitting* | *curve fitting* | *curve fitting* |
| Resultado no DMA | 2 bytes | 4 bytes | 4 bytes | 4 bytes | 4 bytes |
| Taxa máxima (contínuo) | 2 MHz | 83,3 kHz | 83,3 kHz | 83,3 kHz | 83,3 kHz |
| Modo contínuo ocupa o I2S0 | sim | não | não | não | não |
| DAC | sim | não | não | não | não |

- Sem DAC, use um sinal externo e desmarque `LAB07_SINAL_INTERNO`.
- `calibracao.c` precisa trocar para `adc_cali_create_scheme_curve_fitting()`, e `sinal_teste.c` não compila sem DAC.
- No C3 e no S3, o modo contínuo do ADC2 é instável e fica bloqueado por padrão.
- Os pinos do ADC mudam em cada chip: use `adc_oneshot_io_to_channel()`.

## Referências

- [ESP-IDF v6.1 — ADC Oneshot Mode Driver](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/adc/adc_oneshot.html)
- [ESP-IDF v6.1 — ADC Continuous Mode Driver](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/adc/adc_continuous.html)
- [ESP-IDF v6.1 — ADC Calibration Driver](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/adc/adc_calibration.html)
- [ESP-IDF v6.1 — DAC](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/dac.html)
- Exemplos do IDF v6.1: `examples/peripherals/adc/oneshot_read`, `examples/peripherals/adc/continuous_read` e `examples/peripherals/dac/dac_cosine_wave`

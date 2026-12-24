# Lab 06 — GPIO Digital, Debounce e PWM (LEDC)

## Objetivo

Construir uma luminária de um botão:

| Ação | Brilho fixo | Respirando |
|---|---|---|
| Clique | Vai ao próximo nível (0 → 25 → 50 → 100 → 0 %) | Sai do efeito e volta ao último nível |
| Toque longo (0,8 s) | Começa a respirar | Para e volta ao último nível |

Com isso, o lab mostra:

- *debounce* sem bloquear e sem *polling* com o botão parado;
- como transformar um nível elétrico em eventos: pressionado, solto, clique e toque longo;
- PWM com LEDC: frequência, resolução, *timer* e canal;
- *fade* por hardware e a correção gama;
- como contornar uma limitação do ESP32: um *fade* em andamento não pode ser interrompido.

## Hardware e esquema de pinagem

- 1× ESP32 DevKit V1 de 30 pinos (ESP32-D0WD, 4 MB de flash) e 1× cabo USB.
- **Nenhuma ligação externa é obrigatória.**
- Opcional: botão entre GPIO27 e GND, e LED com resistor de 330 Ω entre GPIO25 e GND, selecionados no `menuconfig`.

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
 LED opc. D25    8 |                      | 23  D5  (GPIO5 / strapping)
          D26    9 |                      | 24  TX2 (GPIO17)
 bot.opc. D27   10 |                      | 25  RX2 (GPIO16)
          D14   11 |                      | 26  D4  (GPIO4)
          D12   12 |                      | 27  D2  (GPIO2 / LED onboard / strapping)
          D13   13 |                      | 28  D15 (GPIO15 / strapping)
          GND   14 |                      | 29  GND
          VIN   15 |                      | 30  3V3
                   +----------------------+
                 [BOOT = GPIO0]  [ USB ]  [EN]

 D27 ──[ botao ]── GND            D25 ──[ 330 ohm ]──|>|── GND
```

| Pino físico | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| — | BOOT | 0 | Botão (padrão), ativo baixo | Strapping; pull-up interno habilitado |
| 27 | D2 | 2 | LED onboard (padrão), saída PWM | Strapping. Algumas placas não têm este LED |
| 10 | D27 | 27 | Botão externo opcional | Não é strapping; pull-up interno habilitado |
| 8 | D25 | 25 | LED externo opcional | Não é strapping |
| 22 | D18 | 18 | Autoteste (entrada e saída) | Só com o autoteste ligado; não ligar nada |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (logs) | — |
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação 5 V | Entrada do regulador |
| 30 | 3V3 | — | Saída 3,3 V | — |

- Os GPIOs aceitam apenas **3,3 V**.
- Strapping no ESP32: GPIO0, 2, 5, 12 e 15. Com o BOOT pressionado durante o reset, o chip entra em modo download e o firmware não inicia.
- GPIO34–39 são só entrada e **não têm pull-up interno**.
- GPIO6–11 são usados pela flash: não use.

## Estrutura de arquivos

```text
labs/lab_06_gpio_debounce_pwm/
├── CMakeLists.txt
├── sdkconfig.defaults
├── README.md
├── components/
│   └── luminaria/              # logica pura, sem hardware nem FreeRTOS
│       ├── CMakeLists.txt
│       ├── include/botao_logica.h
│       ├── include/curva_brilho.h
│       ├── botao_logica.c      # debounce e eventos
│       ├── curva_brilho.c      # gama, efeitos e parametros do fade
│       └── test_apps/host/     # testes Unity no target linux
└── main/
    ├── CMakeLists.txt
    ├── Kconfig.projbuild       # menu "Lab 06"
    ├── board_config.h          # pinos, prioridades, nucleos e PWM
    ├── app_main.c              # liga os eventos do botao aos comandos da luz
    ├── botao.c / .h            # ISR e task do botao
    ├── luz.c / .h              # LEDC e task da luz
    └── autoteste.c / .h        # gerador de toques com repique
```

Não há `dependencies.lock`: o lab não usa nenhum `idf_component.yml`, e o build não o gera.

## Debounce

Ao fechar ou abrir, o contato mecânico oscila por alguns milissegundos. Um toque vira dezenas de bordas.

```text
GPIO0 ─ISR─> notificacao ─> task "botao" ─> callback ─> fila ─> task "luz"
```

1. **Repouso:** a task dorme sem prazo. A primeira borda a acorda.
2. **Instável:** a task lê o pino a cada 5 ms. Toda borda ou mudança de nível reinicia a contagem.
3. **Aceito:** o nível só vale após 20 ms sem mudanças (`LAB06_DEBOUNCE_MS`).
4. **Pressionado:** a task dorme até o prazo do toque longo ou até a próxima borda.

A ISR só conta a borda e notifica a task. A notificação é um contador, então nenhum repique se perde, e não existe fila para encher.

`CLIQUE` sai ao soltar, se o prazo do toque longo não venceu. `LONGO` sai uma vez, ainda com o botão pressionado. Um botão já pressionado ao ligar não gera nenhum dos dois.

| Técnica | Problema |
|---|---|
| `vTaskDelay()` na ISR | Proibido: uma ISR não pode bloquear |
| `vTaskDelay()` na task a cada borda | A task fica parada, e o nível lido no fim ainda pode ser de um repique |
| Ignorar bordas por X ms (Lab 05) | Reage na hora, mas soltar após um toque longo pode gerar evento falso |
| *Polling* contínuo | Simples, mas acorda a CPU o tempo todo |
| Filtro RC externo | Funciona e ajuda contra ruído elétrico, mas exige componentes |
| **Estabilidade com ISR (este lab)** | Acrescenta o tempo de *debounce* à resposta |

## PWM com LEDC

- **Timer:** define frequência e resolução. O ESP32 tem 4 por grupo de velocidade.
- **Canal:** liga um GPIO a um timer e define o *duty*. São 8 por grupo.

Vários canais podem usar o mesmo timer, com *duties* independentes e a mesma frequência.

O contador precisa caber em um período: `2^bits ≤ clock / frequência`. Com o clock APB de 80 MHz:

| Frequência | Contagens por período | Resolução máxima | Uso típico |
|---|---|---|---|
| 50 Hz | 1.600.000 | 20 bits (limite do timer) | Servo |
| 1 kHz | 80.000 | 16 bits | LED, aquecedor |
| **5 kHz** | 16.000 | **13 bits** | LED sem cintilação visível |
| 20 kHz | 4.000 | 11 bits | Motor DC, fora da faixa audível |
| 1 MHz | 80 | 6 bits | Sinal de clock |

### Correção gama

O olho percebe melhor as diferenças em luz fraca. Com 50 % do *duty*, um LED parece ter bem mais que metade do brilho. O lab usa `duty = brilho^2,2`:

| Brilho percebido | Duty (de 8192) | Duty em % |
|---|---|---|
| 25 % | 388 | 4,7 % |
| 50 % | 1783 | 21,8 % |
| 100 % | 8192 | 100 % |

### *Fade* em segmentos

No *fade* por hardware, o LEDC muda o *duty* sozinho e gera uma interrupção no fim. Mas o ESP32 não tem `ledc_fade_stop()`, e no driver da v6.1 qualquer mudança de *duty* durante um *fade* **bloqueia a task** até ele terminar.

A solução é dividir o efeito em segmentos de até 50 ms:

- entre dois segmentos, a task `luz` consulta a fila. Um comando novo espera, no máximo, o segmento atual;
- cada segmento mira um ponto da curva gama, então as retas acompanham a curva;
- o alvo de cada segmento vem do relógio, para que os arredondamentos não se acumulem.

`ledc_set_fade_with_time()` arredonda o passo para baixo e pode levar quase o dobro do tempo pedido. O lab calcula escala e ciclos em `curva_fade()` e usa `ledc_set_fade_with_step()`.

Se o aviso de fim não chegar em 200 ms, a task registra o erro e reinstala o serviço de *fade*. Sem isso, a próxima chamada ao driver esperaria para sempre. Nessa recuperação o driver também avisa que o GPIO já está em uso, o que é esperado.

## Build, flash e monitor

Na raiz do repositório:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
idf.py -C labs/lab_06_gpio_debounce_pwm set-target esp32
idf.py -C labs/lab_06_gpio_debounce_pwm build
idf.py -C labs/lab_06_gpio_debounce_pwm -p /dev/ttyUSB0 flash monitor
```

Saia do monitor com `Ctrl+]`.

Testes da lógica no PC, em Docker (os mesmos do CI):

```bash
projects/proj_1_3_build_ci/scripts/testar_host.sh labs/lab_06_gpio_debounce_pwm/components/luminaria/test_apps/host
```

## Tarefas, núcleos e memória

| Contexto | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| ISR do GPIO | 1 | interrupção | stack de ISR | Conta a borda e notifica `botao` |
| ISR do LEDC (do driver) | 1 | interrupção | stack de ISR | O callback de fim de *fade* notifica `luz` |
| `botao` | 1 | 10 | 3072 bytes | *Debounce*, eventos e envio de comandos |
| `luz` | 1 | 5 | 3072 bytes | Única dona do LEDC |
| `autoteste` (opcional) | 0 | 2 | 3072 bytes | Gera os toques e confere os eventos |
| `main_task` | 0 | 1 | padrão | Inicialização; `app_main` retorna |

Cada task instala a própria interrupção, porque o ESP-IDF a aloca no núcleo de quem a instala.

Memória estática (`idf.py size`, configuração padrão):

| Região | Uso |
|---|---|
| Binário (`.bin`) | 162.800 bytes |
| IRAM | 45.447 bytes (35 %) |
| DRAM estática | 13.677 bytes (7,6 %) |

A fila (8 comandos) e as tasks são alocadas no heap uma única vez, na inicialização.

## `sdkconfig.defaults` e `menuconfig`

| Opção | Valor | Motivo |
|---|---|---|
| `CONFIG_FREERTOS_HZ` | 1000 | Tick de 1 ms. Com o padrão de 100 Hz, `pdMS_TO_TICKS(5)` resulta em 0 |
| `CONFIG_ESPTOOLPY_FLASHSIZE_4MB` | y | Flash da DevKit |
| `CONFIG_ESPTOOLPY_FLASHMODE_DIO` / `FLASHFREQ_40M` | y | Padrões do IDF, fixados explicitamente |
| `CONFIG_LOG_DEFAULT_LEVEL_INFO` / `LOG_MAXIMUM_LEVEL_VERBOSE` | y | Log INFO, com níveis mais altos disponíveis em runtime |

Menu **Lab 06**:

| Opção | Padrão | Função |
|---|---|---|
| `LAB06_BOTAO_GPIO` | 0 | GPIO do botão (ativo baixo) |
| `LAB06_LED_GPIO` | 2 | GPIO do LED |
| `LAB06_LED_ATIVO_ALTO` | y | Desmarque para LED ligado ao 3V3 |
| `LAB06_DEBOUNCE_MS` | 20 | Tempo sem mudanças para aceitar um nível |
| `LAB06_LONGO_MS` | 800 | Duração do toque longo |
| `LAB06_FADE_MS` | 400 | Duração da transição entre níveis |
| `LAB06_RESPIRAR_MS` | 3000 | Ciclo completo do efeito |
| `LAB06_AUTOTESTE` | n | Toques simulados no GPIO18, no lugar do botão |

Usar o mesmo GPIO para botão e LED, ou um tick longo demais, interrompe o build (`_Static_assert`).

## Resultado esperado

Com o autoteste ligado, medido em um ESP32 rev. 3.0 a 160 MHz, em 2026-12-23 (trecho):

```text
I (274) BOTAO: GPIO18, debounce de 20 ms, toque longo de 800 ms, ISR no Core 1
I (276) LUZ: GPIO2, PWM de 5000 Hz (pedido: 5000), 13 bits, ISR no Core 1
I (3342) LUZ: Transicao: pedida 400 ms, medida 399 ms, duty 8192/8192
I (18653) AUTOTESTE: Esperado: 20 cliques e 10 longos | obtido: 20 cliques e 10 longos
I (18653) AUTOTESTE: Bordas geradas: 480 | contadas pela ISR: 480
I (18655) AUTOTESTE: PASSOU: 40 casos
```

- As 480 bordas viraram exatamente 30 toques. Os 10 pulsos curtos demais foram ignorados.
- Transições de 400 ms levaram de 388 a 399 ms.
- Com um efeito em andamento, os comandos foram atendidos em até 39 ms, dentro do limite de 50 ms por segmento.

> **Validação (2026-12-23):** testes no host, build local e em Docker, inicialização e autoteste em placa. Botão BOOT, transições de brilho, toque longo e efeito "respirar" conferidos na bancada, a olho. A recuperação de *fade* foi testada com uma versão temporária que descartava avisos de fim.

### Experimentos

1. **Veja os repiques.** Defina `LAB06_DEBOUNCE_MS` como 5 e aperte um botão gasto várias vezes. Procure cliques duplos.
2. **Remova a correção gama.** Em `curva_duty()`, troque `GAMA` por `1.0f`. O efeito parece ficar quase todo o tempo aceso.
3. **Sinta o bloqueio.** Aumente `SEGMENTO_MS` para 1000 e `LAB06_FADE_MS` para 3000. Os toques passam a demorar para fazer efeito.

## Armadilhas de produção

- **LEDC durante um *fade*.** No ESP32, `ledc_set_duty()` e similares bloqueiam até o fim dele. Deixe uma única task dona do canal.
- **Tick de 100 Hz.** `vTaskDelay(pdMS_TO_TICKS(5))` vira `vTaskDelay(0)` e a task não espera.
- **Duty de 100 %.** O valor é `2^bits`, não `2^bits − 1`, que deixa um pulso apagado por período. Se o timer usar a resolução máxima do chip, `2^bits` estoura o contador.
- **LED ativo baixo.** Use `output_invert`. Sem ele, *duty* zero acende o LED.
- **GPIO0 como botão.** Pressionado durante o reset, impede a inicialização. Em produto, prefira um pino que não seja de strapping.
- **Debounce longo demais.** Acima de cerca de 50 ms, a resposta parece lenta e toques rápidos se perdem.
- **Ruído contínuo.** Cada borda gera uma interrupção. Fio longo e sem filtro pode ocupar a CPU: use RC ou pull-up externo mais forte.
- **Light sleep.** O PWM com clock APB para. Veja `sleep_mode` e outra fonte de clock (Lab 19).
- **Corrente do GPIO.** Motores, relés e fitas de LED precisam de transistor ou driver.

## Notas de portabilidade (ESP32-C3/C6/S3/P4)

| | ESP32 | C3 | C6 | S3 | P4 |
|---|---|---|---|---|---|
| Canais LEDC | 8 + 8 | 6 | 6 | 8 | 8 |
| Modo de alta velocidade | sim | não | não | não | não |
| Resolução máxima | 20 bits | 14 bits | 20 bits | 14 bits | 20 bits |
| `ledc_fade_stop()` | não | sim | sim | sim | sim |
| Curva gama por hardware | não | não | sim | não | sim |
| BOOT | GPIO0 | GPIO9 | GPIO9 | GPIO0 | GPIO35 |

- **C6 e P4:** não têm clock APB no LEDC. Troque `LEDC_USE_APB_CLK` por `LEDC_AUTO_CLK`.
- Onde há `ledc_fade_stop()`, os segmentos são dispensáveis: basta interromper o *fade*.
- Alguns chips têm filtro de *glitch* no GPIO. Ele remove pulsos muito curtos e **não substitui o *debounce***, que lida com milissegundos.
- O LED onboard muda de pino, e em várias placas é endereçável (WS2812), que o LEDC não controla (Lab 10).

## Referências

- [ESP-IDF v6.1 — LED Control (LEDC)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/ledc.html)
- [ESP-IDF v6.1 — GPIO](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/peripherals/gpio.html)
- [ESP-IDF v6.1 — FreeRTOS (IDF)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/freertos_idf.html)
- [ESP-IDF v6.1 — Interrupt Allocation](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/intr_alloc.html)
- Exemplos do IDF v6.1: `examples/peripherals/ledc/ledc_fade` e `examples/peripherals/gpio/generic_gpio`
- Código do driver: `components/esp_driver_ledc/src/ledc.c` (bloqueio durante o *fade*)

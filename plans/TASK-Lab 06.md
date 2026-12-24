# TASK-Lab 06 — Especificação

> **Status:** aprovada — implementada; testes no host, build e autoteste em placa validados (2026-12-23). Pendente: botão BOOT e aparência dos efeitos no LED, que dependem de alguém na bancada
> **Resumo:** ISR + *debounce* por estabilidade, LEDC em 5 kHz/13 bits com *fades* de até 50 ms e curva gama + `README.md`; 13 testes no host, 40/40 casos do autoteste (480 bordas) e transições de 388 a 399 ms para 400 ms pedidos, em `esp32` rev. 3.0
> **Ajustes na implementação:** `CONFIG_FREERTOS_HZ=1000`, porque a amostragem de 5 ms não cabe no tick de 10 ms; `ledc_set_fade_with_step()` com parâmetros próprios, porque a versão por tempo pode levar quase o dobro do pedido; sem `dependencies.lock`, que o build não gera sem `idf_component.yml`
> **Item do roteiro:** `plans/README.md` → Lab 06 — GPIO Digital, Debounce e PWM (LEDC)
> **Alvo:** ESP32 genérico (`esp32`, ESP32-D0WD / DevKit WROOM-32), ESP-IDF v6.1
> **Branch:** `lab-06-gpio-debounce-pwm` (a partir da `dev`)
> **Pasta prevista:** `labs/lab_06_gpio_debounce_pwm/`

## 1. Objetivo didático

Construir uma luminária de um botão: um toque muda o brilho com transição suave, e segurar o botão liga ou desliga o efeito "respirar". Com isso, mostrar:

- *Debounce* **sem bloquear**: a ISR só acorda a task, que amostra o pino até ele ficar estável e volta a dormir.
- Como transformar um nível elétrico em eventos: pressionado, solto, clique e toque longo.
- PWM com LEDC: relação entre frequência, resolução e clock, e as diferenças entre *timer* e canal.
- *Fade* por hardware: a CPU define o destino e só é avisada no fim.
- Por que dobrar o duty não dobra o brilho percebido (correção gama).
- Uma limitação real do ESP32: **um *fade* em andamento não pode ser interrompido** (seção 4.3).

O Lab 05 deixou o *debounce* completo para este lab: lá, repiques ao soltar o botão ainda podem gerar eventos falsos.

## 2. Escopo

**Dentro do escopo:**

- Um botão (BOOT por padrão) com ISR nas duas bordas e *debounce* na task.
- Um LED (GPIO2 por padrão) em 5 kHz com 13 bits de resolução.
- Quatro níveis de brilho (0, 25, 50 e 100% percebidos) e modo "respirar".
- **Autoteste sem fiação** (opcional, `menuconfig`): o firmware gera repiques em um pino e confere se cada toque simulado produz um só evento.
- Medição da duração real dos *fades*.
- Testes de unidade no host (target `linux`) da lógica do botão e da curva de brilho. O CI os executa sem configuração adicional.

**Fora do escopo:**

- Vários botões, matriz de teclas, duplo clique e *encoder* (este, no Lab 10).
- Vários LEDs, RGB, servo e motor. O README mostra como adaptar frequência e resolução.
- LED endereçável WS2812 (Lab 10) e touch capacitivo (Lab 08).
- PWM durante *light sleep* (Lab 19) e gravação do brilho em NVS (Lab 11).
- Mudanças em `components/` da raiz. O `led_driver` só liga e desliga, então não é usado: o LEDC assume o pino do LED.

## 3. Hardware e pinagem proposta

- 1× ESP32 DevKit V1 de 30 pinos (4 MB de flash) e 1× cabo USB. **Nenhuma ligação externa é obrigatória.**
- Opcional: botão externo entre GPIO27 e GND, e LED externo com resistor de 330 Ω entre GPIO25 e GND, selecionados no `menuconfig`.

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

| Pino físico | Símbolo | GPIO | Uso | Observações |
|---|---|---|---|---|
| — | BOOT | 0 | Botão (padrão), ativo baixo | Strapping: pressionado durante o reset, entra em modo download. Pull-up interno habilitado |
| 27 | D2 | 2 | LED onboard (padrão), saída PWM | Strapping. Algumas placas não têm este LED |
| 10 | D27 | 27 | Botão externo opcional | Não é strapping; pull-up interno habilitado |
| 8 | D25 | 25 | LED externo opcional | Não é strapping |
| 22 | D18 | 18 | Autoteste (entrada e saída) | Só com o autoteste ligado; não conectar nada |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (logs) | — |
| 14 / 29 | GND | — | Referência comum | — |
| 15 / 30 | VIN / 3V3 | — | Alimentação de 5 V / saída de 3,3 V | GPIOs aceitam no máximo 3,3 V |

GPIO12 também é strapping, GPIO34–39 são só entrada e sem pull-up interno, e GPIO6–11 pertencem à flash.

## 4. Arquitetura proposta

```text
Core 1
  GPIO0 (botao) ──ISR──> notificacao ──> task "botao"
                                           │ debounce + eventos
                                           └─> fila de comandos ─> task "luz" ──> LEDC (GPIO2)
                                                                      ^              │
                                                                      └─ notificacao ┘
                                                                         ISR de fim de fade
Core 0
  main_task: cria os recursos e termina
```

| Contexto | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| ISR do GPIO | 1 | interrupção | stack de ISR | Conta a borda e notifica `botao` |
| ISR do LEDC (do driver) | 1 | interrupção | stack de ISR | Callback de fim de *fade* notifica `luz` |
| `botao` | 1 | 10 | 3072 | *Debounce*, eventos e envio de comandos |
| `luz` | 1 | 5 | 3072 | Única dona do LEDC |
| `main_task` | 0 | 1 | padrão | Inicialização; `app_main` retorna |

Cada task instala as próprias interrupções, para que elas fiquem no Core 1.

### 4.1 Botão

- **Repouso:** a task dorme sem prazo. Não há *polling* com o botão parado.
- **Após uma borda:** a task lê o pino a cada 5 ms. O nível só é aceito depois de ficar igual por `LAB06_DEBOUNCE_MS`. Repiques reiniciam essa contagem.
- **Pressionado e estável:** dorme até o prazo do toque longo ou até a próxima borda.
- Eventos: `PRESSIONADO`, `SOLTO`, `CLIQUE` (solto antes do prazo) e `LONGO` (uma vez, ainda com o botão pressionado). Um toque longo não gera clique ao soltar.
- A ISR não envia nada à fila. Notificações se acumulam sem se perder, mesmo com dezenas de repiques.
- A lógica fica em uma função pura que recebe nível e instante, o que permite testá-la no PC.

### 4.2 PWM

- `LEDC_LOW_SPEED_MODE`, que existe em todos os chips, com clock APB de 80 MHz.
- 5 kHz e 13 bits: 8192 níveis. O limite vem de `80 MHz / 5 kHz = 16 000`, que comporta 13 bits, mas não 14. O README traz uma tabela com outras frequências.
- **Curva de brilho:** duty = brilho^2,2, calculado fora de ISR.

### 4.3 *Fade* que não pode ser interrompido

O ESP32 não tem `ledc_fade_stop()` (disponível em C3, C6, S3 e P4). Pior: no driver da v6.1, qualquer mudança de duty durante um *fade* **bloqueia a task** até ele terminar. Com um *fade* único de 2 s no modo "respirar", um toque poderia levar 2 s para fazer efeito.

Solução: dividir cada transição em **segmentos de cerca de 50 ms**.

- Ao fim de cada segmento, a ISR notifica a task `luz`, que consulta a fila antes de iniciar o próximo. Um comando novo espera, no máximo, o segmento atual.
- Cada segmento mira um ponto da curva gama, então a sequência de retas aproxima a curva. A própria documentação sugere dividir *fades* para melhorar a precisão do tempo.
- A `luz` nunca chama a API do LEDC durante um segmento, portanto nunca bloqueia nela.
- Se o aviso de fim não chegar no prazo de segurança, a task registra o erro e se recupera.

### 4.4 Comandos

| Evento | Brilho fixo | Respirando |
|---|---|---|
| Clique | Vai ao próximo nível (0 → 25 → 50 → 100 → 0%) | Sai do efeito e volta ao último nível |
| Toque longo | Começa a respirar | Para e volta ao último nível |

### 4.5 Erros

Falhas de inicialização usam `ESP_ERROR_CHECK` só no indispensável. Em execução, erros do LEDC e fila cheia são registrados fora da ISR. O callback do *fade* fica em IRAM, exigência do driver.

## 5. Arquivos previstos

```text
labs/lab_06_gpio_debounce_pwm/
├── CMakeLists.txt              # PROJECT_VER fixo, MINIMAL_BUILD
├── sdkconfig.defaults
├── dependencies.lock           # versionado, se o build o gerar
├── README.md
├── components/
│   └── luminaria/              # logica pura, sem hardware nem FreeRTOS
│       ├── CMakeLists.txt
│       ├── include/botao_logica.h
│       ├── include/curva_brilho.h
│       ├── botao_logica.c
│       ├── curva_brilho.c
│       └── test_apps/host/     # testes Unity no target linux
└── main/
    ├── CMakeLists.txt          # PRIV_REQUIRES esp_driver_gpio esp_driver_ledc esp_timer luminaria
    ├── Kconfig.projbuild       # menu "Lab 06"
    ├── board_config.h
    ├── app_main.c
    ├── botao.c / .h            # ISR e task do botao
    ├── luz.c / .h              # LEDC, segmentos e task da luz
    └── autoteste.c / .h        # gerador de repiques
```

O componente é local porque só este lab o utiliza. Assim, nenhum lock de outro projeto muda. Não há `partitions.csv` nem dependências do Registry.

## 6. Configuração

`sdkconfig.defaults`: alvo `esp32`, flash de 4 MB, DIO, 40 MHz e log INFO, como nos labs anteriores. Nenhuma opção do LEDC precisa mudar. Acrescenta `CONFIG_FREERTOS_HZ=1000`, exigido pela amostragem de 5 ms.

| Opção | Padrão | Faixa | Função |
|---|---|---|---|
| `LAB06_BOTAO_GPIO` | 0 | 0–`SOC_GPIO_IN_RANGE_MAX` | Botão, ativo baixo |
| `LAB06_LED_GPIO` | 2 | 0–`SOC_GPIO_OUT_RANGE_MAX` | Saída PWM |
| `LAB06_LED_ATIVO_ALTO` | y | — | Desligar para LED ligado ao 3V3 |
| `LAB06_DEBOUNCE_MS` | 20 | 5–100 | Tempo de estabilidade exigido |
| `LAB06_LONGO_MS` | 800 | 300–5000 | Duração do toque longo |
| `LAB06_FADE_MS` | 400 | 50–5000 | Duração da transição entre níveis |
| `LAB06_RESPIRAR_MS` | 3000 | 1000–10000 | Ciclo completo do efeito |
| `LAB06_AUTOTESTE` | n | — | Toques simulados no GPIO18 |

`_Static_assert` impede pinos repetidos e toque longo menor que o *debounce*.

### Autoteste

Com a opção ligada, o GPIO18 substitui o botão, em modo entrada e saída. Uma task gera uma sequência conhecida de toques curtos e longos, com repiques ao pressionar e ao soltar, e pulsos curtos demais para valer. Ao final, o log compara eventos esperados e obtidos, mostra quantas bordas a ISR contou e informa `PASSOU` ou `FALHOU`.

## 7. Plano de validação

1. **Testes no host:**
   - botão: toque limpo, repique ao pressionar e ao soltar, pulso curto ignorado, clique, toque longo sem clique e botão já pressionado ao ligar;
   - curva: extremos exatos, sempre crescente e segmentos que terminam no destino.
2. **Build em `esp32`** sem warnings, com o autoteste desligado e ligado; `idf.py size` no README.
3. `build_docker.sh` e `testar_host.sh`, os mesmos comandos do CI.
4. **Placa, se disponível e livre:** gravar com o autoteste e registrar eventos, bordas, frequência real e duração medida dos *fades* em relação à pedida.
5. **Com alguém na bancada:** botão BOOT, transições e efeito "respirar" no LED. Se não for feito, fica registrado como pendente.
6. CI verde no PR antes de marcar o checkbox.

Resultados não medidos não serão apresentados como medidos.

## 8. Estrutura prevista do `README.md`

1. Objetivo e uso da luminária.
2. Hardware e esquema de pinagem.
3. Estrutura de arquivos.
4. *Debounce*: o que é repique, a máquina de estados e a comparação com `vTaskDelay()` na ISR ou na task, *polling* e filtro RC.
5. LEDC: *timer*, canal, tabela de frequência × resolução, curva gama e segmentos.
6. Build, flash e monitor; testes no host.
7. Tarefas, núcleos e uso de memória.
8. `sdkconfig.defaults` e `menuconfig`.
9. Resultado esperado e experimentos.
10. Armadilhas de produção: chamada do LEDC que bloqueia durante o *fade*, duty máximo com resolução máxima, LED ativo baixo, GPIO0 no reset, *debounce* longo demais, PWM parado em *light sleep* e carga acima da corrente do GPIO.
11. Notas para ESP32-C3/C6/S3/P4: sem modo de alta velocidade, resolução máxima de 14 bits em C3 e S3, 6 canais em C3 e C6, `ledc_fade_stop()`, curva gama por hardware em C6 e P4, filtro de *glitch* no GPIO (não substitui o *debounce*) e pino do BOOT.
12. Referências.

## 9. Conclusão da tarefa

Após a aprovação: implementar, validar, marcar só o checkbox do Lab 06 em `plans/README.md`, preencher "Status" e "Resumo" nesta spec, fazer commit `feat(lab-06): ...` e abrir PR para `dev`.

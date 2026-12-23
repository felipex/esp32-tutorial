# TASK-Projeto 1.1 — Especificação

> **Status:** aprovada — implementada; testes no host, build em `esp32` e autoteste em placa validados (2026-12-23); medida com botões ou sensores externos sem teste
> **Resumo:** duas entradas com ISR em IRAM + fila, pareamento e estatística de Welford no componente local `medicao` (10 testes Unity no host), autoteste com GPTimer em 100 µs, 10 ms e 100 ms com erro médio de 0 µs em regime + `README.md`
> **Item do roteiro:** `plans/README.md` → Projeto 1.1 — Cronômetro de Bancada com Eventos e Estatística
> **Alvo:** ESP32 genérico (`esp32`, ESP32-D0WD / DevKit WROOM-32), ESP-IDF v6.1
> **Branch:** `proj-1-1-cronometro-bancada` (a partir da `dev`)
> **Pasta prevista:** `projects/proj_1_1_cronometro_bancada/`

## 1. Objetivo

Construir um cronômetro que mede, em µs, o tempo entre dois eventos elétricos externos (**início** e **fim**) e calcula estatísticas das medidas. Exemplos de uso: tempo entre duas barreiras ópticas, atraso de um relé, tempo entre dois botões.

O projeto reúne o que o Módulo 1 ensinou separadamente:

- **Lab 02:** lógica pura em componente próprio, testada no PC.
- **Lab 04:** fila entre produtor e consumidor, tasks fixadas em núcleo.
- **Lab 05:** ISR curta em IRAM, `esp_timer` como relógio e GPTimer como gerador preciso.

Acrescenta três assuntos: máquina de estados para parear eventos, estatística incremental (média e desvio padrão sem guardar as amostras) e verificação do instrumento contra um intervalo conhecido.

## 2. Escopo

**Dentro do escopo:**

- Duas entradas com ISR na borda de descida, cada uma registrando o instante com `esp_timer_get_time()`.
- Envio das bordas por `xQueue` a uma task no Core 1.
- Pareamento início → fim, com tratamento de repique, fim sem início e fim que nunca chega.
- Por medida: valor em µs, média e desvio padrão parciais. Ao fim de cada lote: média, desvio padrão, mínimo, máximo e contagem.
- **Autoteste sem fiação** (opcional, `menuconfig`): o GPTimer gera nos próprios pinos um par de bordas com intervalo conhecido.
- Testes de unidade no host (target `linux`) da máquina de estados e da estatística.

**Fora do escopo:**

- Display, botões de comando, armazenamento em NVS e envio por rede.
- Captura por hardware (MCPWM/RMT/PCNT), que elimina a latência da ISR: Módulo 2. O README explica quando ela é necessária.
- *Debounce* completo de botões (Lab 06).
- Medição de período ou frequência em um só pino e várias medidas simultâneas.
- Calibração do cristal contra referência externa.
- Mudanças em `components/` da raiz ou em labs concluídos.

## 3. Hardware e pinagem proposta

- 1× ESP32 DevKit V1 de 30 pinos (4 MB de flash) e 1× cabo USB.
- Para medir: 2 botões, ou 2 sensores com saída em coletor/dreno aberto, ligados ao GND. Resistores de 10 kΩ para 3V3 são recomendados com fios longos.
- Para o autoteste: só a placa.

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
| 30 | 3V3 | — | Pull-up externo opcional | — |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (logs) | — |

- Entradas de no máximo **3,3 V**. Sensor de 5 V só com saída em coletor aberto ou conversor de nível.
- No autoteste, os pinos ficam em **dreno aberto com pull-up**: o ESP32 só puxa para GND, portanto botões e saídas em coletor aberto podem continuar ligados. Sensores com saída *push-pull* precisam ser desconectados.

## 4. Arquitetura proposta

```text
Core 1
  GPIO25 (inicio) ─ISR─┐
                       ├─> fila de bordas ─> task "cronometro"
  GPIO26 (fim) ────ISR─┘                       │ pareamento (maquina de estados)
     ^                                         │ estatistica (Welford)
     │ autoteste (opcional)                    └─> ESP_LOG
  GPTimer ─ISR─ gera par de bordas

Core 0
  main_task: cria a fila e a task e termina (nao instala interrupcoes)
```

| Contexto | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| ISRs de GPIO | 1 | interrupção | stack de ISR | Instante + envio à fila |
| ISR do GPTimer (autoteste) | 1 | interrupção | stack de ISR | Gera as bordas |
| `cronometro` | 1 | 10 | 4096 | Instala as ISRs, pareia, calcula e registra |
| `main_task` | 0 | 1 | padrão | Inicialização; `app_main` retorna |

### Pareamento

| Estado | Borda | Ação |
|---|---|---|
| Parado | Início | Guarda o instante e passa a Medindo, salvo se ainda estiver no tempo de rearme |
| Parado | Fim | Ignora e conta como fim sem início |
| Medindo | Início | Ignora e conta como repique (vale a primeira borda) |
| Medindo | Fim | Conclui a medida, volta a Parado e inicia o tempo de rearme |
| Medindo | Nenhuma até o tempo limite | Cancela, avisa no log e volta a Parado |

- As ISRs enviam **bordas**, e o pareamento fica na task. A lógica não roda em ISR e pode ser testada no PC.
- O tempo limite usa o *timeout* do `xQueueReceive()`, sem timer adicional. A verificação também considera o instante da borda recebida, para não aceitar um fim atrasado.
- Se a fila encher, a ISR conta a perda sem bloquear. A task percebe o aumento do contador e **descarta a medida em andamento**, porque o par deixou de ser confiável.
- Limitação documentada: um botão de início solto depois do tempo de rearme pode repicar e iniciar uma medida falsa, cancelada pelo tempo limite. Com sensores isso não ocorre.

### Estatística

- Algoritmo de **Welford**, em `double`, com desvio padrão **amostral** (n − 1). Com uma só amostra, o desvio aparece como indisponível.
- Lote de `CRONO_LOTE` medidas: ao completar, imprime o resumo e recomeça. Valor 0 acumula sem reiniciar.

### Exatidão

- **Resolução:** 1 µs. A latência das ISRs de início e de fim tende a se cancelar na diferença; o que sobra é a variação entre elas.
- **Bordas muito próximas:** a segunda ISR espera a primeira terminar, então há um intervalo mínimo confiável. O README trará o valor observado em placa ou, sem esse teste, apenas a explicação.
- **Ordem em empate:** se as duas bordas já estiverem pendentes, o driver atende primeiro o GPIO de menor número. Por isso o início usa um GPIO menor que o do fim, regra garantida por `_Static_assert`.
- **Autoteste:** o GPTimer e o `esp_timer` usam o mesmo cristal. O teste verifica a cadeia de medição, mas **não** a exatidão absoluta do cristal.

### Autoteste

O alarme periódico do GPTimer (`CRONO_AUTOTESTE_US`, com *auto-reload*) avança uma sequência de fases: baixa o início, baixa o fim, solta os dois e aguarda até completar cerca de 500 ms. O intervalo de referência é exatamente um período do alarme, sem reprogramar o timer na ISR. O resumo do lote mostra também o erro médio em relação à referência.

## 5. Arquivos previstos

```text
projects/proj_1_1_cronometro_bancada/
├── CMakeLists.txt              # MINIMAL_BUILD
├── sdkconfig.defaults
├── dependencies.lock           # gerado pelo build e versionado
├── README.md
├── components/
│   └── medicao/                # logica pura, sem hardware nem FreeRTOS
│       ├── CMakeLists.txt
│       ├── idf_component.yml
│       ├── include/pareamento.h
│       ├── include/estatistica.h
│       ├── pareamento.c
│       ├── estatistica.c
│       └── test_apps/host/     # testes Unity no target linux
└── main/
    ├── CMakeLists.txt          # PRIV_REQUIRES esp_driver_gpio esp_driver_gptimer esp_timer medicao
    ├── Kconfig.projbuild       # menu "Cronometro de Bancada"
    ├── board_config.h
    ├── app_main.c
    ├── cronometro.c / .h       # ISRs, fila e task
    └── autoteste.c / .h        # gerador com GPTimer
```

`medicao` é local ao projeto porque nenhum outro item o utiliza. Não há `partitions.csv` (tabela padrão).

## 6. Configuração

`sdkconfig.defaults`: alvo `esp32`, flash de 4 MB, DIO, 40 MHz e nível de log INFO, como nos labs, mais:

```ini
# ISR do GPTimer (autoteste) roda com a cache da flash desabilitada
CONFIG_GPTIMER_ISR_CACHE_SAFE=y
# gpio_set_level() e chamada dentro dessa ISR, entao precisa estar em IRAM
CONFIG_GPIO_CTRL_FUNC_IN_IRAM=y
```

O serviço de ISR do GPIO usa `ESP_INTR_FLAG_IRAM`.

| Opção | Padrão | Faixa | Função |
|---|---|---|---|
| `CRONO_INICIO_GPIO` | 25 | 0–`SOC_GPIO_IN_RANGE_MAX` | Entrada de início |
| `CRONO_FIM_GPIO` | 26 | 0–`SOC_GPIO_IN_RANGE_MAX` | Entrada de fim |
| `CRONO_REARME_MS` | 50 | 0–5000 | Tempo após uma medida em que novos inícios são ignorados |
| `CRONO_LIMITE_S` | 60 | 1–3600 | Tempo máximo de uma medida |
| `CRONO_LOTE` | 10 | 0–10000 | Medidas por lote (0 = acumula sempre) |
| `CRONO_AUTOTESTE` | n | — | Gera as bordas pelo próprio ESP32 |
| `CRONO_AUTOTESTE_US` | 10000 | 100–100000 | Intervalo de referência |

GPIO34–39 funcionam como entrada, mas exigem pull-up externo e não servem para o autoteste; o build recusa essa última combinação.

## 7. Plano de validação

1. **Testes no host** (Docker `espressif/idf:v6.1`, como no Lab 02):
   - pareamento: medida normal, repique de início, fim sem início, rearme, tempo limite, descarte por perda e intervalo maior que 32 bits de µs;
   - estatística: conjunto com média e desvio conhecidos, uma amostra, amostras iguais e reinício do lote.
2. **Build em `esp32`** sem warnings, com o autoteste desligado e ligado.
3. Conferir no ELF que as ISRs e o que elas chamam estão em IRAM; registrar `idf.py size` no README.
4. **Placa, se disponível** e livre: gravar com o autoteste, em 100 µs, 10 ms e 100 ms, e registrar média, desvio e erro. Verificar antes o que está gravado nela.
5. **Medida com botões ou sensores:** depende de alguém na bancada; se não for feita, fica registrada como pendente.

Resultados não medidos não serão apresentados como medidos.

## 8. Estrutura prevista do `README.md`

1. Objetivo e exemplos de uso.
2. Hardware, esquema de pinagem e ligação dos sensores.
3. Estrutura de arquivos.
4. Como funciona: ISR → fila → task, pareamento, Welford e autoteste.
5. Exatidão e limites: resolução, latência, intervalo mínimo, taxa máxima (limitada pela UART a 115200).
6. Build, flash e monitor; testes no host.
7. Tarefas, núcleos e uso de memória.
8. `sdkconfig.defaults` e `menuconfig`.
9. Resultado esperado.
10. Armadilhas de produção.
11. Notas para ESP32-C3/C6/S3/P4.
12. Referências.

## 9. Conclusão da tarefa

Após a aprovação: implementar, validar, marcar só o checkbox do Projeto 1.1 em `plans/README.md`, preencher "Status" e "Resumo" nesta spec, fazer commit `feat(proj-1.1): ...` e abrir PR para `dev`.

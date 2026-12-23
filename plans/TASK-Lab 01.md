# TASK-Lab 01 — Especificação

> **Status:** aprovada — implementada e build validada em `esp32` (2026-12-23)
> **Item do roteiro:** `plans/README.md` → Lab 01 — Estrutura de Projeto, Logs e Memória
> **Alvo:** ESP32 genérico (`esp32`, ESP32-D0WD / DevKit WROOM-32), ESP-IDF v6.x
> **Pasta prevista:** `labs/lab_01_estrutura_logs_memoria/`

## 1. Objetivo didático

Criar o primeiro projeto ESP-IDF independente da série, demonstrando na prática:

- Estrutura mínima de um projeto (`CMakeLists.txt`, `main/`, `sdkconfig.defaults`, `partitions.csv` e `README.md`).
- Uso correto dos níveis de log (`ESP_LOGE`, `ESP_LOGW`, `ESP_LOGI`, `ESP_LOGD`, `ESP_LOGV`), incluindo `TAG`, filtro por módulo com `esp_log_level_set` e efeito dos níveis de compilação/execução.
- Coleta e interpretação de memória em runtime: heap livre total, maior bloco contíguo, menor marca d'água do heap e efeito de uma alocação temporária com `heap_caps_*`.
- Noções básicas de informações do chip e da flash (`esp_chip_info`, tamanho da flash) e por que a tabela de partições importa.

## 2. Escopo

**Dentro do escopo:**

- Projeto compilável com `idf.py set-target esp32 && idf.py build`.
- Tabela de partições customizada (`partitions.csv`) com NVS, PHY e aplicação `factory`, compatível com flash de 4 MB.
- Rotina de inicialização que exibe informações do chip/flash/partição e heap inicial.
- Rotina periódica leve (task única no Core 1 ou `esp_timer`) exibindo heap em intervalos configuráveis, sem bloquear o sistema por longos períodos.
- Demonstração de logs em todos os níveis e explicação de quais aparecem com o nível padrão.
- `README.md` completo em português, incluindo esquema de pinagem da placa.

**Fora do escopo:**

- Multiprocessamento avançado, ISRs, periféricos externos, conectividade ou NVS com dados persistidos.
- Componentes reutilizáveis em `components/` (ficam para o Lab 02).
- Docker/CI (Lab 03).

## 3. Hardware e pinagem proposta

Hardware mínimo:

- 1× ESP32 DevKit V1 de 30 pinos (ESP32-D0WD), 4 MB de flash.
- Cabo USB para alimentação, flash e monitor serial.

Nenhum componente externo é obrigatório. O LED onboard (GPIO2 na maioria das DevKits WROOM-32) pode ser usado apenas como indicação visual opcional do ciclo de log; não é requisito funcional.

Esquema previsto para o `README.md` (tabela pino físico ↔ GPIO ↔ função ↔ ligação):

| Pino físico (DevKit 30 pinos) | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| 1 | EN | — | Reset | Pull-up onboard |
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação 5 V | Entrada do regulador |
| 30 | 3V3 | — | Saída 3,3 V | Não conectar cargas externas |
| 18 | TX0 | GPIO1 | UART0 TX | Ponte USB-serial |
| 19 | RX0 | GPIO3 | UART0 RX | Ponte USB-serial |
| 27 | D2 | 2 | LED onboard (opcional) | Strapping; não usado pelo firmware |
| — | BOOT | 0 | Botão de boot/download | GPIO0 não exposto no header |
| — | USB | — | UART0 / alimentação / flash | Monitor serial |

## 4. Arquitetura proposta

- **Uma task principal** (`app_main` permanece ativa, sem tarefas adicionais complexas), prioridade padrão, núcleo não fixado (ou fixado no Core 1 para já introduzir o conceito de afinidade sem concorrência).
- Laço principal com `vTaskDelay(pdMS_TO_TICKS(intervalo_ms))`; intervalo configurável por `Kconfig` ou constante em header de configuração com padrão de 5 s.
- A cada ciclo: log em nível `INFO` com heap livre, maior bloco livre, mínimo histórico e quantidade de blocos; periodicamente (ex.: a cada 5 ciclos) demonstrar alocação temporária de um buffer e logar o delta de heap antes/depois, liberando em seguida.
- Demonstração de níveis de log na inicialização, com `esp_log_level_set` para um módulo de exemplo, e logs `DEBUG`/`VERBOSE` que só aparecem com nível correspondente.
- Tratamento explícito de `esp_err_t` em chamadas que retornam erro (ex.: informações de flash); `ESP_ERROR_CHECK` apenas onde a falha é fatal na inicialização.
- Sem ISRs, sem callbacks de rede e sem alocação dentro de contexto crítico.
- `main/board_log_demo.c/.h` ou `main/app_main.c` + header de configuração em `main/board_config.h`. Decisão final: manter em `main/app_main.c` + `main/board_config.h` para simplicidade didática, com `TAG` por módulo.

## 5. Arquivos previstos

```text
labs/lab_01_estrutura_logs_memoria/
├── CMakeLists.txt
├── partitions.csv
├── sdkconfig.defaults
├── README.md
└── main/
    ├── CMakeLists.txt
    ├── app_main.c
    └── board_config.h
```

## 6. Configuração e build

- `sdkconfig.defaults`:
  - `CONFIG_IDF_TARGET="esp32"` quando suportado/documentado.
  - `CONFIG_PARTITION_TABLE_CUSTOM=y` e `CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"`.
  - `CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y`.
  - `CONFIG_LOG_DEFAULT_LEVEL_INFO=y` e `CONFIG_LOG_MAXIMUM_LEVEL_DEBUG=y` (ou `VERBOSE`) para permitir demonstrar filtros em runtime, documentando a diferença entre nível de compilação e nível de execução.
  - Configurações de FreeRTOS/pilha apenas se necessárias; evitar excesso de defaults.
- `partitions.csv` proposta para 4 MB:
  - `nvs` (`data/nvs`) 0x6000 (24 KB)
  - `phy_init` (`data/phy`) 0x1000 (4 KB)
  - `factory` (`app/factory`) 0x100000 (1 MB)
  - espaço restante livre (ou partição `storage` opcional de teste não usada) — spec final deve manter tabela simples e válida.
- Build validado com:
  ```bash
  source ~/.espressif/tools/activate_idf_v6.1.sh
  cd labs/lab_01_estrutura_logs_memoria
  idf.py set-target esp32
  idf.py build
  ```
- Não versionar `build/`, `sdkconfig`, `sdkconfig.old` nem `managed_components/`.

## 7. Plano de validação

1. Build limpo em `esp32` sem warnings relevantes (ou documentar warnings conhecidos).
2. Conferir no `build/` a geração correta da tabela de partições customizada.
3. Se houver placa conectada: `idf.py -p /dev/ttyUSB0 flash monitor`, verificar:
   - logs de inicialização com chip, flash e heap;
   - aparição de `E/W/I` com `CONFIG_LOG_DEFAULT_LEVEL_INFO`;
   - `D/V` ocultos por padrão e visíveis após `esp_log_level_set(..., ESP_LOG_DEBUG)` (conforme demonstração);
   - leituras periódicas de heap estáveis (sem vazamento aparente após a alocação temporária).
4. Sem placa: registrar no `README.md` que a validação foi apenas de build.
5. Somente após build validado + `README.md` completo: marcar `Lab 01` em `plans/README.md` como `\[x\]` e atualizar a seção "Progresso".

## 8. Estrutura prevista do `README.md`

1. Título e objetivo.
2. Hardware necessário e esquema de pinagem da placa (tabela pino físico ↔ GPIO ↔ função ↔ ligação, diagrama ASCII, avisos de strapping e variantes de DevKit).
3. Estrutura de arquivos e papel de cada um (`CMakeLists.txt`, `sdkconfig.defaults`, `partitions.csv`).
4. Explicação do código: logs, heap, informações de chip e laço principal.
5. Comandos de build, flash e monitor (incluindo ativação do ambiente EIM).
6. Arquitetura de tasks, núcleo(s) e uso de memória.
7. Explicação das opções de `sdkconfig.defaults` / `menuconfig`.
8. Resultados esperados no monitor serial.
9. Armadilhas de produção (logs em excesso, `ESP_LOGx` em ISR, heap fragmentado, tabela de partições, `sdkconfig` antigo sobrepondo defaults).
10. Notas curtas de portabilidade para ESP32-C3/C6/S3/P4 quando aplicável (pinagem, USB/console, flash).

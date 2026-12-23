# TASK-Lab 01 — Especificação

> **Status:** aprovada — implementada e build validada em `esp32` (2026-12-23)
> **Revisão 1 (2026-12-23):** aprovada — implementada e build validada em `esp32` (somente build, sem placa) — ver seção 9.
> **Resumo:** código + `README.md`, build validado em `esp32` em 2026-12-23; revisão 1 com reset reason, app desc, partições, heap por capacidade, stack watermark e `idf.py size`, build validado em 2026-12-23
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

## 9. Revisão 1 — correções e melhorias (aprovada)

Revisão pedida após a conclusão do lab. O escopo continua sendo "estrutura, logs e memória"; nada de tasks extras, ISRs ou periféricos. Branch: `lab-01-revisao`.

### 9.1 Correções no `README.md` / código

1. Notas de portabilidade: corrigir núcleos (ESP32/S3: 2 núcleos Xtensa; C3: 1 núcleo RISC-V; C6: 1 núcleo HP + 1 núcleo LP; P4: 2 núcleos RISC-V HP + 1 LP, sem rádio).
2. Pinos de strapping do ESP32: GPIO0, 2, **5**, 12 e 15. Incluir o GPIO5 (pino físico 23) na tabela de pinagem e nas armadilhas.
3. `app_main.c`: trocar a mensagem confusa `"nivel atual da TAG=%s e INFO"` por uma frase clara sobre o nível padrão.
4. Comando `/dev/ttyACM0` sai da seção de build (o ESP32 genérico usa conversor USB-UART → `/dev/ttyUSB*`) e fica só nas notas de portabilidade.

### 9.2 Melhorias no código (`main/app_main.c`)

| Item | O que entra | API |
|---|---|---|
| A | Log periódico passa a mostrar o **high watermark** da pilha da task `main` (em bytes; no ESP-IDF a pilha é contada em bytes) | `uxTaskGetStackHighWaterMark(NULL)` |
| B | No boot, **motivo do reset** com nome legível (power-on, software, panic, brownout, watchdogs, deep sleep…) e alerta `ESP_LOGW` para resets anormais | `esp_reset_reason()` |
| C | No boot, **descrição do app**: projeto, versão, versão do IDF, data/hora do build e SHA-256 do ELF (curto). A versão vem de `PROJECT_VER` definido no `CMakeLists.txt` raiz (`1.1.0`) | `esp_app_get_description()`, `esp_app_get_elf_sha256()` |
| D | **Listar todas as partições** (label, tipo, subtipo, offset, tamanho) com iterador, liberado ao final, substituindo a busca só por `factory`/`nvs` | `esp_partition_find(ESP_PARTITION_TYPE_ANY, …)`, `esp_partition_get()`, `esp_partition_next()`, `esp_partition_iterator_release()` |
| E | No boot, **heap por capacidade**: livre/total para `MALLOC_CAP_INTERNAL`, `MALLOC_CAP_DMA`, `MALLOC_CAP_EXEC` (IRAM) e `MALLOC_CAP_8BIT`, seguido de um dump detalhado único das regiões internas | `heap_caps_get_free_size()`, `heap_caps_get_total_size()`, `heap_caps_print_heap_info(MALLOC_CAP_INTERNAL)` |
| G (código) | Após liberar o buffer da demo, verificar a integridade do heap e logar `ESP_LOGE` se houver corrupção | `heap_caps_check_integrity_all(true)` |

Organização: continua em `main/app_main.c` + `main/board_config.h`, uma função por bloco (`log_app_info`, `log_reset_reason`, `log_partitions`, `log_heap_by_caps`, …). Novas constantes em `board_config.h` só se necessário. O `heap_caps_print_heap_info()` usa `printf`, por isso roda uma única vez no boot.

### 9.3 Arquivos alterados

- `CMakeLists.txt` (raiz): `set(PROJECT_VER "1.1.0")` antes de `project()`.
- `main/CMakeLists.txt`: `PRIV_REQUIRES` ganha `esp_app_format` (necessário com `MINIMAL_BUILD`).
- `main/app_main.c`: itens 9.1.3 e A–E, G.
- `README.md`: correções 9.1 e as seções abaixo.
- `sdkconfig.defaults` e `partitions.csv`: **sem mudança**.

### 9.4 Novidades no `README.md`

- **F — Tamanho do firmware no build**: `idf.py size`, `idf.py size-components` e `idf.py size-files`, explicando DRAM, IRAM, flash code/rodata e como relacionar com o heap visto em runtime.
- **G — Armadilhas (texto)**: heap poisoning (`CONFIG_HEAP_POISONING_LIGHT`/`COMPREHENSIVE`) e `heap_caps_check_integrity_all()` para achar corrupção; formato de log v2 (`CONFIG_LOG_VERSION_2`) para reduzir o binário em produção; custo de `heap_caps_print_heap_info()`/`printf` na pilha.
- Explicação dos itens A–E na seção "Como o código funciona", das capacidades de heap do ESP32 (DRAM, IRAM, DMA) e da importância do motivo do reset em campo.
- "Resultado esperado no monitor" atualizado; "Tarefas, núcleos e memória" atualizado com o novo tamanho do binário e o high watermark observado/esperado.

### 9.5 Validação

1. Build limpo (`rm -f sdkconfig && idf.py set-target esp32 && idf.py build`) sem warnings.
2. `idf.py size` executado e números registrados no README.
3. Conferir se a pilha da `main` (3584 bytes) continua suficiente; se o dump de heap exigir mais, aumentar `CONFIG_ESP_MAIN_TASK_STACK_SIZE` em `sdkconfig.defaults` e documentar (única mudança permitida nos defaults).
4. Sem placa conectada, registrar que a validação foi apenas de build.
5. Atualizar a linha do Lab 01 em "Progresso" (`plans/README.md`) mencionando a revisão; commit `feat(lab-01): ...` e PR para `main`.


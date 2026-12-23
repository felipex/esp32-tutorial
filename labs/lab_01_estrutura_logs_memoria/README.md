# Lab 01 — Estrutura de Projeto, Logs e Memória

Projeto ESP-IDF v6.x para ESP32 genérico (ESP32-D0WD / DevKit WROOM-32) que demonstra a estrutura mínima de um projeto, níveis de log, leitura de informações do chip/flash, tabela de partições customizada e inspeção de heap em runtime.

## Objetivo

- Entender o papel de `CMakeLists.txt`, `main/CMakeLists.txt`, `sdkconfig.defaults` e `partitions.csv`.
- Usar os níveis `ESP_LOGE`, `ESP_LOGW`, `ESP_LOGI`, `ESP_LOGD` e `ESP_LOGV`, além de `esp_log_level_set()` por tag.
- Medir heap livre, maior bloco contíguo, mínimo histórico e blocos livres com `heap_caps_get_info()`.
- Observar o efeito de uma alocação temporária de 4 KB e sua liberação.
- Verificar informações do chip (`esp_chip_info`), tamanho da flash (`esp_flash_get_size`) e partições `factory`/`nvs` (`esp_partition_find_first`).
- Compilar e monitorar usando ESP-IDF v6.1 instalado via EIM.

## Hardware e esquema de pinagem

Material necessário:

- 1× ESP32 DevKit V1 de **30 pinos** (DOIT / ESP32-D0WD, 4 MB de flash).
- 1× cabo USB para alimentação, gravação e monitor serial.
- Nenhum componente externo é necessário; o firmware não aciona GPIOs.

O esquema abaixo segue a placa **ESP32 DevKit V1 de 30 pinos**, com o conector USB para baixo e a antena para cima. A numeração física considerada é: coluna esquerda de cima para baixo = pinos 1–15; coluna direita de cima para baixo = pinos 16–30. Alguns fabricantes imprimem os rótulos apenas com o nome do GPIO (ex.: `D2`) — confira o silkscreen da sua placa, pois pode haver variações de layout.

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
          D25    8 |                      | 23  D5  (GPIO5)
          D26    9 |                      | 24  TX2 (GPIO17)
          D27   10 |                      | 25  RX2 (GPIO16)
          D14   11 |                      | 26  D4  (GPIO4)
          D12   12 |                      | 27  D2  (GPIO2 / LED onboard*)
          D13   13 |                      | 28  D15 (GPIO15)
          GND   14 |                      | 29  GND
          VIN   15 |                      | 30  3V3
                   +----------------------+
                       [ USB micro-B ]
       * LED onboard presente na maioria das DevKits V1; não usado neste lab.
       * GPIO0 fica apenas no botão BOOT/strapping desta placa (não exposto no header).
```

Pinos relevantes para este lab:

| Pino físico | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| 1 | EN | — | Reset do chip | Pull-up onboard; botão EN na placa |
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação 5 V (USB ou fonte externa) | Entrada do regulador onboard; também chamado de 5V |
| 30 | 3V3 | — | Saída do regulador de 3,3 V | Usada apenas para periféricos externos, não neste lab |
| 18 | TX0 | GPIO1 | UART0 TX (ponte USB-serial) | Usado para logs/monitor |
| 19 | RX0 | GPIO3 | UART0 RX (ponte USB-serial) | Programação e monitor |
| 27 | D2 | 2 | LED onboard (opcional) | Pino de strapping; não é usado pelo firmware |
| — | BOOT | 0 | Botão BOOT / strapping | **Não use como saída**; pressionado no boot entra em download mode |
| — | USB | — | Alimentação, gravamento e monitor serial | Conecta ao chip via conversor USB-UART (CP2102/CH340) |

Notas de segurança elétrica:

- Todos os GPIOs são **3,3 V**; não aplicar 5 V em GPIOs.
- Evite cargas que consumam mais do que o regulador onboard suporta; para motores/relés use fonte externa e driver adequado.
- `D12` (GPIO12/MTDI) seleciona a tensão de flash no boot; se puxado para alto, pode causar falha de boot em módulos de 3,3 V.
- Nesta placa de 30 pinos, `GPIO0` não está no header: o modo de gravação é acionado pelo botão **BOOT** junto com o **EN**.

## Estrutura de arquivos

```text
labs/lab_01_estrutura_logs_memoria/
├── CMakeLists.txt          # Projeto ESP-IDF; MINIMAL_BUILD para incluir só o necessário
├── partitions.csv          # Tabela customizada de 4 MB (nvs, phy_init, factory)
├── sdkconfig.defaults      # Defaults de flash, tabela de partições e níveis de log
└── main/
    ├── CMakeLists.txt      # Registra app_main.c e dependências (esp_hw_support, spi_flash, esp_partition)
    ├── board_config.h      # Constantes do lab: intervalo, tamanho do buffer e frequência da demo
    └── app_main.c          # Lógica principal
```

## Como o código funciona

### Logs

- `TAG` (`LAB01`) identifica os logs do módulo principal; `TAG_DEMO` (`LAB01_DEMO`) é usada para demonstrar filtro por tag.
- Na inicialização são emitidas mensagens `E`, `W`, `I`, `D` e `V`.
- Com `CONFIG_LOG_DEFAULT_LEVEL_INFO=y`, apenas `E`, `W` e `I` aparecem por padrão.
- Em runtime, `esp_log_level_set(TAG_DEMO, ESP_LOG_DEBUG)` libera `D`, e depois `ESP_LOG_VERBOSE` libera `V`; o nível é então restaurado para `INFO`.
- `CONFIG_LOG_MAXIMUM_LEVEL_VERBOSE=y` permite subir o nível em runtime; sem esse símbolo, mensagens acima do máximo seriam removidas na compilação.

### Heap

`log_heap_snapshot()` usa `heap_caps_get_info(&info, MALLOC_CAP_8BIT)` e mostra:

- `total_free_bytes` — total livre no heap atual.
- `largest_free_block` — maior bloco contíguo alocável (indica fragmentação).
- `minimum_free_bytes` — menor valor histórico de heap livre.
- `free_blocks` — quantidade de blocos livres.

A cada 5 ciclos (`APP_HEAP_DEMO_EVERY_N_CYCLES`), `demo_heap_allocation()` aloca 4096 bytes com `heap_caps_malloc(..., MALLOC_CAP_8BIT)`, registra o heap, libera com `heap_caps_free()` e registra novamente. O par antes/depois deve voltar ao mesmo patamar.

### Chip, flash e partições

- `esp_chip_info()` informa modelo, núcleos, revisão e features do silício.
- `esp_flash_get_size(NULL, &flash_size)` reporta o tamanho da flash (esperado: 4 MB).
- `esp_partition_find_first()` localiza as partições `factory` (app) e `nvs` da tabela customizada e exibe offset/tamanho. O erro de qualquer chamada que retorna `esp_err_t` é tratado e registrado com `ESP_LOGE`.

## Build, flash e monitor

Ative o ambiente do ESP-IDF v6.1 via EIM no mesmo shell do comando:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
cd labs/lab_01_estrutura_logs_memoria
idf.py set-target esp32
idf.py build
```

Para gravar e monitorar (ajuste a porta):

```bash
idf.py -p /dev/ttyUSB0 flash monitor
# ou, em placas com USB nativo/CDC:
idf.py -p /dev/ttyACM0 flash monitor
```

Saia do monitor com `Ctrl+]`. Se alterar `sdkconfig.defaults`, remova o `sdkconfig` gerado antes de reconfigurar, pois um `sdkconfig` existente prevalece sobre os defaults:

```bash
rm -f sdkconfig
idf.py set-target esp32 && idf.py build
```

## Tarefas, núcleos e memória

- Existe apenas a task `main` criada pelo ESP-IDF; `app_main()` permanece viva no laço principal, usando `vTaskDelay()` e sem ocupar a CPU em espera ativa.
- Por padrão do ESP-IDF v6.1, a task `main` roda fixada no **Core 0** (`CONFIG_ESP_MAIN_TASK_AFFINITY_CPU0=y`) com pilha de **3584 bytes** (`CONFIG_ESP_MAIN_TASK_STACK_SIZE`).
- Não há ISRs, callbacks de evento nem tasks adicionais neste lab.
- O binário gerado tem cerca de 130 KB (`0x20500` bytes), ocupando ~13% da partição `factory` de 1 MB (≈87% livre).
- O heap interno é consultado a cada 5 s; a alocação temporária de 4 KB é sempre liberada no mesmo ciclo.

## `sdkconfig.defaults` e `menuconfig`

| Opção | Valor | Por quê |
|---|---|---|
| `CONFIG_IDF_TARGET` | `"esp32"` | Alvo padrão da série (ESP32-D0WD) |
| `CONFIG_ESPTOOLPY_FLASHSIZE_4MB` | `y` | Tamanho típico do módulo WROOM-32 |
| `CONFIG_PARTITION_TABLE_CUSTOM` | `y` | Usa `partitions.csv` em vez da tabela padrão |
| `CONFIG_PARTITION_TABLE_CUSTOM_FILENAME` | `"partitions.csv"` | Nome do arquivo da tabela |
| `CONFIG_LOG_DEFAULT_LEVEL_INFO` | `y` | Nível inicial de log em runtime |
| `CONFIG_LOG_MAXIMUM_LEVEL_VERBOSE` | `y` | Permite habilitar `DEBUG`/`VERBOSE` em runtime |

Para inspecionar ou alterar visualmente:

```bash
idf.py menuconfig
# Component config -> Log output -> Default log verbosity / Maximum log verbosity
# Partition Table -> Custom partition CSV file
```

Toda mudança feita no `menuconfig` deve ser refletida em `sdkconfig.defaults` para build reproduzível.

Tabela de partições (`partitions.csv`, flash 4 MB):

| Partição | Tipo/Subtipo | Offset | Tamanho |
|---|---|---|---|
| `nvs` | `data/nvs` | `0x9000` | 24 KB (`0x6000`) |
| `phy_init` | `data/phy` | `0xf000` | 4 KB (`0x1000`) |
| `factory` | `app/factory` | `0x10000` | 1 MB (`0x100000`) |

O restante da flash fica livre para futuras partições (ex.: `ota_0`/`ota_1`, LittleFS) nos próximos labs.

## Resultado esperado no monitor

Além dos logs de boot do bootloader e do IDF, o app deve imprimir algo semelhante a:

```text
I (xxx) LAB01: Lab 01 iniciado: estrutura, logs e memoria
I (xxx) LAB01: Chip: ESP32, 2 core(s), revisao 3.0, features 0x00000032
I (xxx) LAB01: Flash detectada: 4 MB
I (xxx) LAB01: Particao factory: offset 0x00010000, tamanho 1048576 bytes
I (xxx) LAB01: Particao NVS: offset 0x00009000, tamanho 24576 bytes
I (xxx) LAB01: Heap inicial: livre=..., maior bloco=..., minimo historico=..., blocos livres=...
I (xxx) LAB01: Demonstracao de niveis (nivel atual da TAG=LAB01 e INFO): E/W/I visiveis, D/V ocultos
E (xxx) LAB01_DEMO: [E] Mensagem de erro (sempre visivel se nivel >= ERROR)
W (xxx) LAB01_DEMO: [W] Mensagem de alerta
I (xxx) LAB01_DEMO: [I] Mensagem informativa
I (xxx) LAB01: Nivel de LAB01_DEMO alterado para DEBUG em runtime:
D (xxx) LAB01_DEMO: [D] Mensagem de debug visivel apos esp_log_level_set(..., DEBUG)
I (xxx) LAB01: Nivel de LAB01_DEMO alterado para VERBOSE em runtime:
V (xxx) LAB01_DEMO: [V] Mensagem verbose visivel apos esp_log_level_set(..., VERBOSE)
I (xxx) LAB01: Heap periodico: livre=...
...
I (xxx) LAB01: Ciclo 5: demonstrando alocacao temporaria de 4096 bytes
I (xxx) LAB01: Heap antes da alocacao: ...
I (xxx) LAB01: Heap com buffer alocado: ...
I (xxx) LAB01: Heap apos liberar buffer: ...
```

Os valores exatos de heap e endereços variam entre builds e revisões do IDF; o comportamento esperado é que `D`/`V` iniciais não apareçam e que o heap após a liberação retorne ao nível anterior (a diferença residual, se houver, é mínima).

## Armadilhas de produção

- **Log em excesso**: `ESP_LOGx` é lento e pode consumir pilha/tempo; em laços rápidos ou ISRs prefira contadores e log em baixa frequência. Nunca chame `ESP_LOGx` dentro de ISR.
- **Nível compilado vs. runtime**: se `CONFIG_LOG_MAXIMUM_LEVEL` for menor que o nível desejado, `esp_log_level_set()` não consegue reativar logs removidos na compilação.
- **Heap fragmentado**: `total_free_bytes` grande não garante alocação grande; acompanhe `largest_free_block`. Evite alocações dinâmicas recorrentes no runtime.
- **Tabela de partições**: alterar offsets/tamanhos exige regravar a tabela (`idf.py flash` já grava `partition-table.bin`) e apagar a flash se a NVS antiga ficar incompatível.
- **`sdkconfig` antigo**: um `sdkconfig` existente sobrepõe `sdkconfig.defaults`; em builds limpos/CI remova-o antes de configurar.
- **Pinos de strapping**: `GPIO0`, `GPIO2`, `GPIO12` e `GPIO15` afetam o boot; revise o uso antes de conectar cargas externas.
- **Stack da task `main`**: 3584 bytes é suficiente aqui, mas logs formatados com buffers grandes ou APIs que usam muita pilha podem exigir aumento em `menuconfig`.

## Notas de portabilidade (ESP32-C3/C6/S3/P4)

- **Console/USB**: no ESP32 clássico o monitor usa UART0 através do conversor USB-UART. Em C3/C6/S3, algumas placas expõem USB Serial/JTAG nativo (GPIO18/19 em C3, etc.) e o console pode estar em USB CDC/JTAG; em S3 há também USB OTG. Ajuste a porta (`/dev/ttyACM*` ou `ttyUSB*`) e, se necessário, `CONFIG_ESP_CONSOLE_*` em `sdkconfig.defaults`.
- **Flash**: C3/C6/S3 podem ter 4 MB ou mais e o alvo muda com `idf.py set-target esp32c3|esp32c6|esp32s3|esp32p4`; ajuste `CONFIG_ESPTOOLPY_FLASHSIZE_*` e a tabela conforme o módulo.
- **Número de núcleos**: ESP32/S3 têm 2 núcleos; C3/C6/P4 têm 1 núcleo (P4 é RISC-V dual-core em versões específicas, sem Wi-Fi). A afinidade padrão da task `main` e a arquitetura de tarefas devem ser revistas.
- **Memória**: o total de DRAM/heap varia bastante entre variantes (C3 tem menos SRAM interna); os números exibidos pelo lab mudam, mas a API `heap_caps_get_info` é a mesma.
- **Pinos**: a pinagem física da DevKit não é transferível; consulte o datasheet da placa e evite pinos de strapping específicos de cada chip.

## Referências

- [ESP-IDF v6.1 — Logging library](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/log.html)
- [ESP-IDF v6.1 — Heap Memory Allocation](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/mem_alloc.html)
- [ESP-IDF v6.1 — Partition Tables](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/partition-tables.html)
- [ESP-IDF v6.1 — System API (`esp_chip_info`, informações do sistema)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/system.html)

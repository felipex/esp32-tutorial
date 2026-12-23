# Lab 01 — Estrutura de Projeto, Logs e Memória

Projeto ESP-IDF v6.x para ESP32 genérico (ESP32-D0WD / DevKit WROOM-32) que demonstra a estrutura mínima de um projeto, níveis de log, leitura de informações do chip/flash, tabela de partições customizada e inspeção de heap em runtime.

## Objetivo

- Entender o papel de `CMakeLists.txt`, `main/CMakeLists.txt`, `sdkconfig.defaults` e `partitions.csv`.
- Usar os níveis `ESP_LOGE`, `ESP_LOGW`, `ESP_LOGI`, `ESP_LOGD` e `ESP_LOGV`, além de `esp_log_level_set()` por tag.
- Medir heap livre, maior bloco contíguo, mínimo histórico e blocos livres com `heap_caps_get_info()`.
- Observar o efeito de uma alocação temporária de 4 KB e sua liberação, com verificação de integridade do heap.
- Comparar o heap por capacidade (`MALLOC_CAP_8BIT`, `INTERNAL`, `DMA`, `EXEC`) e medir o *high watermark* da pilha da task `main`.
- Identificar o firmware em execução (`esp_app_get_description`) e o motivo do último reset (`esp_reset_reason`).
- Verificar informações do chip (`esp_chip_info`), tamanho da flash (`esp_flash_get_size`) e listar toda a tabela de partições (`esp_partition_find`).
- Ler o uso de flash, IRAM e DRAM no build com `idf.py size`.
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
          D25    8 |                      | 23  D5  (GPIO5 / strapping)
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
| 23 | D5 | 5 | Livre | Pino de strapping (timing do SDIO slave); evite pull-down externo no boot |
| 27 | D2 | 2 | LED onboard (opcional) | Pino de strapping; não é usado pelo firmware |
| 28 | D15 | 15 | Livre | Pino de strapping (log do ROM bootloader / timing SDIO) |
| — | BOOT | 0 | Botão BOOT / strapping | **Não use como saída**; pressionado no boot entra em download mode |
| — | USB | — | Alimentação, gravamento e monitor serial | Conecta ao chip via conversor USB-UART (CP2102/CH340) |

Notas de segurança elétrica:

- Todos os GPIOs são **3,3 V**; não aplicar 5 V em GPIOs.
- Evite cargas que consumam mais do que o regulador onboard suporta; para motores/relés use fonte externa e driver adequado.
- Pinos de strapping do ESP32: **GPIO0, GPIO2, GPIO5, GPIO12 e GPIO15**. O nível deles no reset define o modo de boot, a tensão da flash e o timing do SDIO.
- `D12` (GPIO12/MTDI) seleciona a tensão de flash no boot; se puxado para alto, pode causar falha de boot em módulos de 3,3 V.
- Nesta placa de 30 pinos, `GPIO0` não está no header: o modo de gravação é acionado pelo botão **BOOT** junto com o **EN**.

## Estrutura de arquivos

```text
labs/lab_01_estrutura_logs_memoria/
├── CMakeLists.txt          # Projeto ESP-IDF; PROJECT_VER e MINIMAL_BUILD
├── partitions.csv          # Tabela customizada de 4 MB (nvs, phy_init, factory)
├── sdkconfig.defaults      # Defaults de flash, tabela de partições e níveis de log
└── main/
    ├── CMakeLists.txt      # Registra app_main.c e dependências (esp_hw_support, spi_flash, esp_partition, esp_app_format, esp_system)
    ├── board_config.h      # Constantes do lab: intervalo, buffer, frequência da demo e tamanho do SHA exibido
    └── app_main.c          # Lógica principal
```

## Como o código funciona

Sequência do `app_main()`: descrição do app → motivo do reset → chip/flash → partições → heap por capacidade → heap inicial → demo de logs → laço periódico.

### Identificação do firmware

`log_app_info()` lê `esp_app_get_description()`, a estrutura `esp_app_desc_t` gravada na seção `.appdesc` do binário:

- `project_name` e `version`: a versão vem de `set(PROJECT_VER "1.1.0")` no `CMakeLists.txt` raiz. Sem `PROJECT_VER`, o IDF usa o arquivo `version.txt` ou o `git describe` do repositório.
- `idf_ver`, `date` e `time`: versão do ESP-IDF e momento do build.
- SHA-256 do ELF (`esp_app_get_elf_sha256`), exibido com 16 caracteres (`APP_ELF_SHA_PRINT_LEN`). É o mesmo hash que o `idf.py monitor` usa para conferir se o ELF local corresponde ao firmware gravado.

Saber exatamente qual firmware está rodando é a base para suporte em campo e para OTA (Lab 21).

### Motivo do reset

`log_reset_reason()` traduz `esp_reset_reason()` para texto. Power-on, software e deep sleep saem em `INFO`; panic, watchdogs e brownout saem em `WARN`, porque indicam falha. Em produção esse valor costuma ser enviado à telemetria: um aparelho que reinicia por brownout tem problema de alimentação, não de software.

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

- `pilha main livre (min)` — *high watermark* de `uxTaskGetStackHighWaterMark(NULL)`: o menor espaço livre que a pilha da task atual já teve. No ESP-IDF a unidade é **byte** (no FreeRTOS "puro" seria palavra). Se esse número se aproximar de zero, aumente `CONFIG_ESP_MAIN_TASK_STACK_SIZE` antes que ocorra *stack overflow*.

A cada 5 ciclos (`APP_HEAP_DEMO_EVERY_N_CYCLES`), `demo_heap_allocation()` aloca 4096 bytes com `heap_caps_malloc(..., MALLOC_CAP_8BIT)`, registra o heap, libera com `heap_caps_free()` e registra novamente. O par antes/depois deve voltar ao mesmo patamar. Em seguida, `heap_caps_check_integrity_all(true)` percorre todos os heaps e acusa (`ESP_LOGE`) se algum cabeçalho de bloco foi corrompido.

### Heap por capacidade

O ESP32 não tem "um" heap: a SRAM interna é dividida em regiões com propriedades diferentes, e cada alocação pede uma **capacidade** (`MALLOC_CAP_*`). `log_heap_by_caps()` mostra livre/total de cada uma com `heap_caps_get_free_size()` e `heap_caps_get_total_size()`:

| Capacidade | Significado | Uso típico |
|---|---|---|
| `MALLOC_CAP_8BIT` | Memória acessível byte a byte (DRAM; inclui PSRAM se houver) | `malloc()` comum |
| `MALLOC_CAP_INTERNAL` | Apenas SRAM interna (exclui PSRAM) | Dados que precisam de acesso rápido ou de cache desligado |
| `MALLOC_CAP_DMA` | Memória que os periféricos alcançam por DMA | Buffers de SPI, I2S, ADC contínuo |
| `MALLOC_CAP_EXEC` | IRAM executável (acesso apenas em 32 bits) | Código carregado em runtime; não serve para dados por byte |

Depois disso, `heap_caps_print_heap_info(MALLOC_CAP_INTERNAL)` imprime cada região interna (endereço, tamanho, livre, maior bloco). Ela escreve com `printf` e gasta pilha, por isso roda **uma vez** no boot.

### Chip, flash e partições

- `esp_chip_info()` informa modelo, núcleos, revisão e features do silício.
- `esp_flash_get_size(NULL, &flash_size)` reporta o tamanho da flash (esperado: 4 MB).
- `log_partitions()` percorre **toda** a tabela com `esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, NULL)` + `esp_partition_get()` / `esp_partition_next()` e mostra label, tipo, subtipo, offset e tamanho. Quando a lista termina, `esp_partition_next()` libera o iterador e retorna `NULL`; o `esp_partition_iterator_release()` ao final mantém o padrão seguro caso o laço seja interrompido antes. Ao editar `partitions.csv`, é aqui que se confere o resultado.
- O erro de qualquer chamada que retorna `esp_err_t` é tratado e registrado com `ESP_LOGE`.

## Build, flash e monitor

Ative o ambiente do ESP-IDF v6.1 via EIM no mesmo shell do comando:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
cd labs/lab_01_estrutura_logs_memoria
idf.py set-target esp32
idf.py build
```

Para gravar e monitorar (ajuste a porta; a DevKit usa um conversor USB-UART, que aparece como `/dev/ttyUSB*`):

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

Saia do monitor com `Ctrl+]`. Se alterar `sdkconfig.defaults`, remova o `sdkconfig` gerado antes de reconfigurar, pois um `sdkconfig` existente prevalece sobre os defaults:

```bash
rm -f sdkconfig
idf.py set-target esp32 && idf.py build
```

## Tamanho do firmware no build (`idf.py size`)

O heap visto em runtime é o que sobra depois que o firmware ocupa sua parte da RAM. Para ver essa parte já no build:

```bash
idf.py size              # resumo por tipo de memória
idf.py size-components   # quanto cada componente (biblioteca) ocupa
idf.py size-files        # quanto cada arquivo objeto ocupa
```

Resumo deste lab (ESP-IDF v6.1, `esp32`, build validado em 2026-12-23):

| Região | Usado | Total | Observação |
|---|---|---|---|
| Flash Code (`.text`) | 49 230 B | — | Código executado direto da flash via cache |
| Flash Data (`.rodata`, `.appdesc`) | 32 200 B | — | Constantes, strings de log e a descrição do app |
| IRAM | 42 651 B (32,5 %) | 131 072 B | Código que precisa rodar sem cache (ISRs, partes do FreeRTOS) |
| DRAM (`.data` + `.bss`) | 13 309 B (7,4 %) | 180 736 B | Variáveis globais; o resto da DRAM vira heap |

Como ler:

- **DRAM** usada por `.data`/`.bss` sai do heap: cada global grande reduz o `livre=` mostrado no monitor.
- A IRAM que sobra aparece no heap com `MALLOC_CAP_EXEC`.
- As strings de `ESP_LOGx` ficam em `.rodata` (flash). Logs demais aumentam o binário, mas não gastam RAM.
- `size-components` responde "quem está ocupando espaço?" antes de otimizar.

## Tarefas, núcleos e memória

- Existe apenas a task `main` criada pelo ESP-IDF; `app_main()` permanece viva no laço principal, usando `vTaskDelay()` e sem ocupar a CPU em espera ativa.
- Por padrão do ESP-IDF v6.1, a task `main` roda fixada no **Core 0** (`CONFIG_ESP_MAIN_TASK_AFFINITY_CPU0=y`) com pilha de **3584 bytes** (`CONFIG_ESP_MAIN_TASK_STACK_SIZE`).
- Não há ISRs, callbacks de evento nem tasks adicionais neste lab.
- O binário gerado tem cerca de 132 KB (`0x20f90` bytes), ocupando ~13% da partição `factory` de 1 MB (≈87% livre).
- O *high watermark* da pilha da `main` é exibido em todo log periódico. O ponto de maior uso é o boot (`heap_caps_print_heap_info()` usa `printf`); os 3584 bytes padrão bastam para este lab, mas confira o valor no monitor ao acrescentar código. Esta revisão foi validada apenas por build, sem placa conectada.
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
I (xxx) LAB01: App: lab_01_estrutura_logs_memoria v1.1.0 | IDF v6.1 | build Dec 23 2026 15:40:00 | ELF SHA 1a2b3c4d5e6f7a8b
I (xxx) LAB01: Motivo do reset: power-on (1)
I (xxx) LAB01: Chip: ESP32, 2 core(s), revisao 3.0, features 0x00000032
I (xxx) LAB01: Flash detectada: 4 MB
I (xxx) LAB01: Tabela de particoes:
I (xxx) LAB01:   label      tipo subtipo offset     tamanho
I (xxx) LAB01:   nvs        data 0x02    0x00009000 24576 bytes (24 KB)
I (xxx) LAB01:   phy_init   data 0x01    0x0000f000 4096 bytes (4 KB)
I (xxx) LAB01:   factory    app  0x00    0x00010000 1048576 bytes (1024 KB)
I (xxx) LAB01: Total: 3 particao(oes)
I (xxx) LAB01: Heap por capacidade:
I (xxx) LAB01:   8BIT (DRAM, acesso por byte)   livre=...... / total=...... bytes
I (xxx) LAB01:   INTERNAL (SRAM interna)        livre=...... / total=...... bytes
I (xxx) LAB01:   DMA (acessivel por DMA)        livre=...... / total=...... bytes
I (xxx) LAB01:   EXEC (IRAM, executavel)        livre=...... / total=...... bytes
I (xxx) LAB01: Detalhe das regioes internas (heap_caps_print_heap_info):
Heap summary for capabilities 0x00000800:
  At 0x3ffae6e0 len ... free ... allocated ... min_free ...
    largest_free_block ... alloc_blocks ... free_blocks ... total_blocks ...
  ...
I (xxx) LAB01: Heap inicial: livre=..., maior bloco=..., minimo historico=..., blocos livres=..., pilha main livre (min)=... bytes
I (xxx) LAB01: Demonstracao de niveis: padrao INFO, entao E/W/I aparecem e D/V ficam ocultos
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
I (xxx) LAB01: Integridade do heap: OK
```

Se a placa reiniciou por falha (panic, watchdog, brownout), a linha do reset sai como `W (xxx) LAB01: Motivo do reset: ... -- reset anormal, investigar`. A data, a hora e o SHA mudam a cada build; endereços e valores de heap são ilustrativos.

Os valores exatos de heap e endereços variam entre builds e revisões do IDF; o comportamento esperado é que `D`/`V` iniciais não apareçam e que o heap após a liberação retorne ao nível anterior (a diferença residual, se houver, é mínima).

## Armadilhas de produção

- **Log em excesso**: `ESP_LOGx` é lento e pode consumir pilha/tempo; em laços rápidos ou ISRs prefira contadores e log em baixa frequência. Nunca chame `ESP_LOGx` dentro de ISR.
- **Nível compilado vs. runtime**: se `CONFIG_LOG_MAXIMUM_LEVEL` for menor que o nível desejado, `esp_log_level_set()` não consegue reativar logs removidos na compilação.
- **Heap fragmentado**: `total_free_bytes` grande não garante alocação grande; acompanhe `largest_free_block`. Evite alocações dinâmicas recorrentes no runtime.
- **Tabela de partições**: alterar offsets/tamanhos exige regravar a tabela (`idf.py flash` já grava `partition-table.bin`) e apagar a flash se a NVS antiga ficar incompatível.
- **`sdkconfig` antigo**: um `sdkconfig` existente sobrepõe `sdkconfig.defaults`; em builds limpos/CI remova-o antes de configurar.
- **Pinos de strapping**: `GPIO0`, `GPIO2`, `GPIO5`, `GPIO12` e `GPIO15` afetam o boot; revise o uso antes de conectar cargas externas.
- **Stack da task `main`**: 3584 bytes é suficiente aqui, mas `printf`, logs formatados com buffers grandes ou APIs que usam muita pilha podem exigir aumento em `menuconfig`. Monitore o *high watermark* em vez de chutar um valor.
- **Corrupção de heap**: escrever fora de um buffer alocado só costuma falhar muito depois, em outro lugar. Para caçar o problema, ative `CONFIG_HEAP_POISONING_LIGHT` (detecta escrita além do fim do bloco, custo baixo) ou `CONFIG_HEAP_POISONING_COMPREHENSIVE` (também detecta uso após `free`, mais lento) e chame `heap_caps_check_integrity_all(true)` em pontos estratégicos. Em produção, deixe o modo leve ou desligado.
- **`heap_caps_print_heap_info()` e `printf`**: imprimem fora do sistema de log (ignoram níveis e tags) e consomem bastante pilha; use apenas em diagnóstico pontual.
- **Tamanho dos logs no binário**: cada `ESP_LOGx` guarda a string de formato na flash. O formato de log v2 (`CONFIG_LOG_VERSION_2`, em *Component config → Log*) reduz o binário e permite trocar o formato da saída; vale avaliar em firmwares grandes. Este lab mantém o v1 (padrão).
- **Reset sem diagnóstico**: sem registrar `esp_reset_reason()` (log, NVS ou telemetria), reinicializações por brownout ou watchdog em campo passam despercebidas.

## Notas de portabilidade (ESP32-C3/C6/S3/P4)

- **Console/USB**: no ESP32 clássico o monitor usa UART0 através do conversor USB-UART (`/dev/ttyUSB*`). C3, C6, S3 e P4 têm USB Serial/JTAG nativo (C3: GPIO18/19; C6: GPIO12/13; S3: GPIO19/20), que aparece como `/dev/ttyACM*`; S3 e P4 têm também USB OTG. Placas que usam o USB nativo exigem `idf.py -p /dev/ttyACM0 flash monitor` e, se necessário, ajuste de `CONFIG_ESP_CONSOLE_*` em `sdkconfig.defaults`.
- **Flash**: C3/C6/S3 podem ter 4 MB ou mais e o alvo muda com `idf.py set-target esp32c3|esp32c6|esp32s3|esp32p4`; ajuste `CONFIG_ESPTOOLPY_FLASHSIZE_*` e a tabela conforme o módulo.
- **Número de núcleos**: ESP32 e S3 têm 2 núcleos Xtensa; C3 tem 1 núcleo RISC-V; C6 tem 1 núcleo RISC-V principal (HP) e 1 de baixo consumo (LP); P4 tem 2 núcleos RISC-V HP e 1 LP, sem rádio integrado. Em chips de 1 núcleo HP, a afinidade da task `main` e a divisão "Core 0 rede / Core 1 aplicação" não se aplicam.
- **Memória**: o total de DRAM/heap varia bastante entre variantes (C3 tem menos SRAM interna; S3 e P4 aceitam PSRAM, que aparece em `MALLOC_CAP_8BIT`/`MALLOC_CAP_SPIRAM`, mas não em `MALLOC_CAP_INTERNAL`). Nos chips RISC-V a IRAM e a DRAM compartilham a mesma SRAM, então a separação `EXEC` vs `8BIT` é diferente da do ESP32. As APIs `heap_caps_*` são as mesmas.
- **Motivo do reset**: há códigos que não existem no ESP32 (ex.: `ESP_RST_USB`, `ESP_RST_JTAG`, `ESP_RST_PWR_GLITCH`); o lab os mostra como "desconhecido/outro".
- **Pinos**: a pinagem física da DevKit não é transferível; consulte o datasheet da placa e evite pinos de strapping específicos de cada chip.

## Referências

- [ESP-IDF v6.1 — Logging library](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/log.html)
- [ESP-IDF v6.1 — Heap Memory Allocation](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/mem_alloc.html)
- [ESP-IDF v6.1 — Partition Tables](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/partition-tables.html)
- [ESP-IDF v6.1 — Miscellaneous System APIs (`esp_chip_info`, `esp_reset_reason`, `esp_app_get_description`)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/misc_system_api.html)
- [ESP-IDF v6.1 — Heap Memory Debugging (integridade e poisoning)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/heap_debug.html)
- [ESP-IDF v6.1 — Application Image Format / App Description](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/app_image_format.html)
- [ESP-IDF v6.1 — Performance: Minimizing Binary Size (`idf.py size`)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/performance/size.html)
- [ESP-IDF v6.1 — FreeRTOS (`uxTaskGetStackHighWaterMark`)](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/freertos_idf.html)

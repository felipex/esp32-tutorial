# Lab 03 — Ambientes Isolados (EIM + Docker para Build/CI)

Projeto ESP-IDF v6.x para ESP32 genérico (ESP32-D0WD / DevKit WROOM-32) que demonstra como fixar a versão do framework no EIM, versionar o arquivo `dependencies.lock` do Component Manager e compilar o mesmo firmware dentro de um container Docker mínimo baseado em `espressif/idf` — e **provar** que os dois ambientes geram exatamente o mesmo binário.

## Objetivo

- Isolar a versão do ESP-IDF instalada no host via **EIM** (`~/.espressif/tools/activate_idf_v6.1.sh`, `eim run`, `eim shell`) sem depender de um `idf.py` global.
- Fixar a versão esperada no repositório em `.idf-version` e validar o ambiente com `scripts/check_env.sh` antes do build (útil como primeiro passo de CI).
- Declarar uma dependência de componente no `main/idf_component.yml`, gerar/versionar `dependencies.lock` e entender hash de componente, `manifest_hash`, integridade e `managed_components/`.
- Compilar o projeto em um container Docker (`Dockerfile` multi-stage + `.dockerignore` + `scripts/docker_build.sh`) derivado da imagem oficial `espressif/idf:v6.1`, **fixada por digest** (`.idf-image`), e exportar os artefatos com BuildKit.
- Ativar o **build reproduzível** (`CONFIG_APP_REPRODUCIBLE_BUILD`) e comparar os SHA-256 dos binários do host e do Docker com `scripts/compare_builds.sh`.
- Usar `check_env.sh --strict` em CI para barrar um `dependencies.lock` desatualizado, e o cache do Component Manager para builds Docker sem novo download.
- Entender como atender projetos legados: coexistência de versões no EIM e troca explícita da tag da imagem (`DOCKER_IDF_VERSION` / `release-vX.Y`), nunca `latest`.

## Hardware e esquema de pinagem

Material necessário:

- 1× ESP32 DevKit V1 de **30 pinos** (DOIT / ESP32-D0WD, 4 MB de flash).
- 1× cabo USB para alimentação, gravação e monitor serial.
- Nenhum componente externo: o firmware só usa a UART0 (ponte USB-serial) para logs.

O esquema abaixo segue a placa **ESP32 DevKit V1 de 30 pinos**, com o conector USB para baixo e a antena para cima. A numeração física considerada é: coluna esquerda de cima para baixo = pinos 1–15; coluna direita de cima para baixo = pinos 16–30. Confira o silkscreen da sua placa, pois alguns fabricantes imprimem apenas os rótulos dos GPIOs.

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
       * LED onboard presente na maioria das DevKits V1; nao usado neste lab.
       * GPIO0 fica apenas no botao BOOT/strapping desta placa.
```

| Pino físico | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação 5 V | Entrada do regulador onboard |
| 30 | 3V3 | — | Saída do regulador de 3,3 V | Usada apenas para periféricos externos |
| 18 | TX0 | GPIO1 | UART0 TX (logs/monitor) | Via conversor USB-serial |
| 19 | RX0 | GPIO3 | UART0 RX (gravação/monitor) | Via conversor USB-serial |
| — | USB | — | Alimentação, gravação e monitor | — |
| — | BOOT | GPIO0 | Botão de boot / download | Pressionar junto com EN se necessário |
| 27 | D2 | GPIO2 | LED onboard (não usado) | Pino de strapping |
| 23 / 28 / 12 | D5 / D15 / D12 | GPIO5 / 15 / 12 | Não usados | Pinos de strapping: evite cargas que mudem o nível no boot |

Notas elétricas e de conexão:

- Todos os GPIOs são **3,3 V**; não aplicar 5 V em GPIOs.
- O firmware não aciona nenhum pino de GPIO; o único recurso externo é a UART0 usada pelo console.
- Pinos de strapping do ESP32: **GPIO0, 2, 5, 12 e 15**. Este lab não os usa, mas vale lembrar antes de ligar qualquer periférico.
- Em Docker no Linux, o build não precisa de dispositivo; para gravar/monitorar a partir do container é necessário passar a porta (`--device=/dev/ttyUSB0`) e o **GID** do grupo dono da porta (`--group-add "$(stat -c %g /dev/ttyUSB0)"`).
- Em macOS e Windows o caminho da porta serial é diferente (`/dev/cu.usb*`, `COMx`), então prefira gravar pelo host com EIM quando o Docker Desktop não expõe a serial.

## Estrutura de arquivos

```text
labs/lab_03_ambientes_isolados/
├── .dockerignore              # exclui build/, build-*/, out/, sdkconfig*, managed_components/, .git/
├── .idf-version               # v6.1 (versao EIM esperada pelo projeto)
├── .idf-image                 # espressif/idf:v6.1@sha256:... (imagem Docker fixada por digest)
├── CMakeLists.txt             # projeto ESP-IDF; PROJECT_VER fixo (1.1.0)
├── Dockerfile                 # multi-stage: build (com cache do Component Manager) + artifacts
├── dependencies.lock          # lock do Component Manager (versionado)
├── sdkconfig.defaults         # flash 4 MB, DIO/40 MHz, logs INFO/VERBOSE, build reproduzivel
├── README.md
├── scripts/
│   ├── check_env.sh           # valida IDF ativo x .idf-version, .idf-image e lock; --strict para CI
│   ├── docker_build.sh        # build em Docker -> out/ (ou --image)
│   └── compare_builds.sh      # compara SHA-256 host x Docker
└── main/
    ├── CMakeLists.txt         # registra app_main.c e PRIV_REQUIRES
    ├── board_config.h         # intervalo de log, JSON de exemplo e tamanho do SHA exibido
    ├── app_main.c             # identidade do build, demo cJSON e laco periodico
    └── idf_component.yml      # idf >= 6.1.0 e espressif/cjson ^1.7.19
```

Fluxo conceitual:

```text
Host (EIM)                                   Container (CI)
activate_idf_v6.1.sh                         Dockerfile (FROM .idf-image, por digest)
  -> idf.py (6.1.0)                            -> COPY . .
  -> Component Manager                         -> idf.py set-target esp32 && idf.py build
     -> main/idf_component.yml                    (mesmo lock, cache do Component Manager)
     -> dependencies.lock                      -> estagio artifacts -> out/
     -> managed_components/espressif__cjson
  -> build/
             \                              /
              compare_builds.sh: SHA-256 de build/ == SHA-256 de out/
```

## EIM: versões isoladas no host

O EIM (*Espressif Installation Manager*) mantém cada versão do ESP-IDF separada em `~/.espressif/vX.Y/esp-idf`, com toolchain, CMake, Ninja e Python/venv próprios. O estado local fica em `~/.espressif/tools/eim_idf.json` e o script de ativação gerado para a versão `v6.1` é `~/.espressif/tools/activate_idf_v6.1.sh`.

Comandos úteis:

```bash
eim list                         # instalacoes disponiveis; v6.1 aparece como selected
eim select v6.1                  # troca a versao ativa
eim run 'idf.py --version' v6.1  # executa um comando em uma versao especifica
eim shell v6.1                   # abre shell isolado com a versao ativada
eim install v5.1                 # instala outra versao (ex.: para projeto legado)
```

Ativação no shell atual (usada nos comandos deste repositório):

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
```

Validação do ambiente:

```bash
cd labs/lab_03_ambientes_isolados
./scripts/check_env.sh            # checagens rapidas, antes do build
./scripts/check_env.sh --strict   # + confere se o lock esta em dia (uso em CI)
```

O `check_env.sh` verifica:

1. `idf.py` está no `PATH`; se não estiver, mostra a linha de ativação baseada em `.idf-version`;
2. `idf.py --version` é exatamente `ESP-IDF v6.1` (regex com fim delimitado: `v6.10` e `v6.1.1` são recusados; sufixos como `-dirty` são aceitos);
3. a tag do `.idf-image` é a mesma do `.idf-version` e a imagem tem digest (`@sha256:`; sem digest, só avisa);
4. `dependencies.lock` existe e fixa `idf` `6.1.x`;
5. o `target` do lock bate com `esp32` (ou `IDF_TARGET` se definido).

Com `--strict`, também:

6. `dependencies.lock` está versionado no Git;
7. roda `idf.py reconfigure` (o Component Manager reescreve o lock se o manifesto mudou) e falha se o lock mudar.

Exemplo de falha (manifesto alterado para `^1.7.18` sem atualizar o lock):

```text
Modo estrito: idf.py reconfigure para conferir o lock...
 labs/lab_03_ambientes_isolados/dependencies.lock | 2 +-
ERRO: dependencies.lock mudou apos reconfigure: revise e commite o lock atualizado
```

Por que `.idf-version` em vez de commitar `eim_idf.json`:

- `eim_idf.json` contém caminhos absolutos e o estado da máquina (IDs de instalação, scripts de ativação); commitar esse arquivo quebra em outra máquina e em CI.
- `.idf-version` é um contrato mínimo e portátil: o projeto espera `v6.1`; o script traduz isso em erro acionável quando o ambiente divergir.
- Ao atualizar a versão do IDF, atualize `.idf-version` **e** `.idf-image`, gere novamente o `dependencies.lock` e rode `compare_builds.sh`.

### Projetos legados

O EIM permite instalar e alternar versões sem contaminar a `v6.1`:

```bash
eim install v5.1
eim run 'idf.py build' v5.1          # sem ativar shell
source ~/.espressif/tools/activate_idf_v5.1.sh   # ou ativar no shell
```

Para imagens Docker legadas, passe a tag em `DOCKER_IDF_VERSION` (ou como argumento do script), por exemplo `release-v5.1`, sem alterar `.idf-version`, `.idf-image` nem o lock do Lab 03. O script avisa que a imagem não está fixada por digest:

```bash
DOCKER_IDF_VERSION=release-v5.1 ./scripts/docker_build.sh
# ou:
./scripts/docker_build.sh release-v5.1
```

Nunca use a tag `latest`: builds de CI precisam ser determinísticos e uma atualização inesperada do framework pode quebrar o projeto.

## Component Manager e `dependencies.lock`

O manifesto `main/idf_component.yml` declara:

```yaml
dependencies:
  idf:
    version: ">=6.1.0"
  espressif/cjson: "^1.7.19"
```

- A faixa `^1.7.19` aceita atualizações compatíveis dentro do registro; a resolução feita pelo Component Manager no build gera `dependencies.lock` com a **versão exata resolvida** (`1.7.19~2`, revisão de pacote do registro) e o `component_hash`.
- `dependencies.lock` registra também `idf` (`6.1.0`), `direct_dependencies`, `manifest_hash`, `target` (`esp32`) e `version` do formato do lock (`3.0.0`).
- O hash do componente é conferido contra o registro; divergência de integridade gera erro. Se o manifesto mudar, o `manifest_hash` muda e o lock é recalculado — é isso que o `check_env.sh --strict` detecta.
- `managed_components/espressif__cjson/` é apenas o cache local baixado; fica ignorado no `.gitignore` e no `.dockerignore`. No build limpo o Component Manager baixa o componente conforme o lock.
- O lock é **específico do target** (`target: esp32`). Ao compilar para `esp32c3`, `esp32c6`, `esp32s3` ou `esp32p4`, o lock precisa ser regenerado/revisado para aquele alvo; não misture lock de um target com build de outro.
- O lock deve ser versionado no Git e incluído no contexto de build do Docker (não coloque `dependencies.lock` no `.dockerignore`).

Conteúdo esperado do lock neste lab (hashes podem variar apenas se o pacote no registro for republicado; o arquivo commitado é a referência):

```yaml
dependencies:
  espressif/cjson:
    component_hash: e788323270d90738662d66fffa910bfe1fba019bba087f01557e70c40485b469
    dependencies:
    - name: idf
      require: private
      version: '>=5.0'
    source:
      registry_url: https://components.espressif.com/
      type: service
    version: 1.7.19~2
  idf:
    source:
      type: idf
    version: 6.1.0
direct_dependencies:
- espressif/cjson
- idf
manifest_hash: 96740d89d2c646597829644325bbd2afad2a7e1ce29e844653888a46d07126dc
target: esp32
version: 3.0.0
```

Regenerar o lock após alterar `main/idf_component.yml` ou o target:

```bash
rm -rf managed_components dependencies.lock
idf.py set-target esp32
idf.py build
git diff -- dependencies.lock   # revise e versione a mudanca
```

## Build reproduzível

Um build é **reproduzível** quando o mesmo código-fonte, com as mesmas ferramentas, gera bit a bit o mesmo binário, em qualquer máquina e a qualquer hora. Isso permite conferir que o firmware gravado em campo veio de um commit específico, e que o CI não está compilando algo diferente do seu PC.

Sem ajustes, dois builds do mesmo código **não** são idênticos:

| Fonte de diferença | Onde aparece | Como este lab resolve |
|---|---|---|
| Data e hora do build | `esp_app_desc_t.date/.time` | `CONFIG_APP_REPRODUCIBLE_BUILD=y` (desliga `APP_COMPILE_TIME_DATE`) |
| Caminhos absolutos (`/home/...` x `/project`) | `__FILE__` em asserts/logs, informações de debug | `CONFIG_APP_REPRODUCIBLE_BUILD=y` (seleciona `COMPILER_HIDE_PATHS_MACROS` e mapeia prefixos) |
| Versão do app via `git describe` | `esp_app_desc_t.version` | `set(PROJECT_VER "1.1.0")` no `CMakeLists.txt` (o `.git/` não vai para o Docker) |
| Versão do IDF/toolchain | todo o binário | `.idf-version` + `.idf-image` com digest |
| Versão dos componentes | código do `cjson` | `dependencies.lock` |

Comparação automática:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
cd labs/lab_03_ambientes_isolados
./scripts/compare_builds.sh
```

Resultado validado em 2026-12-23 (host com EIM v6.1 e Docker `espressif/idf:v6.1@sha256:81893c…`):

```text
arquivo                              host             docker           resultado
lab_03_ambientes_isolados.bin        4580b2c30818ed5b 4580b2c30818ed5b igual
bootloader/bootloader.bin            1126ac17e0dd6951 1126ac17e0dd6951 igual
partition_table/partition-table.bin  7f00b6c042a89b15 7f00b6c042a89b15 igual

Build reproduzivel: host e Docker geraram binarios identicos.
```

O script sai com código `0` quando tudo é igual e `1` quando algo difere, por isso pode virar um passo de CI (Projeto 1.3). O `.elf` não entra na comparação: ele guarda informações de debug que podem variar sem mudar o código gravado na flash.

Com o build reproduzível, o `CONFIG_APP_REPRODUCIBLE_BUILD` gera arquivos em `build/gdbinit/` (incluindo `prefix_map`) com o mapeamento de caminhos para o GDB achar os fontes. Um `sdkconfig` antigo, criado antes de a opção entrar no `sdkconfig.defaults`, prevalece sobre ela: o `compare_builds.sh` detecta isso e pede `rm sdkconfig`.

## Dockerfile, `.dockerignore` e scripts

O `Dockerfile` tem dois estágios:

```dockerfile
ARG IDF_IMAGE=espressif/idf:v6.1@sha256:81893c71bb5e570088901f21def8684c25cd2a9020281bd01b843a7655edb18c

FROM ${IDF_IMAGE} AS build
ARG IDF_TARGET=esp32
ENV IDF_TARGET=${IDF_TARGET}
ENV IDF_COMPONENT_CACHE_PATH=/opt/component-cache
WORKDIR /project
COPY . .
RUN --mount=type=cache,target=/opt/component-cache \
    cd "${IDF_PATH}" && . ./export.sh && cd /project && \
    idf.py set-target "${IDF_TARGET}" && idf.py build

FROM scratch AS artifacts
COPY --from=build /project/build/lab_03_ambientes_isolados.bin \
                  /project/build/lab_03_ambientes_isolados.elf \
                  /project/build/flasher_args.json \
                  /project/build/flash_args /
COPY --from=build /project/build/bootloader/bootloader.bin /bootloader/
COPY --from=build /project/build/partition_table/partition-table.bin /partition_table/
```

- **Imagem por digest**: `.idf-image` guarda `espressif/idf:v6.1@sha256:…`. A tag `v6.1` pode ser republicada (correções na imagem), o digest não: é o hash do conteúdo. O digest usado é o do **índice multi-arquitetura**, então a mesma linha serve em `linux/amd64` e `linux/arm64`. Para atualizar, consulte o digest atual e troque o arquivo:

  ```bash
  docker buildx imagetools inspect espressif/idf:v6.1 | grep -m1 Digest
  ```

- **Ativação do ambiente**: o `RUN` entra em `${IDF_PATH}` e roda `. ./export.sh` antes de chamar `idf.py`, porque a imagem oficial prepara o `PATH` no `ENTRYPOINT` e um `RUN` não executa o `ENTRYPOINT`.
- **Contexto**: `COPY . .` leva `CMakeLists.txt`, `main/`, `sdkconfig.defaults` e `dependencies.lock`; o `.dockerignore` impede que `build/`, `build-*/`, `out/`, `sdkconfig`, `managed_components/` e `.git/` do host contaminem o build.
- **Cache do Component Manager**: `IDF_COMPONENT_CACHE_PATH` aponta para `/opt/component-cache`, montado com `RUN --mount=type=cache`. O cache fica no BuildKit, fora da imagem, e sobrevive entre builds: depois do primeiro download, o `espressif/cjson` vem do cache. Teste feito: com o código alterado e `docker build --network=none`, o build passou sem acesso à rede. Requer BuildKit (padrão no Docker Engine 23+ e no Docker Desktop).
- **Estágio `artifacts`**: `FROM scratch` contém só os arquivos de saída. Com `docker build --output type=local,dest=out`, o BuildKit grava esses arquivos direto no host, sem criar imagem nem precisar de `docker create`/`docker cp`. A estrutura de `out/` imita `build/`, então os caminhos relativos de `flash_args` e `flasher_args.json` continuam válidos.

`scripts/docker_build.sh`:

```bash
./scripts/docker_build.sh            # artefatos em out/ (padrao)
./scripts/docker_build.sh --image    # imagem lab03-esp-idf:v6.1 (estagio build)
./scripts/docker_build.sh release-v5.1   # imagem base legada, sem digest
```

- Lê `.idf-image` por padrão; `DOCKER_IDF_VERSION` (ou o argumento) troca a base por `espressif/idf:<tag>`.
- `DOCKER_IDF_TARGET` muda o target (padrão `esp32`); `OUT_DIR` muda a pasta de saída; `IMAGE_TAG` muda o nome da imagem no modo `--image`.
- Evite usar a variável `IDF_VERSION` do ambiente: o próprio ESP-IDF exporta `IDF_VERSION=6.1.0` quando ativado, e esse valor não é uma tag válida da imagem.

Artefatos gerados:

```text
out/
├── bootloader/bootloader.bin
├── flash_args                # argumentos prontos para esptool write-flash
├── flasher_args.json         # mesmos dados em JSON (offsets, modo e chip)
├── lab_03_ambientes_isolados.bin
├── lab_03_ambientes_isolados.elf
└── partition_table/partition-table.bin
```

Gravar a partir de `out/` (com o EIM ativo, que traz o `esptool` v5; o nome antigo `esptool.py` ainda funciona, mas está deprecado):

```bash
cd out
esptool --chip esp32 -p /dev/ttyUSB0 -b 460800 write-flash @flash_args
```

O arquivo `flash_args` contém o modo de flash e os offsets (no ESP32: bootloader em `0x1000`, tabela de partições em `0x8000`, app em `0x10000`), então ninguém precisa digitá-los à mão.

### Container de desenvolvimento

Para compilar sem instalar nada no host, use a imagem oficial diretamente, com seu usuário (senão `build/` fica com dono `root`) e um diretório de build separado (o `CMakeCache.txt` do host guarda caminhos que não existem no container):

```bash
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp \
  -v "$PWD":/project -w /project "$(cat .idf-image)" \
  idf.py -B build-docker build
```

O binário em `build-docker/` tem o mesmo SHA-256 do build do host.

Gravar/monitorar a partir do container no Linux (ajuste a porta). O grupo precisa ser o **GID** do host, porque o nome `dialout` não existe (ou tem outro número) dentro do container:

```bash
docker run --rm -it -u "$(id -u):$(id -g)" -e HOME=/tmp \
  --device=/dev/ttyUSB0 --group-add "$(stat -c %g /dev/ttyUSB0)" \
  -v "$PWD":/project -w /project "$(cat .idf-image)" \
  idf.py -B build-docker -p /dev/ttyUSB0 flash monitor
```

## Build, flash e monitor

Ambiente local com EIM (no mesmo shell do comando):

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
cd labs/lab_03_ambientes_isolados
./scripts/check_env.sh
idf.py set-target esp32
idf.py build
```

Sem ativar o shell (usando `eim run`):

```bash
cd labs/lab_03_ambientes_isolados
eim run './scripts/check_env.sh' v6.1
eim run 'idf.py set-target esp32' v6.1
eim run 'idf.py build' v6.1
```

Gravar e monitorar (a DevKit usa conversor USB-UART, que aparece como `/dev/ttyUSB*`):

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

Saia do monitor com `Ctrl+]`. Se alterar `sdkconfig.defaults`, remova o `sdkconfig` gerado antes de reconfigurar, pois um `sdkconfig` existente prevalece sobre os defaults:

```bash
rm -f sdkconfig
idf.py set-target esp32 && idf.py build
```

Ver o tamanho por componente:

```bash
idf.py size
idf.py size-components
```

## Tarefas, núcleos e memória

- Existe apenas a task `main` criada pelo ESP-IDF; `app_main()` roda no **Core 0** por padrão (`CONFIG_ESP_MAIN_TASK_AFFINITY_CPU0=y`) com pilha padrão de **3584 bytes** (`CONFIG_ESP_MAIN_TASK_STACK_SIZE`).
- Não há tasks adicionais, filas, semáforos, timers ou ISRs neste lab.
- `log_environment()` lê a descrição do app (`esp_app_get_description()`) e o SHA-256 do ELF, e registra versões, target e se o build é reproduzível.
- `demo_cjson()` parseia o JSON de exemplo direto do literal (`cJSON_Parse()` aceita `const char*`); a árvore é alocada pelo próprio cJSON e liberada com `cJSON_Delete()`.
- O laço principal usa `vTaskDelay(pdMS_TO_TICKS(APP_LOG_INTERVAL_MS))` (5 s por padrão), sem espera ativa.
- Binário do app (2026-12-23): `0x251a0` bytes (~148 KiB), ~14% da partição `factory` padrão de 1 MB (86% livre). Bootloader: `0x6600` bytes. `idf.py size`: Flash Code 57 914 B, Flash Data 37 752 B, IRAM 44 707 B, DRAM 14 045 B.
- O heap livre em runtime depende do build e dos componentes carregados; a árvore cJSON é liberada ainda na inicialização, sem vazamento recorrente.
- Validação desta revisão: builds e scripts executados no host e no Docker; sem placa conectada, a saída do monitor não foi observada em hardware.

## `sdkconfig.defaults` e `menuconfig`

| Opção | Valor | Por quê |
|---|---|---|
| `CONFIG_IDF_TARGET` | `"esp32"` | Alvo padrão da série (ESP32-D0WD) |
| `CONFIG_ESPTOOLPY_FLASHSIZE_4MB` | `y` | Tamanho típico do módulo WROOM-32 |
| `CONFIG_ESPTOOLPY_FLASHMODE_DIO` | `y` | Padrão do IDF para o ESP32, fixado explicitamente |
| `CONFIG_ESPTOOLPY_FLASHFREQ_40M` | `y` | Padrão do IDF para o ESP32, fixado explicitamente |
| `CONFIG_LOG_DEFAULT_LEVEL_INFO` | `y` | Nível inicial de log em runtime |
| `CONFIG_LOG_MAXIMUM_LEVEL_VERBOSE` | `y` | Permite habilitar `DEBUG`/`VERBOSE` em runtime |
| `CONFIG_APP_REPRODUCIBLE_BUILD` | `y` | Remove data, hora e caminhos absolutos do binário |

Para inspecionar ou alterar visualmente:

```bash
idf.py menuconfig
# Serial flasher config -> Flash size / Flash mode / Flash frequency
# Component config -> Log output -> Default log verbosity / Maximum log verbosity
# Build type -> Enable reproducible build
```

Fixar DIO/40 MHz no arquivo, mesmo sendo os padrões, deixa explícito o modo de flash e impede que uma mudança acidental no `menuconfig` passe despercebida. Toda mudança feita no `menuconfig` deve ser refletida em `sdkconfig.defaults` para build reproduzível; por isso o `sdkconfig` gerado é ignorado no Git e no contexto Docker.

## Resultado esperado no monitor

Além do log de boot do bootloader e do IDF, a aplicação imprime algo semelhante a:

```text
I (xxx) LAB03: Lab 03 iniciado: ambientes isolados (EIM + Docker)
I (xxx) LAB03: ESP-IDF de compilacao: v6.1.0 (v6.1)
I (xxx) LAB03: Target: esp32 | Projeto: lab_03_ambientes_isolados | Versao do app: 1.1.0 | ELF SHA xxxxxxxxxxxxxxxx
I (xxx) LAB03: Build reproduzivel: SIM (data/hora omitidas) | IDF gravado no app: v6.1
I (xxx) LAB03: cJSON (espressif/cjson): modo=docker-eim versao=3 detalhes.build=reproduzivel
I (xxx) LAB03: Ciclo 1: heap livre=<bytes> bytes
...
I (xxx) LAB03: Ciclo 2: heap livre=<bytes> bytes
```

O esperado é:

- a versão exibida corresponder ao ESP-IDF ativo (6.1.x), ao target `esp32` e ao `PROJECT_VER` (`1.1.0`), seja o firmware gravado do host ou de `out/`;
- o SHA do ELF ser o mesmo para o build do host e o do Docker;
- a linha "Build reproduzivel: SIM". Se aparecer `W ... Build reproduzivel: NAO`, o `sdkconfig` usado no build não tinha a opção (veja a armadilha do `sdkconfig` antigo);
- o JSON mostrar `modo=docker-eim`, `versao=3` e `detalhes.build=reproduzivel`, provando que o componente gerenciado `espressif/cjson` foi resolvido pelo lock;
- um novo log de ciclo a cada ~5 s.

Se o JSON falhar, o log mostrará `ESP_LOGE` de parse; se o build em Docker falhar antes do binário, verifique rede/registro, o digest em `.idf-image` e se o BuildKit está ativo.

## Armadilhas de produção

- **Tag `latest` em Docker**: nunca use `FROM espressif/idf:latest` em CI. Tags como `v6.1` são melhores, mas podem ser republicadas; para reprodutibilidade, fixe o digest (`@sha256:...`) como no `.idf-image`.
- **Confusão entre nomes de versão**: o EIM usa `v6.1` (ativação), o lock registra `6.1.0`, a tag Docker é `v6.1` e o ambiente ativado exporta `IDF_VERSION=6.1.0`. Mantenha `.idf-version`, `.idf-image` e lock coerentes; o `check_env.sh` confere.
- **Build "reproduzível" sem prova**: sem `CONFIG_APP_REPRODUCIBLE_BUILD` e `PROJECT_VER` fixo, dois builds do mesmo commit diferem (data/hora, caminhos, `git describe`). Compare hashes (`compare_builds.sh`) em vez de confiar.
- **`PROJECT_VER` esquecido**: ao lançar uma versão, atualize `PROJECT_VER`; com versão fixa, dois firmwares diferentes podem ter a mesma string de versão (o SHA do ELF continua diferente).
- **`dependencies.lock` por target**: o lock grava `target`. Trocar o alvo sem regenerar/revisar o lock gera locks inconsistentes ou erros de componentes; revise o arquivo ao trocar de chip.
- **Lock desatualizado ou fora do Docker**: se o manifesto muda e o lock não é commitado, cada máquina resolve versões diferentes. Use `check_env.sh --strict` no CI; nunca coloque o lock no `.dockerignore`.
- **`sdkconfig` do host no contexto**: `COPY . .` sem `.dockerignore` leva `sdkconfig`/`build/` e mascara `sdkconfig.defaults`; o `.dockerignore` deste lab evita isso.
- **`sdkconfig` antigo no host**: um `sdkconfig` criado antes de uma opção entrar no `sdkconfig.defaults` não recebe a opção; apague-o após mudar os defaults.
- **`managed_components` no Git**: é cache baixado pelo Component Manager; mantenha ignorado. Em CI offline, use o cache do BuildKit (`--mount=type=cache`) ou um mirror do registro.
- **Rede no CI**: o primeiro build baixa `espressif/cjson` do `components.espressif.com`. Sem rede e sem cache, o build falha.
- **Container rodando como root**: `docker run -v "$PWD":/project` sem `-u` cria `build/` com dono `root` no host. Use `-u "$(id -u):$(id -g)" -e HOME=/tmp`.
- **`CMakeCache.txt` compartilhado**: o build do host e o do container no mesmo `build/` se atrapalham (caminhos diferentes); use `-B build-docker` no container.
- **Variável `IDF_VERSION` do ambiente**: não use `${IDF_VERSION}` do shell para escolher a tag Docker; ela contém `6.1.0` e não existe como tag. Use `.idf-image` ou `DOCKER_IDF_VERSION`.
- **Scripts sem execução**: os scripts têm permissão de execução no repositório; se forem copiados por outro meio, rode `chmod +x scripts/*.sh` ou invoque com `bash scripts/...`.
- **Serial no container**: Docker Desktop no macOS/Windows não expõe a serial do host de forma simples; grave pelo host com EIM (de `build/` ou de `out/`). No Linux, passe `--device` e o GID com `--group-add "$(stat -c %g /dev/ttyUSB0)"`; evite `--privileged`.
- **`RUN` no Dockerfile não herda o ambiente do `ENTRYPOINT`**: na imagem oficial `espressif/idf`, `idf.py` só entra no `PATH` depois que o entrypoint (ou `. ./export.sh` a partir de `${IDF_PATH}`) ativa o ambiente; um `RUN idf.py ...` direto falha com `idf.py: not found`.
- **Cache de camada Docker**: `COPY . .` invalida a camada do build a cada mudança de arquivo; o cache do Component Manager evita o novo download, mas a compilação recomeça. Em CI, o cache do BuildKit precisa ser exportado/importado entre execuções (`--cache-to`/`--cache-from`).

## Notas de portabilidade (ESP32-C3/C6/S3/P4 e host)

- **Target**: o build pode ser alterado com `DOCKER_IDF_TARGET=esp32c3 ./scripts/docker_build.sh` (ou `idf.py set-target esp32c3` no host). Lembre-se de regenerar `dependencies.lock` para o novo `target`; o lock commitado é `esp32`.
- **Imagem Docker**: `espressif/idf:v6.1` é multi-arquitetura (`linux/amd64` e `linux/arm64`, conferido com `docker buildx imagetools inspect`); em Mac ARM o Docker escolhe a variante arm64 sem `--platform`. O digest do `.idf-image` é o do índice, válido nas duas. Para comparar hashes entre arquiteturas diferentes, confirme com `compare_builds.sh`, porque a toolchain de cada variante é um binário diferente.
- **Núcleos**: ESP32 e S3 têm 2 núcleos Xtensa; C3 tem 1 núcleo RISC-V; C6 tem 1 núcleo RISC-V principal (HP) e 1 de baixo consumo (LP); P4 tem 2 núcleos RISC-V HP e 1 LP, sem rádio integrado. O lab usa só a task `main`.
- **Console/USB**: C3, C6, S3 e P4 têm USB Serial/JTAG nativo (C3: GPIO18/19; C6: GPIO12/13; S3: GPIO19/20), que aparece como `/dev/ttyACM*` (`cu.usbmodem*` no macOS). Use `idf.py -p /dev/ttyACM0 flash monitor` e, se necessário, `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG`/`CONFIG_ESP_CONSOLE_USB_CDC` em `sdkconfig.defaults`. Na gravação por `esptool.py`, o offset do bootloader muda (`0x0` em C3/C6/S3, `0x2000` no P4); use sempre o `flasher_args.json` gerado.
- **Pinos e strapping**: o diagrama é da DevKit V1 de 30 pinos; para módulos C3/C6/S3/P4 consulte o datasheet da placa. Este lab não usa GPIOs, então não há risco de strapping no firmware, mas o botão BOOT/EN continua necessário para gravação em caso de falha de boot.
- **Host**: o build Docker funciona em Linux, macOS e Windows com Docker Engine/Desktop; os scripts são `bash` (no Windows use WSL ou Git Bash). O EIM é específico do host e não é substituído pelo container; use um ou outro conforme o fluxo, mantendo a mesma versão fixada.
- **Projetos legados**: instale a versão antiga no EIM (isolada) e/ou fixe a tag da imagem antiga (`release-vX.Y`) em um `DOCKER_IDF_VERSION` específico do projeto; não altere o `.idf-version` do Lab 03 para atender outro projeto.

## Referências

- ESP-IDF v6.1 — Get Started (instalação, EIM, ambiente): <https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/get-started/index.html>
- EIM (Espressif Installation Manager): <https://dl.espressif.com/dl/eim/>
- ESP-IDF v6.1 — Build System: <https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/build-system.html>
- ESP-IDF v6.1 — Docker Image (`espressif/idf`): <https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/tools/idf-docker-image.html>
- ESP-IDF Component Manager — documentação: <https://docs.espressif.com/projects/idf-component-manager/en/latest/>
- ESP-IDF Component Manager — manifesto `idf_component.yml`: <https://docs.espressif.com/projects/idf-component-manager/en/latest/reference/manifest_file.html>
- ESP-IDF Component Manager — `dependencies.lock`: <https://docs.espressif.com/projects/idf-component-manager/en/latest/reference/dependencies_lock.html>
- Registro de componentes — `espressif/cjson`: <https://components.espressif.com/components/espressif/cjson>
- ESP32-DevKitC — User Guide: <https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html>
- Docker — Building best practices: <https://docs.docker.com/build/building/best-practices/>
- ESP-IDF v6.1 — Reproducible Builds: <https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/reproducible-builds.html>
- ESP-IDF v6.1 — Application Image Format / App Description: <https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/system/app_image_format.html>
- Docker — Multi-stage builds: <https://docs.docker.com/build/building/multi-stage/>
- Docker — Build cache mounts (`RUN --mount=type=cache`): <https://docs.docker.com/build/cache/optimize/#use-cache-mounts>
- Docker — Exporters (`--output type=local`): <https://docs.docker.com/build/exporters/local-tar/>
- Docker — Image digests: <https://docs.docker.com/reference/cli/docker/image/pull/#pull-an-image-by-digest-immutable-identifier>
- Reproducible Builds (projeto): <https://reproducible-builds.org/>
- esptool — comandos básicos (`write-flash`): <https://docs.espressif.com/projects/esptool/en/latest/esp32/esptool/basic-commands.html>

# Lab 03 — Ambientes Isolados (EIM + Docker para Build/CI)

Projeto ESP-IDF v6.x para ESP32 genérico (ESP32-D0WD / DevKit WROOM-32) que demonstra como fixar a versão do framework no EIM, versionar o arquivo `dependencies.lock` do Component Manager e compilar o mesmo firmware dentro de um container Docker mínimo baseado em `espressif/idf`.

## Objetivo

- Isolar a versão do ESP-IDF instalada no host via **EIM** (`~/.espressif/tools/activate_idf_v6.1.sh`, `eim run`, `eim shell`) sem depender de um `idf.py` global.
- Fixar a versão esperada no repositório em `.idf-version` e validar o ambiente com `scripts/check_env.sh` antes do build (útil como primeiro passo de CI).
- Declarar uma dependência de componente no `main/idf_component.yml`, gerar/versionar `dependencies.lock` e entender hash de componente, `manifest_hash`, integridade e `managed_components/`.
- Compilar o projeto em um container Docker reproduzível (`Dockerfile` + `.dockerignore` + `scripts/docker_build.sh`) derivado da imagem oficial `espressif/idf:v6.1`.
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

Notas elétricas e de conexão:

- Todos os GPIOs são **3,3 V**; não aplicar 5 V em GPIOs.
- O firmware não aciona nenhum pino de GPIO; o único recurso externo é a UART0 usada pelo console.
- Em Docker no Linux, o build não precisa de dispositivo; para gravar/monitorar a partir do container é necessário passar a porta (`--device=/dev/ttyUSB0`) e permissão (ou `--group-add dialout`).
- Em macOS e Windows o caminho da porta serial é diferente (`/dev/cu.usb*`, `COMx`), então prefira gravar pelo host com EIM quando o Docker Desktop não expõe a serial.

## Estrutura de arquivos

```text
labs/lab_03_ambientes_isolados/
├── .dockerignore              # exclui build/, sdkconfig, sdkconfig.old, managed_components/, .git/
├── .idf-version               # v6.1 (versao EIM esperada pelo projeto)
├── CMakeLists.txt             # projeto ESP-IDF padrao
├── Dockerfile                 # ARG IDF_VERSION=v6.1; FROM espressif/idf:${IDF_VERSION}; build
├── dependencies.lock          # lock do Component Manager (versionado)
├── sdkconfig.defaults         # flash 4 MB, DIO/40 MHz, logs INFO/VERBOSE
├── README.md
├── scripts/
│   ├── check_env.sh           # valida ESP-IDF ativo x .idf-version e lock
│   └── docker_build.sh        # wrapper de docker build usando .idf-version
└── main/
    ├── CMakeLists.txt         # registra app_main.c e PRIV_REQUIRES
    ├── board_config.h         # intervalo de log e JSON de exemplo
    ├── app_main.c             # logs de ambiente, demo cJSON e laco periodico
    └── idf_component.yml      # idf >= 6.1.0 e espressif/cjson ^1.7.19
```

Fluxo conceitual:

```text
Host (EIM)                                   Container (CI)
activate_idf_v6.1.sh                         Dockerfile
  -> idf.py (6.1.0)                            -> FROM espressif/idf:v6.1
  -> Component Manager                         -> COPY . .
     -> main/idf_component.yml                 -> idf.py set-target esp32
     -> dependencies.lock                      -> idf.py build
     -> managed_components/espressif__cjson       (mesmo lock, mesmos hashes)
  -> build/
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

Uso do projeto com o ambiente fixado em `.idf-version` (`v6.1`):

```bash
cd labs/lab_03_ambientes_isolados
./scripts/check_env.sh
```

O `check_env.sh` verifica:

1. `idf.py` está no `PATH`; se não estiver, mostra a linha de ativação baseada em `.idf-version`;
2. `idf.py --version` contém `ESP-IDF v6.1` (mesma versão do `.idf-version`);
3. `dependencies.lock` existe e fixa `idf` `6.1.0`;
4. o `target` do lock bate com `esp32` (ou `IDF_TARGET` se definido).

Por que `.idf-version` em vez de commitar `eim_idf.json`:

- `eim_idf.json` contém caminhos absolutos e o estado da máquina (IDs de instalação, scripts de ativação); commitar esse arquivo quebra em outra máquina e em CI.
- `.idf-version` é um contrato mínimo e portátil: o projeto espera `v6.1`; o script traduz isso em erro acionável quando o ambiente divergir.
- Ao atualizar a versão do IDF, atualize `.idf-version`, gere novamente o `dependencies.lock` e valide o build local e no Docker.

### Projetos legados

O EIM permite instalar e alternar versões sem contaminar a `v6.1`:

```bash
eim install v5.1
eim run 'idf.py build' v5.1          # sem ativar shell
source ~/.espressif/tools/activate_idf_v5.1.sh   # ou ativar no shell
```

Para imagens Docker legadas, use explicitamente a tag desejada em `DOCKER_IDF_VERSION` (ou como primeiro argumento do script), por exemplo `release-v5.1`, sem alterar o `.idf-version` nem o lock do Lab 03:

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
- O hash do componente é conferido contra o registro; divergência de integridade gera erro. Se o manifesto mudar, o `manifest_hash` muda e o lock é recalculado.
- `managed_components/espressif__cjson/` é apenas o cache local baixado; fica ignorado no `.gitignore` e no `.dockerignore` (veja o arquivo na raiz do repositório). No build limpo o Component Manager baixa o componente conforme o lock.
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

## Dockerfile, `.dockerignore` e scripts

O `Dockerfile` é mínimo e usa apenas a imagem oficial:

```dockerfile
ARG IDF_VERSION=v6.1
FROM espressif/idf:${IDF_VERSION}

ARG IDF_TARGET=esp32
ENV IDF_TARGET=${IDF_TARGET}

WORKDIR /project

COPY . .

RUN cd "${IDF_PATH}" && . ./export.sh && cd /project && \
    idf.py set-target "${IDF_TARGET}" && idf.py build
```

- `ARG IDF_VERSION=v6.1` define a tag da imagem; o valor default é `v6.1` (existe no Docker Hub como `espressif/idf:v6.1`/`release-v6.1`). Observe que a tag Docker não é `v6.1.0`: `v6.1.0` não existe no registro, portanto `.idf-version` usa o nome de versão do EIM (`v6.1`), que coincide com a tag da imagem.
- O `RUN` entra em `${IDF_PATH}` e ativa o ambiente interno da imagem (`. ./export.sh`) antes de chamar `idf.py`, porque a imagem oficial prepara o `PATH` no `ENTRYPOINT` e um `RUN` não executa o `ENTRYPOINT`; além disso, o `export.sh` em `/bin/sh` precisa ser chamado de dentro do diretório do ESP-IDF.
- `COPY . .` leva `CMakeLists.txt`, `main/`, `sdkconfig.defaults` e `dependencies.lock`; o `.dockerignore` impede que `build/`, `sdkconfig`, `sdkconfig.old`, `managed_components/` e `.git/` do host contaminem o build.
- O `RUN` faz `set-target` e `build` do zero dentro do container. O download do `espressif/cjson` exige acesso de rede ao `https://components.espressif.com/` (ou um mirror/cache configurado); em CI offline, pré-baixe o componente em uma camada/cache ou aponte o registro para um espelho interno.
- `scripts/docker_build.sh` lê `.idf-version` por padrão e aceita override por argumento ou variável `DOCKER_IDF_VERSION`; o target é `esp32` por padrão e pode ser alterado por `DOCKER_IDF_TARGET`. A tag da imagem gerada é `lab03-esp-idf:<versao>` (sobrescrevível por `IMAGE_TAG`).
- Evite usar a variável `IDF_VERSION` do ambiente: o próprio ESP-IDF exporta `IDF_VERSION=6.1.0` quando ativado, e esse valor não é uma tag válida da imagem. Por isso o script usa o nome específico `DOCKER_IDF_VERSION`.

Build via script:

```bash
cd labs/lab_03_ambientes_isolados
./scripts/docker_build.sh
# equivalente a:
docker build --build-arg IDF_VERSION=v6.1 --build-arg IDF_TARGET=esp32 \
  -t lab03-esp-idf:v6.1 .
```

Build direto com Docker (sem o script):

```bash
docker build --build-arg IDF_VERSION=v6.1 --build-arg IDF_TARGET=esp32 \
  -t lab03-esp-idf:v6.1 .
```

Uso da imagem como container de desenvolvimento (ou em CI) para recompilar com cache local:

```bash
docker run --rm -v "$PWD":/project -w /project \
  lab03-esp-idf:v6.1 idf.py build
```

Gravar/monitorar a partir do container no Linux (ajuste a porta):

```bash
docker run --rm -it --device=/dev/ttyUSB0 --group-add dialout \
  -v "$PWD":/project -w /project lab03-esp-idf:v6.1 \
  idf.py -p /dev/ttyUSB0 flash monitor
```

O build da imagem já deixa o firmware em `/project/build/lab_03_ambientes_isolados.bin`. Para extrair os artefatos de CI, use `docker create` + `docker cp` ou monte um volume no build.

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

Gravar e monitorar (ajuste a porta):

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

Ver o tamanho por componente:

```bash
idf.py size
idf.py size-components
```

## Tarefas, núcleos e memória

- Existe apenas a task `main` criada pelo ESP-IDF; `app_main()` roda no **Core 0** por padrão (`CONFIG_ESP_MAIN_TASK_AFFINITY_CPU0=y`) com pilha padrão de **3584 bytes** (`CONFIG_ESP_MAIN_TASK_STACK_SIZE`).
- Não há tasks adicionais, filas, semáforos, timers ou ISRs neste lab.
- `log_environment()` lê a descrição do app (`esp_app_get_description()`) e registra versões/target; `demo_cjson()` aloca temporariamente um buffer com `malloc()` para o JSON de exemplo, parseia com cJSON e libera o buffer e a árvore com `free()`/`cJSON_Delete()`.
- O laço principal usa `vTaskDelay(pdMS_TO_TICKS(APP_LOG_INTERVAL_MS))` (5 s por padrão), sem espera ativa.
- Tamanho observado do binário do app: `0x25240` bytes (~148 KiB), ocupando ~15% da partição `factory` padrão de 1 MB (≈85% livre). O bootloader gerado tem `0x6640` bytes (~25 KiB).
- O heap livre em runtime depende do build e dos componentes carregados; o buffer e a árvore cJSON são liberados ainda na inicialização, sem vazamento recorrente.

## `sdkconfig.defaults` e `menuconfig`

| Opção | Valor | Por quê |
|---|---|---|
| `CONFIG_IDF_TARGET` | `"esp32"` | Alvo padrão da série (ESP32-D0WD) |
| `CONFIG_ESPTOOLPY_FLASHSIZE_4MB` | `y` | Tamanho típico do módulo WROOM-32 |
| `CONFIG_ESPTOOLPY_FLASHMODE_DIO` | `y` | Modo de flash seguro para a placa |
| `CONFIG_ESPTOOLPY_FLASHFREQ_40M` | `y` | Frequência conservadora de flash |
| `CONFIG_LOG_DEFAULT_LEVEL_INFO` | `y` | Nível inicial de log em runtime |
| `CONFIG_LOG_MAXIMUM_LEVEL_VERBOSE` | `y` | Permite habilitar `DEBUG`/`VERBOSE` em runtime |

Para inspecionar ou alterar visualmente:

```bash
idf.py menuconfig
# Serial flasher config -> Flash size / Flash mode / Flash frequency
# Component config -> Log output -> Default log verbosity / Maximum log verbosity
```

Toda mudança feita no `menuconfig` deve ser refletida em `sdkconfig.defaults` para build reproduzível; por isso o `sdkconfig` gerado é ignorado no Git e no contexto Docker.

## Resultado esperado no monitor

Além do log de boot do bootloader e do IDF, a aplicação imprime algo semelhante a:

```text
I (xxx) LAB03: Lab 03 iniciado: ambientes isolados (EIM + Docker)
I (xxx) LAB03: ESP-IDF de compilacao: v6.1.0 (v6.1.0)
I (xxx) LAB03: Target: esp32 | Projeto: lab_03_ambientes_isolados | Versao do app: <hash-git>
I (xxx) LAB03: Build: Dec 23 2026 16:xx:xx | IDF gravado no app: v6.1.0
I (xxx) LAB03: cJSON (espressif/cjson): modo=docker-eim versao=3 detalhes.build=reproduzivel
I (xxx) LAB03: Ciclo 1: heap livre=<bytes> bytes
...
I (xxx) LAB03: Ciclo 2: heap livre=<bytes> bytes
```

Os timestamps, hashes e bytes de heap variam entre builds/máquinas. O esperado é:

- a versão exibida corresponder ao ESP-IDF ativo (6.1.x) e ao target `esp32`;
- o JSON mostrar `modo=docker-eim`, `versao=3` e `detalhes.build=reproduzivel`, provando que o componente gerenciado `espressif/cjson` foi resolvido pelo lock;
- um novo log de ciclo a cada ~5 s.

Se o JSON falhar, o log mostrará `ESP_LOGE` de parse/alocação; se o build em Docker falhar antes do binário, verifique rede/registro e a tag da imagem.

## Armadilhas de produção

- **Tag `latest` em Docker**: nunca use `FROM espressif/idf:latest` em CI; fixe uma tag imutável (`v6.1`, `release-v6.1`) e, para produção, considere fixar também o digest (`@sha256:...`).
- **Confusão entre nomes de versão**: o EIM usa `v6.1` (ativação), o lock registra `6.1.0`, a tag Docker disponível é `v6.1` (não `v6.1.0`) e o ambiente ativado exporta `IDF_VERSION=6.1.0`. Mantenha `.idf-version`, `Dockerfile`/`DOCKER_IDF_VERSION` e lock coerentes.
- **`dependencies.lock` por target**: o lock grava `target`. Trocar o alvo sem regenerar/revisar o lock gera locks inconsistentes ou erros de componentes; verse e revise o arquivo ao trocar de chip.
- **Lock fora do Docker**: se `dependencies.lock` for incluído no `.dockerignore` ou não for commitado, cada build resolve versões diferentes; o lock é a garantia de reprodutibilidade.
- **`sdkconfig` do host no contexto**: `COPY . .` sem `.dockerignore` leva `sdkconfig`/`build/` e mascara `sdkconfig.defaults`; o `.dockerignore` deste lab evita isso.
- **`managed_components` no Git**: é cache baixado pelo Component Manager; mantenha ignored. Em CI offline, prefira cache de build ou mirror do registro a commitar o diretório.
- **Rede no CI**: o primeiro build no container baixa `espressif/cjson` do `components.espressif.com`. Sem rede, o build falha; configure cache/mirror ou uma etapa de cache antes do build.
- **Variável `IDF_VERSION` do ambiente**: não use `${IDF_VERSION}` do shell para escolher a tag Docker; ela contém `6.1.0` (versão de ferramenta do IDF) e não existe como tag. Use `.idf-version` ou `DOCKER_IDF_VERSION`.
- **Scripts sem execução**: os scripts têm permissão de execução no repositório; se forem copiados por outro meio, rode `chmod +x scripts/*.sh` ou invoque com `bash scripts/...`.
- **Serial no container**: Docker Desktop no macOS/Windows não expõe a serial do host de forma simples; grave pelo host com EIM. No Linux, passe `--device` e ajuste permissões/grupo (`dialout`) ou use `--privileged` apenas quando estritamente necessário.
- **`RUN` no Dockerfile não herda o ambiente do `ENTRYPOINT`**: na imagem oficial `espressif/idf`, `idf.py` só entra no `PATH` depois que o entrypoint (ou `. ./export.sh` a partir de `${IDF_PATH}`) ativa o ambiente; um `RUN idf.py ...` direto falha com `idf.py: not found`.
- **Cache de camada Docker**: `COPY . .` invalida a camada a cada mudança de arquivo; em CI, se o tempo importar, use cache de build do BuildKit e/ou copie primeiro os arquivos de dependência, com cuidado para não quebrar o `set-target`.

## Notas de portabilidade (ESP32-C3/C6/S3/P4 e host)

- **Target**: o build pode ser alterado com `DOCKER_IDF_TARGET=esp32c3 ./scripts/docker_build.sh` (ou `idf.py set-target esp32c3` no host). Lembre-se de regenerar `dependencies.lock` para o novo `target`; o lock commitado é `esp32`.
- **Imagem Docker**: `espressif/idf:v6.1` é multi-arquitetura; em Mac ARM pode ser necessário `--platform linux/amd64` conforme o suporte da variante escolhida e o driver Docker. O build não usa periféricos, então qualquer target suportado pelo IDF compila o mesmo código.
- **Console/USB**: em C3/C6/S3/P4, placas podem expor USB Serial/JTAG nativo ou USB CDC em vez de UART0 via conversor micro-USB; a porta muda (`/dev/ttyACM*`, `cu.usbmodem*`) e o console pode precisar de `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG`/`CONFIG_ESP_CONSOLE_USB_CDC` em `sdkconfig.defaults`.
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

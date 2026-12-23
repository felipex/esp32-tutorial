# TASK-Lab 03 — Especificação

> **Status:** aprovada — implementada e build validada localmente (EIM v6.1) e em Docker (`espressif/idf:v6.1`) em `esp32` (2026-12-23)
> **Revisão 1 (2026-12-23):** aprovada — implementada; builds no host e no Docker com SHA-256 idênticos, scripts validados, sem placa — ver seção "Revisão 1".
> **Branch:** `lab-03-ambientes-isolados`
> **Resumo:** EIM + Docker + `dependencies.lock` + `README.md`, builds local e Docker validados em `esp32` em 2026-12-23; revisão 1 com build reproduzível comprovado host = Docker, imagem por digest, artefatos via BuildKit, cache do Component Manager e `check_env.sh --strict`, validada em 2026-12-23
> **Item do roteiro:** `plans/README.md` → Lab 03 — Ambientes Isolados (EIM + Docker para Build/CI)
> **Alvo:** ESP32 genérico (`esp32`, ESP32-D0WD / DevKit WROOM-32), ESP-IDF v6.x
> **Pasta prevista:** `labs/lab_03_ambientes_isolados/`

## 1. Objetivo didático

Demonstrar como tornar o build de um projeto ESP-IDF reproduzível em qualquer máquina/CI, isolando a versão do framework, as ferramentas e as dependências de componentes:

- Fixar a versão do ESP-IDF instalada via **EIM** (`v6.1` → 6.1.0), usando o ambiente ativado por versão (`activate_idf_v6.1.sh` / `eim run`) em vez de depender do `idf.py` global.
- Versionar um arquivo de referência de versão do projeto (`.idf-version`) e um script de verificação que falha cedo se o ambiente ativo não corresponder ao esperado.
- Entender o papel do `dependencies.lock` do **Component Manager**: manifesto com faixa de versão (`main/idf_component.yml`), lock gerado com versão exata + `component_hash` + `manifest_hash`, e comportamento em build limpo/CI.
- Compilar o mesmo projeto dentro de um **container Docker mínimo** baseado na imagem oficial `espressif/idf`, sem instalar ESP-IDF no host.
- Entender como atender projetos legados: coexistência de versões no EIM e imagem Docker fixada por tag (`IDF_VERSION`), sem `latest`.

## 2. Escopo

**Dentro do escopo:**

- Projeto `labs/lab_03_ambientes_isolados/`:
  - `CMakeLists.txt`, `main/CMakeLists.txt`, `main/app_main.c`, `main/board_config.h`, `sdkconfig.defaults`.
  - `main/idf_component.yml` declarando uma dependência do Component Registry (`espressif/cjson`, faixa `^1.7.19`) para gerar um `dependencies.lock` com componente real e hash.
  - `dependencies.lock` **versionado** no repositório.
  - `.idf-version` com a versão EIM esperada (`v6.1`).
  - App mínimo: inicializa, registra versão do IDF, target e descrição do app (`esp_app_get_description()`), parseia uma string JSON com cJSON usando heap e libera o buffer; depois entra em laço periódico de log.
  - `scripts/check_env.sh`: valida que o ambiente ativado corresponde ao `.idf-version`, que `idf.py` está no PATH e que existe `dependencies.lock`; retorna erro claro com a linha de ativação correta quando falha.
  - `scripts/docker_build.sh`: executa `docker build` passando `IDF_VERSION` lido de `.idf-version` (ou override explícito) e `IDF_TARGET=esp32`.
- Isolamento com Docker:
  - `Dockerfile` mínimo (`ARG IDF_VERSION=v6.1`, `FROM espressif/idf:${IDF_VERSION}`, `WORKDIR /project`, `COPY . .`, `RUN cd "${IDF_PATH}" && . ./export.sh && cd /project && idf.py set-target "${IDF_TARGET}" && idf.py build`).
  - `.dockerignore` excluindo `build/`, `sdkconfig`, `sdkconfig.old`, `managed_components/` e `.git/` para garantir build limpo a partir dos defaults e do lock.
- `README.md` completo em português, com esquema de pinagem da placa, fluxo EIM, explicação do `dependencies.lock`, comandos locais e Docker, uso de memória, armadilhas de produção, notas multiplataforma e referências.

**Fora do escopo:**

- Pipeline CI completo em GitHub Actions/outros (fica para o Projeto 1.3 — Ambiente de Build Reprodutível com CI). O `Dockerfile` e os scripts daqui são a base para esse pipeline.
- Publicação de imagem em registry, cache de build avançado (BuildKit cache mounts), mirror privado do Component Registry ou build 100% offline.
- Instalar uma segunda versão do ESP-IDF no ambiente local (a documentação explica o procedimento com EIM, mas a validação desta tarefa usa apenas a `v6.1` instalada).
- FreeRTOS avançado, periféricos, NVS/LittleFS, OTA e OTA rollback.
- Testes automatizados de unidade ou hardware-in-the-loop.

## 3. Hardware e pinagem proposta

Hardware mínimo:

- 1× ESP32 DevKit V1 de 30 pinos (ESP32-D0WD), 4 MB de flash.
- 1× cabo USB para alimentação, gravação e monitor serial.
- Nenhum componente externo: o firmware só usa UART0 (ponte USB-serial) para logs.

Esquema previsto para o `README.md` (mesmo padrão do Lab 01, adaptado):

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
       * GPIO0 fica apenas no botão BOOT/strapping desta placa.
```

Tabela de pinagem:

| Pino físico | Símbolo | GPIO | Uso neste lab | Observações |
|---|---|---|---|---|
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação 5 V | Entrada do regulador onboard |
| 30 | 3V3 | — | Saída 3,3 V | Não usar para cargas externas pesadas |
| 18 | TX0 | GPIO1 | UART0 TX (logs/monitor) | Via conversor USB-serial |
| 19 | RX0 | GPIO3 | UART0 RX (gravação/monitor) | Via conversor USB-serial |
| — | USB | — | Alimentação, gravação e monitor | — |
| — | BOOT | GPIO0 | Botão de boot/strapping (não usado) | Pressionar junto com EN para gravar se necessário |
| 27 | D2 | GPIO2 | LED onboard (não usado) | Pino de strapping |

Notas elétricas/operacionais:

- Todos os GPIOs são 3,3 V; não aplicar 5 V neles.
- No Docker em Linux, o acesso à serial exige passar o dispositivo (`--device=/dev/ttyUSB0` ou `/dev/ttyACM0`) e o usuário/grupo adequado (`dialout` ou `--group-add`). Em macOS/Windows o caminho da porta é diferente; o build no container não depende de porta serial.

## 4. Arquitetura proposta

### 4.1 Camada EIM (host de desenvolvimento)

- O EIM mantém cada instalação do ESP-IDF em `~/.espressif/vX.Y/esp-idf` com seus próprios tools (`xtensa-esp-elf`, CMake, Ninja, Python/venv) e gera `activate_idf_vX.Y.sh` em `~/.espressif/tools/`.
- O projeto fixa em `.idf-version` o nome da instalação esperada (`v6.1`). Não se versiona `eim_idf.json` (contém caminhos absolutos e estado local da máquina).
- Para usar o ambiente correto sem alterar o shell atual: `eim run 'idf.py build' v6.1`; para criar um shell isolado: `eim shell v6.1`; para o fluxo padrão do repo: `source ~/.espressif/tools/activate_idf_v6.1.sh`.
- `scripts/check_env.sh` compara `idf.py --version` com o número de `.idf-version` (ex.: `v6.1` → `ESP-IDF v6.1`), verifica `idf.py` disponível, presença de `sdkconfig.defaults`, `dependencies.lock` e confere a versão do `idf` no lock. Em caso de divergência, imprime instrução de correção e sai com código diferente de zero; é adequado para rodar como primeiro passo em CI.
- Versões legadas coexistem: para um projeto antigo, instala-se outra versão no EIM (ex.: `eim install v5.1`), ativa-se/executa-se com `eim run ... v5.1` ou usa-se o Dockerfile com `--build-arg IDF_VERSION=release-v5.1`. Nenhuma dessas ações altera o lock do Lab 03.

### 4.2 Component Manager e `dependencies.lock`

- `main/idf_component.yml` declara a dependência `espressif/cjson` com faixa compatível (`^1.7.19`); o Component Manager resolve a versão exata no primeiro build.
- O resultado é gravado em `dependencies.lock` (formato YAML): dependência `idf` (`source: idf`, `version: 6.1.0`), componente `espressif/cjson` com versão resolvida e `component_hash`, além de `manifest_hash`, `target: esp32` e `version`.
- O lock versionado garante que builds posteriores resolvam a mesma versão/hashes; alteração manual incorreta de hash gera erro de integridade do Component Manager. `managed_components/` e `build/` continuam ignorados pelo `.gitignore`.
- O código de aplicação usa cJSON de forma simples: parseia `{"modo":"docker-eim","versao":3,"detalhes":{"build":"reproduzivel"}}`, registra `modo`, `versao` e `detalhes.build` via logger e libera a árvore/buffer com `cJSON_Delete`/`free`. Qualquer falha de parse ou alocação é tratada com `ESP_LOGE`/`ESP_LOGW` sem panic.
- O lock é específico de `target` (`esp32`); trocar de alvo exige regenerar e revisar o lock (ver armadilhas).

### 4.3 Docker (CI / máquina sem ESP-IDF)

- `Dockerfile` deriva da imagem oficial `espressif/idf` com tag fixa (`ARG IDF_VERSION=v6.1`, default sobrescrevível apenas de forma explícita). A tag `latest` não é usada.
- O contexto de build é a própria pasta do lab (contém `CMakeLists.txt`, `main/`, `sdkconfig.defaults`, `dependencies.lock`, `idf_component.yml` em `main/`). `.dockerignore` impede que `build/`, `sdkconfig`, `managed_components/` e `.git/` do host contaminem o container.
- No build da imagem: `idf.py set-target "${IDF_TARGET}"` (default `esp32`) e `idf.py build`. O `sdkconfig` é gerado dentro do container a partir de `sdkconfig.defaults`; o download de `espressif/cjson` usa o lock e requer acesso à rede ao Component Registry (ou cache/mirror configurado).
- `scripts/docker_build.sh`:
  - verifica se `docker` existe;
  - lê `.idf-version` (`v6.1`) para o default de `IDF_VERSION` da imagem, aceitando override via primeiro argumento ou variável `DOCKER_IDF_VERSION` (não usa `IDF_VERSION`, que o ambiente do ESP-IDF já exporta como `6.1.0` e não é uma tag válida da imagem);
  - escolhe o target via `DOCKER_IDF_TARGET` (default `esp32`);
  - executa `docker build --build-arg IDF_VERSION=... --build-arg IDF_TARGET=... -t lab03-esp-idf:${IDF_VERSION} .` na pasta do lab;
  - exibe resumo/erro e retorna código diferente de zero em falha.
- Para depuração/CI avançado, o README mostra o uso da imagem como base de container de desenvolvimento (`docker run --rm -v "$PWD":/project -w /project ... idf.py build`) e a passagem de dispositivo serial em Linux.

### 4.4 Aplicação e memória

- Task única `main` do ESP-IDF (Core 0 por default), executando `app_main()` e um laço com `vTaskDelay(pdMS_TO_TICKS(APP_LOG_INTERVAL_MS))` (default 5000 ms).
- Sem tasks, filas, semáforos ou ISRs adicionais.
- Heap: alocação temporária do buffer JSON e da árvore cJSON no init, liberada ainda em `app_main`; laço periódico apenas registra logs. Sem alocação recorrente.
- Tratamento de erro: cJSON/clone/parse tratados explicitamente; `esp_err_t` verificados onde aplicável; logs claros com `TAG` `LAB03`.

## 5. Arquivos previstos

```text
labs/lab_03_ambientes_isolados/
├── .dockerignore              # build/, sdkconfig, sdkconfig.old, managed_components/, .git/
├── .idf-version               # v6.1 (versão EIM esperada pelo projeto)
├── CMakeLists.txt             # projeto ESP-IDF padrão (sem MINIMAL_BUILD para manter cjson/libs)
├── Dockerfile                 # ARG IDF_VERSION=v6.1; FROM espressif/idf:${IDF_VERSION}; build no container
├── dependencies.lock          # gerado pelo Component Manager e versionado
├── sdkconfig.defaults         # flash 4 MB, DIO/40 MHz, níveis de log, target esp32
├── README.md
├── scripts/
│   ├── check_env.sh           # valida EIM/IDF ativo x .idf-version e lock
│   └── docker_build.sh        # wrapper de docker build usando .idf-version e IDF_TARGET
└── main/
    ├── CMakeLists.txt         # registra app_main.c e PRIV_REQUIRES (esp_app_format, freertos etc.)
    ├── board_config.h         # intervalos, strings JSON de demo, tags
    ├── app_main.c             # logs de ambiente, parse cJSON, laço periódico
    └── idf_component.yml      # dependencies: idf >= 6.1, espressif/cjson: "^1.7.19"
```

Detalhes de build/CMake:

- `main/CMakeLists.txt` registra `app_main.c` e adiciona em `PRIV_REQUIRES` os componentes usados (`esp_app_format`, `esp_common`/`log` conforme headers, `freertos`). Dependências gerenciadas por `idf_component.yml` (cJSON) são expostas automaticamente pelo Component Manager.
- Se necessário, `sdkconfig.defaults` inclui `CONFIG_IDF_TARGET="esp32"`, flash 4 MB (`CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y`), modo DIO/40 MHz e níveis de log `INFO`/`VERBOSE` como nos labs anteriores.
- Sem `partitions.csv` (tabela padrão; sem NVS customizada, LittleFS ou OTA).

## 6. Configuração e build

`labs/lab_03_ambientes_isolados/sdkconfig.defaults` previsto:

```ini
CONFIG_IDF_TARGET="esp32"
CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y
CONFIG_ESPTOOLPY_FLASHMODE_DIO=y
CONFIG_ESPTOOLPY_FLASHFREQ_40M=y
CONFIG_LOG_DEFAULT_LEVEL_INFO=y
CONFIG_LOG_MAXIMUM_LEVEL_VERBOSE=y
```

Fluxo local previsto (EIM):

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
cd labs/lab_03_ambientes_isolados
./scripts/check_env.sh
idf.py set-target esp32
idf.py build
```

Fluxo com EIM sem ativar shell:

```bash
cd labs/lab_03_ambientes_isolados
eim run './scripts/check_env.sh' v6.1
eim run 'idf.py set-target esp32' v6.1
eim run 'idf.py build' v6.1
```

Fluxo Docker previsto:

```bash
cd labs/lab_03_ambientes_isolados
./scripts/docker_build.sh
# ou diretamente:
docker build --build-arg IDF_VERSION=v6.1 --build-arg IDF_TARGET=esp32 -t lab03-esp-idf:v6.1 .
```

Após alterar `main/idf_component.yml` ou o target, regenerar o lock localmente (removendo `dependencies.lock`/`managed_components/` se necessário) e commitar o novo lock. Um `sdkconfig` existente prevalece sobre `sdkconfig.defaults`; remova-o antes de validar defaults limpos.

## 7. Plano de validação

1. **Build limpo local**: apagar `build/`, `sdkconfig`, `managed_components/` (se existirem) e rodar `./scripts/check_env.sh` + `idf.py set-target esp32` + `idf.py build` com EIM v6.1; sem warnings/errors.
2. **Lock**: confirmar que `dependencies.lock` foi criado/atualizado com `idf` 6.1.0, `espressif/cjson` resolvido com `component_hash` e `target: esp32`; apagar `managed_components/` e rebuildar sem alterar o lock (diff vazio).
3. **Script de ambiente**: rodar `scripts/check_env.sh` no ambiente v6.1 (passa) e simular divergência (ex.: executar com `.idf-version` temporariamente alterado em cópia) para confirmar mensagem de erro e exit code diferente de zero.
4. **Build Docker**: rodar `scripts/docker_build.sh` com Docker disponível; confirmar que a imagem `lab03-esp-idf:v6.1` compila o app do zero sem `build/`/`sdkconfig` do host. Se Docker não estiver acessível no ambiente de validação, registrar a limitação e validar ao menos `docker --version` + sintaxe do Dockerfile/scripts.
5. **Simulação de lock para outro alvo (opcional, sem commitar)**: verificar que alterar `IDF_TARGET`/target exige regenerar `dependencies.lock` (target muda) e restaurar o lock `esp32`.
6. **Execução em placa (se disponível)**: gravar via EIM e monitorar; conferir logs com versão `ESP-IDF v6.1.0`/`6.1.0`, target `esp32`, `APP_DESC` (data/hora de build) e JSON parseado (`modo=docker-eim`, `versao=3`, `detalhes.build=reproduzivel`). Sem placa, validar o binário gerado e o tamanho/memória via `idf.py size`.
7. **README**: revisar esquema de pinagem, comandos e seção de referências antes de marcar o checkbox do Lab 03 em `plans/README.md` e atualizar "Progresso".

## 8. Estrutura prevista do `README.md`

1. Objetivo didático.
2. Hardware e esquema de pinagem da placa (diagrama ASCII + tabela + notas elétricas/serial).
3. Estrutura de arquivos e fluxo de ambiente (EIM → build local; Docker → build em container).
4. EIM: versões isoladas, `.idf-version`, `activate_idf_*.sh`, `eim run/shell/select/install`, por que não versionar `eim_idf.json`, como atender projetos legados.
5. Component Manager: `main/idf_component.yml`, geração e conteúdo do `dependencies.lock`, integridade/hashes, `managed_components/`.
6. Dockerfile, `.dockerignore` e scripts (`check_env.sh`, `docker_build.sh`): construção, cache, requisitos de rede, uso em CI e passagem de serial.
7. Comandos de build, flash e monitor (local e Docker).
8. Tarefas, núcleos e uso de memória (heap temporário do cJSON, task main).
9. Explicação de `sdkconfig.defaults` e de `menuconfig`.
10. Resultado esperado no monitor e tamanho aproximado do binário.
11. Armadilhas de produção: `latest` em imagens, divergência `.idf-version` vs EIM vs Docker, lock sem revisão/por target, `sdkconfig` do host no contexto Docker, falta de `dependencies.lock` no contexto, rede/registry em CI, cache/`managed_components`, permissões de serial no container, mudanças de versão do EIM sem atualizar lock/imagem.
12. Notas de portabilidade para ESP32-C3/C6/S3/P4 e host Linux/macOS/Windows.
13. Referências (documentação oficial ESP-IDF v6.1 sobre EIM, Component Manager, `dependencies.lock`, Docker image `espressif/idf`, Dockerfile e boas práticas de CI).

## Revisão 1 — correções e melhorias (aprovada)

Revisão pedida após a conclusão do lab, com todas as melhorias propostas (A–F). Branch: `lab-03-revisao`. Os itens B, C e D antecipam blocos do Projeto 1.3: lá eles serão apenas orquestrados num workflow de GitHub Actions.

**Experimento prévio (2026-12-23):** com `CONFIG_APP_REPRODUCIBLE_BUILD=y` e `PROJECT_VER` fixo, o `.bin` gerado no host (EIM) e no Docker (`espressif/idf:v6.1`) teve o **mesmo SHA-256**. Sem essas opções, os binários diferem (data/hora do build e versão vinda do `git describe`, que não existe no contexto Docker porque `.git/` está no `.dockerignore`).

### R1. Correções

1. **Reprodutibilidade real** — resolvida pelo item A.
2. **`check_env.sh`**: a comparação de versão passa a usar regex com fim delimitado (`ESP-IDF v6\.1([^0-9.]|$)`), para não aceitar `v6.10`.
3. **`docker run` de desenvolvimento**: usar a imagem oficial (`espressif/idf` do `.idf-image`) com `-u "$(id -u):$(id -g)" -e HOME=/tmp`, para que `build/` não fique com dono `root` no host.
4. **Serial no container**: `--group-add "$(stat -c %g /dev/ttyUSB0)"` (GID do host) no lugar de `--group-add dialout`.
5. **README**: GPIO5 nos pinos de strapping; `/dev/ttyACM0` só nas notas de portabilidade; DIO/40 MHz explicados como padrões do IDF fixados explicitamente; imagem `espressif/idf:v6.1` é multi-arquitetura (`linux/amd64` e `linux/arm64`), sem necessidade de `--platform` em Mac ARM; notas de núcleos como nos Labs 01/02.
6. **`demo_cjson()`**: parsear o literal direto com `cJSON_Parse()` (sem `malloc`/`memcpy`) e usar `valueint`.

### R2. Melhorias

**A — Build reproduzível comprovado**
- `sdkconfig.defaults`: `CONFIG_APP_REPRODUCIBLE_BUILD=y` (remove data, hora e caminhos absolutos do binário; seleciona `COMPILER_HIDE_PATHS_MACROS`).
- `CMakeLists.txt`: `set(PROJECT_VER "1.1.0")` antes do `include(project.cmake)`.
- Novo `scripts/compare_builds.sh`: compila no host (exige ambiente EIM ativo), extrai os artefatos do Docker (item B) e compara o SHA-256 de app, bootloader e tabela de partições. Imprime a tabela de hashes e sai com código ≠ 0 se algum diferir.

**B — Artefatos via BuildKit**
- `Dockerfile` multi-stage: estágio `build` (como hoje) e estágio final `artifacts` (`FROM scratch`) só com `lab_03_ambientes_isolados.bin`, `.elf`, `bootloader.bin`, `partition-table.bin`, `flash_args` e `flasher_args.json` (`flash_args` acrescentado na implementação, para gravar com `esptool write-flash @flash_args`).
- `scripts/docker_build.sh`: `docker build --target artifacts --output type=local,dest=out/ .`; opção `--image` mantém o comportamento antigo (gerar a imagem `lab03-esp-idf:<versão>`).
- `out/` entra no `.gitignore` da raiz e no `.dockerignore`.
- README mostra como gravar a partir de `out/` com `esptool.py` / `idf.py` e `flasher_args.json`.

**C — Imagem fixada por digest**
- Novo `.idf-image` com `espressif/idf:v6.1@sha256:81893c71bb5e570088901f21def8684c25cd2a9020281bd01b843a7655edb18c` (digest do índice multi-arquitetura).
- `Dockerfile`: `ARG IDF_IMAGE` (default = conteúdo do `.idf-image`) no lugar de `ARG IDF_VERSION`.
- `docker_build.sh`: lê `.idf-image` por padrão; `DOCKER_IDF_VERSION`/argumento continuam funcionando para projetos legados (gera `espressif/idf:<versão>` sem digest e avisa).
- `check_env.sh`: confere que a tag do `.idf-image` corresponde ao `.idf-version`.
- README explica tag x digest e como atualizar o digest (`docker buildx imagetools inspect`).

**D — Modo estrito para CI**
- `check_env.sh --strict`: além das checagens atuais, roda `idf.py reconfigure` (o Component Manager reescreve o lock se o manifesto mudou) e falha com `git diff --exit-code -- dependencies.lock` se o lock não estiver atualizado/commitado.

**E — Cache do Component Manager no Docker**
- `Dockerfile`: `ENV IDF_COMPONENT_CACHE_PATH=/opt/component-cache` e `RUN --mount=type=cache,target=/opt/component-cache ...` no build, para não baixar o `espressif/cjson` a cada build.
- README: requisito de BuildKit (padrão no Docker Engine 23+), e o que acontece sem rede/cache.

**F — App mostra reprodutibilidade e identidade**
- `log_environment()` passa a mostrar se o build é reproduzível (`CONFIG_APP_REPRODUCIBLE_BUILD`), a versão `1.1.0` e o SHA-256 do ELF (`esp_app_get_elf_sha256`), como no Lab 01; data/hora aparecem como "omitidas (build reproduzivel)".

### R3. Arquivos

- `labs/lab_03_ambientes_isolados/`: `CMakeLists.txt`, `sdkconfig.defaults`, `Dockerfile`, `.dockerignore`, **novo** `.idf-image`, `scripts/check_env.sh`, `scripts/docker_build.sh`, **novo** `scripts/compare_builds.sh`, `main/app_main.c`, `main/board_config.h` (se preciso), `README.md`.
- `.gitignore` da raiz: `out/`.
- `dependencies.lock`: deve continuar idêntico (manifesto não muda); conferir.

### R4. Validação

1. Build local limpo (`rm -rf build sdkconfig && idf.py set-target esp32 && idf.py build`) sem warnings.
2. `./scripts/check_env.sh` e `./scripts/check_env.sh --strict` passando; simular lock desatualizado (alterar o manifesto temporariamente) e ver o `--strict` falhar.
3. `./scripts/docker_build.sh` gerando `out/` com os 6 artefatos; segundo build reaproveitando o cache (sem novo download do `cjson`).
4. `./scripts/compare_builds.sh` com todos os hashes iguais; registrar os hashes no README.
5. Sem placa: validação só de build/scripts, registrada no README.
6. Atualizar a linha do Lab 03 em "Progresso" (`plans/README.md`); commit `feat(lab-03): ...` e PR para `main`.


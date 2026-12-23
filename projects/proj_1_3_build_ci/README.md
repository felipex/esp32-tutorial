# Projeto 1.3 — Ambiente de Build Reprodutível com CI

## Objetivo

Compilar todos os labs e projetos do repositório a cada pull request, no mesmo ambiente fixado que se usa localmente, e publicar os binários prontos para gravar.

O [Lab 03](../../labs/lab_03_ambientes_isolados/README.md) fez isso para um projeto isolado. Aqui a solução vale para o repositório inteiro:

| Lab 03 | Projeto 1.3 |
|---|---|
| Contexto Docker = pasta do lab, sem acesso a `components/` | Contexto = raiz do repositório |
| Nome do projeto fixo no `Dockerfile` | Um `Dockerfile` para qualquer projeto |
| Execução manual | GitHub Actions em matriz |
| Lock conferido com `git diff` no host | Lock conferido dentro do container |
| Artefatos em `out/` | Artefatos publicados no GitHub, com checksums |

O firmware desta pasta é propositalmente simples: usa `components/` da raiz e mostra no log o hash que o liga ao artefato do CI.

## Hardware e pinagem

O CI não usa hardware. Para rodar o firmware: 1× ESP32 DevKit V1 de 30 pinos (4 MB de flash) e 1× cabo USB. Nenhuma ligação externa.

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
          D12   12 |                      | 27  D2  (GPIO2 / LED onboard / strapping)
          D13   13 |                      | 28  D15 (GPIO15 / strapping)
          GND   14 |                      | 29  GND
          VIN   15 |                      | 30  3V3
                   +----------------------+
                       [ USB micro-B ]
```

| Pino físico | Símbolo | GPIO | Uso | Observações |
|---|---|---|---|---|
| 27 | D2 | 2 | LED onboard (heartbeat) | Strapping. Ajustável em `LED_DRIVER_GPIO`; algumas placas não têm este LED |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (gravação e logs) | Via conversor USB-serial |
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação de 5 V | Também alimentada pelo USB |
| 30 | 3V3 | — | Saída de 3,3 V | Não usada |

GPIO0 (botão BOOT), 2, 5, 12 e 15 são os pinos de strapping do ESP32. Nenhum pull-up externo é necessário.

## Estrutura de arquivos

```text
.github/workflows/build.yml         # na raiz por exigencia do GitHub

projects/proj_1_3_build_ci/
├── .idf-version                    # v6.1
├── .idf-image                      # imagem espressif/idf com digest
├── CMakeLists.txt, sdkconfig.defaults, dependencies.lock
├── docker/
│   ├── Dockerfile                  # estagios build, artifacts e host-test
│   └── Dockerfile.dockerignore     # vale so para este Dockerfile
├── scripts/
│   ├── listar_projetos.sh          # JSON da matriz
│   ├── conferir_versoes.sh         # .idf-version x .idf-image x Lab 03
│   ├── build_docker.sh             # compila um projeto e exporta para out/
│   ├── testar_host.sh              # executa um test_apps/host
│   └── conferir_lock.sh            # usado dentro do container
└── main/                           # firmware de demonstracao
```

## Como funciona

```text
pull_request / push (dev, main) / manual
        │
   [ preparar ]  confere versoes e lista os projetos (JSON)
        │
        ├──> [ firmware ]     1 job por lab/projeto ──> artefato
        ├──> [ testes-host ]  1 job por test_apps/host
        │
   [ ci-ok ]     falha se algum job anterior falhar
```

### Descoberta dos projetos

Todo `labs/*/` ou `projects/*/` com um `CMakeLists.txt` que inclua `project.cmake` entra na matriz. Um lab novo é compilado **sem editar o workflow**. Pastas `test_apps/host/` entram na matriz de testes.

### Docker com contexto na raiz

O `COPY . /repo` leva o repositório inteiro, então `../../components` existe dentro do container como no seu PC. O BuildKit procura `Dockerfile.dockerignore` ao lado do `Dockerfile`, o que evita um `.dockerignore` na raiz.

O estágio `artifacts` contém só os arquivos de saída, exportados com `--output`. O estágio `host-test` compila para o target `linux` e executa os testes; se um falhar, o `docker build` falha.

### Verificação do `dependencies.lock`

O build reescreve o lock sem avisar. O `conferir_lock.sh` compara o arquivo antes e depois:

| Antes | Depois | Resultado |
|---|---|---|
| Existe | Igual | OK |
| Existe | Diferente | Falha e mostra o diff |
| Não existe | Não é gerado | OK |
| Não existe | É gerado | Falha: o lock precisa ser versionado |

**Componentes compartilhados mudam locks de outros labs.** Um componente novo com `idf_component.yml` em `components/`, ou uma mudança de versão nele, altera o `manifest_hash` dos projetos que declaram `EXTRA_COMPONENT_DIRS`, mesmo que não o usem. Quem altera `components/` atualiza esses locks no mesmo PR.

### Artefatos

Cada projeto gera um artefato, retido por 14 dias:

```text
proj_1_3_build_ci/
├── SHA256SUMS                      # confira com: sha256sum -c SHA256SUMS
├── build-info.txt                  # projeto, target, imagem e commit
├── flash_args, flasher_args.json
├── proj_1_3_build_ci.bin / .elf
├── bootloader/bootloader.bin
└── partition_table/partition-table.bin
```

Em um PR, o GitHub compila um commit de merge temporário (branch + `dev`). O `build-info.txt` registra esse commit e o da branch.

### Segurança do workflow

- `permissions: contents: read` e nenhum segredo.
- Evento `pull_request`, e não `pull_request_target`, que daria acesso a segredos a código de forks.
- Actions fixadas pelo SHA do commit: uma tag pode ser movida, um SHA não.
- Nomes de pasta chegam aos scripts por variável de ambiente, nunca interpolados no `run:`.

## Build, flash e monitor

No host, com EIM:

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh
cd projects/proj_1_3_build_ci
idf.py set-target esp32
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor     # sair: Ctrl+]
```

Em Docker, a partir da raiz, para **qualquer** lab ou projeto (exige BuildKit, padrão no Docker Engine 23+):

```bash
projects/proj_1_3_build_ci/scripts/build_docker.sh labs/lab_02_componentes_reutilizaveis
projects/proj_1_3_build_ci/scripts/testar_host.sh components/heartbeat/test_apps/host
```

Os artefatos ficam em `out/<projeto>/`, na raiz.

Com o artefato do CI, sem compilar nada (exige `esptool` v5):

```bash
gh run download <id-da-execucao> -n proj_1_3_build_ci -D artefato
cd artefato
sha256sum -c SHA256SUMS
esptool --chip esp32 -p /dev/ttyUSB0 write-flash @flash_args
```

O `<id-da-execucao>` aparece em `gh run list --workflow build.yml`. O mesmo arquivo pode ser baixado na página da execução, em **Artifacts**.

## Quando o CI falha

Abra o job que falhou e reproduza no seu PC com o mesmo script:

| Mensagem | Causa | O que fazer |
|---|---|---|
| `dependencies.lock desatualizado` | Manifesto ou componente mudou | Rode `idf.py reconfigure` no projeto, revise o diff e versione o lock |
| `o build gerou dependencies.lock` | Lock nunca versionado | Versione o lock gerado |
| `.idf-image usa X, mas .idf-version espera Y` | Atualização pela metade | Veja a seção seguinte |
| Erro de compilação | Código | `build_docker.sh <pasta>` |
| `FAIL` em `testes (...)` | Teste de unidade | `testar_host.sh <pasta>` |

O `ci-ok` só resume os outros: a causa está sempre em outro job.

## Manutenção

**Atualizar a versão do ESP-IDF:** consulte o digest e altere, no mesmo PR, `.idf-version`, `.idf-image` e o `ARG IDF_IMAGE` do `Dockerfile`, aqui e no Lab 03, além dos locks. O job `preparar` falha enquanto houver divergência.

```bash
docker buildx imagetools inspect espressif/idf:v6.1 | grep -m1 Digest
```

**Tornar o CI obrigatório:** no GitHub, em *Settings → Rules → Rulesets*, crie uma regra para `dev` e `main` com *Require status checks to pass* e escolha **`ci-ok`**. Não escolha os jobs da matriz: os nomes deles mudam conforme os projetos.

## Tarefas, núcleos e memória

| Contexto | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| `main_task` | 0 | 1 | 3584 bytes (padrão) | Identificação e laço do heartbeat |

Não há filas, ISRs ou tasks adicionais. O laço dorme até a próxima troca do LED.

`idf.py size` em 2026-12-23: imagem de 134 863 bytes (Flash Code 51 734, Flash Data 30 440, IRAM 42 223, DRAM estática 12 922).

## `sdkconfig.defaults` e `menuconfig`

| Opção | Por quê |
|---|---|
| `CONFIG_IDF_TARGET="esp32"` | Alvo da série |
| `CONFIG_ESPTOOLPY_FLASHSIZE_4MB`, `FLASHMODE_DIO`, `FLASHFREQ_40M` | Módulo WROOM-32; modo e frequência são os padrões, fixados |
| `CONFIG_LOG_DEFAULT_LEVEL_INFO` | Nível de log |
| `CONFIG_APP_REPRODUCIBLE_BUILD` | Remove data, hora e caminhos do binário |

No `menuconfig`, os menus **LED Driver** e **Heartbeat** vêm dos componentes compartilhados. Um `sdkconfig` existente prevalece sobre os defaults: apague-o depois de alterá-los.

## Resultado esperado

```text
I (xxx) PROJ13: proj_1_3_build_ci v1.0.0 | ESP-IDF v6.1 | target esp32
I (xxx) PROJ13: ELF SHA-256: <64 digitos hexadecimais>
```

Depois, o LED dá dois pulsos curtos a cada 2 s. O hash deve ser igual ao da linha `proj_1_3_build_ci.elf` em `SHA256SUMS`: isso prova que a placa roda o binário do CI.

## Resultados da validação

Em 2026-12-23, com a imagem de `.idf-image`:

- Firmware com **SHA-256 idênticos** no host (EIM) e no artefato baixado do GitHub Actions: app (`acd5a03fb27a4ec3…`), ELF, bootloader e tabela de partições.
- CI completo em cerca de 3 minutos: 8 firmwares e 3 conjuntos de testes em paralelo. Cada job da matriz leva de 1min40 a 2min50; o mais lento é o Lab 03, que não usa `MINIMAL_BUILD`.
- Disco do runner após o build: 68 GB usados e 77 GB livres.
- O próprio CI barrou este projeto na primeira execução: o lock ficou desatualizado quando `sys_monitor` entrou na `dev`.
- Falhas provocadas em cópias temporárias, todas detectadas: lock desatualizado, lock ausente, erro de compilação, teste reprovado e versão divergente.
- Placa (ESP32-D0WDQ6-V3): o artefato do CI, gravado com `esptool` e `flash_args`, inicia sem erros, e o SHA-256 do log (`55c461cdf97badef…`) é o do `.elf` publicado. O LED não foi conferido visualmente.

## Armadilhas de produção

- **Hash que muda sem o código mudar:** só o Lab 03 e este projeto usam `CONFIG_APP_REPRODUCIBLE_BUILD`. Nos demais, data e hora entram no binário.
- **Versão do app nos outros labs:** `.git` não entra no container, então projetos sem `PROJECT_VER` não recebem a versão do `git describe`. Use o `build-info.txt` para saber o commit.
- **Build incremental esconde lock desatualizado:** se só mudou algo em `components/` (por exemplo, após um `git merge`), `idf.py build` pode não reexecutar o CMake e deixa o lock antigo. Rode `idf.py reconfigure`. O CI sempre compila do zero.
- **Actions desatualizadas:** fixar por SHA impede surpresas, mas também correções automáticas. Revise periodicamente.
- **Artefato não é release:** expira em 14 dias. Firmware entregue a alguém precisa de armazenamento permanente e, em produção, assinatura.
- **Teste em cache:** o BuildKit não repete um passo cujo conteúdo não mudou. O `testar_host.sh` usa `--no-cache-filter` para que os testes realmente executem.
- **Imagem de cerca de 4 GB** baixada em cada job: é o maior custo de tempo do CI. Com muitos projetos, agrupe-os ou compile só os afetados.
- **Rede:** o Lab 03 baixa o `cjson` do Registry a cada execução. O cache do BuildKit só persiste no seu PC, não nos runners do GitHub.
- **CI verde não testa hardware:** ele prova que o código compila e que a lógica pura passa nos testes.

## Notas para ESP32-C3/C6/S3/P4

- **Target:** `DOCKER_IDF_TARGET=esp32s3 build_docker.sh <pasta>` compila para outro chip, mas o lock registra o target; se o projeto tiver lock, a verificação falha até ele ser regenerado. Os `sdkconfig.defaults` da série também fixam `esp32`.
- **Imagem:** a mesma imagem inclui os toolchains Xtensa (ESP32, S3) e RISC-V (C3, C6, P4).
- **Bootloader:** o offset muda (`0x1000` no ESP32, `0x0` no C3/C6/S3 e `0x2000` no P4). O `flash_args` já traz o valor certo.
- **LED:** muitas placas C3, C6 e S3 têm LED endereçável (WS2812), que não funciona com `led_driver`. GPIO2 é strapping no C3, mas não no S3.
- **Serial:** C3, C6, S3 e P4 têm USB Serial/JTAG e podem aparecer como `/dev/ttyACM0`.

## Referências

- [ESP-IDF v6.1 — IDF Docker Image](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/tools/idf-docker-image.html)
- [ESP-IDF v6.1 — Reproducible Builds](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/reproducible-builds.html)
- [ESP-IDF v6.1 — Running Applications on Host](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-guides/host-apps.html)
- [IDF Component Manager](https://docs.espressif.com/projects/idf-component-manager/en/latest/)
- [GitHub Actions — Workflow syntax](https://docs.github.com/en/actions/writing-workflows/workflow-syntax-for-github-actions)
- [GitHub Actions — Security hardening](https://docs.github.com/en/actions/security-for-github-actions/security-guides/security-hardening-for-github-actions)
- [Docker — Build context e `.dockerignore`](https://docs.docker.com/build/concepts/context/)
- [Docker — Local exporter](https://docs.docker.com/build/exporters/local-tar/)

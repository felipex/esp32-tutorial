# TASK-Projeto 1.3 — Especificação

> **Status:** aprovada (opção A da seção 8) — implementada; build local, Docker e GitHub Actions validados em `esp32`; artefato do CI gravado em placa com hash conferido (2026-12-23); LED sem conferência visual
> **Resumo:** workflow com descoberta automática de projetos, `Dockerfile` com contexto na raiz, verificação de `dependencies.lock`, testes de host e artefatos com checksums; CI verde com 8 firmwares e 3 conjuntos de testes em cerca de 3 minutos, e binários do CI idênticos aos do host
> **Item do roteiro:** `plans/README.md` → Projeto 1.3 — Ambiente de Build Reprodutível com CI
> **Alvo:** ESP32 genérico (`esp32`, ESP32-D0WD / DevKit WROOM-32), ESP-IDF v6.1
> **Branch:** `proj-1-3-build-ci` (a partir da `dev`)
> **Pasta prevista:** `projects/proj_1_3_build_ci/`, mais o workflow em `.github/workflows/build.yml`

## 1. Objetivo

Compilar automaticamente todos os labs e projetos do repositório a cada pull request, em um ambiente fixado e igual ao que se usa localmente, e entregar os binários prontos para gravar.

O Lab 03 resolveu isso para **um** projeto. Este projeto estende a solução para o repositório:

| Lab 03 | Projeto 1.3 |
|---|---|
| Contexto Docker = pasta do lab, sem acesso a `components/` | Contexto = raiz do repositório |
| Um projeto, nome fixo no `Dockerfile` | Um `Dockerfile` para qualquer projeto |
| Execução manual | GitHub Actions em matriz |
| Lock conferido com `git diff` no host | Lock conferido dentro do container |
| Artefatos em `out/` | Artefatos publicados no GitHub, com checksums |

## 2. Escopo

**Dentro do escopo:**

- `Dockerfile` genérico com contexto na raiz e imagem fixada por versão e digest.
- Workflow que descobre os projetos sozinho e compila cada um em um job da matriz.
- Verificação de `dependencies.lock` em cada projeto.
- Publicação dos binários, com `SHA256SUMS` e a identificação do commit.
- Execução dos testes de host (target `linux`) já existentes no repositório.
- Os mesmos scripts no CI e na máquina local.
- Firmware mínimo que usa `components/` da raiz e mostra o hash que o liga ao artefato do CI.

**Fora do escopo:**

- Mudar labs concluídos, `components/`, `AGENTS.md` ou `CLAUDE.md`.
- Compilar só os projetos afetados por cada mudança: útil quando o repositório crescer; hoje são poucos projetos.
- Outros targets além de `esp32` e várias versões do IDF.
- Releases, assinatura de firmware, OTA e testes em placa pelo CI.
- Publicar imagem própria em registry.
- Tornar o check obrigatório no GitHub: é uma configuração da conta, feita pelo usuário. O README explica como.

## 3. Hardware e pinagem proposta

O CI não usa hardware. O firmware de demonstração precisa de 1× ESP32 DevKit V1 de 30 pinos (4 MB de flash) e 1× cabo USB.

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
```

| Pino físico | Símbolo | GPIO | Uso | Observações |
|---|---|---|---|---|
| 27 | D2 | 2 | LED onboard (heartbeat) | Strapping; ajustável em `LED_DRIVER_GPIO`. Algumas placas não têm este LED |
| 18 / 19 | TX0 / RX0 | 1 / 3 | UART0 (gravação e logs) | Via conversor USB-serial |
| 14 / 29 | GND | — | Referência comum | — |
| 15 | VIN | — | Alimentação de 5 V | Também alimentada pelo USB |

GPIO12 também é pino de strapping. Nenhuma ligação externa nem pull-up é necessário.

## 4. Arquitetura proposta

### 4.1 Workflow

```text
pull_request / push (dev, main) / manual
        │
   [ preparar ]  confere versoes e lista os projetos (JSON)
        │
        ├──> [ firmware ]     matriz: 1 job por lab/projeto ──> artefato
        ├──> [ testes-host ]  matriz: 1 job por test_apps/host
        │
   [ ci-ok ]     falha se algum job anterior falhar
```

- **Descoberta automática:** um projeto é toda pasta de `labs/*/` ou `projects/*/` cujo `CMakeLists.txt` inclui `project.cmake`. Testes são pastas `test_apps/host/`. Um lab novo entra na matriz sem editar o workflow, o que evita conflito entre tarefas paralelas.
- **`fail-fast: false`:** a falha de um projeto não esconde o resultado dos outros.
- **`ci-ok`:** um único nome estável para usar como check obrigatório, já que os nomes da matriz mudam conforme os projetos.
- **`concurrency`:** um novo push no mesmo PR cancela a execução anterior.
- **Sem filtro por caminho:** um workflow ignorado por `paths` deixaria pendente um check obrigatório.
- **Segurança:** `permissions: contents: read`, nenhum segredo, evento `pull_request` (não `pull_request_target`), actions fixadas pelo SHA do commit e nomes de pasta passados aos scripts por variável de ambiente.

### 4.2 Docker

- **Estágio `build`:** copia o repositório, guarda o lock, roda `set-target` e `build` na pasta indicada por `PROJECT_PATH` e confere o lock.
- **Estágio `artifacts`** (`FROM scratch`): `.bin`, `.elf`, bootloader, tabela de partições, `flash_args` e `flasher_args.json`, na estrutura de `build/`.
- **Estágio `host-test`:** compila para `linux` e executa os testes; o código de saída decide o resultado.
- Usa `Dockerfile.dockerignore`, ao lado do `Dockerfile`, em vez de um `.dockerignore` na raiz. Ele exclui `.git`, `worktree/`, `build/`, `sdkconfig`, `managed_components/` e `out/`.
- O `RUN` usa `bash`, porque o `export.sh` do IDF não funciona no `sh` da imagem quando chamado de outra pasta.

### 4.3 Versão do IDF

`.idf-version` (`v6.1`) e `.idf-image` (tag e digest) ficam na pasta do projeto, no formato do Lab 03. O job `preparar` falha se os dois divergirem entre si ou dos arquivos do Lab 03, para que uma atualização não fique pela metade.

### 4.4 Verificação do lock

O build reescreve `dependencies.lock` em silêncio quando algo muda. O CI compara o arquivo antes e depois:

| Antes | Depois do build | Resultado |
|---|---|---|
| Existe | Igual | OK |
| Existe | Diferente | Falha e mostra o diff |
| Não existe | Não é gerado (Labs 01 e 04) | OK |
| Não existe | É gerado | Falha: o lock precisa ser versionado |

### 4.5 Artefatos

- Um artefato por projeto, retido por 14 dias, com `SHA256SUMS` e `build-info.txt` (commit, projeto, target e imagem).
- Em um PR, o GitHub compila o commit de merge temporário; `build-info.txt` registra esse commit e o da branch.
- Gravação sem ESP-IDF: baixar, extrair e rodar `esptool --chip esp32 write-flash @flash_args`.
- Só o Lab 03 e este projeto usam `CONFIG_APP_REPRODUCIBLE_BUILD`. Nos demais, o hash muda a cada build, por causa da data e hora.

### 4.6 Firmware

`app_main` registra a versão do app, a do IDF e o **SHA-256 do ELF**, e depois pisca o LED com `heartbeat` e `led_driver`. Comparar esse hash com o do `.elf` baixado mostra se a placa roda o binário do CI.

| Contexto | Núcleo | Prioridade | Stack | Papel |
|---|---|---|---|---|
| `main_task` | 0 | 1 | padrão | Identificação e laço do heartbeat |

Sem filas, ISRs ou tasks adicionais.

## 5. Arquivos previstos

```text
.github/workflows/build.yml         # precisa ficar na raiz por exigencia do GitHub

projects/proj_1_3_build_ci/
├── .idf-version                    # v6.1
├── .idf-image                      # espressif/idf:v6.1@sha256:...
├── CMakeLists.txt                  # EXTRA_COMPONENT_DIRS, PROJECT_VER fixo, MINIMAL_BUILD
├── sdkconfig.defaults
├── dependencies.lock               # gerado pelo build e versionado
├── README.md
├── docker/
│   ├── Dockerfile
│   └── Dockerfile.dockerignore
├── scripts/
│   ├── listar_projetos.sh          # JSON da matriz; --testes lista os testes de host
│   ├── conferir_versoes.sh         # .idf-version x .idf-image x Lab 03
│   ├── build_docker.sh             # compila um projeto e exporta para out/
│   ├── testar_host.sh              # roda um test_apps/host em Docker
│   └── conferir_lock.sh            # chamado dentro do container
└── main/
    ├── CMakeLists.txt
    ├── board_config.h
    └── app_main.c
```

Sem `partitions.csv` (tabela padrão) e sem dependências do Registry: o Lab 03 já cobre esse caso e faz parte da matriz.

## 6. Configuração

`sdkconfig.defaults`: alvo `esp32`, flash de 4 MB, DIO, 40 MHz, log INFO e `CONFIG_APP_REPRODUCIBLE_BUILD=y`. Não há opções novas de `menuconfig`; valem as de `led_driver` e `heartbeat`.

Uso local, a partir da raiz:

```bash
projects/proj_1_3_build_ci/scripts/build_docker.sh labs/lab_02_componentes_reutilizaveis
projects/proj_1_3_build_ci/scripts/testar_host.sh components/heartbeat/test_apps/host
```

## 7. Verificações já feitas

Feitas em 2026-12-23, em cópias temporárias da `dev` (`c79ab33`), com a imagem `espressif/idf:v6.1`:

- Os Labs 01 a 05 compilam no container. Os locks dos Labs 02, 03 e 05 não mudam; os Labs 01 e 04 não geram lock.
- O Lab 02, que usa `components/` da raiz, compila por `docker build` com contexto na raiz e exporta os 6 arquivos previstos.
- O Lab 03 compilado com contexto na raiz gera app, bootloader e tabela de partições com o **mesmo SHA-256** do build com contexto na pasta do lab.
- Os 8 testes de host do `heartbeat` passam na imagem, sem instalar pacotes.
- **Um componente novo com `idf_component.yml` em `components/` altera o `manifest_hash` dos locks dos Labs 02 e 05**, mesmo sem ser usado por eles. O mesmo vale para mudar a versão do `led_driver`, testada no Lab 05.

## 8. Decisão necessária: locks e componentes compartilhados

O último ponto acima afeta o **Projeto 1.2**, que cria `components/sys_monitor/`: com o CI ativo, os Labs 02 e 05 falhariam até terem seus locks atualizados, mas o `AGENTS.md` não permite alterar labs concluídos sem pedido explícito.

- **Opção A (recomendada):** manter a verificação rígida. Quem muda `components/` atualiza, no mesmo PR, os locks afetados. Isso exige uma exceção no `AGENTS.md`, limitada a `dependencies.lock` e feita em um PR `docs-` separado.
- **Opção B:** ignorar diferenças apenas em `manifest_hash`. Não exige exceção, mas os locks ficam desatualizados e mudanças reais no manifesto podem passar despercebidas.

**Decisão (2026-12-23): opção A.** A exceção entrou no `AGENTS.md` pelo PR #15.

## 9. Plano de validação

**Local, antes do PR:**

1. Build do firmware no host (EIM) sem warnings; `idf.py size` registrado no README.
2. `build_docker.sh` em todos os labs e neste projeto; `testar_host.sh` no `heartbeat`.
3. SHA-256 deste firmware igual no host e no Docker.
4. Casos de falha, em cópias temporárias: lock desatualizado, lock ausente, erro de compilação, teste reprovado e `.idf-version` divergente. Cada um deve terminar com código diferente de zero e mensagem clara.
5. `shellcheck` nos scripts e `actionlint` no workflow, por container.

**No GitHub:**

6. Abrir o PR para `dev` como rascunho; todos os jobs precisam passar.
7. Baixar o artefato deste projeto, conferir `SHA256SUMS` e comparar com o build local.
8. Registrar a duração dos jobs no README.

**Placa, se disponível e livre:** gravar o artefato do CI e comparar o SHA-256 do log com o do `.elf`. Se não for feito, fica registrado como pendente.

### Riscos

- **Espaço e tempo no runner:** a imagem tem cerca de 4 GB compactada e é baixada em cada job. Se faltar disco, o job remove ferramentas não usadas do runner antes do download; se ficar lento, a matriz passa a agrupar projetos.
- **Limite de downloads do Docker Hub:** se ocorrer, reduzir os jobs simultâneos com `max-parallel`.
- **Rede:** o Lab 03 baixa o `cjson` do Registry a cada execução.

## 10. Estrutura prevista do `README.md`

1. Objetivo e diferenças em relação ao Lab 03.
2. Hardware e esquema de pinagem.
3. Estrutura de arquivos.
4. Como funciona: descoberta, matriz, Docker na raiz e verificação do lock.
5. Build, flash e monitor: host, Docker e artefato do CI.
6. Como ler uma falha do CI e reproduzi-la localmente.
7. Como atualizar a versão do IDF e tornar o `ci-ok` obrigatório.
8. Tarefas, núcleos e uso de memória.
9. `sdkconfig.defaults` e `menuconfig`.
10. Resultado esperado.
11. Armadilhas de produção.
12. Notas para ESP32-C3/C6/S3/P4.
13. Referências.

## 11. Conclusão da tarefa

Após a aprovação: implementar, validar localmente, fazer commit `feat(proj-1.3): ...` e abrir o PR em rascunho para `dev`. Com o CI verde, marcar só o checkbox do Projeto 1.3 em `plans/README.md`, preencher "Status" e "Resumo" nesta spec e tirar o PR do rascunho.

O workflow entra em vigor para as outras branches depois do merge na `dev`, quando elas a incorporarem. O botão de execução manual só aparece após a promoção para a `main`.

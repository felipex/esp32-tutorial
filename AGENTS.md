# AGENTS.md — Tutoriais ESP-IDF v6.x

Série de labs e projetos em **C** com ESP-IDF v6.x. Alvo padrão: `esp32` (ESP32-D0WD / DevKit WROOM-32).
O roteiro oficial (22 labs, 18 projetos) é `plans/README.md`. O progresso fica nos checkboxes de `plans/README.md`, e os detalhes de cada item, no cabeçalho da sua spec; `labs/`, `projects/` e `components/` crescem sob demanda.

## Ambiente e build
- ESP-IDF é instalado via **EIM** (v6.1) e `idf.py` **não** está no PATH. Ative no mesmo comando do shell:
  `source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py build`
- A raiz não é um projeto: rode `idf.py` dentro da pasta do lab/projeto (ou use `idf.py -C <pasta>`).
- Validação: `idf.py set-target esp32 && idf.py build`. Não há linter configurado.
- **CI** (`.github/workflows/build.yml`, Projeto 1.3): a cada PR para `dev` ou `main`, compila todos os labs/projetos em Docker, confere os `dependencies.lock` e roda os testes de host (`test_apps/host/`, target `linux`). Projetos novos entram sozinhos. O check que resume o resultado é o `ci-ok`; só faça merge com ele verde.
- Um `sdkconfig` existente prevalece sobre `sdkconfig.defaults`: após alterar os defaults, apague o `sdkconfig` gerado (ou rode `set-target` de novo).
- `.gitignore` na raiz ignora `build/`, `sdkconfig`, `sdkconfig.old` e `managed_components/`. `dependencies.lock` é versionado.
- Docker é usado apenas nos labs/fluxos de CI.

## Armadilhas do ESP-IDF v6
- MQTT, cJSON, mDNS e LittleFS não vêm no IDF: declare em `idf_component.yml` (`espressif/mqtt`, `espressif/cjson`, `espressif/mdns`, `joltwallet/littlefs`).
- `driver/i2c.h`, `driver/twai.h` e `driver/touch_pad.h` ainda existem, mas são legados: não use.
- Em `REQUIRES`/`PRIV_REQUIRES`, declare o driver específico (`esp_driver_gpio`, `esp_driver_i2c`, …), não o componente `driver`.
- Na dúvida sobre uma API, confira os headers e `examples/` em `~/.espressif/v6.1/esp-idf`.

## Estrutura
- `labs/lab_XX_<slug>/` e `projects/proj_X_Y_<slug>/` (ex.: Projeto 1.2 → `projects/proj_1_2_monitor_saude/`): cada um é um projeto ESP-IDF independente.
- `components/<nome>/` para código compartilhado, ou `<projeto>/components/<nome>/` se for local. Componentes levam `include/` e, quando fizer sentido, `Kconfig` e `idf_component.yml`.

Obrigatório em cada projeto:
- `CMakeLists.txt`, `main/CMakeLists.txt`, `main/app_main.c`
- headers de configuração (`include/` ou `main/board_config.h`)
- `sdkconfig.defaults` (toda mudança de `menuconfig` vai aqui)
- `partitions.csv` se houver NVS customizada, LittleFS, OTA ou binário grande
- `idf_component.yml` se usar componentes do Registry ou locais
- `README.md`

## Regras de código
- Apenas APIs estáveis da v6.x; nada deprecated de v4/v5.
- ISRs (`IRAM_ATTR`) e callbacks de evento: sem bloqueio, log pesado ou alocação dinâmica; despache via fila, notificação ou event group.
- Trate todo `esp_err_t`: `ESP_ERROR_CHECK` só em inicialização crítica; em runtime, trate o erro. Um `TAG` por módulo; libere recursos.
- Comente apenas intenção não óbvia.

## README de cada exemplo (em português)
- Objetivo, hardware e pinout: inclua um **esquema de pinagem da placa** (diagrama ASCII ou tabela pino físico ↔ GPIO ↔ periférico ↔ ligação), destacando alimentação, GND, pinos de strapping e pull-ups
- Comandos de build, flash e monitor
- Tarefas, núcleos (Core 0/1) e uso de memória
- Explicação de `sdkconfig.defaults` / `menuconfig`
- Armadilhas de produção
- Ao final, notas curtas sobre ESP32-C3/C6/S3/P4 quando periférico, pino de strapping, consumo ou API diferirem
- Seção **Referências** com os links da documentação oficial da Espressif (preferencialmente da versão do IDF usada) e de outras fontes que serviram de inspiração

## Commits
- Seguem o formato `<tipo>(escopo): descrição` (em português, imperativo e curto).
- Tipos:
  - `feat` — nova funcionalidade (versionamento MINOR)
  - `fix` — correção de bug (PATCH)
  - `docs` — mudanças em documentação
  - `refactor` — refatoração sem mudança de comportamento
  - `style` — formatação, sem impacto no código
  - `chore` — tarefas de build e configuração
  - `perf` — melhorias de performance

## Fluxo obrigatório (spec → aprovação → implementação)
1. **Escolher o Lab XX** em `plans/README.md` e ler o item correspondente.
2. **Criar uma branch a partir da `dev`** para a tarefa/projeto (ex.: `lab-01-estrutura-logs-memoria`) antes de qualquer alteração.
3. **Escrever a especificação em `plans/TASK-Lab XX.md`** (XX com dois dígitos, ex.: `plans/TASK-Lab 01.md`) antes de criar qualquer código. A spec deve cobrir: objetivo didático, escopo e não-escopo, hardware e pinout proposto, arquitetura (tasks, núcleos, filas/ISRs), componentes e arquivos previstos, configurações (`sdkconfig.defaults`, `partitions.csv`), plano de validação/build e estrutura do `README.md`.
4. **Parar e aguardar aprovação explícita do usuário** sobre a spec. Não implementar, não criar a pasta do lab e não marcar o item antes do "ok".
5. **Construir `labs/lab_XX_<slug>/`** (referido como `labs/Lab XX`) exatamente conforme a spec aprovada, com código e `README.md` detalhado incluindo o esquema de pinagem da placa.
6. **Validar o build** (`idf.py set-target esp32 && idf.py build`), revisar o `README.md` e só então marcar o checkbox correspondente em `plans/README.md`. Os checkboxes estão escritos como `\[ \]` (viram `\[x\]`). Registre data e validação em "Status" e "Resumo", no cabeçalho da spec.
7. **Fazer commit** seguindo a convenção e **abrir um pull request** para `dev` (`gh pr create --base dev`); aguardar a confirmação do PR (revisão/merge).
8. **Após a confirmação do PR, pedir ao usuário para apagar a branch** (local e remota) e, se a tarefa usou um worktree, removê-lo (`git worktree remove <pasta>`).
9. **Não alterar labs/projetos já concluídos** sem pedido explícito. Única exceção: o `dependencies.lock`, quando uma mudança em `components/` o desatualizar. Se a implementação aprovada exigir mudança de escopo, atualize primeiro a spec em `plans/TASK-Lab XX.md` e peça nova aprovação.

Projetos finais (`projects/proj_X_Y_<slug>/`) seguem o mesmo fluxo, usando `plans/TASK-Projeto X.Y.md` como especificação.

## Branches e trabalho em paralelo
- `main` recebe apenas versões integradas; `dev` integra os labs/projetos concluídos. Toda branch de tarefa sai da `dev` e volta para ela por PR.
- **Promoção `dev` → `main`**: quando o usuário pedir (ex.: um conjunto de labs pronto), abrir `gh pr create --base main --head dev`. Esse PR é mergeado com **merge commit**, nunca *squash* ou *rebase*, para `dev` e `main` não divergirem.
- **Tarefas simultâneas** usam um `git worktree` por branch, dentro de `worktree/` na raiz do repositório (ignorada pelo `.gitignore`): `git worktree add worktree/esp32-tutorial-lab04 -b lab-04-<slug> dev`. Cada worktree tem sua própria sessão e seu próprio `build/`; o ESP-IDF do EIM é compartilhado. Buscas (`grep`, `find`) na raiz devem excluir `worktree/`, que contém cópias completas do repositório.
- **Cada tarefa altera só os próprios arquivos**: a pasta do lab/projeto, a sua spec e o seu checkbox em `plans/README.md`. Não crie resumos de progresso em arquivos comuns.
- **Regras em PR próprio**: `AGENTS.md`, `CLAUDE.md` e o restante de `plans/README.md` não são alterados em branch de lab/projeto, e sim em uma branch `docs-<slug>` com PR curto para `dev`. Depois do merge, cada sessão aberta roda `git fetch origin && git merge origin/dev` na sua branch e relê as regras.
- **Componentes compartilhados em PR próprio**: mudanças em `components/` são integradas na `dev` antes dos labs/projetos que dependem delas. Criar ou mudar um componente com `idf_component.yml` altera o `manifest_hash` do `dependencies.lock` dos projetos que declaram `EXTRA_COMPONENT_DIRS`, mesmo que não o usem: rode `idf.py reconfigure` neles (o build incremental pode não atualizar o lock) e versione os locks atualizados no mesmo PR.
- **Placa**: só uma sessão por vez grava ou monitora uma porta serial. Antes de gravar, confira se ela está livre (`fuser -v /dev/ttyUSB0`) e combine com o usuário se houver outra tarefa em teste: porta livre não garante que a placa esteja livre.
- Se ainda houver conflito, quem fizer o merge por último atualiza a branch com `git merge origin/dev`, preserva as mudanças das duas tarefas e refaz o build. Se o merge trouxe mudanças em `components/`, rode antes `idf.py reconfigure`.
- Antes de criar componentes compartilhados em `components/` em tarefas paralelas, confira se outra branch aberta já usa o mesmo nome.

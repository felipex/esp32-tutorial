# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

As regras do projeto (ambiente, armadilhas do ESP-IDF v6, estrutura obrigatória, regras de código, formato do README, commits e o fluxo spec → aprovação → implementação) estão em `AGENTS.md` e valem integralmente aqui:

@AGENTS.md

## Complementos ao AGENTS.md

### Roteiro e specs
- O que já foi concluído e o próximo item estão nos checkboxes de `plans/README.md`; não repita esse estado aqui.
- Specs aprovadas ficam em `plans/TASK-Lab XX.md`. Use as specs e os labs já existentes como referência de tom, nível de detalhe e estrutura de README.
- Todo o conteúdo (specs, README, logs, mensagens de commit) é escrito em português.

### Comandos
```bash
# build de um lab sem sair da raiz
source ~/.espressif/tools/activate_idf_v6.1.sh && idf.py -C labs/<lab> set-target esp32 && idf.py -C labs/<lab> build

# Lab 03: conferir se IDF ativo, .idf-version e dependencies.lock batem
source ~/.espressif/tools/activate_idf_v6.1.sh && labs/lab_03_ambientes_isolados/scripts/check_env.sh

# Lab 03: build reprodutível em Docker (imagem espressif/idf:<.idf-version>)
labs/lab_03_ambientes_isolados/scripts/docker_build.sh [vX.Y]

# mesmos comandos do CI, a partir da raiz: qualquer lab/projeto (saída em out/) e testes de host
projects/proj_1_3_build_ci/scripts/build_docker.sh labs/<lab>
projects/proj_1_3_build_ci/scripts/testar_host.sh components/<nome>/test_apps/host
```
A validação exigida pelo fluxo é o build; flash/monitor (`idf.py -p <porta> flash monitor`) ficam documentados no README de cada lab.

### Componentes compartilhados
- `components/led_driver` (GPIO, sem lógica) e `components/heartbeat` (regra de negócio; `REQUIRES led_driver`) são reutilizados pelos labs. Cada um tem `Kconfig` próprio, então as opções aparecem no `menuconfig` do lab que os usa.
- Um lab só enxerga `components/` da raiz se declarar no `CMakeLists.txt` raiz, **antes** do `include(project.cmake)`:
  `set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../components")` (ver Lab 02).
- O Lab 02 usa `idf_build_set_property(MINIMAL_BUILD ON)`: só entram no build os componentes alcançados por `REQUIRES`/`PRIV_REQUIRES` de `main`, por isso as dependências precisam estar declaradas corretamente.
- O `Dockerfile` do Lab 03 faz `COPY . .` só da pasta do lab; um lab que dependa de `components/` da raiz não compila nele. Para esses, use o `build_docker.sh` do Projeto 1.3, cujo contexto é a raiz.

### Dependências e lock
- Dependências do Registry vão em `main/idf_component.yml`; `dependencies.lock` é gerado pelo build no diretório do lab e deve ser commitado. Ele registra a versão do IDF e o target; trocar o target com `set-target` o regera.
- O ambiente EIM exporta `IDF_VERSION` (ex.: `6.1.0`); scripts não devem reutilizar esse nome para outra finalidade (o `docker_build.sh` usa `DOCKER_IDF_VERSION`).

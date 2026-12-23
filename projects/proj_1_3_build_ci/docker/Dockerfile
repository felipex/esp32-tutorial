# Contexto: raiz do repositorio. Use scripts/build_docker.sh e scripts/testar_host.sh,
# que passam a imagem de .idf-image e a pasta do projeto.
ARG IDF_IMAGE=espressif/idf:v6.1@sha256:81893c71bb5e570088901f21def8684c25cd2a9020281bd01b843a7655edb18c

FROM ${IDF_IMAGE} AS base
# export.sh nao funciona no sh da imagem quando chamado de outra pasta.
SHELL ["/bin/bash", "-eo", "pipefail", "-c"]
ENV IDF_COMPONENT_CACHE_PATH=/opt/component-cache
COPY . /repo

# Firmware de um lab/projeto.
FROM base AS build
ARG PROJECT_PATH
ARG IDF_TARGET=esp32
WORKDIR /repo/${PROJECT_PATH}
RUN --mount=type=cache,target=/opt/component-cache \
    . "${IDF_PATH}/export.sh" >/dev/null; \
    conferir=/repo/projects/proj_1_3_build_ci/scripts/conferir_lock.sh; \
    "$conferir" guardar; \
    idf.py set-target "${IDF_TARGET}"; \
    idf.py build; \
    "$conferir" conferir; \
    mkdir /artefatos; cd build; \
    app="$(python -c 'import json; print(json.load(open("project_description.json"))["project_name"])')"; \
    cp --parents "$app.bin" "$app.elf" flash_args flasher_args.json \
        bootloader/bootloader.bin partition_table/partition-table.bin /artefatos

# Apenas os arquivos de saida, na estrutura de build/ (caminhos de flash_args).
FROM scratch AS artifacts
COPY --from=build /artefatos /

# Testes de unidade no target linux; o codigo de saida do executavel decide.
FROM base AS host-test
ARG PROJECT_PATH
WORKDIR /repo/${PROJECT_PATH}
RUN --mount=type=cache,target=/opt/component-cache \
    . "${IDF_PATH}/export.sh" >/dev/null; \
    conferir=/repo/projects/proj_1_3_build_ci/scripts/conferir_lock.sh; \
    "$conferir" guardar; \
    idf.py --preview set-target linux; \
    idf.py build; \
    "$conferir" conferir; \
    app="$(python -c 'import json; print(json.load(open("build/project_description.json"))["project_name"])')"; \
    timeout 60 "./build/$app.elf"

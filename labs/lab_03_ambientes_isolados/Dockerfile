# Imagem fixada por digest (ver .idf-image); scripts/docker_build.sh passa o valor do arquivo.
ARG IDF_IMAGE=espressif/idf:v6.1@sha256:81893c71bb5e570088901f21def8684c25cd2a9020281bd01b843a7655edb18c

# Estagio 1: compila o firmware.
FROM ${IDF_IMAGE} AS build

ARG IDF_TARGET=esp32
ENV IDF_TARGET=${IDF_TARGET}
# Cache do Component Manager fora do projeto, montado como cache do BuildKit.
ENV IDF_COMPONENT_CACHE_PATH=/opt/component-cache

WORKDIR /project

COPY . .

# RUN nao passa pelo ENTRYPOINT da imagem: o ambiente do IDF e ativado aqui.
RUN --mount=type=cache,target=/opt/component-cache \
    cd "${IDF_PATH}" && . ./export.sh && cd /project && \
    idf.py set-target "${IDF_TARGET}" && idf.py build

# Estagio 2: apenas os artefatos, exportados com `docker build --output`.
# A estrutura de pastas segue build/, para que os caminhos de flasher_args.json funcionem.
FROM scratch AS artifacts
COPY --from=build /project/build/lab_03_ambientes_isolados.bin \
                  /project/build/lab_03_ambientes_isolados.elf \
                  /project/build/flasher_args.json \
                  /project/build/flash_args /
COPY --from=build /project/build/bootloader/bootloader.bin /bootloader/
COPY --from=build /project/build/partition_table/partition-table.bin /partition_table/

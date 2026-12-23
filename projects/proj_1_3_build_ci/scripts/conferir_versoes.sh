#!/usr/bin/env bash
# Confere se .idf-version, .idf-image, o padrao do Dockerfile e os arquivos
# equivalentes do Lab 03 apontam para a mesma versao do ESP-IDF.
#
# Uso: conferir_versoes.sh
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."
LAB03="../../labs/lab_03_ambientes_isolados"

fail() {
    echo "ERRO: $*" >&2
    exit 1
}

ler() {
    [[ -f "$1" ]] || fail "arquivo nao encontrado: $1"
    tr -d '[:space:]' < "$1"
}

versao="$(ler .idf-version)"
imagem="$(ler .idf-image)"

[[ "$imagem" =~ ^espressif/idf:([^@]+)@sha256:[0-9a-f]{64}$ ]] \
    || fail ".idf-image deve ter o formato espressif/idf:<tag>@sha256:<digest>: $imagem"
tag="${BASH_REMATCH[1]}"
[[ "$tag" == "$versao" ]] || fail ".idf-image usa ${tag}, mas .idf-version espera ${versao}"

padrao="$(sed -n 's/^ARG IDF_IMAGE=//p' docker/Dockerfile)"
[[ "$padrao" == "$imagem" ]] || fail "a imagem padrao de docker/Dockerfile difere de .idf-image"

for f in .idf-version .idf-image; do
    [[ "$(ler "$f")" == "$(ler "$LAB03/$f")" ]] \
        || fail "$f difere do Lab 03: atualize os dois juntos"
done

echo "Versoes OK: ${imagem}"

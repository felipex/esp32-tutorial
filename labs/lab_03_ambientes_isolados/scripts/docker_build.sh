#!/usr/bin/env bash
# Compila o firmware em Docker e exporta os artefatos para out/ (padrao)
# ou gera uma imagem de build (--image).
#
# Uso: scripts/docker_build.sh [--image] [versao-legada]
#   --image          gera a imagem lab03-esp-idf:<versao> em vez de exportar out/
#   versao-legada    tag do espressif/idf (ex.: release-v5.1); sem digest
#
# Variaveis: DOCKER_IDF_VERSION (mesmo papel do argumento), DOCKER_IDF_TARGET
# (padrao esp32), OUT_DIR (padrao out), IMAGE_TAG.
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$PROJECT_DIR"

fail() {
    echo "ERRO: $*" >&2
    exit 1
}

MODE="artifacts"
if [[ "${1:-}" == "--image" ]]; then
    MODE="image"
    shift
fi

command -v docker >/dev/null 2>&1 || fail "docker nao encontrado no PATH"

# Nao usar IDF_VERSION: o ambiente do ESP-IDF ja exporta essa variavel (ex.: 6.1.0).
LEGACY_VERSION="${1:-${DOCKER_IDF_VERSION:-}}"
if [[ -n "$LEGACY_VERSION" ]]; then
    IDF_IMAGE="espressif/idf:${LEGACY_VERSION}"
    VERSION_LABEL="$LEGACY_VERSION"
    echo "AVISO: usando ${IDF_IMAGE} sem digest (tag pode ser republicada)." >&2
else
    [[ -f .idf-image ]] || fail "arquivo .idf-image nao encontrado"
    IDF_IMAGE="$(tr -d '[:space:]' < .idf-image)"
    [[ -n "$IDF_IMAGE" ]] || fail ".idf-image esta vazio"
    VERSION_LABEL="$(tr -d '[:space:]' < .idf-version)"
fi

IDF_TARGET="${DOCKER_IDF_TARGET:-esp32}"

if [[ "$MODE" == "image" ]]; then
    IMAGE_TAG="${IMAGE_TAG:-lab03-esp-idf:${VERSION_LABEL}}"
    echo "Construindo imagem ${IMAGE_TAG} (base ${IDF_IMAGE}, target ${IDF_TARGET})..."
    docker build --target build \
        --build-arg "IDF_IMAGE=${IDF_IMAGE}" \
        --build-arg "IDF_TARGET=${IDF_TARGET}" \
        -t "${IMAGE_TAG}" .
    echo "Imagem construida: ${IMAGE_TAG}"
else
    OUT_DIR="${OUT_DIR:-out}"
    echo "Compilando em Docker (base ${IDF_IMAGE}, target ${IDF_TARGET}) -> ${OUT_DIR}/"
    rm -rf "${OUT_DIR}"
    docker build --target artifacts \
        --build-arg "IDF_IMAGE=${IDF_IMAGE}" \
        --build-arg "IDF_TARGET=${IDF_TARGET}" \
        --output "type=local,dest=${OUT_DIR}" .
    echo "Artefatos em ${OUT_DIR}/:"
    (cd "${OUT_DIR}" && find . -type f | sort | sed 's|^\./|  |')
fi

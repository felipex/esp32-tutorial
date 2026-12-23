#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$PROJECT_DIR"

fail() {
    echo "ERRO: $*" >&2
    exit 1
}

command -v docker >/dev/null 2>&1 || fail "docker nao encontrado no PATH"

if [[ -n "${1:-}" ]]; then
    IDF_VERSION_ARG="$1"
else
    # Nao usar IDF_VERSION: o ambiente do ESP-IDF ja exporta essa variavel (ex.: 6.1.0).
    IDF_VERSION_ARG="${DOCKER_IDF_VERSION:-$(tr -d '[:space:]' < .idf-version)}"
fi
[[ -n "$IDF_VERSION_ARG" ]] || fail "versao do IDF vazia (argumento, DOCKER_IDF_VERSION ou .idf-version)"

IDF_TARGET="${DOCKER_IDF_TARGET:-esp32}"
IMAGE_TAG="${IMAGE_TAG:-lab03-esp-idf:${IDF_VERSION_ARG}}"

echo "Construindo ${IMAGE_TAG} (IDF_VERSION=${IDF_VERSION_ARG}, IDF_TARGET=${IDF_TARGET})..."
docker build \
    --build-arg "IDF_VERSION=${IDF_VERSION_ARG}" \
    --build-arg "IDF_TARGET=${IDF_TARGET}" \
    -t "${IMAGE_TAG}" \
    .

echo "Imagem construida: ${IMAGE_TAG}"

#!/usr/bin/env bash
# Compila e executa, em Docker, testes de unidade do target linux.
#
# Uso: testar_host.sh <pasta>     (ex.: components/heartbeat/test_apps/host)
set -euo pipefail

PROJ13="projects/proj_1_3_build_ci"
cd "$(dirname "${BASH_SOURCE[0]}")/../../.."

fail() {
    echo "ERRO: $*" >&2
    exit 1
}

[[ $# -eq 1 ]] || fail "uso: $0 <pasta test_apps/host>"
teste="${1%/}"
[[ "$teste" =~ ^(components|labs|projects)/[A-Za-z0-9_/-]*test_apps/host$ ]] \
    || fail "informe uma pasta .../test_apps/host, relativa a raiz: $teste"
[[ -f "$teste/CMakeLists.txt" ]] || fail "teste nao encontrado: $teste"
command -v docker >/dev/null 2>&1 || fail "docker nao encontrado no PATH"

# --no-cache-filter: com cache, o BuildKit repetiria o resultado sem executar o teste.
docker build --progress=plain -f "$PROJ13/docker/Dockerfile" --target host-test \
    --no-cache-filter host-test \
    --build-arg "IDF_IMAGE=$(tr -d '[:space:]' < "$PROJ13/.idf-image")" \
    --build-arg "PROJECT_PATH=$teste" \
    --output type=cacheonly .

echo "Testes OK: $teste"

#!/usr/bin/env bash
# Compila no host (EIM) e no Docker e compara os SHA-256 dos binarios.
# Sai com codigo 0 se todos forem identicos (build reproduzivel).
#
# Uso: scripts/compare_builds.sh   (com o ambiente EIM ativo)
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$PROJECT_DIR"

fail() {
    echo "ERRO: $*" >&2
    exit 1
}

command -v idf.py >/dev/null 2>&1 || fail "idf.py nao encontrado: ative o EIM antes"
command -v sha256sum >/dev/null 2>&1 || fail "sha256sum nao encontrado"

TARGET="${DOCKER_IDF_TARGET:-esp32}"
OUT_DIR="${OUT_DIR:-out}"

# Um sdkconfig antigo (sem a opcao) prevalece sobre sdkconfig.defaults.
if [[ -f sdkconfig ]] && ! grep -q '^CONFIG_APP_REPRODUCIBLE_BUILD=y' sdkconfig; then
    fail "sdkconfig existente sem CONFIG_APP_REPRODUCIBLE_BUILD=y; apague-o (rm sdkconfig) e rode de novo"
fi

LOG="$(mktemp)"
trap 'rm -f "$LOG"' EXIT

run_logged() {
    if ! "$@" >"$LOG" 2>&1; then
        tail -n 30 "$LOG" >&2
        fail "falhou: $*"
    fi
}

echo "== Build no host (EIM) =="
[[ -f sdkconfig ]] || run_logged idf.py set-target "$TARGET"
run_logged idf.py build
echo "OK"

echo "== Build no Docker =="
run_logged env OUT_DIR="$OUT_DIR" DOCKER_IDF_TARGET="$TARGET" ./scripts/docker_build.sh
echo "OK"

FILES=(
    lab_03_ambientes_isolados.bin
    bootloader/bootloader.bin
    partition_table/partition-table.bin
)

status=0
printf '\n%-36s %-16s %-16s %s\n' "arquivo" "host" "docker" "resultado"
for f in "${FILES[@]}"; do
    [[ -f "build/$f" ]] || fail "build/$f nao encontrado"
    [[ -f "$OUT_DIR/$f" ]] || fail "$OUT_DIR/$f nao encontrado"
    h="$(sha256sum "build/$f" | cut -d' ' -f1)"
    d="$(sha256sum "$OUT_DIR/$f" | cut -d' ' -f1)"
    if [[ "$h" == "$d" ]]; then
        r="igual"
    else
        r="DIFERENTE"
        status=1
    fi
    printf '%-36s %-16s %-16s %s\n' "$f" "${h:0:16}" "${d:0:16}" "$r"
done

echo
if [[ "$status" == 0 ]]; then
    echo "Build reproduzivel: host e Docker geraram binarios identicos."
else
    echo "Builds diferentes: confira CONFIG_APP_REPRODUCIBLE_BUILD, PROJECT_VER e a versao do IDF/imagem." >&2
fi
exit "$status"

#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$PROJECT_DIR"

fail() {
    echo "ERRO: $*" >&2
    exit 1
}

[[ -f .idf-version ]] || fail "arquivo .idf-version nao encontrado em $PROJECT_DIR"
EXPECTED_IDF="$(tr -d '[:space:]' < .idf-version)"
[[ -n "$EXPECTED_IDF" ]] || fail ".idf-version esta vazio"

if ! command -v idf.py >/dev/null 2>&1; then
    echo "ERRO: idf.py nao encontrado no PATH." >&2
    echo "Ative o ambiente EIM: source ~/.espressif/tools/activate_idf_${EXPECTED_IDF}.sh" >&2
    echo "Ou execute: eim run './scripts/check_env.sh' ${EXPECTED_IDF}" >&2
    exit 1
fi

IDF_OUTPUT="$(idf.py --version 2>/dev/null | tr -d '\r' | tail -n 1)"
if [[ "$IDF_OUTPUT" != *"ESP-IDF ${EXPECTED_IDF}"* ]]; then
    echo "ERRO: versao ativa do ESP-IDF diverge de .idf-version (${EXPECTED_IDF})." >&2
    echo "Versao detectada: ${IDF_OUTPUT:-desconhecida}" >&2
    echo "Use: source ~/.espressif/tools/activate_idf_${EXPECTED_IDF}.sh" >&2
    echo "Ou:  eim run './scripts/check_env.sh' ${EXPECTED_IDF}" >&2
    exit 1
fi

LOCK_FILE="dependencies.lock"
[[ -f "$LOCK_FILE" ]] || fail "dependencies.lock ausente; rode 'idf.py build' para gera-lo e versione-o"

LOCK_IDF_VERSION="$(awk '
    /^dependencies:/ { in_deps = 1; next }
    in_deps && /^[^[:space:]]/ { in_deps = 0 }
    in_deps && /^  idf:/ { in_idf = 1; next }
    in_idf && /^  [^[:space:]]/ { in_idf = 0 }
    in_idf && /^[[:space:]]+version:/ { print $2; exit }
' "$LOCK_FILE")"
[[ -n "$LOCK_IDF_VERSION" ]] || fail "nao foi possivel ler a versao do idf em $LOCK_FILE"

EXPECTED_NUM="${EXPECTED_IDF#v}"
if [[ "$LOCK_IDF_VERSION" != "$EXPECTED_NUM" && "$LOCK_IDF_VERSION" != "$EXPECTED_NUM".* ]]; then
    fail "dependencies.lock fixa idf ${LOCK_IDF_VERSION}, mas .idf-version espera ${EXPECTED_IDF}"
fi

LOCK_TARGET="$(awk '/^target:/ { print $2; exit }' "$LOCK_FILE")"
EXPECTED_TARGET="${IDF_TARGET:-esp32}"
if [[ -n "$LOCK_TARGET" && "$LOCK_TARGET" != "$EXPECTED_TARGET" ]]; then
    fail "dependencies.lock foi gerado para target ${LOCK_TARGET}, mas o alvo atual e ${EXPECTED_TARGET}"
fi

echo "Ambiente OK: ${IDF_OUTPUT} | lock idf=${LOCK_IDF_VERSION} | target=${LOCK_TARGET:-desconhecido}"

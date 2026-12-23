#!/usr/bin/env bash
# Valida o ambiente antes do build: ESP-IDF ativo x .idf-version, imagem
# Docker x .idf-image e dependencies.lock.
#
# Uso: scripts/check_env.sh [--strict]
#   --strict  tambem roda `idf.py reconfigure` e falha se dependencies.lock
#             mudar ou nao estiver commitado (uso em CI)
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$PROJECT_DIR"

fail() {
    echo "ERRO: $*" >&2
    exit 1
}

STRICT=0
if [[ "${1:-}" == "--strict" ]]; then
    STRICT=1
elif [[ -n "${1:-}" ]]; then
    fail "opcao desconhecida: $1 (uso: $0 [--strict])"
fi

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
# Fim delimitado: v6.1 nao pode casar com v6.10 nem com v6.1.1.
EXPECTED_RE="ESP-IDF ${EXPECTED_IDF//./\\.}([^0-9.]|$)"
if [[ ! "$IDF_OUTPUT" =~ $EXPECTED_RE ]]; then
    echo "ERRO: versao ativa do ESP-IDF diverge de .idf-version (${EXPECTED_IDF})." >&2
    echo "Versao detectada: ${IDF_OUTPUT:-desconhecida}" >&2
    echo "Use: source ~/.espressif/tools/activate_idf_${EXPECTED_IDF}.sh" >&2
    echo "Ou:  eim run './scripts/check_env.sh' ${EXPECTED_IDF}" >&2
    exit 1
fi

[[ -f .idf-image ]] || fail "arquivo .idf-image nao encontrado"
IDF_IMAGE="$(tr -d '[:space:]' < .idf-image)"
IMAGE_TAG="${IDF_IMAGE#*:}"
IMAGE_TAG="${IMAGE_TAG%%@*}"
[[ "$IMAGE_TAG" == "$EXPECTED_IDF" ]] \
    || fail ".idf-image usa a tag ${IMAGE_TAG}, mas .idf-version espera ${EXPECTED_IDF}"
[[ "$IDF_IMAGE" == *@sha256:* ]] \
    || echo "AVISO: .idf-image sem digest (@sha256:...); a tag pode ser republicada." >&2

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

if [[ "$STRICT" == 1 ]]; then
    command -v git >/dev/null 2>&1 || fail "--strict exige git"
    git ls-files --error-unmatch "$LOCK_FILE" >/dev/null 2>&1 \
        || fail "$LOCK_FILE nao esta versionado no Git"
    echo "Modo estrito: idf.py reconfigure para conferir o lock..."
    RECONF_LOG="$(mktemp)"
    trap 'rm -f "$RECONF_LOG"' EXIT
    if ! idf.py reconfigure >"$RECONF_LOG" 2>&1; then
        tail -n 30 "$RECONF_LOG" >&2
        fail "idf.py reconfigure falhou"
    fi
    if ! git diff --quiet -- "$LOCK_FILE"; then
        git --no-pager diff --stat -- "$LOCK_FILE" >&2
        fail "$LOCK_FILE mudou apos reconfigure: revise e commite o lock atualizado"
    fi
fi

echo "Ambiente OK: ${IDF_OUTPUT} | imagem ${IMAGE_TAG} | lock idf=${LOCK_IDF_VERSION} | target=${LOCK_TARGET:-desconhecido}$([[ "$STRICT" == 1 ]] && echo ' | lock em dia')"

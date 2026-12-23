#!/usr/bin/env bash
# Detecta mudancas em dependencies.lock causadas pelo build. Roda dentro do
# container, na pasta do projeto, onde nao ha .git para usar `git diff`.
#
# Uso: conferir_lock.sh guardar    (antes do build)
#      conferir_lock.sh conferir   (depois do build)
set -euo pipefail

LOCK="dependencies.lock"
COPIA="${LOCK_COPIA:-/tmp/dependencies.lock.antes}"

case "${1:-}" in
    guardar)
        rm -f "$COPIA"
        if [[ -f "$LOCK" ]]; then cp "$LOCK" "$COPIA"; fi
        ;;
    conferir)
        if [[ ! -f "$LOCK" && ! -f "$COPIA" ]]; then
            echo "Lock OK: o projeto nao usa dependencies.lock"
        elif [[ ! -f "$COPIA" ]]; then
            echo "ERRO: o build gerou $LOCK, que nao esta versionado:" >&2
            cat "$LOCK" >&2
            exit 1
        elif [[ ! -f "$LOCK" ]]; then
            echo "ERRO: $LOCK esta versionado, mas o build o removeu" >&2
            exit 1
        elif ! diff -u --label "$LOCK (versionado)" --label "$LOCK (apos o build)" \
                "$COPIA" "$LOCK" >&2; then
            echo "ERRO: $LOCK desatualizado: rode 'idf.py reconfigure', revise e versione o novo" >&2
            exit 1
        else
            echo "Lock OK: $LOCK em dia"
        fi
        ;;
    *)
        echo "uso: $0 guardar|conferir" >&2
        exit 2
        ;;
esac

#!/usr/bin/env bash
# Lista os projetos do repositorio como um array JSON, para a matriz do CI.
#
# Uso: listar_projetos.sh [--testes]
#   (padrao)   pastas de labs/ e projects/ que sao projetos ESP-IDF
#   --testes   pastas test_apps/host (testes de unidade no target linux)
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/../../.."

fail() {
    echo "ERRO: $*" >&2
    exit 1
}

raizes=()
for d in labs projects components; do
    if [[ -d "$d" ]]; then raizes+=("$d"); fi
done

case "${1:-}" in
    "")
        candidatos="$(find "${raizes[@]}" -mindepth 2 -maxdepth 2 -name CMakeLists.txt \
            -not -path 'components/*')"
        ;;
    --testes)
        candidatos="$(find "${raizes[@]}" \( -name build -o -name managed_components \) -prune \
            -o -path '*/test_apps/host/CMakeLists.txt' -print)"
        ;;
    *) fail "opcao desconhecida: $1 (uso: $0 [--testes])" ;;
esac

itens=()
while IFS= read -r arquivo; do
    [[ -n "$arquivo" ]] || continue
    grep -q 'project\.cmake' "$arquivo" || continue
    pasta="$(dirname "$arquivo")"
    # O nome vai para JSON e para argumentos: nada de espacos, aspas ou acentos.
    [[ "$pasta" =~ ^[A-Za-z0-9_./-]+$ ]] || fail "nome de pasta invalido: $pasta"
    itens+=("\"$pasta\"")
done < <(sort <<<"$candidatos")

(IFS=,; echo "[${itens[*]}]")

#!/usr/bin/env bash
# Compila um lab/projeto em Docker, com contexto na raiz do repositorio, e
# exporta os artefatos para out/<projeto>/. Mesmo comando no CI e localmente.
#
# Uso: build_docker.sh <pasta>     (ex.: labs/lab_02_componentes_reutilizaveis)
#
# Variaveis: DOCKER_IDF_TARGET (padrao esp32); COMMIT_BRANCH (o CI informa o
# commit da branch, porque em PR o HEAD e um commit de merge temporario).
set -euo pipefail

PROJ13="projects/proj_1_3_build_ci"
cd "$(dirname "${BASH_SOURCE[0]}")/../../.."

fail() {
    echo "ERRO: $*" >&2
    exit 1
}

[[ $# -eq 1 ]] || fail "uso: $0 <pasta do lab/projeto>"
projeto="${1%/}"
# So caminhos relativos a raiz: sao os que existem dentro do contexto Docker.
[[ "$projeto" =~ ^(labs|projects)/[A-Za-z0-9_-]+$ ]] \
    || fail "informe labs/<lab> ou projects/<projeto>, relativo a raiz: $projeto"
[[ -f "$projeto/CMakeLists.txt" ]] || fail "projeto nao encontrado: $projeto"
command -v docker >/dev/null 2>&1 || fail "docker nao encontrado no PATH"

imagem="$(tr -d '[:space:]' < "$PROJ13/.idf-image")"
target="${DOCKER_IDF_TARGET:-esp32}"
saida="out/$(basename "$projeto")"

rm -rf "$saida"
docker build --progress=plain -f "$PROJ13/docker/Dockerfile" --target artifacts \
    --build-arg "IDF_IMAGE=$imagem" \
    --build-arg "PROJECT_PATH=$projeto" \
    --build-arg "IDF_TARGET=$target" \
    --output "type=local,dest=$saida" .

commit="$(git rev-parse HEAD)"
if [[ -n "$(git status --porcelain)" ]]; then
    commit+=" (com alteracoes locais)"
fi
{
    echo "projeto: $projeto"
    echo "target: $target"
    echo "imagem: $imagem"
    echo "commit: $commit"
    if [[ -n "${COMMIT_BRANCH:-}" ]]; then echo "commit da branch: $COMMIT_BRANCH"; fi
} > "$saida/build-info.txt"

(
    cd "$saida"
    somas="$(find . -type f -printf '%P\0' | LC_ALL=C sort -z | xargs -0 sha256sum)"
    echo "$somas" > SHA256SUMS
    echo "Artefatos em $saida/:"
    echo "$somas"
)

#!/usr/bin/env bash
# Builds and tests the plugins inside the Ubuntu 24.04 build image.
#
#   scripts/docker-build.sh [workflow-preset...]      default: linux-release
#   scripts/docker-build.sh linux-release linux-asan
#   scripts/docker-build.sh --print-image             image name only (used by CI)
#
# - Builds the image from docker/Dockerfile when it does not exist yet. The tag contains a hash of
#   the Dockerfile and scripts/install-deps.sh, so changing either rebuilds it automatically.
# - Runs as the host user (UID/GID), so everything in build/ and .cache/ belongs to you.
# - Mounts the repository at the same absolute path as on the host: build/<preset>/ and its
#   compile_commands.json use paths that are valid outside the container too.
# - Each preset runs `cmake --workflow`: configure, build, then CTest (unit tests + pluginval).
#
# Environment:
#   DOCKER_PLATFORM   e.g. linux/amd64 to emulate x86_64 on an arm64 Mac (slow, but runs pluginval)
#   TEMPLATE_IMAGE    use this image instead of the computed name
#   DOCKER_RUN_ARGS   extra `docker run` arguments, e.g. behind a TLS-intercepting proxy:
#                     DOCKER_RUN_ARGS="-v /path/corp-ca.pem:/etc/ssl/certs/ca-certificates.crt:ro"
#   HTTP(S)_PROXY / NO_PROXY are passed into the container when set.
#   TEMPLATE_CORE_SOURCE_DIR  local AudioPluginsCore checkout instead of the pinned tag; must lie
#                     inside this repository (e.g. .core/), the only directory mounted.
set -euo pipefail

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

hash_files() {
    if command -v sha256sum >/dev/null 2>&1; then
        cat "$@" | sha256sum | cut -c1-12
    else
        cat "$@" | shasum -a 256 | cut -c1-12 # macOS
    fi
}

platform="${DOCKER_PLATFORM:-}"
tag="$(hash_files "$repo/docker/Dockerfile" "$repo/scripts/install-deps.sh")"
if [[ -n "$platform" ]]; then
    tag="$tag-${platform//\//-}"
fi
image="${TEMPLATE_IMAGE:-audio-plugins-template-build:$tag}"

if [[ "${1:-}" == "--print-image" ]]; then
    echo "$image"
    exit 0
fi

if ! command -v docker >/dev/null 2>&1; then
    echo "error: docker not found" >&2
    exit 1
fi

platform_args=()
if [[ -n "$platform" ]]; then
    platform_args=(--platform "$platform")
fi

if ! docker image inspect "$image" >/dev/null 2>&1; then
    echo "==> Building image $image"
    docker build ${platform_args[@]+"${platform_args[@]}"} -t "$image" -f "$repo/docker/Dockerfile" "$repo"
fi

presets=("$@")
if [[ ${#presets[@]} -eq 0 ]]; then
    presets=(linux-release)
fi

tty_args=()
if [[ -t 0 && -t 1 ]]; then
    tty_args=(-it)
fi

mkdir -p "$repo/build" "$repo/.cache"

env_args=()
for var in HTTP_PROXY HTTPS_PROXY NO_PROXY http_proxy https_proxy no_proxy \
           CMAKE_BUILD_PARALLEL_LEVEL CTEST_PARALLEL_LEVEL TEMPLATE_CORE_SOURCE_DIR; do
    if [[ -n "${!var:-}" ]]; then
        env_args+=(--env "$var")
    fi
done

extra_args=()
if [[ -n "${DOCKER_RUN_ARGS:-}" ]]; then
    read -r -a extra_args <<< "$DOCKER_RUN_ARGS"
fi

echo "==> Running ${presets[*]} in $image"
docker run --rm ${tty_args[@]+"${tty_args[@]}"} ${platform_args[@]+"${platform_args[@]}"} \
    --user "$(id -u):$(id -g)" \
    --volume "$repo:$repo" \
    --workdir "$repo" \
    --env HOME=/tmp \
    ${env_args[@]+"${env_args[@]}"} \
    ${extra_args[@]+"${extra_args[@]}"} \
    "$image" \
    bash -c 'set -e; for preset in "$@"; do echo "==> cmake --workflow --preset $preset"; cmake --workflow --preset "$preset"; done' \
    bash "${presets[@]}"

echo "==> Done. Results are in $repo/build/"

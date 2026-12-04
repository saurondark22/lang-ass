#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

if [[ $(uname -sm) != 'Linux x86_64' ]] || ! command -v pacman >/dev/null; then
    printf '%s\n' 'Use x86-64 Arch-based Linux or x86-64 Arch Linux under WSL 2.' >&2
    exit 1
fi

packages=(gcc make git cmake uv qt6-base qt6-multimedia qt6-wayland)
if ! pacman -T "${packages[@]}"; then
    if (( EUID == 0 )); then
        pacman -Syu --needed "${packages[@]}"
    else
        sudo pacman -Syu --needed "${packages[@]}"
    fi
fi

cmake -S . -B build/release -G 'Unix Makefiles' -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
cmake --install build/release --prefix "$PWD/build/install"
printf '%s\n' 'Built app: ./build/install/bin/lang-ass'

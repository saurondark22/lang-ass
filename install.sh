#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

if [[ $(uname -sm) != 'Linux x86_64' ]] || ! command -v pacman >/dev/null; then
    printf '%s\n' 'Use x86-64 Arch-based Linux or x86-64 Arch Linux under WSL 2.' >&2
    exit 1
fi

if (( EUID == 0 )); then
    printf '%s\n' 'Run this installer as your desktop user, without sudo.' >&2
    exit 1
fi

packages=(gcc make git cmake uv qt6-base qt6-multimedia qt6-wayland desktop-file-utils)
if ! pacman -T "${packages[@]}"; then
    sudo pacman -Syu --needed "${packages[@]}"
fi

prefix="$HOME/.local"
applications="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
desktop=io.github.lang_ass.LangAss.desktop
cmake -S . -B build/release -G 'Unix Makefiles' -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
cmake --install build/release --prefix "$prefix" --component LangAss

# KDE may not inherit ~/.local/bin on PATH. Replace the old entry by desktop ID.
exe="$prefix/bin/lang-ass"
exec_path=${exe//\\/\\\\}
exec_path=${exec_path//\"/\\\"}
exec_path=${exec_path//\$/\\\$}
exec_path=${exec_path//\`/\\\`}
exec_path=${exec_path//\%/%%}
desktop-file-install --dir="$applications" --set-key=Exec --set-value="\"$exec_path\"" "$desktop"
printf 'Installed app: %s\nLaunch Lang Ass from the application menu. Quit any older tray instance first.\n' "$exe"

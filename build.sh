#!/usr/bin/env bash
# ./build.sh [debug]    build gbemu into ./build (SDL3 and Dear ImGui are fetched by CMake)
set -euo pipefail
cd "$(dirname "$0")"

BUILD_TYPE=Release
[ "${1:-}" = "debug" ] && BUILD_TYPE=Debug

have() { command -v "$1" >/dev/null 2>&1; }

pkg_install_cmd() {
    case "$(uname -s)" in
        Linux)
            if   have apt-get; then echo "sudo apt-get update && sudo apt-get install -y build-essential cmake git";
            elif have dnf;     then echo "sudo dnf install -y gcc-c++ cmake git";
            elif have pacman;  then echo "sudo pacman -S --needed base-devel cmake git";
            elif have zypper;  then echo "sudo zypper install -y gcc-c++ cmake git";
            else echo ""; fi ;;
        Darwin)
            if have brew; then echo "xcode-select --install ; brew install cmake";
            else echo "xcode-select --install"; fi ;;
        *) echo "" ;;
    esac
}

prereqs_missing() {
    local m=()
    have cmake || m+=("cmake")
    have git   || m+=("git")
    if ! have cc && ! have gcc && ! have clang; then m+=("a C++ compiler"); fi
    echo "${m[*]}"
}

missing="$(prereqs_missing)"
if [ -n "$missing" ]; then
    echo
    echo "Missing prerequisites: $missing"
    cmd="$(pkg_install_cmd)"
    if [ -z "$cmd" ]; then
        echo "Install a C++ compiler, CMake and Git, then re-run ./build.sh"
        exit 1
    fi
    echo "Install command for your system:"
    echo "  $cmd"
    echo
    if [ -t 0 ]; then
        read -r -p "Run it now? [y/N] " reply
    else
        reply="n"   # no terminal: never install unattended
    fi
    case "$reply" in
        [yY]|[yY][eE][sS]) echo ">> Installing prerequisites..."; eval "$cmd" ;;
        *) echo "Run the command above, then re-run ./build.sh"; exit 1 ;;
    esac
    missing="$(prereqs_missing)"
    if [ -n "$missing" ]; then
        echo "Still missing: $missing (on macOS, finish the Command Line Tools install first)"
        exit 1
    fi
fi

echo ">> Configuring ($BUILD_TYPE)..."
cmake -S . -B build -DCMAKE_BUILD_TYPE="$BUILD_TYPE"

echo ">> Building..."
cmake --build build --config "$BUILD_TYPE" -j "$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)"

echo
echo "Done. Run it with:  ./build/gbemu <rom.gb>"

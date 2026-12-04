#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# CCKBDScreenSaver - Ken Burns slideshow screen saver
# Copyright (c) 2026 Markus Debus, CITRO Computer
#
# Cross-compiles CCKBDScreenSaver.scr with MinGW-w64 on Linux.
#
# Usage:  ./build.sh [x64|x86|all]        (default: all)
#
# Requirements (Debian/Ubuntu):
#   sudo apt install g++-mingw-w64-x86-64-posix     # 64-bit
#   sudo apt install g++-mingw-w64-i686-posix       # 32-bit
#
# Results (statically linked, no runtime DLLs needed):
#   build/x64/CCKBDScreenSaver.scr
#   build/x86/CCKBDScreenSaver.scr

set -euo pipefail
cd "$(dirname "$0")"

build_arch() {
    local arch=$1 prefix extra=()
    case "$arch" in
        x64) prefix=x86_64-w64-mingw32 ;;
        x86) prefix=i686-w64-mingw32
             # 32-bit: allow up to 4 GB address space on 64-bit Windows (large pictures).
             extra=(-Wl,--large-address-aware) ;;
        *)   echo "Unknown architecture: $arch" >&2; exit 1 ;;
    esac

    local out="build/$arch"
    mkdir -p "$out"

    "$prefix-windres" -I res -I src res/CCKBDScreenSaver.rc -O coff -o "$out/resources.o"

    "$prefix-g++-posix" -std=c++17 -O2 -Wall -Wextra -Wno-unknown-pragmas -Wno-cast-function-type \
        -municode -mwindows -static -s \
        -DUNICODE -D_UNICODE -DNOMINMAX -D_CRT_SECURE_NO_WARNINGS -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 \
        src/main.cpp src/settings.cpp src/monitors.cpp src/playlist.cpp src/motion.cpp \
        src/imageloader.cpp src/renderer.cpp src/configdlg.cpp src/install.cpp src/log.cpp "$out/resources.o" \
        -o "$out/CCKBDScreenSaver.scr" "${extra[@]}" \
        -ld2d1 -ldwrite -lwindowscodecs -lole32 -loleaut32 -luuid -lcomctl32 -lshell32 -lshlwapi -lwinmm -lwtsapi32

    echo "Built: $out/CCKBDScreenSaver.scr"
}

case "${1:-all}" in
    all) build_arch x64; build_arch x86 ;;
    *)   build_arch "$1" ;;
esac

# SPDX-License-Identifier: GPL-3.0-or-later
# CCKBDScreenSaver - Ken Burns slideshow screen saver
# Copyright (c) 2026 Markus Debus, CITRO Computer
#
# Build on Windows with Visual Studio 2022 (or newer):
#   cmake -S . -B build-x64 -A x64      (32-bit: -B build-x86 -A Win32)
#   cmake --build build-x64 --config Release
# Result: build-x64/Release/CCKBDScreenSaver.scr

cmake_minimum_required(VERSION 3.16)
project(CCKBDScreenSaver LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static runtime -> the .scr needs no Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(CCKBDScreenSaver WIN32
    src/main.cpp
    src/settings.cpp
    src/monitors.cpp
    src/playlist.cpp
    src/motion.cpp
    src/imageloader.cpp
    src/renderer.cpp
    src/configdlg.cpp
    src/install.cpp
    src/log.cpp
    res/CCKBDScreenSaver.rc)

set_target_properties(CCKBDScreenSaver PROPERTIES SUFFIX ".scr")

target_compile_definitions(CCKBDScreenSaver PRIVATE
    UNICODE _UNICODE NOMINMAX _CRT_SECURE_NO_WARNINGS WINVER=0x0A00 _WIN32_WINNT=0x0A00)

target_include_directories(CCKBDScreenSaver PRIVATE src res)

target_link_libraries(CCKBDScreenSaver PRIVATE
    d2d1 dwrite windowscodecs ole32 oleaut32 uuid comctl32 shell32 shlwapi winmm wtsapi32)

if(MSVC)
    target_compile_options(CCKBDScreenSaver PRIVATE /W4 /utf-8)
    # The manifest is embedded by the resource script (res/app.manifest).
    target_link_options(CCKBDScreenSaver PRIVATE /MANIFEST:NO)
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        # 32-bit: allow up to 4 GB address space on 64-bit Windows (large pictures).
        target_link_options(CCKBDScreenSaver PRIVATE /LARGEADDRESSAWARE)
    endif()
else()
    target_link_options(CCKBDScreenSaver PRIVATE -municode -static)
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        target_link_options(CCKBDScreenSaver PRIVATE -Wl,--large-address-aware)
    endif()
endif()

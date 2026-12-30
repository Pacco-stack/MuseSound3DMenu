# MuseSound3DMenu — CMake (Windows x64, VS2022 + VISE SDK only)
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Menu nativo INTEGRADO (estilo Kerosene) — v0.2.0. NÃO é o mod
# MuseSound3D: é o plugin do MENU, que fala com o mod (plugin
# MuseSound3DBox 0.3.16 + .luau calço v5.15) por eventos ms3d:ui_cmd /
# ms3d:status / ms3d:notice / ms3d:ui_state. Desenha a tela Tocando em
# D3D12 (via register_hud do host), com cursor de software, clique por
# evento LL e trava de câmera por registro de raw input. Ver README.md.
#
# Build on Windows (see README.md):
#   cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH=C:\SDK\VISE-Offline-Luau-0.1.0-windows-x64
#   cmake --build build --config Release
# Este arquivo recusa configurar em hosts não-Windows: o plugin precisa
# do Windows SDK e do VISE SDK, que não existem na VM Linux de pesquisa.
# NÃO tente cross-compilar lá; ver BUILD-STATUS.md.
cmake_minimum_required(VERSION 3.24)
project(MuseSound3DMenu VERSION 0.2.0 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "MuseSound3DMenu builds on Windows x64 only (VS2022 + Windows SDK + VISE SDK). See README.md.")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "MuseSound3DMenu requires a 64-bit (x64) build.")
endif()

find_package(VISE CONFIG REQUIRED)

add_library(MuseSound3DMenu MODULE
  src/menu.cpp
  src/log.cpp
)

# user32 (ShowCursor/GetAsyncKeyState/ganchos) já vem por padrão no MSVC;
# o spike não usa waveOut/WASAPI/COM — nenhuma lib extra.
target_link_libraries(MuseSound3DMenu PRIVATE
  vise::sdk_cpp
)

target_compile_features(MuseSound3DMenu PRIVATE cxx_std_20)
target_compile_definitions(MuseSound3DMenu PRIVATE
  NOMINMAX WIN32_LEAN_AND_MEAN _UNICODE UNICODE
)
if(MSVC)
  target_compile_options(MuseSound3DMenu PRIVATE /W4 /EHsc /permissive- /utf-8)
endif()

# Motor de som integrado (antes MuseSound3DBox.asi).
target_sources(MuseSound3DMenu PRIVATE
  src/audio/audio_plugin.cpp src/audio/audio_log.cpp src/audio/ring.cpp
  src/audio/config.cpp src/audio/capture.cpp src/audio/dsp.cpp
  src/audio/beat.cpp src/audio/output.cpp src/audio/mp3/decoder.cpp
  src/audio/mp3/library.cpp src/audio/mp3/player.cpp)
target_link_libraries(MuseSound3DMenu PRIVATE winmm ole32 uuid shell32 mmdevapi)

set_target_properties(MuseSound3DMenu PROPERTIES
  PREFIX ""
  SUFFIX ".asi"
  OUTPUT_NAME "MuseSound3DMenu"
)

# Copy the sample .ini next to the built .asi so the test package is complete.
add_custom_command(TARGET MuseSound3DMenu POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_CURRENT_SOURCE_DIR}/MuseSound3DMenu.ini
          $<TARGET_FILE_DIR:MuseSound3DMenu>/MuseSound3DMenu.ini
  COMMENT "Copying MuseSound3DMenu.ini next to the .asi"
)

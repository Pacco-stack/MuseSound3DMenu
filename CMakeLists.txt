cmake_minimum_required(VERSION 3.16)
project(MuseSound3DMenu LANGUAGES CXX)

if(NOT MSVC)
    message(FATAL_ERROR "MuseSound3DMenu requer MSVC (Windows x64)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)

# VISE SDK (caminho ajustado via -DCMAKE_PREFIX_PATH)
find_package(vise REQUIRED PATHS ${CMAKE_PREFIX_PATH} NO_DEFAULT_PATH)

add_library(MuseSound3DMenu SHARED
    src/menu.cpp
    src/log.cpp
    src/pages.h
    src/log.h
)

target_include_directories(MuseSound3DMenu PRIVATE src)

target_link_libraries(MuseSound3DMenu PRIVATE
    vise::sdk_cpp
    winmm
    ole32
    uuid
    shell32
    mmdevapi
)

target_compile_definitions(MuseSound3DMenu PRIVATE)

set_target_properties(MuseSound3DMenu PROPERTIES
    PREFIX ""
    SUFFIX ".asi"
    OUTPUT_NAME "MuseSound3DMenu"
    LINKER_LANGUAGE CXX
)

# Copia o .ini ao lado do binario apos a build
add_custom_command(TARGET MuseSound3DMenu POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/MuseSound3DMenu.ini
            $<TARGET_FILE_DIR:MuseSound3DMenu>
)

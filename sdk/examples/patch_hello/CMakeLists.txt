cmake_minimum_required(VERSION 3.20)

set(CPS2_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "Path to cps2-sdk/sdk")
set(CPS2_TOOLS_DIR "${CPS2_SDK_DIR}/../tools" CACHE PATH "Path to cps2-sdk/tools")
set(CMAKE_TOOLCHAIN_FILE "${CPS2_SDK_DIR}/cmake/m68k-toolchain.cmake")

project(patch_hello LANGUAGES C CXX)

set(_default_base_zip "")
if(DEFINED ENV{CPS2_BASE_ZIP} AND NOT "$ENV{CPS2_BASE_ZIP}" STREQUAL "")
    set(_default_base_zip "$ENV{CPS2_BASE_ZIP}")
endif()

set(BASE_ROM_ZIP "${_default_base_zip}" CACHE FILEPATH "Path to base CPS2 ROM zip")
if(NOT BASE_ROM_ZIP OR NOT EXISTS "${BASE_ROM_ZIP}")
    message(FATAL_ERROR
        "Base ROM zip not found. Pass -DBASE_ROM_ZIP=/path/to/game.zip "
        "or set the CPS2_BASE_ZIP environment variable."
    )
endif()

set(RAM_ORIGIN "0x660000" CACHE STRING "Unused 68k RAM address for patch .data/.bss")
set(RAM_LENGTH "0x001000" CACHE STRING "Byte size reserved for patch RAM")

set(CPS2_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${CPS2_SDK_DIR}" sdk_build)

get_filename_component(_rom_name "${BASE_ROM_ZIP}" NAME)

cps2_add_patch(patch_hello
    BASE_ZIP     "${BASE_ROM_ZIP}"
    OUT_ZIP      "${CMAKE_CURRENT_BINARY_DIR}/${_rom_name}"
    RAM_ORIGIN   "${RAM_ORIGIN}"
    RAM_LENGTH   "${RAM_LENGTH}"
    BUILTIN_FONT
    SOURCES      main.cpp
)

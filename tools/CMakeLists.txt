cmake_minimum_required(VERSION 3.20...4.0)
project(cps2_tools LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)

FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(stb)

FetchContent_Declare(
    miniz
    GIT_REPOSITORY "https://github.com/richgel999/miniz.git"
    GIT_TAG        3.1.2
)
FetchContent_MakeAvailable(miniz)
if(TARGET miniz)
    target_compile_definitions(miniz PUBLIC
        MINIZ_NO_ZLIB_APIS
        MINIZ_NO_ZLIB_COMPATIBLE_NAMES
    )
endif()

FetchContent_Declare(
    mame_cps2_driver
    URL "https://raw.githubusercontent.com/mamedev/mame/refs/heads/master/src/mame/capcom/cps2.cpp"
    DOWNLOAD_NO_EXTRACT TRUE
    DOWNLOAD_NAME "cps2.cpp"
)
FetchContent_MakeAvailable(mame_cps2_driver)

FetchContent_Declare(
    mame_cps1_video
    URL "https://raw.githubusercontent.com/mamedev/mame/refs/heads/master/src/mame/capcom/cps1_v.cpp"
    DOWNLOAD_NO_EXTRACT TRUE
    DOWNLOAD_NAME "cps1_v.cpp"
)
FetchContent_MakeAvailable(mame_cps1_video)

if(NOT mame_cps2_driver_POPULATED)
    FetchContent_Populate(mame_cps2_driver)
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# --- Generated MAME CPS2 ROM LUT (used by cps2_patcher) ---
set(MAME_CPS2_SRC "${mame_cps2_driver_SOURCE_DIR}/cps2.cpp")
set(MAME_CPS1_V_SRC "${mame_cps1_video_SOURCE_DIR}/cps1_v.cpp")
set(CPS2_LUT_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated/cps2_lut_generated.h")

add_custom_command(
    OUTPUT "${CPS2_LUT_HEADER}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/generated"
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/generate_cps2_lut.py"
            "${MAME_CPS2_SRC}" "${MAME_CPS1_V_SRC}" "${CPS2_LUT_HEADER}"
    DEPENDS "${MAME_CPS2_SRC}" "${MAME_CPS1_V_SRC}" "${CMAKE_CURRENT_SOURCE_DIR}/generate_cps2_lut.py"
    COMMENT "Generating CPS2 ROM LUT..."
)
add_custom_target(generate_cps2_lut DEPENDS "${CPS2_LUT_HEADER}")

# --- Embedded default Z80 QSound driver (used by cps2_packer) ---
set(Z80_ASM_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/../sdk/z80/asm_z80.py")
set(Z80_DRIVER_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../sdk/z80/qsound_driver.s")
set(Z80_DRIVER_BIN "${CMAKE_CURRENT_BINARY_DIR}/qsound_driver.bin")
set(Z80_DRIVER_HDR "${CMAKE_CURRENT_BINARY_DIR}/default_z80_driver.h")

add_custom_command(
    OUTPUT "${Z80_DRIVER_BIN}" "${Z80_DRIVER_HDR}"
    COMMAND Python3::Interpreter "${Z80_ASM_SCRIPT}" "${Z80_DRIVER_SRC}" "${Z80_DRIVER_BIN}"
            --header "${Z80_DRIVER_HDR}"
    DEPENDS "${Z80_ASM_SCRIPT}" "${Z80_DRIVER_SRC}"
    COMMENT "Embedding default Z80 QSound driver into cps2_packer"
)
add_custom_target(generate_z80_driver DEPENDS "${Z80_DRIVER_HDR}")

# --- Shared common library ---
add_library(cps2_tools_common STATIC
    src/common/assets_header.cpp
    src/common/binary_io.cpp
    src/common/builtin_fonts.cpp
    src/common/crypter.cpp
    src/common/elf.cpp
    src/common/gfx_codec.cpp
    src/common/mra_common.cpp
    src/common/perf_audit.cpp
    src/common/scaffold.cpp
    src/common/tilemap_importer.cpp
    src/patcher/m68k_decoder.cpp
)
target_include_directories(cps2_tools_common
    PUBLIC  "${CMAKE_CURRENT_SOURCE_DIR}/include"
    SYSTEM PRIVATE "${stb_SOURCE_DIR}"
)
target_compile_options(cps2_tools_common PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra>
)

# --- Standalone homebrew ROM packer library and CLI ---
add_library(cps2_packer_lib STATIC
    src/packer/audio_packer.cpp
    src/packer/homebrew_mra.cpp
    src/packer/homebrew_rom.cpp
    src/packer/packer_cli.cpp
    src/packer/seq_converter.cpp
    "${Z80_DRIVER_HDR}"
)
add_dependencies(cps2_packer_lib generate_z80_driver)
target_include_directories(cps2_packer_lib
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}"
)
target_link_libraries(cps2_packer_lib PUBLIC cps2_tools_common)
target_compile_options(cps2_packer_lib PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra>
)

add_executable(cps2_packer
    src/packer/main.cpp
)
target_link_libraries(cps2_packer PRIVATE cps2_packer_lib)
target_compile_options(cps2_packer PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra>
)

# --- Standalone commercial ROM patcher library and CLI ---
add_library(cps2_patcher_lib STATIC
    src/patcher/cave_scanner.cpp
    src/patcher/mra_writer.cpp
    src/patcher/patch_codegen.cpp
    src/patcher/patch_injector.cpp
    src/patcher/patcher_cli.cpp
    src/patcher/rom_set.cpp
    "${CPS2_LUT_HEADER}"
)
add_dependencies(cps2_patcher_lib generate_cps2_lut)
target_include_directories(cps2_patcher_lib
    PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/generated"
)
target_link_libraries(cps2_patcher_lib PUBLIC cps2_tools_common miniz)
target_compile_options(cps2_patcher_lib PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra>
)

add_executable(cps2_patcher
    src/patcher/main.cpp
)
target_link_libraries(cps2_patcher PRIVATE cps2_patcher_lib)
target_compile_options(cps2_patcher PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra>
)

# --- Host unit tests (CTest) ---
include(CTest)
if(BUILD_TESTING)
    add_executable(cps2_tools_tests
        tests/test_main.cpp
        tests/test_audio_seq.cpp
        tests/test_crypter.cpp
        tests/test_gfx_codec.cpp
        tests/test_homebrew_mra.cpp
        tests/test_m68k_decoder.cpp
        tests/test_patch_injector.cpp
        tests/test_perf_audit.cpp
    )
    target_link_libraries(cps2_tools_tests PRIVATE cps2_packer_lib cps2_patcher_lib cps2_tools_common)
    target_compile_options(cps2_tools_tests PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra>
    )
    add_test(NAME cps2_tools_tests COMMAND cps2_tools_tests)
endif()

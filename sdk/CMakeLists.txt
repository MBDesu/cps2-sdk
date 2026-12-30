cmake_minimum_required(VERSION 3.20...4.0)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/m68k-toolchain.cmake"
        CACHE FILEPATH "m68k cross-toolchain file")
endif()

project(cps2_sdk LANGUAGES C CXX)

# Bare-metal freestanding targets do not use C++20 modules; disable module
# scanning so CMake 4.5+ / GCC 15+ does not synthesize `import std` targets
# (scanning std.cc fails under -ffreestanding).
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CPS2_ENCRYPT "Encrypt 68000 ROMs with CPS2 security key" ON)
option(CPS2_BUILD_EXAMPLES "Build SDK example ROMs" ON)
option(CPS2_BUILD_Z80_DRIVER "Build built-in Z80 QSound driver" ON)
set(_cps2_is_top_level OFF)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_cps2_is_top_level ON)
endif()
option(CPS2_WRITE_IDE_FILES "Generate .clangd and compile_flags.txt in source trees" ${_cps2_is_top_level})
option(CPS2_WRITE_PROJECT_CLANGD "Generate .clangd in consuming project root for clangd IDE resolution" ON)

find_program(CPS2_PACKER
    NAMES cps2_packer
    HINTS "${CMAKE_CURRENT_SOURCE_DIR}/../tools/build"
)
find_program(CPS2_PATCHER
    NAMES cps2_patcher
    HINTS "${CMAKE_CURRENT_SOURCE_DIR}/../tools/build"
)

set(CPS2_PACKER "${CPS2_PACKER}" CACHE FILEPATH "Path to cps2_packer")
set(CPS2_PATCHER "${CPS2_PATCHER}" CACHE FILEPATH "Path to cps2_patcher")

set(CPS2_ASM_INCLUDES
    "${CMAKE_CURRENT_LIST_DIR}/include/cps2.inc"
    "${CMAKE_CURRENT_LIST_DIR}/include/asm/cps2_hw.inc"
    "${CMAKE_CURRENT_LIST_DIR}/include/asm/cps2_abi.inc"
    "${CMAKE_CURRENT_LIST_DIR}/include/asm/cps2_mem.inc"
    "${CMAKE_CURRENT_LIST_DIR}/include/asm/cps2_obj.inc"
    "${CMAKE_CURRENT_LIST_DIR}/include/asm/cps2_vram.inc"
    "${CMAKE_CURRENT_LIST_DIR}/include/asm/cps2_input.inc"
    "${CMAKE_CURRENT_LIST_DIR}/include/asm/cps2_qsound.inc"
    "${CMAKE_CURRENT_LIST_DIR}/include/asm/cps2_math.inc"
    "${CMAKE_CURRENT_LIST_DIR}/include/asm/cps2_capcom.inc"
    CACHE INTERNAL "SDK Motorola 68000 .inc files"
)

set(CPS2_CRT0 "${CMAKE_BINARY_DIR}/crt0.o"
    CACHE INTERNAL "Path to crt0.o")
add_custom_command(
    OUTPUT "${CPS2_CRT0}"
    COMMAND "${CMAKE_ASM_COMPILER}" -Felf -m68000
            -I"${CMAKE_CURRENT_LIST_DIR}/include" -quiet
            "${CMAKE_CURRENT_LIST_DIR}/src/crt0.s" -o "${CPS2_CRT0}"
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/crt0.s" ${CPS2_ASM_INCLUDES}
    COMMENT "Assembling crt0.s"
)
add_custom_target(cps2_crt0 DEPENDS "${CPS2_CRT0}")

set(CPS2_ASM_KERNELS "${CMAKE_BINARY_DIR}/cps2_asm_kernels.o"
    CACHE INTERNAL "Path to cps2_asm_kernels.o")
add_custom_command(
    OUTPUT "${CPS2_ASM_KERNELS}"
    COMMAND "${CMAKE_ASM_COMPILER}" -Felf -m68000
            -I"${CMAKE_CURRENT_LIST_DIR}/include" -quiet
            "${CMAKE_CURRENT_LIST_DIR}/src/asm/cps2_asm_kernels.s" -o "${CPS2_ASM_KERNELS}"
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/asm/cps2_asm_kernels.s" ${CPS2_ASM_INCLUDES}
    COMMENT "Assembling cps2_asm_kernels.s"
)
add_custom_target(cps2_asm_kernels DEPENDS "${CPS2_ASM_KERNELS}")

function(cps2_split_and_assemble_vasm TARGET OUT_C_SRCS OUT_ASM_OBJS)
    cmake_parse_arguments(VASM "" "" "SOURCES;INCLUDE_DIRS;EXTRA_DEPS" ${ARGN})
    set(_c_srcs)
    set(_asm_objs)
    set(_vasm_inc_flags "-I${CMAKE_CURRENT_FUNCTION_LIST_DIR}/include")
    foreach(_inc IN LISTS VASM_INCLUDE_DIRS)
        list(APPEND _vasm_inc_flags "-I${_inc}")
    endforeach()

    set(_asm_idx 0)
    foreach(_src IN LISTS VASM_SOURCES)
        if(_src MATCHES "\\.[sS]$" OR _src MATCHES "\\.[aA][sS][mM]$")
            set(_src_abs "${_src}")
            if(NOT IS_ABSOLUTE "${_src_abs}")
                set(_src_abs "${CMAKE_CURRENT_SOURCE_DIR}/${_src}")
            endif()
            get_filename_component(_stem "${_src_abs}" NAME_WE)
            set(_obj "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}_asm_${_asm_idx}_${_stem}.o")
            math(EXPR _asm_idx "${_asm_idx} + 1")
            add_custom_command(
                OUTPUT "${_obj}"
                COMMAND "${CMAKE_ASM_COMPILER}" -Felf -m68000
                        ${_vasm_inc_flags} -quiet
                        "${_src_abs}" -o "${_obj}"
                DEPENDS "${_src_abs}" ${CPS2_ASM_INCLUDES} ${VASM_EXTRA_DEPS}
                COMMENT "Assembling ${_src} for ${TARGET}"
                VERBATIM
            )
            list(APPEND _asm_objs "${_obj}")
        else()
            list(APPEND _c_srcs "${_src}")
        endif()
    endforeach()

    set(${OUT_C_SRCS} "${_c_srcs}" PARENT_SCOPE)
    set(${OUT_ASM_OBJS} "${_asm_objs}" PARENT_SCOPE)
endfunction()

add_library(cps2_sdk_core INTERFACE)
target_include_directories(cps2_sdk_core INTERFACE
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(cps2_sdk_core INTERFACE cxx_std_20)
target_compile_options(cps2_sdk_core INTERFACE
    -m68000 -mstrict-align -O2 -mlra -Wall -Wextra
    -Wdouble-promotion -Wfloat-conversion -Wframe-larger-than=384
    -Werror=vla -Wnull-dereference -Wundef
    -ffreestanding -fno-exceptions -fno-jump-tables -nostdlib
    -fno-math-errno -fno-trapping-math -fomit-frame-pointer
    -ffunction-sections -fdata-sections -fconserve-stack
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit>
)
target_link_libraries(cps2_sdk_core INTERFACE gcc)

add_library(cps2_sdk_runtime STATIC
    "${CMAKE_CURRENT_LIST_DIR}/src/cps2_crash.cpp"
)
target_link_libraries(cps2_sdk_runtime PUBLIC cps2_sdk_core)

add_library(cps2_sdk INTERFACE)
target_link_libraries(cps2_sdk INTERFACE cps2_sdk_core cps2_sdk_runtime)
target_link_options(cps2_sdk INTERFACE
    -m68000 -mstrict-align -T "${CMAKE_CURRENT_LIST_DIR}/ld/cps2.ld" -nostdlib
    -Wl,--build-id=none -Wl,--gc-sections -Wl,--no-warn-rwx-segments
)

# Optional vanilla C11/C17 compatibility wrapper library
add_library(cps2_sdk_c OBJECT
    "${CMAKE_CURRENT_LIST_DIR}/src/cps2_c.cpp"
)
target_link_libraries(cps2_sdk_c PUBLIC cps2_sdk)

function(cps2_add_patch TARGET)
    cmake_parse_arguments(
        PATCH
        "BUILTIN_FONT;NO_PERF_AUDIT;PERF_REPORT;PERF_STRICT"
        "BASE_ZIP;PARENT_ZIP;OUT_ZIP;OUT_MRA;OUT_SYM;MRA_NAME;MRA_SETNAME;MRA_META;KEY_FILE;GAME;CAVE_ORIGIN;CAVE_LENGTH;RAM_ORIGIN;RAM_LENGTH;HOOK_STACK_SIZE;ASSETS_HEADER;ASSETS_INC;PERF_MAX_HOOK_BYTES;PERF_MAX_RAM_PCT;PERF_MIN_STACK"
        "SOURCES;INCLUDE_DIRS;COMPILE_DEFINITIONS;COMPILE_OPTIONS;SPRITES;TILES;ASSETS_DEPENDS"
        ${ARGN}
    )

    if(NOT CPS2_PATCHER)
        message(FATAL_ERROR
            "cps2_patcher not found. Build tools first or pass -DCPS2_PATCHER=/path/to/cps2_patcher:\n"
            "  cmake -S tools -B tools/build && cmake --build tools/build -j")
    endif()
    if(NOT PATCH_BASE_ZIP OR NOT PATCH_SOURCES)
        message(FATAL_ERROR
            "cps2_add_patch(${TARGET}): BASE_ZIP and SOURCES are required")
    endif()
    if(NOT EXISTS "${PATCH_BASE_ZIP}")
        message(FATAL_ERROR
            "cps2_add_patch(${TARGET}): BASE_ZIP not found: ${PATCH_BASE_ZIP}")
    endif()
    if(PATCH_PARENT_ZIP AND NOT EXISTS "${PATCH_PARENT_ZIP}")
        message(FATAL_ERROR
            "cps2_add_patch(${TARGET}): PARENT_ZIP not found: ${PATCH_PARENT_ZIP}")
    endif()
    if(NOT PATCH_RAM_ORIGIN)
        message(WARNING
            "cps2_add_patch(${TARGET}): RAM_ORIGIN not specified; defaulting "
            "PATCH_RAM to 0x90c000 (GFX/VRAM), which many games overwrite. "
            "Pass RAM_ORIGIN 0x660000 or an unused 0xffxxxx Work RAM address.")
        set(PATCH_RAM_ORIGIN "0x90c000")
    endif()
    if(PATCH_OUT_MRA AND PATCH_RAM_ORIGIN MATCHES "^0[xX]66")
        message(WARNING
            "cps2_add_patch(${TARGET}): OUT_MRA is enabled with PATCH_RAM at ${PATCH_RAM_ORIGIN} "
            "(Extra RAM 0x660000..0x66ffff). MiSTer jtcps2 does not map Extra RAM; "
            "set RAM_ORIGIN to an unused Work RAM slice (0xffxxxx) for MiSTer or real hardware.")
    endif()
    if(NOT PATCH_RAM_LENGTH)
        set(PATCH_RAM_LENGTH "0x004000")
    endif()

    if(NOT PATCH_OUT_ZIP AND NOT PATCH_OUT_MRA)
        get_filename_component(_base_name "${PATCH_BASE_ZIP}" NAME)
        set(PATCH_OUT_ZIP "${CMAKE_CURRENT_BINARY_DIR}/${_base_name}")
    endif()

    set(_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}_patch_gen")
    file(MAKE_DIRECTORY "${_gen_dir}")
    set(_gen_ld "${_gen_dir}/cps2_patch.ld")
    set(_gen_info_h "${_gen_dir}/cps2_patch_info.h")
    set(_gen_info_inc "${_gen_dir}/cps2_patch_info.inc")

    set(_configure_deps "${PATCH_BASE_ZIP}")
    set(_scan_args
        --base-zip "${PATCH_BASE_ZIP}"
        --scan-cave
        --out-ld "${_gen_ld}"
        --out-info-header "${_gen_info_h}"
        --out-info-asm "${_gen_info_inc}"
        --ram-origin "${PATCH_RAM_ORIGIN}"
        --ram-length "${PATCH_RAM_LENGTH}"
    )
    if(PATCH_HOOK_STACK_SIZE)
        list(APPEND _scan_args --hook-stack-size "${PATCH_HOOK_STACK_SIZE}")
    endif()
    if(PATCH_PARENT_ZIP)
        list(APPEND _scan_args --parent-zip "${PATCH_PARENT_ZIP}")
        list(APPEND _configure_deps "${PATCH_PARENT_ZIP}")
    endif()
    if(PATCH_KEY_FILE)
        list(APPEND _scan_args --key-file "${PATCH_KEY_FILE}")
        list(APPEND _configure_deps "${PATCH_KEY_FILE}")
    endif()
    if(PATCH_GAME)
        list(APPEND _scan_args --game "${PATCH_GAME}")
    endif()
    if(PATCH_CAVE_ORIGIN)
        list(APPEND _scan_args --cave-origin "${PATCH_CAVE_ORIGIN}")
    endif()
    if(PATCH_CAVE_LENGTH)
        list(APPEND _scan_args --cave-length "${PATCH_CAVE_LENGTH}")
    endif()

    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_configure_deps})

    execute_process(
        COMMAND "${CPS2_PATCHER}" ${_scan_args}
        RESULT_VARIABLE _scan_res
    )
    if(NOT _scan_res EQUAL 0)
        message(FATAL_ERROR "cps2_patcher --scan-cave failed for ${PATCH_BASE_ZIP}")
    endif()

    set(_sprite_args)
    set(_sprite_deps)
    foreach(_sp IN LISTS PATCH_SPRITES)
        string(REPLACE ":" ";" _parts "${_sp}")
        list(LENGTH _parts _plen)
        if(_plen EQUAL 2)
            list(GET _parts 0 _sp_sym)
            list(GET _parts 1 _sp_png)
            set(_sp_sz 16)
        elseif(_plen EQUAL 3)
            list(GET _parts 0 _sp_sym)
            list(GET _parts 1 _sp_png)
            list(GET _parts 2 _sp_sz)
        else()
            message(FATAL_ERROR
                "cps2_add_patch(${TARGET}): invalid SPRITES entry '${_sp}' "
                "(expected PREFIX:PATH[:TILE_SIZE])")
        endif()
        list(APPEND _sprite_args --sprite "${_sp_sym}" "${_sp_png}" "${_sp_sz}")
        list(APPEND _sprite_deps "${_sp_png}")
    endforeach()
    foreach(_tl IN LISTS PATCH_TILES)
        string(REPLACE ":" ";" _parts "${_tl}")
        list(LENGTH _parts _plen)
        if(_plen EQUAL 2)
            list(GET _parts 0 _tl_sym)
            list(GET _parts 1 _tl_png)
            set(_tl_sz 16)
        elseif(_plen EQUAL 3)
            list(GET _parts 0 _tl_sym)
            list(GET _parts 1 _tl_png)
            list(GET _parts 2 _tl_sz)
        else()
            message(FATAL_ERROR
                "cps2_add_patch(${TARGET}): invalid TILES entry '${_tl}' "
                "(expected PREFIX:PATH[:TILE_SIZE])")
        endif()
        list(APPEND _sprite_args --png "${_tl_sym}" "${_tl_png}" "${_tl_sz}")
        list(APPEND _sprite_deps "${_tl_png}")
    endforeach()

    set(_extra_sources)
    set(_extra_inc_dirs "${_gen_dir}")
    set(_asm_extra_deps "${_gen_info_inc}")
    set(_force_includes "SHELL:-include \"${_gen_info_h}\"")
    if(PATCH_SPRITES OR PATCH_TILES OR PATCH_BUILTIN_FONT)
        if(NOT PATCH_ASSETS_HEADER)
            set(PATCH_ASSETS_HEADER "${_gen_dir}/cps2_patch_assets.h")
        endif()
        if(NOT PATCH_ASSETS_INC)
            set(PATCH_ASSETS_INC "${_gen_dir}/cps2_patch_assets.inc")
        endif()
        get_filename_component(_assets_dir "${PATCH_ASSETS_HEADER}" DIRECTORY)
        get_filename_component(_assets_inc_dir "${PATCH_ASSETS_INC}" DIRECTORY)
        list(APPEND _extra_inc_dirs "${_assets_dir}" "${_assets_inc_dir}")

        set(_hdr_args
            --base-zip "${PATCH_BASE_ZIP}"
            --scan-cave
            --header "${PATCH_ASSETS_HEADER}"
            --asm-header "${PATCH_ASSETS_INC}"
            ${_sprite_args}
        )
        if(PATCH_BUILTIN_FONT)
            list(APPEND _hdr_args --builtin-font)
        endif()
        if(PATCH_PARENT_ZIP)
            list(APPEND _hdr_args --parent-zip "${PATCH_PARENT_ZIP}")
        endif()
        if(PATCH_KEY_FILE)
            list(APPEND _hdr_args --key-file "${PATCH_KEY_FILE}")
        endif()
        if(PATCH_GAME)
            list(APPEND _hdr_args --game "${PATCH_GAME}")
        endif()
        if(PATCH_CAVE_ORIGIN)
            list(APPEND _hdr_args --cave-origin "${PATCH_CAVE_ORIGIN}")
        endif()
        if(PATCH_CAVE_LENGTH)
            list(APPEND _hdr_args --cave-length "${PATCH_CAVE_LENGTH}")
        endif()

        set(_hdr_deps ${_sprite_deps} ${PATCH_ASSETS_DEPENDS} "${PATCH_BASE_ZIP}")
        if(PATCH_PARENT_ZIP)
            list(APPEND _hdr_deps "${PATCH_PARENT_ZIP}")
        endif()
        add_custom_command(
            OUTPUT "${PATCH_ASSETS_HEADER}" "${PATCH_ASSETS_INC}"
            COMMAND "${CPS2_PATCHER}" ${_hdr_args}
            DEPENDS ${_hdr_deps}
            COMMENT "Generating ${TARGET} sprite asset headers"
            VERBATIM
        )
        list(APPEND _extra_sources "${PATCH_ASSETS_HEADER}")
        list(APPEND _asm_extra_deps "${PATCH_ASSETS_INC}")
        list(APPEND _force_includes "SHELL:-include \"${PATCH_ASSETS_HEADER}\"")
    endif()

    cps2_split_and_assemble_vasm(${TARGET} _patch_c_srcs _patch_asm_objs
        SOURCES ${PATCH_SOURCES}
        INCLUDE_DIRS ${_extra_inc_dirs} ${PATCH_INCLUDE_DIRS}
        EXTRA_DEPS ${_asm_extra_deps}
    )

    add_executable(
        ${TARGET}
        ${_patch_c_srcs}
        ${_patch_asm_objs}
        ${_extra_sources}
        "${CPS2_ASM_KERNELS}"
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/cps2_patch_builtins.cpp"
    )
    add_dependencies(${TARGET} cps2_asm_kernels)
    set_target_properties(${TARGET} PROPERTIES CXX_SCAN_FOR_MODULES OFF)
    target_link_libraries(${TARGET} PRIVATE cps2_sdk_core)
    target_compile_options(${TARGET} PRIVATE
        ${_force_includes}
        -O2
        -flto
        -ffixed-a5
        -fomit-frame-pointer
        -fipa-pta
        -fgcse-after-reload
        -fgcse-sm
        -fgcse-las
        -fno-exceptions
        -fno-rtti
        -fno-threadsafe-statics
        -Wa,--register-prefix-optional
        ${PATCH_COMPILE_OPTIONS}
    )
    if(PATCH_COMPILE_DEFINITIONS)
        target_compile_definitions(${TARGET} PRIVATE ${PATCH_COMPILE_DEFINITIONS})
    endif()
    target_include_directories(${TARGET} PRIVATE ${_extra_inc_dirs} ${PATCH_INCLUDE_DIRS})
    target_link_options(${TARGET} PRIVATE
        -m68000
        -mstrict-align
        -O2
        -mlra
        -flto
        -ffixed-a5
        -Wa,--register-prefix-optional
        -T "${_gen_ld}"
        -nostdlib
        -Wl,--build-id=none
        -Wl,--gc-sections
        -Wl,-u,_cps2_patch_init_once
        -Wl,-u,memcpy
        -Wl,-u,memset
        -Wl,-u,memmove
        "-Wl,-Map=${_gen_dir}/${TARGET}.map"
    )

    set(_patch_args
        --base-zip "${PATCH_BASE_ZIP}"
        --elf "$<TARGET_FILE:${TARGET}>"
    )
    if(PATCH_OUT_ZIP)
        list(APPEND _patch_args --out-zip "${PATCH_OUT_ZIP}")
    endif()
    if(PATCH_OUT_MRA)
        list(APPEND _patch_args --out-mra "${PATCH_OUT_MRA}")
    endif()
    if(NOT PATCH_OUT_SYM)
        set(PATCH_OUT_SYM "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}.sym")
    endif()
    if(NOT PATCH_OUT_SYM STREQUAL "OFF" AND NOT PATCH_OUT_SYM STREQUAL "FALSE")
        list(APPEND _patch_args --out-sym "${PATCH_OUT_SYM}")
    endif()
    if(PATCH_MRA_NAME)
        list(APPEND _patch_args --mra-name "${PATCH_MRA_NAME}")
    endif()
    if(PATCH_MRA_SETNAME)
        list(APPEND _patch_args --mra-setname "${PATCH_MRA_SETNAME}")
    endif()
    if(PATCH_MRA_META)
        list(APPEND _patch_args --mra-meta "${PATCH_MRA_META}")
    endif()
    if(_sprite_args)
        list(APPEND _patch_args ${_sprite_args})
    endif()
    if(PATCH_BUILTIN_FONT)
        list(APPEND _patch_args --builtin-font)
    endif()
    if(PATCH_PARENT_ZIP)
        list(APPEND _patch_args --parent-zip "${PATCH_PARENT_ZIP}")
    endif()
    if(PATCH_KEY_FILE)
        list(APPEND _patch_args --key-file "${PATCH_KEY_FILE}")
    endif()
    if(PATCH_GAME)
        list(APPEND _patch_args --game "${PATCH_GAME}")
    endif()
    if(PATCH_CAVE_ORIGIN)
        list(APPEND _patch_args --cave-origin "${PATCH_CAVE_ORIGIN}")
    endif()
    if(PATCH_CAVE_LENGTH)
        list(APPEND _patch_args --cave-length "${PATCH_CAVE_LENGTH}")
    endif()
    if(PATCH_NO_PERF_AUDIT)
        list(APPEND _patch_args --no-perf-audit)
    endif()
    if(PATCH_PERF_REPORT)
        list(APPEND _patch_args --perf-report)
    endif()
    if(PATCH_PERF_STRICT)
        list(APPEND _patch_args --perf-strict)
    endif()
    if(PATCH_PERF_MAX_HOOK_BYTES)
        list(APPEND _patch_args --perf-max-hook-bytes "${PATCH_PERF_MAX_HOOK_BYTES}")
    endif()
    if(PATCH_PERF_MAX_RAM_PCT)
        list(APPEND _patch_args --perf-max-ram-pct "${PATCH_PERF_MAX_RAM_PCT}")
    endif()
    if(PATCH_PERF_MIN_STACK)
        list(APPEND _patch_args --perf-min-stack "${PATCH_PERF_MIN_STACK}")
    endif()

    add_custom_command(
        TARGET ${TARGET} POST_BUILD
        COMMAND "${CPS2_PATCHER}" ${_patch_args}
        COMMENT "Injecting ${TARGET} hooks, assets, and code"
        VERBATIM
    )

    if(CPS2_WRITE_PROJECT_CLANGD)
        execute_process(
            COMMAND "${CMAKE_CXX_COMPILER}" -m68000 -print-file-name=include
            OUTPUT_VARIABLE _patch_m68k_gcc_inc
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        set(_clangd_inc_dirs
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/include"
            ${_extra_inc_dirs}
            ${PATCH_INCLUDE_DIRS}
        )
        list(REMOVE_DUPLICATES _clangd_inc_dirs)

        string(CONCAT _clangd_content
            "CompileFlags:\n"
            "  Remove:\n"
            "    - -m68000\n"
            "    - -mstrict-align\n"
            "    - -mlra\n"
            "    - -fconserve-stack\n"
            "    - -ffixed-a5\n"
            "    - -fipa-pta\n"
            "    - -fgcse-after-reload\n"
            "    - -fgcse-sm\n"
            "    - -fgcse-las\n"
            "    - -Wframe-larger-than=*\n"
            "    - -Wa,*\n"
            "  Add:\n"
            "    - --target=m68k-unknown-elf\n"
            "    - -std=c++20\n"
            "    - -ffreestanding\n"
        )
        if(_patch_m68k_gcc_inc AND NOT _patch_m68k_gcc_inc STREQUAL "include")
            string(APPEND _clangd_content "    - -isystem${_patch_m68k_gcc_inc}\n")
        endif()
        foreach(_inc_dir IN LISTS _clangd_inc_dirs)
            string(APPEND _clangd_content "    - -I${_inc_dir}\n")
        endforeach()
        foreach(_def IN LISTS PATCH_COMPILE_DEFINITIONS)
            if(NOT _def MATCHES "\\$<")
                string(APPEND _clangd_content "    - -D${_def}\n")
            endif()
        endforeach()
        string(APPEND _clangd_content
            "    - -include\n"
            "    - ${_gen_info_h}\n"
        )
        if(PATCH_ASSETS_HEADER)
            string(APPEND _clangd_content
                "    - -include\n"
                "    - ${PATCH_ASSETS_HEADER}\n"
            )
        endif()

        set(_project_clangd "${CMAKE_SOURCE_DIR}/.clangd")
        set(_write_clangd TRUE)
        if(EXISTS "${_project_clangd}")
            file(READ "${_project_clangd}" _existing_clangd)
            if(_existing_clangd STREQUAL "${_clangd_content}")
                set(_write_clangd FALSE)
            endif()
        endif()
        if(_write_clangd)
            file(WRITE "${_project_clangd}" "${_clangd_content}")
        endif()
    endif()
endfunction()

function(cps2_add_homebrew TARGET)
    cmake_parse_arguments(
        HB
        "C17;NO_PERF_AUDIT;PERF_REPORT;PERF_STRICT"
        "NAME;OUT_ZIP;OUT_MRA;OUT_SYM;MRA_NAME;MRA_SETNAME;MRA_META;ASSETS_HEADER;ASSETS_INC;Z80;QSOUND;KEY_FILE;PERF_MAX_RAM_PCT"
        "SOURCES;INCLUDE_DIRS;COMPILE_DEFINITIONS;COMPILE_OPTIONS;SPRITES;SPRITE_BLOCKS;TILES;TILEMAPS;SFX;BGM;SEQ"
        ${ARGN}
    )

    if(NOT CPS2_PACKER)
        message(FATAL_ERROR
            "cps2_packer not found. Build tools first or pass -DCPS2_PACKER=/path/to/cps2_packer:\n"
            "  cmake -S tools -B tools/build && cmake --build tools/build -j")
    endif()
    if(NOT HB_SOURCES)
        message(FATAL_ERROR "cps2_add_homebrew(${TARGET}): SOURCES is required")
    endif()
    if(NOT HB_NAME)
        set(HB_NAME "hb")
    endif()
    if(NOT HB_OUT_ZIP)
        set(HB_OUT_ZIP "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}.zip")
    endif()
    if(NOT HB_OUT_MRA)
        set(HB_OUT_MRA "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}.mra")
    endif()
    if(NOT HB_ASSETS_HEADER)
        set(HB_ASSETS_HEADER "${CMAKE_CURRENT_BINARY_DIR}/assets.h")
    endif()

    set(_pack_args)
    set(_pack_deps)

    foreach(_sp IN LISTS HB_SPRITES)
        string(REPLACE ":" ";" _parts "${_sp}")
        list(LENGTH _parts _plen)
        if(_plen EQUAL 2)
            list(GET _parts 0 _sp_sym)
            list(GET _parts 1 _sp_path)
            set(_sp_sz 16)
        elseif(_plen EQUAL 3)
            list(GET _parts 0 _sp_sym)
            list(GET _parts 1 _sp_path)
            list(GET _parts 2 _sp_sz)
        else()
            message(FATAL_ERROR
                "cps2_add_homebrew(${TARGET}): invalid SPRITES entry '${_sp}' "
                "(expected SYMBOL:PATH[:TILE_SIZE])")
        endif()
        if(NOT IS_ABSOLUTE "${_sp_path}")
            set(_sp_path "${CMAKE_CURRENT_SOURCE_DIR}/${_sp_path}")
        endif()
        list(APPEND _pack_args --sprite "${_sp_sym}" "${_sp_path}" "${_sp_sz}")
        list(APPEND _pack_deps "${_sp_path}")
    endforeach()

    foreach(_sb IN LISTS HB_SPRITE_BLOCKS)
        string(REPLACE ":" ";" _parts "${_sb}")
        list(LENGTH _parts _plen)
        if(NOT _plen EQUAL 4)
            message(FATAL_ERROR
                "cps2_add_homebrew(${TARGET}): invalid SPRITE_BLOCKS entry '${_sb}' "
                "(expected SYMBOL:PATH:W_BLOCKS:H_BLOCKS)")
        endif()
        list(GET _parts 0 _sb_sym)
        list(GET _parts 1 _sb_path)
        list(GET _parts 2 _sb_w)
        list(GET _parts 3 _sb_h)
        if(NOT IS_ABSOLUTE "${_sb_path}")
            set(_sb_path "${CMAKE_CURRENT_SOURCE_DIR}/${_sb_path}")
        endif()
        list(APPEND _pack_args --sprite-block "${_sb_sym}" "${_sb_path}" "${_sb_w}" "${_sb_h}")
        list(APPEND _pack_deps "${_sb_path}")
    endforeach()

    foreach(_tl IN LISTS HB_TILES)
        string(REPLACE ":" ";" _parts "${_tl}")
        list(LENGTH _parts _plen)
        if(_plen EQUAL 2)
            list(GET _parts 0 _tl_sym)
            list(GET _parts 1 _tl_path)
            set(_tl_sz 16)
        elseif(_plen EQUAL 3)
            list(GET _parts 0 _tl_sym)
            list(GET _parts 1 _tl_path)
            list(GET _parts 2 _tl_sz)
        else()
            message(FATAL_ERROR
                "cps2_add_homebrew(${TARGET}): invalid TILES entry '${_tl}' "
                "(expected SYMBOL:PATH[:TILE_SIZE])")
        endif()
        if(NOT IS_ABSOLUTE "${_tl_path}")
            set(_tl_path "${CMAKE_CURRENT_SOURCE_DIR}/${_tl_path}")
        endif()
        list(APPEND _pack_args --png "${_tl_sym}" "${_tl_path}" "${_tl_sz}")
        list(APPEND _pack_deps "${_tl_path}")
    endforeach()

    foreach(_tm IN LISTS HB_TILEMAPS)
        string(REPLACE ":" ";" _parts "${_tm}")
        list(LENGTH _parts _plen)
        if(_plen EQUAL 3)
            list(GET _parts 0 _tm_sym)
            list(GET _parts 1 _tm_path)
            list(GET _parts 2 _tm_ts)
            set(_tm_pal 0)
        elseif(_plen EQUAL 4)
            list(GET _parts 0 _tm_sym)
            list(GET _parts 1 _tm_path)
            list(GET _parts 2 _tm_ts)
            list(GET _parts 3 _tm_pal)
        else()
            message(FATAL_ERROR
                "cps2_add_homebrew(${TARGET}): invalid TILEMAPS entry '${_tm}' "
                "(expected SYMBOL:PATH:TILESET_SYM[:PAL])")
        endif()
        if(NOT IS_ABSOLUTE "${_tm_path}")
            set(_tm_path "${CMAKE_CURRENT_SOURCE_DIR}/${_tm_path}")
        endif()
        list(APPEND _pack_args --tilemap "${_tm_sym}" "${_tm_path}" "${_tm_ts}" "${_tm_pal}")
        list(APPEND _pack_deps "${_tm_path}")
    endforeach()

    foreach(_sx IN LISTS HB_SFX)
        string(REPLACE ":" ";" _parts "${_sx}")
        list(LENGTH _parts _plen)
        if(NOT _plen EQUAL 2)
            message(FATAL_ERROR
                "cps2_add_homebrew(${TARGET}): invalid SFX entry '${_sx}' "
                "(expected SYMBOL:PATH)")
        endif()
        list(GET _parts 0 _sx_sym)
        list(GET _parts 1 _sx_path)
        if(NOT IS_ABSOLUTE "${_sx_path}")
            set(_sx_path "${CMAKE_CURRENT_SOURCE_DIR}/${_sx_path}")
        endif()
        list(APPEND _pack_args --sfx "${_sx_sym}" "${_sx_path}")
        list(APPEND _pack_deps "${_sx_path}")
    endforeach()

    foreach(_bm IN LISTS HB_BGM)
        string(REPLACE ":" ";" _parts "${_bm}")
        list(LENGTH _parts _plen)
        if(_plen EQUAL 2)
            list(GET _parts 0 _bm_sym)
            list(GET _parts 1 _bm_path)
            set(_bm_loop "")
        elseif(_plen EQUAL 3)
            list(GET _parts 0 _bm_sym)
            list(GET _parts 1 _bm_path)
            list(GET _parts 2 _bm_loop)
        else()
            message(FATAL_ERROR
                "cps2_add_homebrew(${TARGET}): invalid BGM entry '${_bm}' "
                "(expected SYMBOL:PATH[:LOOP_SECONDS])")
        endif()
        if(NOT IS_ABSOLUTE "${_bm_path}")
            set(_bm_path "${CMAKE_CURRENT_SOURCE_DIR}/${_bm_path}")
        endif()
        if(_bm_loop STREQUAL "")
            list(APPEND _pack_args --bgm "${_bm_sym}" "${_bm_path}")
        else()
            list(APPEND _pack_args --bgm-loop-start "${_bm_sym}" "${_bm_path}" "${_bm_loop}")
        endif()
        list(APPEND _pack_deps "${_bm_path}")
    endforeach()

    foreach(_sq IN LISTS HB_SEQ)
        string(REPLACE ":" ";" _parts "${_sq}")
        list(LENGTH _parts _plen)
        if(NOT _plen EQUAL 2)
            message(FATAL_ERROR
                "cps2_add_homebrew(${TARGET}): invalid SEQ entry '${_sq}' "
                "(expected SYMBOL:PATH)")
        endif()
        list(GET _parts 0 _sq_sym)
        list(GET _parts 1 _sq_path)
        if(NOT IS_ABSOLUTE "${_sq_path}")
            set(_sq_path "${CMAKE_CURRENT_SOURCE_DIR}/${_sq_path}")
        endif()
        list(APPEND _pack_args --seq "${_sq_sym}" "${_sq_path}")
        list(APPEND _pack_deps "${_sq_path}")
    endforeach()

    set(_has_asm_sources FALSE)
    foreach(_src IN LISTS HB_SOURCES)
        if(_src MATCHES "\\.[sS]$" OR _src MATCHES "\\.[aA][sS][mM]$")
            set(_has_asm_sources TRUE)
            break()
        endif()
    endforeach()
    if(_has_asm_sources AND NOT HB_ASSETS_INC)
        set(HB_ASSETS_INC "${CMAKE_CURRENT_BINARY_DIR}/assets.inc")
    endif()

    set(_extra_sources)
    set(_extra_inc_dirs "${HB_INCLUDE_DIRS}")
    set(_asm_extra_deps)
    set(_hdr_arg)
    if(HB_SPRITES OR HB_SPRITE_BLOCKS OR HB_TILES OR HB_TILEMAPS OR HB_SFX OR HB_BGM OR HB_SEQ)
        get_filename_component(_assets_dir "${HB_ASSETS_HEADER}" DIRECTORY)
        list(APPEND _extra_inc_dirs "${_assets_dir}")
        set(_hdr_outputs "${HB_ASSETS_HEADER}")
        set(_hdr_cmd_args --header "${HB_ASSETS_HEADER}")
        if(HB_ASSETS_INC)
            get_filename_component(_assets_inc_dir "${HB_ASSETS_INC}" DIRECTORY)
            list(APPEND _extra_inc_dirs "${_assets_inc_dir}")
            list(APPEND _hdr_outputs "${HB_ASSETS_INC}")
            list(APPEND _hdr_cmd_args --asm-header "${HB_ASSETS_INC}")
            list(APPEND _asm_extra_deps "${HB_ASSETS_INC}")
        endif()
        add_custom_command(
            OUTPUT ${_hdr_outputs}
            COMMAND "${CPS2_PACKER}" ${_hdr_cmd_args} ${_pack_args}
            DEPENDS ${_pack_deps} "${CPS2_PACKER}"
            COMMENT "Generating asset headers for ${TARGET}"
            VERBATIM
        )
        list(APPEND _extra_sources "${HB_ASSETS_HEADER}")
        set(_hdr_arg --header "${HB_ASSETS_HEADER}")
    endif()

    cps2_split_and_assemble_vasm(${TARGET} _hb_c_srcs _hb_asm_objs
        SOURCES ${HB_SOURCES}
        INCLUDE_DIRS ${_extra_inc_dirs}
        EXTRA_DEPS ${_asm_extra_deps}
    )

    set(_elf "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}.elf")
    set(_bin "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}.bin")
    set(_rom_dir "${CMAKE_CURRENT_BINARY_DIR}/rom")

    add_executable(${TARGET}.elf ${_hb_c_srcs} ${_hb_asm_objs} ${_extra_sources} "${CPS2_CRT0}" "${CPS2_ASM_KERNELS}")
    set_target_properties(${TARGET}.elf PROPERTIES
        SUFFIX ""
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        OUTPUT_NAME "${TARGET}.elf"
        CXX_SCAN_FOR_MODULES OFF
    )
    if(NOT _hb_c_srcs)
        set_target_properties(${TARGET}.elf PROPERTIES LINKER_LANGUAGE C)
        target_link_libraries(${TARGET}.elf PRIVATE cps2_sdk)
    elseif(HB_C17)
        set_target_properties(${TARGET}.elf PROPERTIES LINKER_LANGUAGE CXX)
        target_compile_options(${TARGET}.elf PRIVATE
            -std=c17 -flto -fipa-pta -fgcse-after-reload -fgcse-sm -fgcse-las
            ${HB_COMPILE_OPTIONS})
        target_link_libraries(${TARGET}.elf PRIVATE cps2_sdk_c)
    else()
        target_compile_options(${TARGET}.elf PRIVATE
            -flto -fipa-pta -fgcse-after-reload -fgcse-sm -fgcse-las
            ${HB_COMPILE_OPTIONS})
        target_link_libraries(${TARGET}.elf PRIVATE cps2_sdk)
    endif()
    target_link_options(${TARGET}.elf PRIVATE
        -flto -fipa-pta -fgcse-after-reload -fgcse-sm -fgcse-las
    )
    if(HB_COMPILE_DEFINITIONS)
        target_compile_definitions(${TARGET}.elf PRIVATE ${HB_COMPILE_DEFINITIONS})
    endif()
    if(_extra_inc_dirs)
        target_include_directories(${TARGET}.elf PRIVATE ${_extra_inc_dirs})
    endif()
    add_dependencies(${TARGET}.elf cps2_crt0 cps2_asm_kernels)

    if(HB_Z80)
        if(NOT IS_ABSOLUTE "${HB_Z80}")
            set(HB_Z80 "${CMAKE_CURRENT_SOURCE_DIR}/${HB_Z80}")
        endif()
        list(APPEND _pack_args --z80 "${HB_Z80}")
        list(APPEND _pack_deps "${HB_Z80}")
    endif()
    if(HB_QSOUND)
        if(NOT IS_ABSOLUTE "${HB_QSOUND}")
            set(HB_QSOUND "${CMAKE_CURRENT_SOURCE_DIR}/${HB_QSOUND}")
        endif()
        list(APPEND _pack_args --qsound "${HB_QSOUND}")
        list(APPEND _pack_deps "${HB_QSOUND}")
    endif()

    set(_audio_files)
    if(HB_SFX OR HB_BGM OR HB_SEQ OR HB_Z80 OR HB_QSOUND)
        list(APPEND _audio_files "${HB_NAME}.01")
    endif()
    if(HB_SFX OR HB_BGM OR HB_SEQ OR HB_QSOUND)
        list(APPEND _audio_files "${HB_NAME}.11")
    endif()

    set(_mra_args)
    set(_out_mra_files)
    if(NOT HB_OUT_MRA STREQUAL "OFF" AND NOT HB_OUT_MRA STREQUAL "FALSE")
        get_filename_component(_out_zip_name "${HB_OUT_ZIP}" NAME)
        list(APPEND _mra_args --out-mra "${HB_OUT_MRA}" --mra-zip "${_out_zip_name}")
        if(HB_MRA_NAME)
            list(APPEND _mra_args --mra-name "${HB_MRA_NAME}")
        endif()
        if(HB_MRA_SETNAME)
            list(APPEND _mra_args --mra-setname "${HB_MRA_SETNAME}")
        endif()
        if(HB_MRA_META)
            if(NOT IS_ABSOLUTE "${HB_MRA_META}")
                set(HB_MRA_META "${CMAKE_CURRENT_SOURCE_DIR}/${HB_MRA_META}")
            endif()
            list(APPEND _mra_args --mra-meta "${HB_MRA_META}")
            list(APPEND _pack_deps "${HB_MRA_META}")
        endif()
        set(_out_mra_files "${HB_OUT_MRA}")
    endif()

    if(HB_KEY_FILE)
        if(NOT IS_ABSOLUTE "${HB_KEY_FILE}")
            set(HB_KEY_FILE "${CMAKE_CURRENT_SOURCE_DIR}/${HB_KEY_FILE}")
        endif()
        set(_enc_args --key-file "${HB_KEY_FILE}")
        set(_key_files "${HB_NAME}.key")
        list(APPEND _pack_deps "${HB_KEY_FILE}")
    else()
        set(_enc_args $<$<BOOL:${CPS2_ENCRYPT}>:--encrypt>)
        set(_key_files $<$<BOOL:${CPS2_ENCRYPT}>:${HB_NAME}.key>)
    endif()

    set(_sym_args)
    set(_out_sym_files)
    if(NOT DEFINED HB_OUT_SYM)
        set(HB_OUT_SYM "${CMAKE_CURRENT_BINARY_DIR}/${TARGET}.sym")
    endif()
    if(NOT HB_OUT_SYM STREQUAL "OFF" AND NOT HB_OUT_SYM STREQUAL "FALSE")
        list(APPEND _sym_args --out-sym "${HB_OUT_SYM}")
        set(_out_sym_files "${HB_OUT_SYM}")
    endif()
    if(HB_NO_PERF_AUDIT)
        list(APPEND _pack_args --no-perf-audit)
    endif()
    if(HB_PERF_REPORT)
        list(APPEND _pack_args --perf-report)
    endif()
    if(HB_PERF_STRICT)
        list(APPEND _pack_args --perf-strict)
    endif()
    if(HB_PERF_MAX_RAM_PCT)
        list(APPEND _pack_args --perf-max-ram-pct "${HB_PERF_MAX_RAM_PCT}")
    endif()

    set(_gfx_files
        "${HB_NAME}.13" "${HB_NAME}.14" "${HB_NAME}.15" "${HB_NAME}.16"
        "${HB_NAME}.17" "${HB_NAME}.18" "${HB_NAME}.19" "${HB_NAME}.20"
    )

    add_custom_command(
        OUTPUT "${HB_OUT_ZIP}" ${_out_mra_files} ${_out_sym_files}
        COMMAND "${CMAKE_OBJCOPY}" -O binary "${_elf}" "${_bin}"
        COMMAND "${CMAKE_COMMAND}" -E remove_directory "${_rom_dir}"
        COMMAND "${CPS2_PACKER}" --prog "${_bin}" --elf "${_elf}"
                --out-dir "${_rom_dir}" --name "${HB_NAME}"
                ${_enc_args} ${_mra_args} ${_sym_args} ${_pack_args}
        COMMAND "${CMAKE_COMMAND}" -E chdir "${_rom_dir}"
                "${CMAKE_COMMAND}" -E tar cf "${HB_OUT_ZIP}" --format=zip
                ${_audio_files} "${HB_NAME}.03" ${_gfx_files} ${_key_files}
        DEPENDS ${TARGET}.elf ${_pack_deps} "${CPS2_PACKER}"
        COMMENT "Packing ${TARGET} -> ${HB_OUT_ZIP}"
        VERBATIM
    )

    add_custom_target(${TARGET} ALL DEPENDS "${HB_OUT_ZIP}" ${_out_mra_files} ${_out_sym_files})
endfunction()

if(CPS2_BUILD_Z80_DRIVER)
    set(CPS2_Z80_DRIVER "${CMAKE_CURRENT_BINARY_DIR}/z80/qsound_driver.bin")
    add_subdirectory(z80)
endif()

if(CPS2_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(CPS2_WRITE_IDE_FILES)
    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" -m68000 -print-file-name=include
        OUTPUT_VARIABLE _m68k_gcc_inc
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )

    file(WRITE "${CMAKE_CURRENT_LIST_DIR}/.clangd"
        "CompileFlags:\n"
        "  Remove:\n"
        "    - -m68000\n"
        "    - -mstrict-align\n"
        "    - -mlra\n"
        "    - -fconserve-stack\n"
        "    - -Wframe-larger-than=*\n"
        "  Add:\n"
        "    - --target=m68k-unknown-elf\n"
        "    - -ffreestanding\n"
        "    - -isystem${_m68k_gcc_inc}\n"
        "    - -I${CMAKE_CURRENT_LIST_DIR}/include\n"
    )

    file(WRITE "${CMAKE_SOURCE_DIR}/compile_flags.txt"
        "--target=m68k-unknown-elf\n"
        "-std=c++20\n"
        "-ffreestanding\n"
        "-I${CMAKE_SOURCE_DIR}/include\n"
    )
endif()

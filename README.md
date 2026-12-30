# cps2-sdk

C++20 and C17 SDK, ROM packer, and binary ROM patcher for Capcom CPS2 hardware.

## Layout

- `docs/`: Architecture and tuning documentation, including the [68000 Performance Guide](docs/PERFORMANCE.md), [68000 Assembly and Macro Library Guide](docs/ASSEMBLY.md), and [Capcom CPS2 Assembly Idioms](docs/CAPCOM_IDIOMS.md).
- `sdk/`: Freestanding `m68k-elf` C++20 headers (`cps2.h`, `cps2_*.h`), Motorola 68000 macro library (`cps2.inc`, `sdk/include/asm/*.inc`) and ASM fast-path kernels (`cps2_asm.h`, `sdk/src/asm/cps2_asm_kernels.s`), raster IRQ and row-scroll helpers (`cps2_raster.h`), fixed-capacity pools and bounding boxes (`cps2_pool.h`), RAM/VRAM snapshot savestates (`cps2_snapshot.h`), hardware raster-counter profiler (`cps2_prof.h`), ROM-patching hook framework (`cps2_patch.h`), 68000 memory/sprite/VRAM/math helpers (`cps2_memops.h`, `cps2_sprite.h`, `cps2_vram.h`, `cps2_math.h`), C17 shim (`cps2_c.h`), `crt0.s` startup code with optional crash screen (`cps2_crash.cpp`), 16-channel Z80 QSound driver (`sdk/z80/`), `cps2_add_homebrew()` and `cps2_add_patch()` CMake helpers (supporting C, C++, and `.s`/`.asm` via `vasmm68k_mot`), linker script, homebrew examples (`asm_hello`, `cpp_hello`, `c_hello`, `sprite_demo`, `big_sprite_demo`, `audio_demo`, `raster_demo`, `snake`), and standalone patch example (`patch_hello`).
- `tools/`: Host CLI tools built on `cps2_tools_common`:
  - `cps2_packer`: Homebrew ROM builder. Converts PNGs into CPS2 4bpp planar graphics ROMs (`.13`-`.20`), packs WAV audio and `.mod`/`.seq.json` music into QSound ROMs (`.11`-`.12`) with the embedded Z80 QSound driver (`.01`), generates `assets.h`, encrypts 68000 code with `.key` files, exports `.sym` files, audits linked ELFs for 68000 performance pitfalls, and scaffolds new homebrew projects (`--init`).
  - `cps2_patcher`: Commercial ROM patcher. Scans code/GFX caves, generates linker scripts and `cps2_patch_info.h`, injects C++ hooks, static `PATCH(...)` bytes, custom sprites and scroll tiles, and MiSTer `.mra` patches into existing CPS2 `.zip` ROM sets (`--base-zip`), exports `.sym` symbol files, runs static ELF/hook performance audits, and scaffolds new patch projects (`--init`).

## Requirements

- CMake 3.20+
- Host C++20 compiler (`clang++` or `g++`)
- Python 3 (assembles `sdk/z80/qsound_driver.s` via `sdk/z80/asm_z80.py`)
- `m68k-elf-gcc`, `m68k-elf-g++`, `m68k-elf-objcopy`, and `vasmm68k_mot`

### macOS

```bash
brew install m68k-elf-gcc vasm
```

### Linux

- Debian / Ubuntu:
```bash
sudo apt install build-essential cmake python3 git gcc-m68k-linux-gnu g++-m68k-linux-gnu binutils-m68k-linux-gnu
```
  Build `vasmm68k_mot` from [sun.hasenbraten.de/vasm](http://hasenbraten.de) (`make CPU=m68k SYNTAX=mot`) and place it on your `PATH`.

- Arch Linux:
```bash
yay -S m68k-elf-gcc m68k-elf-binutils vasm
```

### Windows (MSYS2 UCRT64)

1. Install [MSYS2](https://msys2.org) and open the MSYS2 UCRT64 shell:
```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-python git
```
2. Place `m68k-elf-gcc`, `m68k-elf-g++`, `m68k-elf-objcopy`, and `vasmm68k_mot.exe` in `C:\msys64\ucrt64\bin` (or on your `PATH`).

## Building the SDK and Examples

Build `tools` and `sdk` together:

```bash
make -j
```

Or build each directory separately:

```bash
cmake -S tools -B tools/build
cmake --build tools/build -j

cmake -S sdk -B sdk/build
cmake --build sdk/build -j
```

In-tree `sdk` builds encrypt example ROMs by default (`CPS2_ENCRYPT=ON`). Pass `-DCPS2_ENCRYPT=OFF` when configuring `sdk` to build unencrypted ROMs without a `.key` file:

```bash
cmake -S sdk -B sdk/build -DCPS2_ENCRYPT=OFF
cmake --build sdk/build -j
```

### Included Examples

| Example | Path | Demonstrates |
| :--- | :--- | :--- |
| `cpp_hello` | [`sdk/examples/cpp_hello`](sdk/examples/cpp_hello/main.cpp) | Minimal C++20 Scroll1 text, camera scroll, input, and palette animation |
| `c_hello` | [`sdk/examples/c_hello`](sdk/examples/c_hello/main.c) | Same minimal setup written in C17 via `cps2_c.h` |
| `sprite_demo` | [`sdk/examples/sprite_demo`](sdk/examples/sprite_demo/main.cpp) | Sprites, tilemaps, Scroll2/Scroll3 layers, `Pool` projectiles, `Rect16` collisions, and `PaletteFlash` |
| `big_sprite_demo` | [`sdk/examples/big_sprite_demo`](sdk/examples/big_sprite_demo/main.cpp) | `MetaSprite` character pieces, variable-duration `AnimTrack`, `PaletteFlash`, and parallax scrolling |
| `audio_demo` | [`sdk/examples/audio_demo`](sdk/examples/audio_demo/main.cpp) | QSound SFX, streaming WAV BGM, and `.seq.json` sequenced music |
| `raster_demo` | [`sdk/examples/raster_demo`](sdk/examples/raster_demo/main.cpp) | Declarative `ParallaxBands` scanline splits, `PaletteCycle`, and sine + `fill_perspective` Scroll2 row-scroll |
| `snake` | [`sdk/examples/snake`](sdk/examples/snake/main.cpp) | Complete Snake game with Scroll 1 UI/menus, streaming QSound BGM, and 93C46 NVRAM high-score persistence |
| `patch_hello` | [`sdk/examples/patch_hello`](sdk/examples/patch_hello/main.cpp) | Minimal ROM patch using `CPS2_VBLANK_HOOK`, `RomView`/`Field`, `BUILTIN_FONT`, and `ScopedObjWriter` |

The seven homebrew `.zip` ROMs are written under `sdk/build/examples/<name>/<name>.zip`.

`patch_hello` is a standalone CMake project because it patches a user-supplied base ROM archive:

```bash
# Minimal ROM patch example (works with any supported CPS2 .zip)
cmake -S sdk/examples/patch_hello -B build_patch_hello -DBASE_ROM_ZIP=/path/to/game.zip
cmake --build build_patch_hello -j
```

## Running the Output

- **`mbdcps2`**: Loads homebrew `.zip` and patched `.zip` archives directly without CRC checks. Pass the `.sym` file emitted by `cps2_patcher --out-sym` (automatic in `cps2_add_patch()`) to inspect patched functions and variables in the debugger.
- **MAME and FBNeo**: Both expect known MAME set names and ROM CRCs. Homebrew `.zip` files will not run as unknown sets, and patched `.zip` files will trigger CRC mismatch errors unless bypassed or added to a custom driver/set.
- **MiSTer (`jtcps2`)**: `cps2_add_homebrew()` generates `<target>.mra` automatically alongside `<target>.zip` (pass `OUT_MRA OFF` to skip). For commercial patches, pass `OUT_MRA` (or `--out-mra`) to generate a `.mra` patch file and load it alongside the unmodified base commercial `.zip`. Keep `PATCH_RAM` in verified unused main Work RAM (`0xffxxxx`); Extra RAM (`0x660000`) is not mapped on `jtcps2`.
- **Encryption**: `cps2_add_homebrew()` encrypts when `CPS2_ENCRYPT=ON` (default inside `sdk/`; `cps2_packer --init` defaults `CPS2_ENCRYPT` to `OFF`). `cps2_add_patch()` always preserves the base game's key and re-encrypts modified program ROMs.

## Quick Start: Homebrew

### 1. Scaffold and Build a New Project

Build `tools/` first (`cmake -S tools -B tools/build`, then `cmake --build tools/build -j`), then generate a project with `cps2_packer --init`:

```bash
./tools/build/cps2_packer --init ../my_game --name my_game
cmake -S ../my_game -B ../my_game/build
cmake --build ../my_game/build -j
```

`cps2_packer --init` creates `CMakeLists.txt`, `include/game.h`, `src/main.cpp`, and `.gitignore`. `--sdk-dir` is detected automatically from the tool location (pass `--sdk-dir /path/to/cps2-sdk/sdk` if you move the binary).

### 2. Standalone CMake Project Setup

If you create `CMakeLists.txt` manually outside this repository, set `CMAKE_TOOLCHAIN_FILE` before `project(...)` so CMake selects `m68k-elf-gcc` instead of your host compiler:

```cmake
cmake_minimum_required(VERSION 3.20)

set(CPS2_SDK_DIR "/path/to/cps2-sdk/sdk" CACHE PATH "Path to cps2-sdk/sdk")
set(CMAKE_TOOLCHAIN_FILE "${CPS2_SDK_DIR}/cmake/m68k-toolchain.cmake")

project(my_game LANGUAGES C CXX ASM)

option(CPS2_ENCRYPT "Encrypt output program ROM and generate .key" OFF)

set(CPS2_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${CPS2_SDK_DIR}" sdk_build)

cps2_add_homebrew(my_game
    NAME         hb
    INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/include"
    SPRITES      "HERO:assets/hero.png:16"
    TILES        "BG:assets/bg_tiles.png:16"
    SFX          "LASER:assets/laser.wav"
    BGM          "THEME:assets/theme.wav"
    SEQ          "TUNE:assets/tune.mod"
    SOURCES      src/main.cpp
)
```

Optional arguments to `cps2_add_homebrew()`: `C17`, `NAME`, `OUT_ZIP`, `OUT_MRA` (defaults to `${TARGET}.mra`, pass `OFF` to skip), `OUT_SYM` (defaults to `${TARGET}.sym`, pass `OFF` to skip), `MRA_NAME`, `MRA_SETNAME`, `MRA_META`, `ASSETS_HEADER`, `Z80`, `QSOUND`, `KEY_FILE`, `INCLUDE_DIRS`, `COMPILE_DEFINITIONS`, `COMPILE_OPTIONS`, `SPRITES`, `SPRITE_BLOCKS` (`SYM:PATH:W:H`), `TILES`, `TILEMAPS` (`SYM:PATH:TILESET[:PAL]`), `SFX`, `BGM` (`SYM:PATH[:LOOP_SECONDS]`), `SEQ` (`SYM:PATH` for ProTracker `.mod` or `.seq.json`), `NO_PERF_AUDIT`, `PERF_REPORT`, `PERF_STRICT`, `PERF_MAX_RAM_PCT`.

When including `sdk/` from a standalone or submodule project, you can also configure `CPS2_BUILD_EXAMPLES` (`OFF` to skip SDK examples), `CPS2_BUILD_Z80_DRIVER` (`OFF` if you supply your own Z80 driver or build a patch), `CPS2_WRITE_IDE_FILES` (defaults to `OFF` when consumed as a subproject so `.clangd` and `compile_flags.txt` are not written inside the SDK checkout), and `-DCPS2_PACKER=/path/to/cps2_packer` if tools were built outside `tools/build`.

### 3. Screen Coordinates and Assets

- **Visible screen**: `384x224` pixels (`cps2::kScreenWidth` x `cps2::kScreenHeight`).
- **Scroll1 text coordinates**: Scroll1 is offset inside the hardware 64x64 tilemap, so visible tiles start at `(cps2::kScr1Left, cps2::kScr1Top)` (`8, 2`), not `(0, 0)`.
- **Generated `assets.h`**: When you pass `SPRITES`, `TILES`, `SFX`, `BGM`, or `SEQ` to `cps2_add_homebrew()`, `cps2_packer` generates `assets.h` with `<PREFIX>_FIRST_TILE`, `<PREFIX>_SHEET` (or `<PREFIX>_BLOCKS` / `<PREFIX>_MAP`), `<PREFIX>_ID`, and `<PREFIX>_SEQ_ID`. Load a sheet's palette with `cps2::palette::load(...)` before drawing it.

### 4. Minimal C++20 Example

Include `"cps2.h"` and `"assets.h"` (or omit `"assets.h"` if your project has no `SPRITES`/`TILES`):

```cpp
#include "assets.h"
#include "cps2.h"

namespace {
cps2::Input g_input;
} // namespace

void cps2::on_vblank() {
  g_input.poll();

  {
    cps2::ScopedSpriteBatch batch;
    batch.draw(cps2::Sprite{.x = 184, .y = 160, .tile = HERO_FIRST_TILE, .palette = 0});
  }

  cps2::palette::commit();
}

int main() {
  cps2::video::init(cps2::LayerMask::Obj | cps2::LayerMask::Scroll1);
  cps2::sprite::clear_all();

  cps2::palette::set_backdrop(cps2::rgb(0x01, 0x02, 0x05));
  cps2::palette::load(cps2::PalPage::Obj, 0, HERO_SHEET);
  cps2::palette::set_entry(cps2::PalPage::Scroll1, 0, 1,
                           cps2::rgb(0x0f, 0x0f, 0x0f));
  cps2::palette::commit();

  cps2::Scroll1.clear_transparent();
  cps2::Scroll1.print(cps2::kScr1Left + 2, cps2::kScr1Top + 2, 0,
                      "HELLO CPS2!");

  for (;;) {
    cps2::halt_until_vblank();
  }
}
```

### 5. Vanilla C17 Usage

To write a project in pure C (`main.c`), pass `C17` to `cps2_add_homebrew()`:

```cmake
cps2_add_homebrew(my_game
    C17
    SOURCES src/main.c
)
```

Include `"cps2_c.h"` and implement `void cps2_on_vblank(void)`:

```c
#include "cps2_c.h"

void cps2_on_vblank(void) {
  cps2_input_poll();
  cps2_palette_commit();
}

int main(void) {
  cps2_video_init(CPS2_LAYER_OBJ | CPS2_LAYER_SCR1);
  cps2_sprite_clear_all();

  cps2_palette_set_backdrop(cps2_pal_color(0x01, 0x02, 0x05, 0x0f));
  cps2_palette_set_entry(CPS2_PAL_SCR1, 0, 1,
                         cps2_pal_color(0x0f, 0x0f, 0x0f, 0x0f));
  cps2_palette_commit();

  cps2_scroll_clear_transparent(1, 0);
  cps2_scroll_print(1, CPS2_SCR1_LEFT + 2, CPS2_SCR1_TOP + 2, 0,
                    "HELLO CPS2 FROM C!");

  for (;;) {
    cps2_halt_until_vblank();
  }
}
```

### 6. Homebrew Runtime and Hardware Features

- **Game loop and timing (`cps2_hw.h`)**: Use either `void cps2::on_vblank()` callbacks or a `while (true)` loop calling `cps2::wait_vblank()`, with `cps2::frame_count()`, `cps2::dropped_frames()`, and `cps2::panic()` / `CPS2_ASSERT()`.
- **Exception / crash screen (`crt0.s`, `cps2_crash.cpp`)**: Bus, Address, Illegal, Divide-by-Zero, Privilege, Line-A, and Line-F traps render register and stack dumps to Scroll 1 and halt (weak `__cps2_on_exception`, disable with `-DCPS2_NO_CRASH_SCREEN`).
- **Fixed-point math, trig, and PRNG (`cps2_math.h`)**: `cps2::fx16` (`Q8.8`), `cps2::fx32` (`Q16.16`), 256-entry ROM `sin`/`cos` and `atan2_u8` LUTs, `abs_val`/`clamp`/`lerp`/`approach`, hardware `mulu16`/`muls16`/`udivmod16`/`sdivmod16`, compile-time constant divider `div_const<D>`, power-of-2 `RingBuf<T, N>`, and xorshift32 `cps2::Rng`.
- **Scanline IRQs, frame-top reset, and profiler (`cps2_raster.h`, `cps2_prof.h`)**: Level 4 (`$70`) CPS-B scanline counter helpers (`cps2::raster::set_scanline`, `SplitTable`, declarative `ParallaxBands<N>` / `ScrollSplit` with `set_frame_top()` VBlank reset), live scanline readback (`current_mame_scanline()` / `current_visible_scanline()`), `cps2::debug::ScopedRasterBar`, Scroll 2 per-line row-scroll (`cps2::rowscroll::enable`, `fill_sine_wave`, `fill_linear`, `fill_perspective`), and the `cps2::prof::Tracker` hardware timer HUD (`cps2_prof.h`).
- **OBJ, layer ordering, VRAM layout, and palette helpers (`cps2_sprite.h`, `cps2_scroll.h`, `cps2_vram.h`, `cps2_palette.h`, `cps2_pool.h`)**: Build sprites off-screen in `ObjBuffer::Back` (`$708000`) and flip via `cps2::sprite::swap_banks()` (`$8040e0`), variable-duration `MetaSprite` / `AnimTrack` with flip-aware anchor offsets, fixed-capacity `Pool<T, N>` and `Rect16` AABB helpers (`cps2_pool.h`), adjust OBJ offsets (`$400008`/`$40000a`), compose layer priorities and tilemap entries (`LayerMask`, `LayerId`, `TileFlip`, `cps2::vram::layer_ctrl_word()`, `tile_entry()`, hardware-banked `scroll1_addr()`/`scroll2_addr()`/`scroll3_addr()`, `LayerPriorities`, `set_layer_priorities()`, `pri_mask[0..3]`), flip palette banks (`commit_bank(0/1)`), fade brightness (`set_screen_brightness`, `fade_toward`), cycle palette ranges (`palette::cycle_range`, `PaletteCycle`), and drive hit-flashes (`PaletteFlash`).
- **Tiled maps, starfields, and 4P/board I/O (`cps2_scroll.h`, `cps2_input.h`)**: `cps2::CameraScroll` streaming tilemap blitter (`blit_column`/`blit_row`), `cps2::stars`, `cps2::Input4P` (`$804030`), and `cps2::board` coin counter/lockout latch helpers.
- **Extended QSound audio and bytecode sequencer (`cps2_sound.h`)**: `play_sfx_async()` / `play_sfx_at_async()` alongside synchronous `play_sfx()` / `play_sfx_at()` (returning channel `1..15`), live `stop_channel`/`set_channel_volume`/`set_channel_pitch`, Z80 252 Hz multi-channel bytecode music sequencer (`play_seq()`, `stop_seq()`, `is_seq_playing()`), and Z80 telemetry (`is_bgm_playing()`, `is_paused()`, `is_fading()`).

## Quick Start: ROM Patching

`cps2-sdk` can inject freestanding C++ hooks, `.data`/`.bss` state, static `PATCH(...)` bytes, and custom 4bpp sprite sheets into commercial CPS2 `.zip` ROM sets without replacing boot code or startup vectors. `cps2_patcher` detects the game from its built-in MAME LUT, decrypts the program ROMs using the `.key` file in the archive, finds unused code and GFX caves, links your ELF at the cave address, emits `JMP` trampolines that preserve stolen instructions without leaking a return address onto the stack, and re-encrypts the modified program ROMs.

### 1. First Patch Workflow

1. **Check that your base `.zip` is recognized and has cave space:**
   ```bash
   ./tools/build/cps2_patcher --base-zip /path/to/game.zip --scan-cave --scan-gfx
   ```
2. **Scaffold and build a patch project:**
   ```bash
   ./tools/build/cps2_patcher --init ../my_patch --base-zip /path/to/game.zip --name my_patch
   cmake -S ../my_patch -B ../my_patch/build
   cmake --build ../my_patch/build -j
   ```
3. **Start with `CPS2_VBLANK_HOOK` and `BUILTIN_FONT`** (no reverse-engineering needed to verify your build and draw on screen):
   ```cpp
   #include "cps2_patch.h"
   #include "cps2_sprite.h"

   namespace {
   uint32_t g_frames = 0u;
   } // namespace

   CPS2_VBLANK_HOOK(on_vblank, cps2::patch::AfterOrig) {
     ++g_frames;
     auto obj = cps2::ScopedObjWriter::from_tail(0x700000u);
     if (obj.valid()) {
       obj.draw_text(16, 16, "CPS2 PATCH OK");
       obj.draw_uint(16, 32, g_frames, 0u, 6u);
     }
   }
   ```
4. **Move to game-specific hooks and safe `PATCH_RAM`**: `cps2_patcher --init` defaults `RAM_ORIGIN` to `0x660000` (Extra RAM), which works in emulators for quick testing. Before running on MiSTer (`jtcps2`) or real CPS2 boards without Extra RAM, override `RAM_ORIGIN` / `RAM_LENGTH` to a verified unused slice of main Work RAM (`0xffxxxx`). Load the generated `.sym` file in `mbdcps2` to debug your hooks.

### 2. Standalone CMake Setup (`cps2_add_patch`)

Like homebrew projects, standalone patch projects must set `CMAKE_TOOLCHAIN_FILE` before `project(...)`:

```cmake
cmake_minimum_required(VERSION 3.20)

set(CPS2_SDK_DIR "/path/to/cps2-sdk/sdk" CACHE PATH "Path to cps2-sdk/sdk")
set(CMAKE_TOOLCHAIN_FILE "${CPS2_SDK_DIR}/cmake/m68k-toolchain.cmake")

project(my_patch LANGUAGES C CXX)

set(CPS2_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${CPS2_SDK_DIR}" sdk_build)

cps2_add_patch(my_patch
    BASE_ZIP       "/path/to/game.zip"
    OUT_ZIP        "${CMAKE_CURRENT_BINARY_DIR}/patched.zip"
    OUT_MRA        "${CMAKE_CURRENT_BINARY_DIR}/patched.mra"
    RAM_ORIGIN     "0xff61a0" # verified unused Work RAM for target game
    RAM_LENGTH     "0x001d00"
    BUILTIN_FONT
    ASSETS_HEADER  "${CMAKE_CURRENT_BINARY_DIR}/cps2_patch_assets.h"
    SPRITES        "HUD_LABELS:${CMAKE_CURRENT_SOURCE_DIR}/assets/hud.png:16"
    SOURCES        src/main.cpp
)
```

Optional arguments to `cps2_add_patch()`: `BUILTIN_FONT` (packs the built-in 16x16 debug sprite font and defines `CPS2_BUILTIN_FONT_FIRST_TILE` in `cps2_patch_assets.h`), `OUT_MRA`, `OUT_SYM` (defaults to `${TARGET}.sym`, pass `OFF` to skip), `MRA_NAME`, `MRA_SETNAME`, `MRA_META`, `KEY_FILE`, `GAME`, `HOOK_STACK_SIZE`, `ASSETS_HEADER`, `SPRITES`, `TILES` (`PREFIX:PATH[:TILE_SIZE]`), `ASSETS_DEPENDS`, `INCLUDE_DIRS`, `COMPILE_DEFINITIONS`, `COMPILE_OPTIONS`, `NO_PERF_AUDIT`, `PERF_REPORT`, `PERF_STRICT`, `PERF_MAX_HOOK_BYTES`, `PERF_MAX_RAM_PCT`, `PERF_MIN_STACK`. Both `cps2_add_homebrew()` and `cps2_add_patch()` enable `-flto`, `-mlra`, `-fipa-pta`, `-fgcse-after-reload`, `-fgcse-sm`, `-fgcse-las`, `-ffunction-sections`, `-fdata-sections`, `-Wl,--gc-sections`, and `-fconserve-stack`; `cps2_add_patch()` also enables `-ffixed-a5` and `-Wa,--register-prefix-optional`, force-includes `cps2_patch_info.h` (plus `ASSETS_HEADER` when `SPRITES`, `TILES`, or `BUILTIN_FONT` is passed), and passes `-Wl,-u,memcpy/memset/memmove`. When consuming `sdk/` from a standalone or submodule patch project, set `CPS2_BUILD_Z80_DRIVER OFF`, rely on `CPS2_WRITE_IDE_FILES` defaulting to `OFF` for subprojects, and pass `-DCPS2_PATCHER=/path/to/cps2_patcher` if tools are built outside `tools/build`. See [`sdk/examples/patch_hello/CMakeLists.txt`](sdk/examples/patch_hello/CMakeLists.txt).

### 3. How Hook Trampolines Work

1. At each hooked address (`target_addr`), `cps2_patcher` decodes at least 6 bytes of complete instructions (rejecting PC-relative instructions or block terminators mid-span, and `NOP`-padding if the final instruction ends past byte 6) and overwrites the site with `JMP <trampoline>`.
2. Inside the cave trampoline, depending on `HookFlags`:
   - **Optional private stack (`PrivateStack`)**: Checks whether `A7` (`SP`) is already inside `_cps2_hook_stack_base .. _cps2_hook_stack_top`. If not, switches `SP` to `_cps2_hook_stack_top` and saves the caller's original `SP` on the private stack before pushing registers.
   - **Register save**: Pushes `SR`, then saves either ABI caller-saved `d0-d1/a0-a1` (default, since `m68k-elf-gcc` preserves callee-saved registers automatically) or all `d0-d7/a0-a6` (`SaveAllRegs`, implied by `CPS2_HOOK_CTX`).
   - **One-time runtime init**: If `.data` or `.bss` is non-empty and `SkipInit` is not set, calls `_cps2_patch_init_once()` to copy `.data` from ROM and zero `.bss` on the first hook invocation (`"CPS2"` sentinel). Stateless patches skip this automatically.
   - **Handler call**: For `CPS2_HOOK_CTX`, passes a pointer to the saved `HookRegs` struct on the stack, then calls your C++ handler (`JSR handler`).
   - **Restore and resume**: Restores saved registers (including any edits written to `HookRegs *regs`), restores `CCR`, restores the caller's `SP` (if `PrivateStack`), executes the stolen original instructions either **before** (`AfterOrig`) or **after** (default) the handler, and exits via `JMP target_addr + stolenLen`.

### 4. Hook Examples (and When to Use Each)

Define game-specific ROM hook sites and Work RAM offsets as named `constexpr` constants per game (for example `namespace game { ... }`), as shown in [`sdk/examples/patch_hello/main.cpp`](sdk/examples/patch_hello/main.cpp):

1. **`CPS2_HOOK(addr, fn [, flags])`**: Default hook for running C++ logic at any ROM address when you do not need register access. Saves/restores only ABI caller-saved `d0-d1/a0-a1` and runs before the stolen instructions unless `AfterOrig` is passed:
```cpp
// Runs before the instruction(s) at game::kRoundStartHook
CPS2_HOOK(game::kRoundStartHook, on_round_start) {
  cps2::write8(game::kRoundTimer, game::kTimer99Bcd);
}

// Runs AFTER the instruction(s) at game::kInputDecodeHook, and skips the
// redundant _cps2_patch_init_once check on a secondary hot hook
CPS2_HOOK(game::kInputDecodeHook, on_input_decode,
          cps2::patch::AfterOrig | cps2::patch::SkipInit) {
  cps2::write16(game::kP2InputOverride, game::kInputDown);
}
```

2. **`CPS2_HOOK_CTX(addr, fn [, flags])`**: Use when you need to read or modify 68000 registers (`d0-d7`, `a0-a6`), or pivot onto a private stack inside a small-stack game task (`PrivateStack`):
```cpp
// Mutate a register argument (D0) in place before resuming
CPS2_HOOK_CTX(game::kApplyDamageHook, clamp_damage_arg) {
  if (regs->d[0] > game::kMaxDamage) {
    regs->d[0] = game::kMaxDamage;
  }
}

// Pivot to dedicated PATCH_RAM stack while appending sprites via ObjWriter
CPS2_HOOK_CTX(game::kEndOfSpriteBuildHook, on_sprite_tail,
              cps2::patch::PrivateStack) {
  auto obj = cps2::ObjWriter::at(regs->a[2], game::kObjBank);
  obj.draw_text(16, 16, "PATCH OK");
  regs->a[2] = obj.cursor(regs->a[2]);
}
```

3. **`CPS2_VBLANK_HOOK(fn [, flags])`**: Once-per-frame hook targeting the auto-discovered `CPS2_AUTO_VBLANK_ADDR` site (runs on `SSP`, so `PrivateStack` is disallowed at compile time):
```cpp
CPS2_VBLANK_HOOK(on_vblank) {
  ++g_frame_counter;
}

// Or run after the discovered VBlank JSR:
CPS2_VBLANK_HOOK(on_vblank_after, cps2::patch::AfterOrig) {
  update_frame_overlay();
}
```

4. **`PATCH(addr, code[, count])`, `PATCH_ASM(addr, asm_body[, max_bytes])`, and `PATCH_DATA(addr, data[, count])`**: Static ROM patching with no C++ call or trampoline:
```cpp
// Encrypted 68000 opcode / immediate patch (.cps2_patches):
PATCH(game::kWatchdogCheckAddr, cps2::m68k::nop(), 2); // overwrite 4 bytes with NOP; NOP

// Raw 68000 assembly patch with optional max byte check (.cps2_patches):
PATCH_ASM(game::kScoreHookSite, "moveq #0, d0\n rts", 4);

// Unencrypted ROM data patch (.cps2_data_patches: strings, tables, palettes):
PATCH_DATA(game::kMenuLabelAddr, cps2::patch::ascii("TOREMO"));
PATCH_DATA(game::kTableByteAddr, cps2::patch::bytes(0x12u));
```

### 5. Hook Types and Flags (`cps2::patch`)

| Macro / Utility | Handler Signature | Description |
| :--- | :--- | :--- |
| `CPS2_HOOK(addr, fn [, flags])` | `void fn()` | Patches `addr` (16-bit aligned) with a caller-saved trampoline. Pass optional `HookFlags` (`AfterOrig`, `PrivateStack`, `SaveAllRegs`, `SkipInit`) as the 3rd argument. |
| `CPS2_HOOK_CTX(addr, fn [, flags])` | `void fn(HookRegs *regs)` | Saves all `d0-d7`/`a0-a6` into `HookRegs` (`regs->d[0..7]`, `regs->a[0..6]`, `d16`/`ds16`/`d8`/`ds8`/`set_d16`/`set_d8`, `ptr<T>(reg)`, `set_ptr(reg, p)`) so you can inspect or modify registers before resuming. |
| `CPS2_VBLANK_HOOK(fn [, flags])` | `void fn()` | Hooks `CPS2_AUTO_VBLANK_ADDR` discovered by `cps2_patcher --out-info-header`. Disallows `PrivateStack` at compile time because VBlank already runs on `SSP`. |
| `PATCH(addr, code[, count])` | (none) | Emits encrypted 68000 machine code or immediates (`cps2::m68k::nop()`, `rts()`, `rte()`, `illegal()`, `moveq()`, `bra_s()`, `bra_w()`, `jmp()`, `jsr()`, `trap()`, `word()`, `longword()`, `+`) into `.cps2_patches`. |
| `PATCH_ASM(addr, asm_body[, max_bytes])` | (none) | Assembles raw 68000 mnemonics directly into `.cps2_patches` with optional max-byte assertion (`max_bytes`). Both `%a5` and bare `a5` work under `cps2_add_patch`. |
| `PATCH_NOP_RANGE(start, end)` | (none) | Overwrites the 16-bit aligned range `[start, end)` in encrypted program ROM with `NOP`s (`0x4e71`). |
| `CPS2_HOOK_REPLACE(addr, fn [, flags])` / `PATCH_REPLACE(addr, fn)` | `void fn()` | Replaces the stolen instructions without re-executing them (`HookFlags::SkipOrig`). |
| `CPS2_HOOK_REPLACE_CTX(addr, fn [, flags])` / `PATCH_REPLACE_REGS(addr, fn)` | `void fn(HookRegs *regs)` | Replaces stolen instructions with full `HookRegs*` context (`regs->pc` redirect / `regs->return_from_callee()`, `PrivateStack`). |
| `cps2::patch::call_rom(addr, io)` / `RomFn` / `RomProc` | (none) | Invokes a commercial 68000 ROM subroutine from C++ with full `HookRegs` register I/O (`D0-D7/A0-A6` and `SR`), or cleanly via typed `RomFn<Addr, RetReg, RetType, Arg<Reg, T>...>` / `RomProc` declarations that preserve `A5`. |
| `PATCH_DATA(addr, data[, count])` | (none) | Emits unencrypted ROM data (`cps2::patch::bytes(...)`, `ascii(...)`, `cstr(...)`, `m68k::word/longword`) into `.cps2_data_patches` (even or odd addresses). |
| `cps2::Snapshot<Regions...>` / `SnapshotView` (`cps2_snapshot.h`) | (none) | Declarative save/restore state container copying arbitrary `{addr, size}` RAM/VRAM/palette regions cleanly with 68k burst moves. |
| `cps2::read<T>` / `write<T>` / `read8/16/32` / `read_s8/s16/s32` / `write8/16/32` / `ram<T>` | (none) | Typed volatile RAM/MMIO accessors in `cps2_memops.h` (included by `cps2_patch.h` and `cps2.h`). |
| `cps2::vram` (`cps2_vram.h`) | (none) | `LayerMask`, `LayerId`, `TileFlip`, `layer_ctrl_word`, `tile_entry`, and hardware-banked Scroll 1/2/3 nametable offset/address helpers (`scroll1_addr`, `scroll2_addr`, `scroll3_addr`), included by `cps2_patch.h` and `cps2.h`. |
| `cps2::RamView` / `cps2::RomView` / `cps2::Field<T, Offset>` / `cps2::RamVar<T, Addr>` | (none) | Typed handle and subscript (`view[field]`, `view.get(field)`) wrappers for live RAM structs and immutable ROM tables (`RomView`) enforcing width, signedness, and 68000 even alignment without manual `_padXX` arrays. |
| `cps2::Input` / `cps2::EdgeLatch<T>` | (none) | Active-low hardware I/O (`0x804000`-`0x804020`) polling with edge detection (`poll()`, `pressed()`, `held()`, `held_all()`, `released()`, `pressed_mask()`), plus `EdgeLatch` for game RAM input bitmasks. |
| `cps2::nvram` (`cps2_nvram.h`) | (none) | 93C46 EEPROM (64 x 16-bit words / 128 bytes) word/byte read/write/erase and checksummed POD record helpers (`load_record<T>` / `save_record<T>`), with optional `BusConfig` for sharing `0x804040` with a base game's VBlank handler. |
| `CPS2_COLD` / `CPS2_HOT` | (none) | Hints (`[[gnu::noinline, gnu::cold]]` / `[[gnu::hot]]`) to keep rare paths (menus, save states, one-time init) out of hot hook stack frames under `-flto`. |
| `cps2::patch::regcall_a0<Impl>(d0, d1, a0[, a1])` | (none) | Invokes a non-inlined 3- or 4-argument C++ function strictly through caller-saved registers `(d0, d1, a0[, a1])` and returns its pointer result in `a0`. |

| `HookFlags` Bit | Effect |
| :--- | :--- |
| `cps2::patch::None` (`0u`) | Default: runs handler before stolen instruction(s), saving caller-saved `d0-d1`/`a0-a1` (`SaveAllRegs` for `CPS2_HOOK_CTX`). |
| `cps2::patch::AfterOrig` (`1u << 0`) | Executes the stolen original 68000 instruction(s) before calling your handler instead of after. |
| `cps2::patch::PrivateStack` (`1u << 1`) | Switches `SP` (`A7`) to `_cps2_hook_stack_base .. _cps2_hook_stack_top` in `PATCH_RAM` before saving registers, then restores the caller's original `SP`. Needed when hooking tasks with tiny User Stacks (such as 128 bytes). Auto-sized from remaining `PATCH_RAM` after `.data` + `.bss` (requires at least 256 bytes, or set via `--hook-stack-size`). |
| `cps2::patch::SaveAllRegs` (`1u << 2`) | Forces saving/restoring all `d0-d7` and `a0-a6` (implied by `CPS2_HOOK_CTX`; unnecessary for plain C++ hooks since GCC preserves callee-saved registers). |
| `cps2::patch::SkipInit` (`1u << 3`) | Omits the per-call `JSR _cps2_patch_init_once` check from the trampoline (automatic when `.data` and `.bss` are empty; useful on secondary hot hooks when an earlier hook handles init). |
| `cps2::patch::SkipOrig` (`1u << 5`) | Skips executing stolen original instructions so a hook replaces a routine or instruction span. |

### 6. Patching Rules and Caveats

- **Instruction boundaries and relocations**: `cps2_patcher` requires at least 6 bytes (`JMP abs.l`) at the hook address without crossing a basic-block terminator (`RTS`, `RTE`, `JMP`, `BRA`, conditional branch, `TRAP`) or PC-relative addressing mode, and rejects overlapping hook sites. When a complete instruction extends past 6 bytes, `cps2_patcher` pads trailing bytes with `NOP`s.
- **Avoid `SR` writes in User Mode**: When hooking game logic running in User Mode (`S=0`), do not execute privileged instructions such as `move.w ..., %sr`; doing so triggers a Privilege Violation (`Vector $20`). `cps2_patcher` trampolines restore flags via `MOVE.W (SP)+, CCR` so they are safe in both User and Supervisor mode.
- **Choose `PATCH_RAM` carefully (`--ram-origin` / `--ram-length`)**:
  - `cps2_patcher` and `cps2_add_patch()` warn and fall back to `0x90c000` (`0x4000` bytes, inside GFX/VRAM `0x900000..0x92ffff`) if no RAM origin is specified, whereas `cps2_patcher --init` defaults to `0x660000` (`0x4000` bytes, CPS2 Extra RAM).
  - Neither default is universally safe: games can overwrite `0x90c000` with scroll/tilemap data, and Extra RAM (`0x660000`) is absent on many original boards and not mapped on MiSTer `jtcps2` (it works in emulators, not `jtcps2`). For compatibility across emulators, MiSTer, and original boards, set `--ram-origin` / `--ram-length` to a verified unused slice of main Work RAM (`0xffxxxx`, for example `0xff61a0`, length `0x1d00` for `vsav`).
  - When any hook uses `PrivateStack`, `cps2_patcher`'s linker script reserves the unused tail of `PATCH_RAM` after `.data` + `.bss` for `_cps2_hook_stack_base .. _cps2_hook_stack_top` (failing at link time if fewer than 256 bytes remain, or if an explicit `--hook-stack-size` exceeds `PATCH_RAM`).

### 7. High-Throughput Memory, Sprite, and Math Primitives

See the [68000 Performance Guide](docs/PERFORMANCE.md) for frame budgets, cycle costs, and concrete before/after examples.

- **`cps2::ObjWriter`, `cps2::ScopedObjWriter`, `cps2::ObjBatch<N>`, `cps2::DirtyObjBatch<N>`, `cps2::ThrottledObjBatch<N>`, and `cps2::CachedObjBatch<Key, N>`** (`cps2_sprite.h`): Bounds-checked cursor for appending sprites directly into CPS2 OBJ RAM (`ObjWriter::at(regs->a[2], bank_base)` or `ObjWriter::from_tail(bank_base)`), `ScopedObjWriter` for RAII writeback/termination on scope exit, plus `ObjBatch<N>`, dirty-flag `DirtyObjBatch<N>`, power-of-2 frame-throttled `ThrottledObjBatch<N>`, and key-invalidated `CachedObjBatch<Key, N>` for caching HUD/menu sprites in RAM and burst-copying on hit. `render()` enforces captureless lambdas (with state passed as trailing arguments) or `render<fn>()` at compile time so closures never spill locals onto the 68000 stack on hit frames; `render_capturing()` provides an explicit cold-path escape hatch. All batch types support `.draw(Sprite)`, `.draw(...)`, `.write(...)`, `.draw_text(...)`, `.draw_uint(...)`, `.draw_int(...)`, and `.draw_hex(...)`.
- **`cps2::mem::copy_pairs_volatile` and `cps2::mem::copy32`** (`cps2_memops.h`): `copy_pairs_volatile(dst, src, pair_count)` copies `pair_count` 8-byte pairs into volatile OBJ/VRAM memory using a 4x-unrolled `move.l (%s)+, (%d)+` loop; `copy32(dst, src, byte_len)` uses a 32-byte `movem.l` burst path for `>= 128B` transfers (useful for save states) with a 4x-unrolled longword tail.
- **`cps2::ObjEntry` and `cps2::sprite::pack*`** (`cps2_sprite.h`): `constexpr` builders (`pack_w0`, `pack_w1`, `pack_w01`, `pack_w23`, `pack`, `encode_size`, `is_offscreen`) for pre-packing 8-byte hardware sprite descriptors in RAM or ROM, paired with `cps2::sprite::write_packed(dst, objs, count)`.
- **`cps2::sprite::find_tail(obj_base, start_slot, end_slot, fallback_slot)`**: 8x-unrolled `tst.w`/`bmi` scanner to find the `y >= 0x8000` hardware OBJ list terminator in `0x700000`/`0x708000`.
- **`cps2::fmt` (`cps2_fmt.h`)**: Zero-division ASCII integer, percentage (`pct_x10`), and hex formatters (`u16`, `u16_right`, `u32`, `i32`, `pct_x10`, `hex`) shared by `ScrollPlane`, `ObjWriter`, and `cps2_prof.h` with no `divu.w` or `libgcc` soft math.
- **`cps2::math::mulu16` / `muls16` / `udivmod16` / `sdivmod16` / `div_const<D>`** (`cps2_math.h`): Inline 68000 `mulu.w`, `muls.w`, `divu.w`, and `divs.w` wrappers plus compile-time exact 16-bit constant division (`div_const<D>(x)`) using shifts and `mulu.w`, alongside bitmasked `cps2::RingBuf<T, Pow2N>`.
- **Compiler defaults**: `cps2_sdk_core`, `cps2_add_homebrew`, and `cps2_add_patch` enable `-mlra`, `-flto`, `-ffunction-sections`, `-fdata-sections`, `-Wl,--gc-sections`, `-fconserve-stack`, `-Wdouble-promotion`, `-Wfloat-conversion`, and `-Wframe-larger-than=384`.

### 8. NVRAM / 93C46 EEPROM Persistence (`cps2_nvram.h`)

CPS2 boards include a 128-byte (64 x 16-bit word) 93C46 serial EEPROM bit-banged through `0x804040` (`CS`/`CLK`/`DI`) and `0x804020` (`DO`). `cps2_nvram.h` (included by `cps2.h` and usable standalone in patches) provides word/byte/erase primitives and magic + XOR-checksummed struct records (`load_record<T>` / `save_record<T>`):

```cpp
// Homebrew: default BusConfig{} preserves QSound Z80 reset release (0x0808)
struct HighScores { uint32_t top_score; uint8_t initials[4]; };
HighScores hs{};
if (!cps2::nvram::load_record(0, 0x48u, hs)) {
  hs = {10000u, {'C', 'P', 'S', '2'}};
  cps2::nvram::save_record(0, 0x48u, hs);
}

// Commercial ROM patch: pass the base game's 0x804040 shadow/busy RAM addresses
inline constexpr cps2::nvram::BusConfig kGameNvramBus{
    .base_mask = 0x0000u,
    .busy_flag_addr = 0xff8087u,
    .shadow16_addr = 0xff806au,
    .shadow16_mask = 0x7f33u,
    .shadow8_addr = 0xff8088u,
    .shadow8_or = 0x08u,
};
cps2::nvram::save_record(60, 0x56u, my_settings, kGameNvramBus);
```

C17 projects can call `cps2_nvram_read_word`, `cps2_nvram_write_word`, `cps2_nvram_read_bytes`, `cps2_nvram_write_bytes`, `cps2_nvram_load_record`, `cps2_nvram_save_record`, and `cps2_nvram_set_bus` from `cps2_c.h`.

### 9. Two-Step Manual Patch Build Workflow

If you are not using CMake, invoke `cps2_patcher` twice around `m68k-elf-g++`:

1. **Discover caves and emit the linker script and info header** from the base `.zip`:
```bash
./tools/build/cps2_patcher \
  --base-zip vsav.zip \
  --ram-origin 0xff7000 \
  --ram-length 0x400 \
  --out-ld build/patch.ld \
  --out-info-header build/patch_info.h \
  --sprite HUD_LABELS assets/hud.png 16 \
  --header build/patch_assets.h
```
2. **Compile and link your patch ELF** against `build/patch.ld` (`-ffreestanding -nostdlib`, no `crt0.s`), then **apply the ELF and custom PNGs** to produce the patched `.zip`:
```bash
./tools/build/cps2_patcher \
  --base-zip vsav.zip \
  --elf build/mod.elf \
  --sprite HUD_LABELS assets/hud.png 16 \
  --header build/patch_assets.h \
  --out-zip build/vsav_patched.zip
```

## Performance Profiling

The toolchain splits 68000 performance profiling across build time, in-game runtime, and emulator execution (see also [docs/PERFORMANCE.md](docs/PERFORMANCE.md) for optimization rules):

1. **Static ELF Audit (`cps2_packer` and `cps2_patcher`)**: Runs automatically at link/pack time (`--perf-audit` is on by default; disable with `--no-perf-audit` or CMake `NO_PERF_AUDIT`). It inspects the ELF for `libgcc` soft-math helpers (`__udivsi3`, `__mulsi3`, floats), RAM and remaining `PrivateStack` headroom, ROM code size, and per-hook worst-case call-graph stack depth and 68000 cycle estimates (`--perf-report` prints the full breakdown; `--perf-strict` fails the build on warnings).
2. **In-Game Hardware Timer (`cps2_prof.h`)**: Measures frame and zone timings on real CPS2 boards, MiSTer `jtcps2`, and emulators using the CPS-B-21 scanline (`$800150`/`$800152`) and 4-cycle horizontal (`$80014e`) counters with zero `libgcc` math helpers:
   ```cpp
   cps2::prof::Tracker<4> g_prof;
   // Homebrew startup (takes ownership of raster counter 1 + hpos):
   g_prof.init_hw();
   g_prof.set_zone(0, "LOGIC");
   g_prof.set_zone(1, "DRAW");

   // In VBlank or main loop:
   g_prof.frame_begin();
   {
     CPS2_PROF_SCOPE(g_prof, 0);
     update_game();
   }
   {
     CPS2_PROF_SCOPE(g_prof, 1);
     draw_sprites();
   }
   g_prof.frame_end();
   g_prof.draw_scroll1(cps2::Scroll1, cps2::kScr1Left + 1, cps2::kScr1Top + 1, 0);
   ```
   For commercial ROM patches, call `g_prof.init_readonly()` instead of `init_hw()` so game raster counters are left untouched, and draw the overlay with `g_prof.draw_obj(obj, x, y)` (using `BUILTIN_FONT` or a custom tile sheet). You can also bracket an entire frame with `CPS2_PROF_FRAME(g_prof)` instead of manual `frame_begin()` / `frame_end()` calls. Build with `-DCPS2_PROF_ENABLE=0` to compile `Tracker`, `ScopedZone`, `ScopedFrame`, `CPS2_PROF_SCOPE`, and `CPS2_PROF_FRAME` out cleanly with zero RAM cost.
3. **Emulator Profiling and Symbols**: `cps2_add_homebrew()` and `cps2_add_patch()` both emit `<TARGET>.sym` by default (pass `OUT_SYM OFF` to skip). Load that `.sym` file in a compatible emulator debugger or profiler (such as `mbdcps2`) to resolve function and variable names during dynamic cycle profiling.

## CLI Reference

### `cps2_packer` (Homebrew ROMs)

```bash
./tools/build/cps2_packer \
  --prog game.bin \
  --elf game.elf \
  --out-dir dist/ \
  --name hb \
  --header build/assets.h \
  --encrypt \
  --sprite HERO assets/hero.png 16 \
  --png BG assets/bg_tiles.png 16 \
  --sfx LASER assets/laser.wav \
  --bgm THEME assets/theme.wav
```

- `--sprite <PREFIX> <PNG> <TILE_SIZE>`: Packs a sprite sheet into the object graphics region (`$000000`+) and emits `<PREFIX>_FIRST_TILE`, `<PREFIX>_TILE_COUNT`, `<PREFIX>_PALETTE`, and `<PREFIX>_SHEET`.
- `--sprite-block <PREFIX> <PNG> <W_BLOCKS> <H_BLOCKS>`: Packs multi-block sprites (`1..16` x `1..16` 16x16 blocks per hardware entry) aligned on 16-tile boundaries with `0x10`-tile row stride, and emits `<PREFIX>_BLOCKS` (`cps2::SpriteBlockSheet`) for single-entry `batch.draw_block(...)`.
- `--png <PREFIX> <PNG> <TILE_SIZE>`: Packs a tileset into the scroll graphics region (`$400000`+) and emits `<PREFIX>_FIRST_TILE`, `<PREFIX>_TILE_COUNT`, `<PREFIX>_PALETTE`, and `<PREFIX>_SHEET`.
- `--tilemap <PREFIX> <MAP.csv|MAP.tmj|MAP.json> <TILESET_PREFIX> [PAL]`: Imports a Tiled CSV or JSON tilemap (including H/V flip flags) and emits `<PREFIX>_CELLS[]` and `<PREFIX>_MAP` (`cps2::Tilemap`) for `cps2::CameraScroll` / `ScrollPlane::blit_row` and `blit_column`.
- `--sfx <PREFIX> <WAV>`: Packs an uncompressed 8/16-bit PCM `.wav` clip into QSound sample ROM and emits `#define <PREFIX>_ID`.
- `--bgm <PREFIX> <WAV>`: Same as `--sfx`, emitting `#define <PREFIX>_ID` (with bit `0x80` set) so `cps2::sound::play_bgm(<PREFIX>_ID)` loops the track on QSound channel 0 and streams longer songs across consecutive 64 KB QSound banks.
- `--bgm-loop-start <PREFIX> <WAV> <SECONDS>`: Packs a BGM track with a custom loop-in point in seconds (supports single-chunk and multi-bank streaming BGM).
- `--seq <PREFIX> <MOD|JSON>`: Converts a 4/6/8-channel ProTracker `.mod` (extracting instruments into QSound sample ROM) or a declarative `.seq.json` pattern script into Z80 sequencer bytecode packed across Z80 ROM banks `0..3` (`0x1800` directory + `0x10000+`), and emits `#define <PREFIX>_SEQ_ID` for `cps2::sound::play_seq(<PREFIX>_SEQ_ID)`.
- `--z80 <BIN>`: Optional override to pack your own custom Z80 sound driver binary into `<name>.01` (and `<name>.02` if larger than 128 KB) instead of the embedded default driver.
- `--qsound <BIN>`: Copies a pre-built raw 8-bit signed PCM binary directly into `<name>.11` (and `<name>.12` if larger than 2 MB).
- `--encrypt`: Encrypts executable 68000 sections from `--elf` and writes `<name>.key` using the default key (`0x12345678` / `0x9abcdef0`). When invoking `cps2_packer` directly, output is unencrypted unless `--encrypt`, `--key`, or `--key-file` is passed.
- `--key <K0_HEX> <K1_HEX>`: Encrypts using a custom 64-bit key pair (implies `--encrypt`) and writes a matching `<name>.key`.
- `--key-file <PATH>`: Encrypts using an existing 20-byte `.key` file (implies `--encrypt`) and copies it to `<out-dir>/<name>.key`.
- `--init <DIR>` (alias `--init-homebrew <DIR>`): Generates a ready-to-build homebrew project scaffold (`--name <HB>`, `--sdk-dir <DIR>`).
- `--out-sym <PATH>`: Exports linked ELF functions and globals to an `mbdcps2`-compatible `.sym` file (`cps2_add_homebrew()` emits `${TARGET}.sym` by default unless `OUT_SYM OFF` is passed).
- `--out-mra <PATH>`: Generates a MiSTer `jtcps2`-compatible `.mra` description for the packed homebrew ROM set (optional `--mra-zip <ZIP>`, `--mra-name <NAME>`, `--mra-setname <SET>`, and `--mra-meta <JSON>`).
- `--perf-audit` / `--no-perf-audit` / `--perf-report` / `--perf-strict` / `--perf-max-ram-pct <PCT>`: Static ELF performance audit controls (`cps2_add_homebrew()` accepts `NO_PERF_AUDIT`, `PERF_REPORT`, `PERF_STRICT`, and `PERF_MAX_RAM_PCT`).

### `cps2_patcher` (Commercial ROM Patching)

- `--base-zip <ZIP>`: Base commercial CPS2 `.zip` archive (auto-detected via the MAME ROM LUT and decrypted with its embedded `.key` or `--key-file`).
- `--out-zip <ZIP>`: Output path for the patched CPS2 `.zip` archive (requires `--elf`, unless only `--out-mra` is given).
- `--out-mra <PATH>`: Generates a MiSTer-compatible `.mra` ROM patch file containing the binary deltas against the base set (optional `--mra-name <NAME>`, `--mra-setname <SET>`, and `--mra-meta <JSON>`).
- `--out-sym <PATH>`: Exports ELF functions/data and generated hook trampolines to an `mbdcps2`-compatible `.sym` symbol file.
- `--out-ld <PATH>`: Generates a GNU `ld` linker script placing `PATCH_ROM` in the discovered encrypted program code cave and `PATCH_RAM` at `--ram-origin` (also auto-sizes `_cps2_hook_stack_base .. _cps2_hook_stack_top` in remaining `PATCH_RAM` when `PrivateStack` is used).
- `--out-info-header <PATH>`: Emits `#define CPS2_PATCH_GAME_NAME`, `CPS2_PATCH_CAVE_START`, `CPS2_PATCH_CAVE_END`, and (when detected) `CPS2_AUTO_VBLANK_ADDR`.
- `--ram-origin <HEX>` / `--ram-length <HEX>`: Sets `PATCH_RAM` origin and byte length in the generated linker script (defaults to `0x90c000` and `0x004000`; `cps2_patcher --init` scaffolds `0x660000` / `0x004000`).
- `--hook-stack-size <HEX>`: Explicit byte size for the `PrivateStack` hook stack in `PATCH_RAM` (defaults to `0`, which auto-sizes to the remaining `PATCH_RAM` after `.data` + `.bss`).
- `--game <SET_NAME>`: MAME set name override (such as `vsav`) if the `.zip` filename or entries do not match automatically.
- `--scan-cave`: Prints the detected encrypted 68000 code cave range and exits without writing an output `.zip`.
- `--scan-gfx`: Lists all unused contiguous 4bpp GFX caves (`>= 4` 16x16 tiles) and their starting tile indices, then exits.
- `--sprite <PREFIX> <PNG> <TILE_SIZE>`: Packs custom sprite sheets into the largest unused GFX cave (aligning 16-tile-wide `16x16` sheets on 16-tile boundaries) and emits `<PREFIX>_FIRST_TILE`, `<PREFIX>_TILE_COUNT`, `<PREFIX>_PALETTE`, and `<PREFIX>_SHEET` in `--header`.
- `--png <PREFIX> <PNG> <TILE_SIZE>`: Packs custom scroll tilesets into the largest unused cave inside the hardware scroll GFX bank and emits `<PREFIX>_FIRST_TILE`, `<PREFIX>_TILE_COUNT`, `<PREFIX>_PALETTE`, and `<PREFIX>_SHEET` in `--header`.
- `--builtin-font`: Packs a built-in 65-tile `16x16` sprite debug font (ASCII `' '..'_'` plus solid block) into the GFX cave and emits `CPS2_BUILTIN_FONT_FIRST_TILE`, `CPS2_BUILTIN_FONT_TILE_COUNT`, and `CPS2_BUILTIN_FONT_SOLID_TILE` in `--header` (`cps2::ObjWriter::draw_text` / `draw_uint` use it automatically).
- `--init <DIR>` (alias `--init-patch <DIR>`): Generates a ready-to-build ROM patch project scaffold (`--base-zip <ZIP>`, `--name <MOD>`, `--sdk-dir <DIR>`).
- `--perf-audit` / `--no-perf-audit` / `--perf-report` / `--perf-strict`: Static ELF and per-hook stack/cycle audit controls. Override warning thresholds with `--perf-max-hook-bytes <N>`, `--perf-max-ram-pct <PCT>`, or `--perf-min-stack <BYTES>` (`cps2_add_patch()` accepts `NO_PERF_AUDIT`, `PERF_REPORT`, `PERF_STRICT`, `PERF_MAX_HOOK_BYTES`, `PERF_MAX_RAM_PCT`, and `PERF_MIN_STACK`).

### Custom Z80 Audio Drivers

Whenever you pass `--sfx`, `--bgm`, or `--seq`, `cps2_packer` bakes the SDK's built-in 16-channel QSound Z80 driver (`sdk/z80/qsound_driver.s`) into `<name>.01`. Call `cps2::sound::init()` (`cps2_sound_init()` in C) on startup to release the Z80 from reset. You can also supply your own Z80 driver (using `sdk/z80/qsound_driver.s` as a reference and assembling with `python3 sdk/z80/asm_z80.py my_driver.s my_driver.bin` or `vasmz80_oldstyle`), then pass `--z80 my_driver.bin` to `cps2_packer` in your project's `CMakeLists.txt`. If you still use `--sfx` or `--bgm` alongside `--z80`, keep `0x2000..0x47ff` free in your Z80 memory map for `cps2_packer`'s sample descriptor and loop tables, or replace `sdk/z80/qsound_driver.s` directly.

### Sprite Sheet and Tileset Rules

| Rule | Requirement | Why |
| :--- | :--- | :--- |
| Dimensions | Exact multiples of `<TILE_SIZE>` (`8`, `16`, or `32` px) | `cps2_packer` rejects partial edge tiles |
| Multi-Tile Frames | Stack frames vertically (`W*16` x `H*16*frames`) | `cps2_packer` scans row-by-row; vertical strips keep each frame's sub-tiles contiguous (`0..N-1`) for `Sprite` (`w_tiles` x `h_tiles`) and `SpriteAnim::from_sheet` |
| Single-Tile Frames | Horizontal or vertical 16 px strips | Each frame is 1 tile wide, so both directions pack sequentially |
| Transparency | `alpha < 128` = transparent (`0x0f`) | CPS2 hardware reserves color index `15` (`0x0f`) for transparency |
| Color Limit | Max 14 opaque colors per PNG | Index `0` is reserved (`0x0000`) and index `15` is transparent, leaving `1..14` for colors |

- Always pass `16` for `--sprite` tile size. CPS2 object hardware renders all sprites out of `16x16` blocks. Build larger characters (`32x32`, `32x48`, `64x64`, etc.) by setting `w_tiles` and `h_tiles` on `cps2::Sprite` (`Cps2Sprite` in C17), and pad smaller sprites (`8x8` bullets) inside a `16x16` transparent frame.
- Multiple sprite sheets and palettes: Pass `--sprite` once per sprite sheet (for example separate sheets for the player, enemies, and projectiles, or separate sheets when one character has animations of different sizes such as `32x48` walking frames vs. `48x48` punch frames). Load each sheet's palette into one of the 32 object palette slots (`0..31`) via `cps2::palette::load(cps2::PalPage::Obj, slot, <PREFIX>_SHEET)`, and set `Sprite::palette = slot` when drawing.

### Audio and WAV Rules

| Rule | Requirement | Why |
| :--- | :--- | :--- |
| WAV Format | Uncompressed 8-bit or 16-bit PCM `.wav` (mono or stereo) | `cps2_packer` mixes stereo to mono and converts to 8-bit signed PCM |
| Clip Length | `--sfx`: up to 1.36s (`32,736` samples); `--bgm`: up to 42.5s (`32` banks) | Each QSound hardware voice addresses `0x0000..0x7fff` (`s16`) per 64 KB bank; longer `--bgm` tracks are sliced across banks and chained by the Z80 252 Hz timer |
| Max Clips | Up to 511 total `--sfx` and `--bgm` entries per ROM | Z80 sample table (`0x2000..0x3fff` in `<name>.01`) reserves 512 x 16-byte slots (`id = 1..511`), extended loop table at `0x4000..0x47ff` |
| Startup Init | Call `cps2::sound::init()` (`cps2_sound_init()` in C) once at boot | Releases the Z80 co-processor from reset (`0x804040`) so the QSound driver boots |

## Host Tests

Run the host tool unit test suite (encryption, 4bpp planar interleaving, multi-block sprite packing, Tiled CSV/JSON tilemaps, M68k instruction decoder, hook trampoline injection, and static ELF performance auditing):

```bash
ctest --test-dir tools/build --output-on-failure
```

## Contributing

- Keep the C17 shim in sync: Whenever you add or modify public homebrew API types, constants, or functions (`cps2.h`, `cps2_hw.h`, `cps2_input.h`, `cps2_nvram.h`, `cps2_palette.h`, `cps2_prof.h`, `cps2_scroll.h`, `cps2_sprite.h`, `cps2_sound.h`, `cps2_vram.h`), expose matching `extern "C"` wrappers in `sdk/include/cps2_c.h` and implement them in `sdk/src/cps2_c.cpp`.
- Verify all targets: Before submitting changes, run `make -j` and `ctest --test-dir tools/build --output-on-failure` from the repository root and confirm that all seven example `.zip` ROMs and host unit tests build and pass without compiler warnings.

## TODO

- Compile-time / QEMU-m68k runtime tests for `sdk/` inline 68000 asm and C17 wrappers.

# 68000 Performance Guide

The CPS2 main CPU is a 16 MHz Motorola 68000 with a 16-bit external data bus. Writing fast homebrew or commercial ROM patches mostly comes down to avoiding software 32-bit math, minimizing per-frame work, and keeping register pressure low.

## Frame Budget

At 59.637 Hz, one frame is **268,288 cycles** (about 16.77 ms).

- **Homebrew**: OBJ DMA steals roughly 34,000 cycles during VBlank depending on how much work you schedule, leaving about **233,000 cycles** per frame for your game loop.
- **Commercial ROM patches**: The base game already uses most of the frame. Heavy action frames in games like Vampire Savior regularly exceed 85% CPU, leaving little margin before frame drops. Keep your patch hooks under **5% to 8%** of frame time (about 13,000 to 21,000 cycles/frame).

## 68000 Cycle Cost Reference

| Operation | Typical Cost | Notes |
| :--- | :--- | :--- |
| `add.w` / `sub.w` / bitwise (register) | 4 cyc | Baseline ALU work |
| `dbra` loop branch overhead | 10 cyc / iter | Use `uint16_t` loop counters so GCC emits `dbra` |
| `mulu.w` / `muls.w` (`cps2::math::mulu16`, `muls16`) | 54 to 70 cyc | Hardware 16x16 to 32-bit multiply |
| `cps2::math::div_const<D>(uint16_t)` | ~60 cyc | Exact compile-time multiply-shift division (no `divu.w`) |
| `divu.w` / `divs.w` (`udivmod16`, `sdivmod16`) | 140 to 158 cyc | Hardware 32/16 division; avoid inside tight loops |
| `libgcc` 32-bit `/` or `%` (`__udivsi3`, `__divsi3`) | 400 to 800+ cyc | Software loop; fails `--perf-strict` |
| IEEE float/double math (`libgcc`) | 500 to 3000+ cyc | No FPU on 68000; fails `--perf-strict` |
| `ObjBatch` flush (`ObjWriter::write`) | ~42 cyc / sprite | Unrolled `move.l` burst copy into OBJ RAM |
| `cps2::mem::copy32` (`>= 128B`) | ~7 cyc / byte | Uses `movem.l` bursts for bulk RAM copies |
| `CPS2_HOOK` vs `CPS2_HOOK_CTX` | `SR` + 4 regs vs `SR` + 15 regs | Use `CPS2_HOOK` unless you must edit registers |

## Six Rules for Fast CPS2 Code

### 1. Cache HUD and Menu Sprites

Rebuilding sprite geometry and formatting ASCII digits every frame wastes thousands of cycles when text rarely changes. Build sprites into a RAM `ObjBatch` only when dirty or throttled, then burst-copy pre-packed entries into `ObjWriter`.

- `cps2::DirtyObjBatch<N>`: rebuilds when `mark_dirty()` is set.
- `cps2::ThrottledObjBatch<N>`: rebuilds once every `(refresh_mask + 1)` frames (power-of-2 mask).
- `cps2::CachedObjBatch<Key, N>`: rebuilds when `key` changes.

`render()` rejects capturing lambdas (`[&]`, `[=]`) at compile time because GCC must mark captured locals address-taken and materialize a closure struct on the 68000 stack even on clean frames. Pass a captureless lambda with trailing arguments, or use `render<fn>(...)`. Keep `render_capturing()` strictly for cold code.

```cpp
// Bad: formats digits and packs sprites every frame
obj.draw_text(16, 16, "HP:");
obj.draw_uint(48, 16, hp, 0u, 3u);

// Good: rebuilds cold only when value changes, then bursts pre-packed entries
static cps2::CachedObjBatch<uint16_t, 16> s_hp_hud;
s_hp_hud.render(obj, hp,
                [](cps2::ObjBatch<16> &b, uint16_t val) {
                  b.draw_text(16, 16, "HP:");
                  b.draw_uint(48, 16, val, 0u, 3u);
                },
                hp);
```

### 2. Outline Cold Paths with `CPS2_COLD`

Because the SDK enables `-flto`, GCC aggressively inlines helper functions into hot hooks. If a rare branch (opening a menu, saving to EEPROM, initializing state) gets inlined into a per-frame hook, its register pressure spills onto the whole hook's prologue/epilogue even when the branch is never taken.

```cpp
CPS2_COLD void handle_menu_action(uint16_t item) {
  // Large, rare logic stays out of the hot hook's register allocation
}

CPS2_HOOK(game::kTickHook, on_tick) {
  if (menu_open) [[unlikely]] {
    handle_menu_action(selected_item);
  }
}
```

### 3. Keep Hot Math and Formatting 16-Bit

GCC generates `dbra` loops for `uint16_t` counts up to 65,535, whereas `uint32_t` loop counters force 32-bit `subq.l`/`bne`. Use 16-bit math, power-of-2 bitmasks, and SDK formatters on hot paths:

- Division by constants: use `cps2::math::div_const<D>(uint16_t)` or power-of-2 shifts (`>>`).
- Signed/unsigned 16-bit division: use `cps2::math::udivmod16` / `sdivmod16` (returns both quotient and remainder from one `divu.w`/`divs.w`).
- 16x16 multiply: use `cps2::math::mulu16` / `muls16`, or `cps2::fx16` (`Q8.8`) / `cps2::fx32` (`Q16.16`) for fractional math.
- Circular buffers: use `cps2::RingBuf<T, Pow2N>` (`& (Pow2N - 1)` instead of `% capacity`).
- Text formatting: use `cps2::fmt` (`u16`, `u16_right`, `u32`, `i32`, `pct_x10`, `hex`), which converts digits by subtraction without `divu.w` or `libgcc`.

```cpp
// Bad: pulls in __udivsi3 (600+ cycles per call)
uint32_t pct = (cycles * 1000u) / 268288u;
uint32_t next = (idx + 1u) % 60u;

// Good: hardware mulu.w + bitmask
uint16_t pct_x10 = cps2::prof::ticks4_to_pct_x10(t4);
cps2::RingBuf<uint16_t, 64u> history; // bitmask index wrap
```

### 4. Use `RomView` for ROM Tables, `RamView` for Live RAM

`cps2::read*` and `cps2::RamView` issue `volatile` reads so the compiler never caches stale hardware or game RAM state. Do not use `RamView` on immutable ROM lookup tables (frame data, hitbox tables, animation tables), because `volatile` prevents constant folding, CSE, and register caching across reads.

```cpp
// Bad: volatile re-read on every field access
auto move_entry = cps2::RamView(table_addr + id * 16u);

// Good: non-volatile reads allow GCC to cache and hoist invariants
auto move_entry = cps2::RomView(table_addr + cps2::math::mulu16(id, 16u));
```

### 5. Skip Non-Render Ticks and Redundant Hook Init

Many CPS2 games execute gameplay ticks on lag frames, hitstop frames, or frame-skip ticks where the PPU will not consume newly built overlay sprites anyway. Check the base game's render/skip flag early in sprite-building hooks so you do not burn cycles emitting unused OBJ entries.

In multi-hook patches, only the first boot/init hook needs `_cps2_patch_init_once` checking. Pass `cps2::patch::SkipInit` on secondary hot hooks, and prefer `CPS2_HOOK` (saves 4 registers) over `CPS2_HOOK_CTX` (saves 15 registers) whenever you do not need raw CPU register access.

```cpp
CPS2_HOOK(game::kSecondaryHotHook, on_hot_tick,
          cps2::patch::AfterOrig | cps2::patch::SkipInit) {
  if (!is_render_tick()) {
    return;
  }
  draw_overlay();
}
```

### 6. Profile Before Guessing

Use all three layers built into `cps2-sdk`:

1. **Static ELF audit (`cps2_packer` and `cps2_patcher`)**: enabled automatically on every build. Pass `PERF_REPORT` (or `--perf-report`) in CMake for function sizes, call-graph stack depth, and 68000 cycle estimates. Pass `PERF_STRICT` (or `--perf-strict`) in CI to fail builds if `libgcc` soft math (`__udivsi3`, floats) slips in.
2. **In-game hardware profiler (`cps2_prof.h`)**: times frames and code zones using the CPS-B scanline and 4-cycle horizontal counters with minimal overhead (and zero RAM cost when compiled with `-DCPS2_PROF_ENABLE=0`). Use `init_hw()` for homebrew and `init_readonly()` for commercial patches so base-game raster IRQs are untouched.
3. **Emulator cycle profiling (`.sym`)**: `cps2_add_homebrew()` and `cps2_add_patch()` emit `<TARGET>.sym` by default. Load it in a compatible profiler or debugger (such as `mbdcps2`) to measure exact cycle counts per function across real gameplay.

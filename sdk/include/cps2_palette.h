#pragma once
#ifndef CPS2_SDK_PALETTE_H
#define CPS2_SDK_PALETTE_H

#include "cps2_hw.h"
#include "cps2_math.h"
#include <stdint.h>

namespace cps2 {

struct TileSheet {
  uint32_t first_tile;
  uint32_t tile_count;
  const uint16_t *palette;

  constexpr uint32_t tile(uint32_t offset = 0) const {
    const uint32_t clamped =
        (tile_count > 0u && offset >= tile_count) ? (tile_count - 1u) : offset;
    return first_tile + clamped;
  }
};

// Descriptor for hardware single-entry WxH multi-block sprites (packed with
// 16-tile row stride and 16-tile start alignment via cps2_packer --sprite-block).
struct SpriteBlockSheet {
  uint32_t first_tile;
  uint8_t block_w;
  uint8_t block_h;
  uint16_t frame_count;
  uint32_t frame_stride; // = block_h * 16
  const uint16_t *palette;

  constexpr uint32_t frame_tile(uint16_t frame = 0) const {
    const uint16_t f =
        (frame_count > 0u && frame >= frame_count)
            ? static_cast<uint16_t>(frame_count - 1u)
            : frame;
    if (__builtin_is_constant_evaluated()) {
      return first_tile + static_cast<uint32_t>(f) * frame_stride;
    }
    return first_tile + math::mulu16(f, static_cast<uint16_t>(frame_stride));
  }
};

struct TileCell {
  uint16_t tile;
  uint16_t attr;
};

struct Tilemap {
  uint16_t width;
  uint16_t height;
  const TileCell *cells;
};

enum class PalPage : uint32_t {
  Obj = 0,
  Scroll1 = 1,
  Scroll2 = 2,
  Scroll3 = 3,
};

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b, uint8_t bright = 0x0f) {
  return static_cast<uint16_t>(((bright & 0x0fu) << 12) | ((r & 0x0fu) << 8) |
                               ((g & 0x0fu) << 4) | (b & 0x0fu));
}

constexpr uint16_t rgb8(uint8_t r8, uint8_t g8, uint8_t b8,
                        uint8_t bright = 0x0f) {
  return rgb(static_cast<uint8_t>(r8 >> 4), static_cast<uint8_t>(g8 >> 4),
             static_cast<uint8_t>(b8 >> 4), bright);
}

constexpr uint16_t rgb24(uint32_t hex_rrggbb, uint8_t bright = 0x0f) {
  return rgb8(static_cast<uint8_t>(hex_rrggbb >> 16),
              static_cast<uint8_t>(hex_rrggbb >> 8),
              static_cast<uint8_t>(hex_rrggbb), bright);
}

namespace color {
inline constexpr uint16_t kBlack = rgb(0x00, 0x00, 0x00);
inline constexpr uint16_t kWhite = rgb(0x0f, 0x0f, 0x0f);
inline constexpr uint16_t kRed = rgb(0x0f, 0x00, 0x00);
inline constexpr uint16_t kGreen = rgb(0x00, 0x0f, 0x00);
inline constexpr uint16_t kBlue = rgb(0x00, 0x00, 0x0f);
inline constexpr uint16_t kYellow = rgb(0x0f, 0x0f, 0x00);
inline constexpr uint16_t kCyan = rgb(0x00, 0x0f, 0x0f);
inline constexpr uint16_t kMagenta = rgb(0x0f, 0x00, 0x0f);
inline constexpr uint16_t kGray = rgb(0x08, 0x08, 0x08);
} // namespace color

constexpr uint16_t lerp_color(uint16_t a, uint16_t b, uint8_t t_0_to_15) {
  const uint16_t t = (t_0_to_15 > 15u) ? 15u : t_0_to_15;
  const uint16_t inv = static_cast<uint16_t>(15u - t);
  auto blend4 = [&](uint8_t shift) -> uint16_t {
    const uint16_t ca = static_cast<uint16_t>((a >> shift) & 0x0fu);
    const uint16_t cb = static_cast<uint16_t>((b >> shift) & 0x0fu);
    const uint16_t sum = static_cast<uint16_t>(ca * inv + cb * t);
    const uint16_t res = static_cast<uint16_t>((sum * 0x1112u) >> 16);
    return static_cast<uint16_t>((res & 0x0fu) << shift);
  };
  return static_cast<uint16_t>(blend4(12u) | blend4(8u) | blend4(4u) |
                               blend4(0u));
}

namespace palette {

inline uint8_t &active_bank_storage() {
  static uint8_t bank = 0u;
  return bank;
}

inline uint32_t bank_word_base(uint8_t bank) {
  return (bank & 1u) ? 0x1000u : 0x0000u; // 0x902000 vs 0x900000
}

inline void set_active_bank(uint8_t bank) { active_bank_storage() = bank & 1u; }
inline uint8_t active_bank() { return active_bank_storage(); }

inline void set_backdrop(uint16_t color) { gfx_ram()[0x0bffu] = color; }

inline void set_entry(PalPage page, uint32_t slot, uint32_t entry,
                      uint16_t color) {
  const uint32_t offset = bank_word_base(active_bank()) +
                          ((static_cast<uint32_t>(page) & 3u) * 0x200u) +
                          ((slot & 31u) * 16u) + (entry & 15u);
  gfx_ram()[offset] = color;
}

inline uint16_t get_entry(PalPage page, uint32_t slot, uint32_t entry) {
  const uint32_t offset = bank_word_base(active_bank()) +
                          ((static_cast<uint32_t>(page) & 3u) * 0x200u) +
                          ((slot & 31u) * 16u) + (entry & 15u);
  return gfx_ram()[offset];
}

inline void load(PalPage page, uint32_t slot, const uint16_t *colors16) {
  const uint32_t base = bank_word_base(active_bank()) +
                        ((static_cast<uint32_t>(page) & 3u) * 0x200u) +
                        ((slot & 31u) * 16u);
  volatile uint16_t *dst = &gfx_ram()[base];
  for (uint32_t i = 0; i < 16u; ++i) {
    asm volatile("" : "+r"(dst));
    dst[i] = colors16[i];
  }
}

inline void load(PalPage page, uint32_t slot, const TileSheet &sheet) {
  load(page, slot, sheet.palette);
}

inline void load(PalPage page, uint32_t slot, const SpriteBlockSheet &sheet) {
  load(page, slot, sheet.palette);
}

inline void load_faded(PalPage page, uint32_t slot, const uint16_t *colors16,
                       uint8_t level) {
  const uint32_t base = bank_word_base(active_bank()) +
                        ((static_cast<uint32_t>(page) & 3u) * 0x200u) +
                        ((slot & 31u) * 16u);
  volatile uint16_t *dst = &gfx_ram()[base];
  const uint16_t scale = (level > 15u) ? 15u : level;
  for (uint16_t i = 0; i < 16u; ++i) {
    asm volatile("" : "+r"(dst));
    const uint16_t c = colors16[i];
    const uint16_t prod = static_cast<uint16_t>(((c >> 12) & 0x0fu) * scale);
    // Exact floor(prod / 15) for prod in [0, 225]: (prod * 0x1112) >> 16
    const uint16_t bright =
        static_cast<uint16_t>(math::mulu16(prod, 0x1112u) >> 16);
    dst[i] = static_cast<uint16_t>((bright << 12) | (c & 0x0fffu));
  }
}

inline void load_faded(PalPage page, uint32_t slot, const TileSheet &sheet,
                       uint8_t level) {
  load_faded(page, slot, sheet.palette, level);
}

inline void load_faded(PalPage page, uint32_t slot,
                       const SpriteBlockSheet &sheet, uint8_t level) {
  load_faded(page, slot, sheet.palette, level);
}

// Adjust hardware 4-bit brightness nibble on an existing subpalette in VRAM
// (ideal for fast global fade-to-black without keeping CPU shadow copies).
inline void set_brightness(PalPage page, uint32_t slot, uint8_t level_0_to_15) {
  const uint32_t base = bank_word_base(active_bank()) +
                        ((static_cast<uint32_t>(page) & 3u) * 0x200u) +
                        ((slot & 31u) * 16u);
  volatile uint16_t *dst = &gfx_ram()[base];
  const uint16_t br = static_cast<uint16_t>((level_0_to_15 > 15u ? 15u : level_0_to_15) << 12);
  for (uint16_t i = 0; i < 16u; ++i) {
    asm volatile("" : "+r"(dst));
    dst[i] = static_cast<uint16_t>(br | (dst[i] & 0x0fffu));
  }
}

// Adjust brightness across all 4 visible palette pages (Obj + Scroll1..3).
inline void set_screen_brightness(uint8_t level_0_to_15) {
  const uint32_t base = bank_word_base(active_bank());
  volatile uint16_t *dst = &gfx_ram()[base];
  const uint16_t br = static_cast<uint16_t>((level_0_to_15 > 15u ? 15u : level_0_to_15) << 12);
  for (uint32_t i = 0; i < 4u * 0x200u; ++i) {
    asm volatile("" : "+r"(dst));
    dst[i] = static_cast<uint16_t>(br | (dst[i] & 0x0fffu));
  }
}

// Fade/flash a subpalette from `colors16` toward `target_color` (e.g. white 0xFFFF).
inline void fade_toward(PalPage page, uint32_t slot, const uint16_t *colors16,
                        uint16_t target_color, uint8_t step_0_to_15) {
  const uint32_t base = bank_word_base(active_bank()) +
                        ((static_cast<uint32_t>(page) & 3u) * 0x200u) +
                        ((slot & 31u) * 16u);
  volatile uint16_t *dst = &gfx_ram()[base];
  for (uint16_t i = 0; i < 16u; ++i) {
    asm volatile("" : "+r"(dst));
    dst[i] = lerp_color(colors16[i], target_color, step_0_to_15);
  }
}

inline void commit_bank(uint8_t bank) {
  cpsa().palette_base = (bank & 1u) ? 0x9020u : 0x9000u;
}

inline void commit() { commit_bank(active_bank()); }

} // namespace palette
} // namespace cps2

#endif // CPS2_SDK_PALETTE_H

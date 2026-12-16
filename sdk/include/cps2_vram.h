#pragma once
#ifndef CPS2_SDK_VRAM_H
#define CPS2_SDK_VRAM_H

#include <stdint.h>

namespace cps2 {

enum class LayerMask : uint16_t {
  None = 0,
  Obj = 1u << 0,
  Scroll1 = 1u << 1,
  Scroll2 = 1u << 2,
  Scroll3 = 1u << 3,
  Stars1 = 1u << 4,
  Stars2 = 1u << 5,
  All = Obj | Scroll1 | Scroll2 | Scroll3,
};

constexpr LayerMask operator|(LayerMask a, LayerMask b) {
  return static_cast<LayerMask>(static_cast<uint16_t>(a) |
                                static_cast<uint16_t>(b));
}
constexpr LayerMask operator&(LayerMask a, LayerMask b) {
  return static_cast<LayerMask>(static_cast<uint16_t>(a) &
                                static_cast<uint16_t>(b));
}
constexpr LayerMask operator^(LayerMask a, LayerMask b) {
  return static_cast<LayerMask>(static_cast<uint16_t>(a) ^
                                static_cast<uint16_t>(b));
}
constexpr LayerMask operator~(LayerMask a) {
  return static_cast<LayerMask>(~static_cast<uint16_t>(a));
}
constexpr LayerMask &operator|=(LayerMask &a, LayerMask b) { return a = a | b; }
constexpr LayerMask &operator&=(LayerMask &a, LayerMask b) { return a = a & b; }
constexpr LayerMask &operator^=(LayerMask &a, LayerMask b) { return a = a ^ b; }

enum class LayerId : uint8_t {
  Obj = 0,
  Scroll1 = 1,
  Scroll2 = 2,
  Scroll3 = 3,
};

enum class TileFlip : uint16_t {
  None = 0,
  X = 1u << 5,
  Y = 1u << 6,
  XY = X | Y,
};

constexpr TileFlip operator|(TileFlip a, TileFlip b) {
  return static_cast<TileFlip>(static_cast<uint16_t>(a) |
                               static_cast<uint16_t>(b));
}
constexpr TileFlip operator&(TileFlip a, TileFlip b) {
  return static_cast<TileFlip>(static_cast<uint16_t>(a) &
                               static_cast<uint16_t>(b));
}
constexpr TileFlip operator^(TileFlip a, TileFlip b) {
  return static_cast<TileFlip>(static_cast<uint16_t>(a) ^
                               static_cast<uint16_t>(b));
}
constexpr TileFlip operator~(TileFlip a) {
  return static_cast<TileFlip>(~static_cast<uint16_t>(a));
}
constexpr TileFlip &operator|=(TileFlip &a, TileFlip b) { return a = a | b; }
constexpr TileFlip &operator&=(TileFlip &a, TileFlip b) { return a = a & b; }
constexpr TileFlip &operator^=(TileFlip &a, TileFlip b) { return a = a ^ b; }

namespace vram {

inline constexpr uint16_t kLayerEnableMask = 0x003fu;
inline constexpr uint16_t kScrollAllMask =
    static_cast<uint16_t>(LayerMask::Scroll1 | LayerMask::Scroll2 |
                          LayerMask::Scroll3);

// Compose CPS-B layer_ctrl ($800166) value from 4 priority slots and enables.
constexpr uint16_t layer_ctrl_word(LayerId back_l0, LayerId mid_l1,
                                   LayerId front_l2, LayerId top_l3,
                                   LayerMask enable) {
  return static_cast<uint16_t>(((static_cast<uint16_t>(back_l0) & 3u) << 6) |
                               ((static_cast<uint16_t>(mid_l1) & 3u) << 8) |
                               ((static_cast<uint16_t>(front_l2) & 3u) << 10) |
                               ((static_cast<uint16_t>(top_l3) & 3u) << 12) |
                               (static_cast<uint16_t>(enable) &
                                kLayerEnableMask));
}

// Pack a 32-bit CPS2 Scroll tilemap entry: high word = tile, low word = attr.
constexpr uint32_t tile_entry(uint16_t tile, uint8_t palette = 0u,
                              TileFlip flip = TileFlip::None,
                              uint8_t group = 0u) {
  const uint16_t attr = static_cast<uint16_t>(
      (static_cast<uint16_t>(palette) & 0x1fu) | static_cast<uint16_t>(flip) |
      ((static_cast<uint16_t>(group) & 0x03u) << 7));
  return (static_cast<uint32_t>(tile) << 16) | attr;
}

// Hardware-banked 64x64 Scroll 1 (8x8) nametable byte offsets and addresses.
constexpr uint32_t scroll1_row_offset(uint16_t row) {
  return ((static_cast<uint32_t>(row) & 0x20u) << 8) |
         ((static_cast<uint32_t>(row) & 0x1fu) << 2);
}

constexpr uint32_t scroll1_col_offset(uint16_t col) {
  return (static_cast<uint32_t>(col) & 0x3fu) << 7;
}

constexpr uint32_t scroll1_offset(uint16_t col, uint16_t row) {
  return scroll1_row_offset(row) | scroll1_col_offset(col);
}

constexpr uint32_t scroll1_row_base(uint32_t vram_base, uint16_t row) {
  return vram_base + scroll1_row_offset(row);
}

constexpr uint32_t scroll1_addr(uint32_t vram_base, uint16_t col,
                                uint16_t row) {
  return vram_base + scroll1_offset(col, row);
}

// Hardware-banked 64x64 Scroll 2 (16x16) nametable byte offsets and addresses.
constexpr uint32_t scroll2_row_offset(uint16_t row) {
  return ((static_cast<uint32_t>(row) & 0x30u) << 8) |
         ((static_cast<uint32_t>(row) & 0x0fu) << 2);
}

constexpr uint32_t scroll2_col_offset(uint16_t col) {
  return (static_cast<uint32_t>(col) & 0x3fu) << 6;
}

constexpr uint32_t scroll2_offset(uint16_t col, uint16_t row) {
  return scroll2_row_offset(row) | scroll2_col_offset(col);
}

constexpr uint32_t scroll2_row_base(uint32_t vram_base, uint16_t row) {
  return vram_base + scroll2_row_offset(row);
}

constexpr uint32_t scroll2_addr(uint32_t vram_base, uint16_t col,
                                uint16_t row) {
  return vram_base + scroll2_offset(col, row);
}

// Hardware-banked 64x64 Scroll 3 (32x32) nametable byte offsets and addresses.
constexpr uint32_t scroll3_row_offset(uint16_t row) {
  return ((static_cast<uint32_t>(row) & 0x38u) << 8) |
         ((static_cast<uint32_t>(row) & 0x07u) << 2);
}

constexpr uint32_t scroll3_col_offset(uint16_t col) {
  return (static_cast<uint32_t>(col) & 0x3fu) << 5;
}

constexpr uint32_t scroll3_offset(uint16_t col, uint16_t row) {
  return scroll3_row_offset(row) | scroll3_col_offset(col);
}

constexpr uint32_t scroll3_row_base(uint32_t vram_base, uint16_t row) {
  return vram_base + scroll3_row_offset(row);
}

constexpr uint32_t scroll3_addr(uint32_t vram_base, uint16_t col,
                                uint16_t row) {
  return vram_base + scroll3_offset(col, row);
}

} // namespace vram
} // namespace cps2

#endif // CPS2_SDK_VRAM_H

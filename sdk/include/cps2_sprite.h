#pragma once
#ifndef CPS2_SDK_SPRITE_H
#define CPS2_SDK_SPRITE_H

#include "cps2_fmt.h"
#include "cps2_hw.h"
#include "cps2_math.h"
#include "cps2_memops.h"
#include "cps2_palette.h"

#include <stdint.h>

namespace cps2 {

inline constexpr uint32_t kMaxSprites = 1024u;

struct ObjEntry {
  uint32_t w01;
  uint32_t w23;
};
static_assert(sizeof(ObjEntry) == 8u);

enum class SpriteFlip : uint16_t {
  None = 0,
  X = 1u << 5,
  Y = 1u << 6,
  XY = X | Y,
};

enum class ObjBuffer : uint8_t {
  Front = 0, // $700000 active display bank
  Back = 1,  // $708000 off-screen back bank (commit with sprite::swap_banks())
};

struct Sprite {
  int16_t x = 0;
  int16_t y = 0;
  uint32_t tile = 0;
  uint8_t palette = 0;
  uint8_t priority = 7;
  uint8_t w_tiles = 1;
  uint8_t h_tiles = 1;
  SpriteFlip flip = SpriteFlip::None;
  bool use_offset = false;
};

struct SpriteAnim {
  uint32_t base_tile = 0;
  uint16_t frame_count = 1;
  uint16_t tiles_per_frame = 1;
  uint8_t ticks_per_frame = 6;
  bool loop = true;

  uint16_t frame = 0;
  uint8_t timer = 0;
  bool finished = false;

  static constexpr SpriteAnim from_sheet(const TileSheet &sheet,
                                         uint8_t ticks_per_frame = 6,
                                         bool loop = true,
                                         uint32_t tile_offset = 0) {
    return SpriteAnim{
        .base_tile = sheet.first_tile + tile_offset,
        .frame_count = static_cast<uint16_t>(
            sheet.tile_count > tile_offset ? sheet.tile_count - tile_offset
                                           : 1u),
        .tiles_per_frame = 1,
        .ticks_per_frame = ticks_per_frame,
        .loop = loop,
    };
  }

  static constexpr SpriteAnim
  from_sheet(const TileSheet &sheet, uint16_t frame_count, uint8_t w_tiles,
             uint8_t h_tiles, uint8_t ticks_per_frame = 6, bool loop = true,
             uint32_t tile_offset = 0) {
    return SpriteAnim{
        .base_tile = sheet.first_tile + tile_offset,
        .frame_count = frame_count,
        .tiles_per_frame = static_cast<uint16_t>(
            static_cast<uint16_t>(w_tiles) * static_cast<uint16_t>(h_tiles)),
        .ticks_per_frame = ticks_per_frame,
        .loop = loop,
    };
  }

  void reset() {
    frame = 0;
    timer = 0;
    finished = false;
  }

  void tick() {
    if (finished || frame_count <= 1 || ticks_per_frame == 0) {
      return;
    }
    if (++timer >= ticks_per_frame) {
      timer = 0;
      if (frame + 1 < frame_count) {
        ++frame;
      } else if (loop) {
        frame = 0;
      } else {
        finished = true;
      }
    }
  }

  constexpr uint32_t current_tile() const {
    if (__builtin_is_constant_evaluated()) {
      return base_tile + static_cast<uint32_t>(frame) * tiles_per_frame;
    }
    return base_tile + math::mulu16(frame, tiles_per_frame);
  }
};

constexpr SpriteFlip operator|(SpriteFlip a, SpriteFlip b) {
  return static_cast<SpriteFlip>(static_cast<uint16_t>(a) |
                                 static_cast<uint16_t>(b));
}
constexpr SpriteFlip operator&(SpriteFlip a, SpriteFlip b) {
  return static_cast<SpriteFlip>(static_cast<uint16_t>(a) &
                                 static_cast<uint16_t>(b));
}
constexpr SpriteFlip operator^(SpriteFlip a, SpriteFlip b) {
  return static_cast<SpriteFlip>(static_cast<uint16_t>(a) ^
                                 static_cast<uint16_t>(b));
}
constexpr SpriteFlip operator~(SpriteFlip a) {
  return static_cast<SpriteFlip>(~static_cast<uint16_t>(a));
}
constexpr SpriteFlip &operator|=(SpriteFlip &a, SpriteFlip b) {
  return a = a | b;
}
constexpr SpriteFlip &operator&=(SpriteFlip &a, SpriteFlip b) {
  return a = a & b;
}
constexpr SpriteFlip &operator^=(SpriteFlip &a, SpriteFlip b) {
  return a = a ^ b;
}

inline constexpr uint8_t kInheritPalette = 0xffu;

struct MetaSpritePiece {
  int8_t ox = 0;
  int8_t oy = 0;
  uint32_t tile = 0u;
  uint8_t w_blocks = 1u;
  uint8_t h_blocks = 1u;
  uint8_t palette = kInheritPalette;
  SpriteFlip flip = SpriteFlip::None;
};

struct MetaSprite {
  const MetaSpritePiece *pieces = nullptr;
  uint8_t count = 0u;
};

struct AnimFrame {
  const MetaSprite *sprite = nullptr;
  uint8_t duration = 1u;
};

/// Variable-duration MetaSprite animation track.
struct AnimTrack {
  const AnimFrame *frames = nullptr;
  uint16_t frame_count = 0u;
  bool loop = true;
  uint16_t index = 0u;
  uint8_t timer = 0u;
  bool finished = false;

  void play(const AnimFrame *seq, uint16_t count, bool do_loop = true,
            bool force_restart = false) {
    if (!force_restart && frames == seq && frame_count == count &&
        loop == do_loop) {
      return;
    }
    frames = seq;
    frame_count = count;
    loop = do_loop;
    reset();
  }

  void reset() {
    index = 0u;
    timer = 0u;
    finished = (frames == nullptr || frame_count == 0u);
  }

  void tick() {
    if (finished || frames == nullptr || frame_count == 0u) {
      return;
    }
    const uint8_t dur = frames[index].duration;
    if (dur == 0u) {
      return;
    }
    if (++timer >= dur) {
      timer = 0u;
      if (index + 1u < frame_count) {
        ++index;
      } else if (loop) {
        index = 0u;
      } else {
        finished = true;
      }
    }
  }

  const MetaSprite *current_sprite() const {
    if (frames == nullptr || index >= frame_count) {
      return nullptr;
    }
    return frames[index].sprite;
  }
};

namespace sprite {

[[gnu::always_inline]] inline constexpr uint16_t
encode_size(uint8_t width_blocks, uint8_t height_blocks) {
  const uint16_t w = static_cast<uint16_t>((width_blocks - 1u) & 0x0fu);
  const uint16_t h = static_cast<uint16_t>((height_blocks - 1u) & 0x0fu);
  return static_cast<uint16_t>((w << 8) | (h << 12));
}

[[gnu::always_inline]] inline constexpr uint16_t
pack_w0(int16_t x, uint8_t priority = 7u, int16_t x_bias = 0) {
  return static_cast<uint16_t>(
      ((static_cast<uint16_t>(x + x_bias)) & 0x03ffu) |
      ((static_cast<uint16_t>(priority & 0x07u)) << 13));
}

[[gnu::always_inline]] inline constexpr uint16_t
pack_w1(int16_t y, uint32_t tile, int16_t y_bias = 0) {
  return static_cast<uint16_t>(
      ((static_cast<uint16_t>(y + y_bias)) & 0x03ffu) |
      (static_cast<uint16_t>(((tile >> 16) & 0x03u) << 13)));
}

[[gnu::always_inline]] inline constexpr uint32_t
pack_w01(int16_t x, int16_t y, uint32_t tile, uint8_t priority = 7u,
         int16_t x_bias = 0, int16_t y_bias = 0) {
  return (static_cast<uint32_t>(pack_w0(x, priority, x_bias)) << 16) |
         pack_w1(y, tile, y_bias);
}

[[gnu::always_inline]] inline constexpr uint32_t
pack_w23(uint32_t tile, uint8_t palette, uint8_t width_blocks = 1u,
         uint8_t height_blocks = 1u, SpriteFlip flip = SpriteFlip::None,
         bool use_offset = false) {
  const uint16_t w2 = static_cast<uint16_t>(tile & 0xffffu);
  const uint16_t w3 = static_cast<uint16_t>(
      (palette & 0x1fu) | (static_cast<uint16_t>(flip) & 0x0060u) |
      (use_offset ? 0x0080u : 0u) |
      encode_size(width_blocks, height_blocks));
  return (static_cast<uint32_t>(w2) << 16) | w3;
}

[[gnu::always_inline]] inline constexpr ObjEntry
pack(int16_t x, int16_t y, uint32_t tile, uint8_t palette,
     uint8_t priority = 7u, uint8_t width_blocks = 1u,
     uint8_t height_blocks = 1u, SpriteFlip flip = SpriteFlip::None,
     int16_t x_bias = 0, int16_t y_bias = 0, bool use_offset = false) {
  return ObjEntry{
      pack_w01(x, y, tile, priority, x_bias, y_bias),
      pack_w23(tile, palette, width_blocks, height_blocks, flip, use_offset),
  };
}

constexpr bool is_offscreen(int16_t x, int16_t y, uint8_t width_blocks,
                            uint8_t height_blocks) {
  const int16_t px_w = static_cast<int16_t>(width_blocks * 16);
  const int16_t px_h = static_cast<int16_t>(height_blocks * 16);
  return (x + px_w <= 0) || (x >= kScreenWidth) || (y + px_h <= 0) ||
         (y >= kScreenHeight);
}

inline volatile uint16_t *buffer_ptr(ObjBuffer buf) {
  return (buf == ObjBuffer::Back) ? obj_ram_back() : obj_ram();
}

inline void set_global_offset(int16_t x, int16_t y) {
  cps2_obj().obj_x_ofs = x;
  cps2_obj().obj_y_ofs = y;
}

inline void swap_banks() {
  reg_obj_bank() = static_cast<uint16_t>((reg_obj_bank() ^ 1u) & 1u);
}

inline void set_ext(uint32_t index, int16_t x, int16_t y, uint32_t tile,
                    uint8_t palette, uint8_t priority, uint8_t width_blocks,
                    uint8_t height_blocks, SpriteFlip flip = SpriteFlip::None,
                    ObjBuffer buf = ObjBuffer::Front, bool use_offset = false) {
  if (index >= kMaxSprites) {
    return;
  }
  volatile uint32_t *entry =
      reinterpret_cast<volatile uint32_t *>(&buffer_ptr(buf)[index * 4u]);
  const ObjEntry obj =
      pack(x, y, tile, palette, priority, width_blocks, height_blocks, flip,
           0, 0, use_offset);
  entry[0] = obj.w01;
  entry[1] = obj.w23;
}

inline void set(uint32_t index, int16_t x, int16_t y, uint32_t tile,
                uint8_t palette, uint8_t priority = 7,
                SpriteFlip flip = SpriteFlip::None,
                ObjBuffer buf = ObjBuffer::Front) {
  set_ext(index, x, y, tile, palette, priority, 1u, 1u, flip, buf, false);
}

inline void hide(uint32_t index, ObjBuffer buf = ObjBuffer::Front) {
  if (index >= kMaxSprites) {
    return;
  }
  volatile uint32_t *entry =
      reinterpret_cast<volatile uint32_t *>(&buffer_ptr(buf)[index * 4u]);
  entry[0] = 0x000001f0u;
  entry[1] = 0x00000000u;
}

inline void end(uint32_t count, ObjBuffer buf = ObjBuffer::Front) {
  if (count >= kMaxSprites) {
    return;
  }
  volatile uint32_t *entry =
      reinterpret_cast<volatile uint32_t *>(&buffer_ptr(buf)[count * 4u]);
  entry[0] = 0x00008000u;
  entry[1] = 0x0000ff00u;
}

inline void clear_buffer(ObjBuffer buf) { end(0u, buf); }
inline void clear_all() { end(0u, ObjBuffer::Front); }

/// Copy pre-packed ObjEntry items to a volatile OBJ RAM cursor via 68k burst moves.
[[gnu::always_inline]] inline volatile uint32_t *
write_packed(volatile uint32_t *dst, const ObjEntry *objs, uint16_t count) {
  return mem::copy_pairs_volatile(dst, objs, count);
}

/// Scan CPS2 OBJ RAM from `start_slot` up to `end_slot` for the `y >= 0x8000`
/// hardware list terminator using an 8x-unrolled 68000 `tst.w`/`bmi` loop.
[[gnu::always_inline]] inline uint16_t
find_tail(const volatile uint16_t *obj_base = obj_ram(),
          uint16_t start_slot = 0u,
          uint16_t end_slot = static_cast<uint16_t>(kMaxSprites),
          uint16_t fallback_slot = 512u) {
  if (start_slot >= end_slot) {
    return fallback_slot;
  }
  const uint16_t total = static_cast<uint16_t>(end_slot - start_slot);
  const uint16_t blocks8 = total >> 3;
  const uint8_t *const base_y =
      reinterpret_cast<const uint8_t *>(const_cast<const uint16_t *>(obj_base)) +
      2u;
  const uint8_t *p = base_y + (static_cast<uint32_t>(start_slot) << 3);

  if (blocks8 != 0u) {
    uint16_t cnt = static_cast<uint16_t>(blocks8 - 1u);
    uint32_t found = 0u;
    asm volatile(
        "1:\n\t"
        "tst.w  (%[p])\n\t"
        "bmi.s  2f\n\t"
        "tst.w  8(%[p])\n\t"
        "bmi.s  3f\n\t"
        "tst.w  16(%[p])\n\t"
        "bmi.s  4f\n\t"
        "tst.w  24(%[p])\n\t"
        "bmi.s  5f\n\t"
        "tst.w  32(%[p])\n\t"
        "bmi.s  6f\n\t"
        "tst.w  40(%[p])\n\t"
        "bmi.s  7f\n\t"
        "tst.w  48(%[p])\n\t"
        "bmi.s  8f\n\t"
        "tst.w  56(%[p])\n\t"
        "bmi.s  9f\n\t"
        "lea    64(%[p]), %[p]\n\t"
        "dbra   %[cnt], 1b\n\t"
        "bra.s  10f\n\t"
        "9:\n\taddq.l #8, %[p]\n\t"
        "8:\n\taddq.l #8, %[p]\n\t"
        "7:\n\taddq.l #8, %[p]\n\t"
        "6:\n\taddq.l #8, %[p]\n\t"
        "5:\n\taddq.l #8, %[p]\n\t"
        "4:\n\taddq.l #8, %[p]\n\t"
        "3:\n\taddq.l #8, %[p]\n\t"
        "2:\n\t"
        "moveq  #1, %[found]\n\t"
        "10:\n\t"
        : [p] "+a"(p), [cnt] "+d"(cnt), [found] "+d"(found)
        :
        : "cc", "memory");
    if (found != 0u) {
      return static_cast<uint16_t>(static_cast<uintptr_t>(p - base_y) >> 3);
    }
  }

  const uint16_t tail = total & 7u;
  uint16_t slot = static_cast<uint16_t>(start_slot + (blocks8 << 3));
  for (uint16_t i = 0u; i < tail; ++i, ++slot, p += 8) {
    if (*reinterpret_cast<const volatile int16_t *>(p) < 0) {
      return slot;
    }
  }
  return fallback_slot;
}

/// Map ASCII `' '..'_'` (`'a'..'z'` folded to uppercase) onto the 16x16
/// built-in debug font packed by `cps2_patcher --builtin-font`.
constexpr uint32_t builtin_font_tile(uint32_t first_tile, char ch) {
  uint8_t c = static_cast<uint8_t>(ch);
  if (c >= 'a' && c <= 'z') {
    c = static_cast<uint8_t>(c - ('a' - 'A'));
  }
  if (c < 0x20u || c > 0x5fu) {
    c = '?';
  }
  return first_tile + static_cast<uint32_t>(c - 0x20u);
}

namespace detail {

template <typename Sink>
inline void draw_text_to(Sink &out, int16_t x, int16_t y,
                         uint32_t font_first_tile, const char *str,
                         uint8_t palette, int8_t step_x, uint8_t priority) {
  auto d0 = out.raw_cursor();
  const auto d0_end = out.raw_end();
  if (d0 == nullptr || d0 >= d0_end) {
    return;
  }

  const uint16_t prio_hi = static_cast<uint16_t>((priority & 0x07u) << 13);
  const uint16_t y_base =
      static_cast<uint16_t>(static_cast<uint16_t>(y + out.y_bias()) & 0x03ffu);
  const uint32_t pal_lo = static_cast<uint32_t>(palette & 0x1fu);
  int16_t cx = static_cast<int16_t>(x + out.x_bias());
  const bool same_page =
      ((font_first_tile >> 16) == ((font_first_tile + 63u) >> 16));

  if (same_page) {
    const uint16_t y_lo = static_cast<uint16_t>(
        y_base | static_cast<uint16_t>(((font_first_tile >> 16) & 0x03u) << 13));
    const uint16_t first_tile_lo = static_cast<uint16_t>(font_first_tile);
    for (const char *p = str; *p != '\0';
         ++p, cx = static_cast<int16_t>(cx + step_x)) {
      uint8_t c = static_cast<uint8_t>(*p);
      if (c == ' ') {
        continue;
      }
      if (c >= 'a' && c <= 'z') {
        c = static_cast<uint8_t>(c - ('a' - 'A'));
      }
      if (c < 0x20u || c > 0x5fu) {
        c = '?';
      }
      const uint16_t x_hi = static_cast<uint16_t>(
          prio_hi | (static_cast<uint16_t>(cx) & 0x03ffu));
      const uint16_t tile_lo = static_cast<uint16_t>(first_tile_lo + (c - 0x20u));
      d0[0] = (static_cast<uint32_t>(x_hi) << 16) | y_lo;
      d0[1] = (static_cast<uint32_t>(tile_lo) << 16) | pal_lo;
      d0 += 2;
      if (d0 >= d0_end) {
        break;
      }
    }
  } else {
    for (const char *p = str; *p != '\0';
         ++p, cx = static_cast<int16_t>(cx + step_x)) {
      if (*p == ' ') {
        continue;
      }
      const uint32_t tile = builtin_font_tile(font_first_tile, *p);
      const uint16_t x_hi = static_cast<uint16_t>(
          prio_hi | (static_cast<uint16_t>(cx) & 0x03ffu));
      const uint16_t y_lo = static_cast<uint16_t>(
          y_base | static_cast<uint16_t>(((tile >> 16) & 0x03u) << 13));
      const uint16_t tile_lo = static_cast<uint16_t>(tile);
      d0[0] = (static_cast<uint32_t>(x_hi) << 16) | y_lo;
      d0[1] = (static_cast<uint32_t>(tile_lo) << 16) | pal_lo;
      d0 += 2;
      if (d0 >= d0_end) {
        break;
      }
    }
  }

  out.commit_raw(d0);
}

template <typename Sink>
inline void draw_uint_to(Sink &out, int16_t x, int16_t y,
                         uint32_t font_first_tile, uint32_t val,
                         uint8_t palette, uint8_t min_digits, int8_t step_x,
                         uint8_t priority) {
  char str[12];
  fmt::u32(str, val, min_digits);
  draw_text_to(out, x, y, font_first_tile, str, palette, step_x, priority);
}

template <typename Sink>
inline void draw_int_to(Sink &out, int16_t x, int16_t y,
                        uint32_t font_first_tile, int32_t val, uint8_t palette,
                        bool show_plus, uint8_t min_digits, int8_t step_x,
                        uint8_t priority) {
  char str[13];
  fmt::i32(str, val, show_plus, min_digits);
  draw_text_to(out, x, y, font_first_tile, str, palette, step_x, priority);
}

template <typename Sink>
inline void draw_hex_to(Sink &out, int16_t x, int16_t y,
                        uint32_t font_first_tile, uint32_t val, uint8_t palette,
                        uint8_t digits, int8_t step_x, uint8_t priority) {
  if (digits == 0u) {
    return;
  }
  char str[9];
  fmt::hex(str, val, digits);
  draw_text_to(out, x, y, font_first_tile, str, palette, step_x, priority);
}

template <typename Sink>
inline void draw_sprite_to(Sink &out, const Sprite &spr) {
  const uint8_t w = (spr.w_tiles > 0u) ? spr.w_tiles : 1u;
  const uint8_t h = (spr.h_tiles > 0u) ? spr.h_tiles : 1u;
  if (w == 1u && h == 1u) {
    out.draw(spr.x, spr.y, spr.tile, spr.palette, spr.priority, 1u, 1u,
             spr.flip);
    return;
  }
  const bool hflip = (static_cast<uint16_t>(spr.flip) &
                      static_cast<uint16_t>(SpriteFlip::X)) != 0;
  const bool vflip = (static_cast<uint16_t>(spr.flip) &
                      static_cast<uint16_t>(SpriteFlip::Y)) != 0;
  for (uint8_t ty = 0; ty < h; ++ty) {
    const uint8_t src_y = vflip ? static_cast<uint8_t>(h - 1u - ty) : ty;
    for (uint8_t tx = 0; tx < w; ++tx) {
      const uint8_t src_x = hflip ? static_cast<uint8_t>(w - 1u - tx) : tx;
      const uint32_t tile =
          spr.tile + math::mulu16(src_y, w) + src_x;
      out.draw(static_cast<int16_t>(spr.x + tx * 16),
               static_cast<int16_t>(spr.y + ty * 16), tile, spr.palette,
               spr.priority, 1u, 1u, spr.flip);
    }
  }
}

template <typename Sink>
inline void draw_meta_sprite_to(Sink &out, const MetaSprite &meta, int16_t x,
                                int16_t y, uint8_t palette, uint8_t priority,
                                SpriteFlip flip) {
  if (meta.pieces == nullptr || meta.count == 0u) {
    return;
  }
  const uint8_t base_pal = (palette == kInheritPalette) ? 0u : palette;
  const bool hflip =
      (static_cast<uint16_t>(flip) & static_cast<uint16_t>(SpriteFlip::X)) != 0;
  const bool vflip =
      (static_cast<uint16_t>(flip) & static_cast<uint16_t>(SpriteFlip::Y)) != 0;
  for (uint8_t i = 0u; i < meta.count; ++i) {
    const MetaSpritePiece &p = meta.pieces[i];
    const uint8_t wb = (p.w_blocks > 0u) ? p.w_blocks : 1u;
    const uint8_t hb = (p.h_blocks > 0u) ? p.h_blocks : 1u;
    const int16_t px =
        hflip ? static_cast<int16_t>(x - static_cast<int16_t>(p.ox) -
                                     static_cast<int16_t>(wb) * 16)
              : static_cast<int16_t>(x + static_cast<int16_t>(p.ox));
    const int16_t py =
        vflip ? static_cast<int16_t>(y - static_cast<int16_t>(p.oy) -
                                     static_cast<int16_t>(hb) * 16)
              : static_cast<int16_t>(y + static_cast<int16_t>(p.oy));
    const uint8_t pal = (p.palette != kInheritPalette) ? p.palette : base_pal;
    out.draw_ext(px, py, p.tile, pal, priority, wb, hb, p.flip ^ flip);
  }
}

template <typename T> struct remove_ref {
  using type = T;
};
template <typename T> struct remove_ref<T &> {
  using type = T;
};
template <typename T> struct remove_ref<T &&> {
  using type = T;
};
template <typename T> struct remove_cv {
  using type = T;
};
template <typename T> struct remove_cv<const T> {
  using type = T;
};
template <typename T> struct remove_cv<volatile T> {
  using type = T;
};
template <typename T> struct remove_cv<const volatile T> {
  using type = T;
};
template <typename T>
using remove_cvref_t = typename remove_cv<typename remove_ref<T>::type>::type;

template <bool Cond, typename A, typename B> struct select_type {
  using type = A;
};
template <typename A, typename B> struct select_type<false, A, B> {
  using type = B;
};

template <typename T, typename U = remove_cvref_t<T>>
using cold_arg_t =
    typename select_type<(sizeof(U) <= 4u) && __is_trivially_copyable(U), U,
                         T>::type;

} // namespace detail

} // namespace sprite

/// Pre-packed RAM sprite buffer for cached HUD/menu overlays.
template <uint16_t Capacity> class ObjBatch {
public:
  constexpr ObjBatch(int16_t x_bias = 0, int16_t y_bias = 0)
      : x_bias_(x_bias), y_bias_(y_bias) {}

  void set_bias(int16_t x_bias, int16_t y_bias) {
    x_bias_ = x_bias;
    y_bias_ = y_bias;
  }

  void clear() { count_ = 0u; }

  [[gnu::always_inline]] inline void draw_raw(const ObjEntry &obj) {
    if (count_ < Capacity) {
      entries_[count_++] = obj;
    }
  }

  [[gnu::always_inline]] inline void
  draw(int16_t x, int16_t y, uint32_t tile, uint8_t palette = 0u,
       uint8_t priority = 7u, uint8_t width_blocks = 1u,
       uint8_t height_blocks = 1u, SpriteFlip flip = SpriteFlip::None) {
    if (count_ < Capacity) {
      entries_[count_++] = sprite::pack(x, y, tile, palette, priority,
                                        width_blocks, height_blocks, flip,
                                        x_bias_, y_bias_);
    }
  }

  [[gnu::always_inline]] inline void
  draw_ext(int16_t x, int16_t y, uint32_t tile, uint8_t palette,
           uint8_t priority, uint8_t width_blocks, uint8_t height_blocks,
           SpriteFlip flip = SpriteFlip::None) {
    draw(x, y, tile, palette, priority, width_blocks, height_blocks, flip);
  }

  void draw(const Sprite &spr) { sprite::detail::draw_sprite_to(*this, spr); }

  void draw_meta(const MetaSprite &meta, int16_t x, int16_t y,
                 uint8_t palette = kInheritPalette, uint8_t priority = 7u,
                 SpriteFlip flip = SpriteFlip::None) {
    sprite::detail::draw_meta_sprite_to(*this, meta, x, y, palette, priority,
                                        flip);
  }

  void draw_block(const SpriteBlockSheet &sheet, uint16_t frame, int16_t x,
                  int16_t y, uint8_t palette = 0u, uint8_t priority = 7u,
                  SpriteFlip flip = SpriteFlip::None) {
    draw(x, y, sheet.frame_tile(frame), palette, priority, sheet.block_w,
         sheet.block_h, flip);
  }

  void draw_text_tiles(int16_t x, int16_t y, uint32_t font_first_tile,
                       const char *str, uint8_t palette = 0u, int8_t step_x = 8,
                       uint8_t priority = 7u) {
    sprite::detail::draw_text_to(*this, x, y, font_first_tile, str, palette,
                                 step_x, priority);
  }

  void draw_text(int16_t x, int16_t y, const TileSheet &font, const char *str,
                 uint8_t palette = 0u, int8_t step_x = 8,
                 uint8_t priority = 7u) {
    draw_text_tiles(x, y, font.first_tile, str, palette, step_x, priority);
  }

  void draw_uint_tiles(int16_t x, int16_t y, uint32_t font_first_tile,
                       uint32_t val, uint8_t palette = 0u,
                       uint8_t min_digits = 1u, int8_t step_x = 8,
                       uint8_t priority = 7u) {
    sprite::detail::draw_uint_to(*this, x, y, font_first_tile, val, palette,
                                 min_digits, step_x, priority);
  }

  void draw_uint(int16_t x, int16_t y, const TileSheet &font, uint32_t val,
                 uint8_t palette = 0u, uint8_t min_digits = 1u,
                 int8_t step_x = 8, uint8_t priority = 7u) {
    draw_uint_tiles(x, y, font.first_tile, val, palette, min_digits, step_x,
                    priority);
  }

  void draw_int_tiles(int16_t x, int16_t y, uint32_t font_first_tile,
                      int32_t val, uint8_t palette = 0u, bool show_plus = false,
                      uint8_t min_digits = 1u, int8_t step_x = 8,
                      uint8_t priority = 7u) {
    sprite::detail::draw_int_to(*this, x, y, font_first_tile, val, palette,
                                show_plus, min_digits, step_x, priority);
  }

  void draw_int(int16_t x, int16_t y, const TileSheet &font, int32_t val,
                uint8_t palette = 0u, bool show_plus = false,
                uint8_t min_digits = 1u, int8_t step_x = 8,
                uint8_t priority = 7u) {
    draw_int_tiles(x, y, font.first_tile, val, palette, show_plus, min_digits,
                   step_x, priority);
  }

  void draw_hex_tiles(int16_t x, int16_t y, uint32_t font_first_tile,
                      uint32_t val, uint8_t palette = 0u, uint8_t digits = 4u,
                      int8_t step_x = 8, uint8_t priority = 7u) {
    sprite::detail::draw_hex_to(*this, x, y, font_first_tile, val, palette,
                                digits, step_x, priority);
  }

  void draw_hex(int16_t x, int16_t y, const TileSheet &font, uint32_t val,
                uint8_t palette = 0u, uint8_t digits = 4u, int8_t step_x = 8,
                uint8_t priority = 7u) {
    draw_hex_tiles(x, y, font.first_tile, val, palette, digits, step_x,
                   priority);
  }

#ifdef CPS2_BUILTIN_FONT_FIRST_TILE
  void draw_text(int16_t x, int16_t y, const char *str, uint8_t palette = 0u,
                 int8_t step_x = 8, uint8_t priority = 7u) {
    draw_text_tiles(x, y, CPS2_BUILTIN_FONT_FIRST_TILE, str, palette, step_x,
                    priority);
  }

  void draw_uint(int16_t x, int16_t y, uint32_t val, uint8_t palette = 0u,
                 uint8_t min_digits = 1u, int8_t step_x = 8,
                 uint8_t priority = 7u) {
    draw_uint_tiles(x, y, CPS2_BUILTIN_FONT_FIRST_TILE, val, palette,
                    min_digits, step_x, priority);
  }

  void draw_int(int16_t x, int16_t y, int32_t val, uint8_t palette = 0u,
                bool show_plus = false, uint8_t min_digits = 1u,
                int8_t step_x = 8, uint8_t priority = 7u) {
    draw_int_tiles(x, y, CPS2_BUILTIN_FONT_FIRST_TILE, val, palette, show_plus,
                   min_digits, step_x, priority);
  }

  void draw_hex(int16_t x, int16_t y, uint32_t val, uint8_t palette = 0u,
                uint8_t digits = 4u, int8_t step_x = 8, uint8_t priority = 7u) {
    draw_hex_tiles(x, y, CPS2_BUILTIN_FONT_FIRST_TILE, val, palette, digits,
                   step_x, priority);
  }
#endif

  const ObjEntry *data() const { return entries_; }
  ObjEntry *data() { return entries_; }
  uint16_t size() const { return count_; }
  static constexpr uint16_t capacity() { return Capacity; }
  int16_t x_bias() const { return x_bias_; }
  int16_t y_bias() const { return y_bias_; }
  uint32_t *raw_cursor() { return reinterpret_cast<uint32_t *>(entries_ + count_); }
  uint32_t *raw_end() { return reinterpret_cast<uint32_t *>(entries_ + Capacity); }
  void commit_raw(uint32_t *new_dst) {
    uint32_t *const base = reinterpret_cast<uint32_t *>(entries_);
    if (new_dst <= base) {
      count_ = 0u;
    } else {
      const uint16_t n = static_cast<uint16_t>((new_dst - base) >> 1);
      count_ = (n <= Capacity) ? n : Capacity;
    }
  }

private:
  ObjEntry entries_[Capacity]{};
  uint16_t count_ = 0u;
  int16_t x_bias_ = 0;
  int16_t y_bias_ = 0;
};

/// Bounds-checked cursor for appending overlay sprites directly into CPS2
/// hardware OBJ RAM (`0x700000` / `0x708000`) from a patch hook.
class ObjWriter {
public:
  ObjWriter() = default;

  /// Attach at an existing OBJ RAM cursor inside `bank_base` (e.g. `regs->a[2]`).
  [[nodiscard]] static ObjWriter at(uint32_t cursor_addr,
                                    uint32_t bank_base = 0x700000u,
                                    int16_t x_bias = 0, int16_t y_bias = 0,
                                    uint16_t max_slots = 1023u) {
    ObjWriter w;
    w.x_bias_ = x_bias;
    w.y_bias_ = y_bias;
    const uint32_t bank_limit =
        bank_base + (static_cast<uint32_t>(max_slots) << 3);
    if (cursor_addr >= bank_base && cursor_addr < bank_limit &&
        (cursor_addr & 7u) == 0u) {
      w.dst_ = reinterpret_cast<volatile uint32_t *>(cursor_addr);
      w.end_ = reinterpret_cast<volatile uint32_t *>(bank_limit);
    }
    return w;
  }

  /// Scan `bank_base` for the `y >= 0x8000` terminator and attach there.
  [[nodiscard]] static ObjWriter from_tail(uint32_t bank_base = 0x700000u,
                                           int16_t x_bias = 0,
                                           int16_t y_bias = 0,
                                           uint16_t start_slot = 0u,
                                           uint16_t end_slot = 1023u,
                                           uint16_t fallback_slot = 512u) {
    const uint16_t slot = sprite::find_tail(
        reinterpret_cast<const volatile uint16_t *>(bank_base), start_slot,
        end_slot, fallback_slot);
    return at(bank_base + (static_cast<uint32_t>(slot) << 3), bank_base,
              x_bias, y_bias, end_slot);
  }

  [[nodiscard]] bool valid() const { return dst_ != nullptr; }
  [[nodiscard]] bool has_space() const { return dst_ < end_; }
  [[nodiscard]] uint16_t remaining() const {
    return (dst_ < end_) ? static_cast<uint16_t>((end_ - dst_) >> 1) : 0u;
  }
  volatile uint32_t *raw_cursor() const { return dst_; }
  volatile uint32_t *raw_end() const { return end_; }
  int16_t x_bias() const { return x_bias_; }
  int16_t y_bias() const { return y_bias_; }

  [[nodiscard]] uint32_t cursor(uint32_t fallback = 0u) const {
    return (dst_ != nullptr)
               ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(dst_))
               : fallback;
  }

  [[gnu::always_inline]] inline void commit_raw(volatile uint32_t *new_dst) {
    if (dst_ != nullptr) {
      dst_ = (new_dst <= end_) ? new_dst : end_;
    }
  }

  void set_cursor(volatile uint32_t *new_dst, uint32_t bank_base = 0x700000u,
                  uint16_t max_slots = 1023u) {
    const uint32_t addr =
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(new_dst));
    const uint32_t bank_limit =
        bank_base + (static_cast<uint32_t>(max_slots) << 3);
    end_ = reinterpret_cast<volatile uint32_t *>(bank_limit);
    dst_ = (addr >= bank_base && addr < bank_limit) ? new_dst : end_;
  }

  [[gnu::always_inline]] inline void draw_raw(uint32_t w01, uint32_t w23) {
    if (dst_ < end_) {
      dst_[0] = w01;
      dst_[1] = w23;
      dst_ += 2;
    }
  }

  [[gnu::always_inline]] inline void draw(const ObjEntry &obj) {
    draw_raw(obj.w01, obj.w23);
  }

  [[gnu::always_inline]] inline void
  draw(int16_t x, int16_t y, uint32_t tile, uint8_t palette = 0u,
       uint8_t priority = 7u, uint8_t width_blocks = 1u,
       uint8_t height_blocks = 1u, SpriteFlip flip = SpriteFlip::None) {
    if (dst_ < end_) {
      const ObjEntry obj =
          sprite::pack(x, y, tile, palette, priority, width_blocks,
                       height_blocks, flip, x_bias_, y_bias_);
      dst_[0] = obj.w01;
      dst_[1] = obj.w23;
      dst_ += 2;
    }
  }

  [[gnu::always_inline]] inline void
  draw_ext(int16_t x, int16_t y, uint32_t tile, uint8_t palette,
           uint8_t priority, uint8_t width_blocks, uint8_t height_blocks,
           SpriteFlip flip = SpriteFlip::None) {
    draw(x, y, tile, palette, priority, width_blocks, height_blocks, flip);
  }

  void draw(const Sprite &spr) { sprite::detail::draw_sprite_to(*this, spr); }

  void draw_meta(const MetaSprite &meta, int16_t x, int16_t y,
                 uint8_t palette = kInheritPalette, uint8_t priority = 7u,
                 SpriteFlip flip = SpriteFlip::None) {
    sprite::detail::draw_meta_sprite_to(*this, meta, x, y, palette, priority,
                                        flip);
  }

  void draw_block(const SpriteBlockSheet &sheet, uint16_t frame, int16_t x,
                  int16_t y, uint8_t palette = 0u, uint8_t priority = 7u,
                  SpriteFlip flip = SpriteFlip::None) {
    draw(x, y, sheet.frame_tile(frame), palette, priority, sheet.block_w,
         sheet.block_h, flip);
  }

  void write(const ObjEntry *objs, uint16_t count) {
    const uint16_t rem = remaining();
    const uint16_t n = (count < rem) ? count : rem;
    if (n == 0u) {
      return;
    }
    dst_ = sprite::write_packed(dst_, objs, n);
  }

  template <uint16_t Capacity> void write(const ObjBatch<Capacity> &batch) {
    write(batch.data(), batch.size());
  }

  void draw_text_tiles(int16_t x, int16_t y, uint32_t font_first_tile,
                       const char *str, uint8_t palette = 0u, int8_t step_x = 8,
                       uint8_t priority = 7u) {
    sprite::detail::draw_text_to(*this, x, y, font_first_tile, str, palette,
                                 step_x, priority);
  }

  void draw_text(int16_t x, int16_t y, const TileSheet &font, const char *str,
                 uint8_t palette = 0u, int8_t step_x = 8,
                 uint8_t priority = 7u) {
    draw_text_tiles(x, y, font.first_tile, str, palette, step_x, priority);
  }

  void draw_uint_tiles(int16_t x, int16_t y, uint32_t font_first_tile,
                       uint32_t val, uint8_t palette = 0u,
                       uint8_t min_digits = 1u, int8_t step_x = 8,
                       uint8_t priority = 7u) {
    sprite::detail::draw_uint_to(*this, x, y, font_first_tile, val, palette,
                                 min_digits, step_x, priority);
  }

  void draw_uint(int16_t x, int16_t y, const TileSheet &font, uint32_t val,
                 uint8_t palette = 0u, uint8_t min_digits = 1u,
                 int8_t step_x = 8, uint8_t priority = 7u) {
    draw_uint_tiles(x, y, font.first_tile, val, palette, min_digits, step_x,
                    priority);
  }

  void draw_int_tiles(int16_t x, int16_t y, uint32_t font_first_tile,
                      int32_t val, uint8_t palette = 0u, bool show_plus = false,
                      uint8_t min_digits = 1u, int8_t step_x = 8,
                      uint8_t priority = 7u) {
    sprite::detail::draw_int_to(*this, x, y, font_first_tile, val, palette,
                                show_plus, min_digits, step_x, priority);
  }

  void draw_int(int16_t x, int16_t y, const TileSheet &font, int32_t val,
                uint8_t palette = 0u, bool show_plus = false,
                uint8_t min_digits = 1u, int8_t step_x = 8,
                uint8_t priority = 7u) {
    draw_int_tiles(x, y, font.first_tile, val, palette, show_plus, min_digits,
                   step_x, priority);
  }

  void draw_hex_tiles(int16_t x, int16_t y, uint32_t font_first_tile,
                      uint32_t val, uint8_t palette = 0u, uint8_t digits = 4u,
                      int8_t step_x = 8, uint8_t priority = 7u) {
    sprite::detail::draw_hex_to(*this, x, y, font_first_tile, val, palette,
                                digits, step_x, priority);
  }

  void draw_hex(int16_t x, int16_t y, const TileSheet &font, uint32_t val,
                uint8_t palette = 0u, uint8_t digits = 4u, int8_t step_x = 8,
                uint8_t priority = 7u) {
    draw_hex_tiles(x, y, font.first_tile, val, palette, digits, step_x,
                   priority);
  }

#ifdef CPS2_BUILTIN_FONT_FIRST_TILE
  void draw_text(int16_t x, int16_t y, const char *str, uint8_t palette = 0u,
                 int8_t step_x = 8, uint8_t priority = 7u) {
    draw_text_tiles(x, y, CPS2_BUILTIN_FONT_FIRST_TILE, str, palette, step_x,
                    priority);
  }

  void draw_uint(int16_t x, int16_t y, uint32_t val, uint8_t palette = 0u,
                 uint8_t min_digits = 1u, int8_t step_x = 8,
                 uint8_t priority = 7u) {
    draw_uint_tiles(x, y, CPS2_BUILTIN_FONT_FIRST_TILE, val, palette,
                    min_digits, step_x, priority);
  }

  void draw_int(int16_t x, int16_t y, int32_t val, uint8_t palette = 0u,
                bool show_plus = false, uint8_t min_digits = 1u,
                int8_t step_x = 8, uint8_t priority = 7u) {
    draw_int_tiles(x, y, CPS2_BUILTIN_FONT_FIRST_TILE, val, palette, show_plus,
                   min_digits, step_x, priority);
  }

  void draw_hex(int16_t x, int16_t y, uint32_t val, uint8_t palette = 0u,
                uint8_t digits = 4u, int8_t step_x = 8, uint8_t priority = 7u) {
    draw_hex_tiles(x, y, CPS2_BUILTIN_FONT_FIRST_TILE, val, palette, digits,
                   step_x, priority);
  }
#endif

  void terminate() {
    if (dst_ != nullptr) {
      dst_[0] = 0x00008000u;
      dst_[1] = 0x00000000u;
    }
  }

private:
  volatile uint32_t *dst_ = nullptr;
  volatile uint32_t *end_ = nullptr;
  int16_t x_bias_ = 0;
  int16_t y_bias_ = 0;
};

/// RAII wrapper around ObjWriter that writes back `*cursor_reg` (for `at`)
/// or calls `terminate()` (for `from_tail`) automatically on scope exit.
class ScopedObjWriter : public ObjWriter {
public:
  [[nodiscard]] static ScopedObjWriter at(uint32_t &cursor_reg,
                                          uint32_t bank_base = 0x700000u,
                                          int16_t x_bias = 0,
                                          int16_t y_bias = 0,
                                          uint16_t max_slots = 1023u) {
    ScopedObjWriter out(ObjWriter::at(cursor_reg, bank_base, x_bias, y_bias,
                                      max_slots));
    out.cursor_reg_ = &cursor_reg;
    return out;
  }

  [[nodiscard]] static ScopedObjWriter from_tail(uint32_t bank_base = 0x700000u,
                                                 int16_t x_bias = 0,
                                                 int16_t y_bias = 0,
                                                 uint16_t start_slot = 0u,
                                                 uint16_t end_slot = 1023u,
                                                 uint16_t fallback_slot = 512u) {
    ScopedObjWriter out(ObjWriter::from_tail(bank_base, x_bias, y_bias,
                                             start_slot, end_slot,
                                             fallback_slot));
    out.terminate_on_exit_ = true;
    return out;
  }

  ScopedObjWriter(const ScopedObjWriter &) = delete;
  ScopedObjWriter &operator=(const ScopedObjWriter &) = delete;

  ScopedObjWriter(ScopedObjWriter &&other) noexcept
      : ObjWriter(other), cursor_reg_(other.cursor_reg_),
        terminate_on_exit_(other.terminate_on_exit_) {
    other.cursor_reg_ = nullptr;
    other.terminate_on_exit_ = false;
  }

  ScopedObjWriter &operator=(ScopedObjWriter &&other) noexcept {
    if (this != &other) {
      commit();
      static_cast<ObjWriter &>(*this) = other;
      cursor_reg_ = other.cursor_reg_;
      terminate_on_exit_ = other.terminate_on_exit_;
      other.cursor_reg_ = nullptr;
      other.terminate_on_exit_ = false;
    }
    return *this;
  }

  void commit() {
    if (cursor_reg_ != nullptr) {
      *cursor_reg_ = cursor(*cursor_reg_);
      cursor_reg_ = nullptr;
    } else if (terminate_on_exit_) {
      if (valid()) {
        terminate();
      }
      terminate_on_exit_ = false;
    }
  }

  ~ScopedObjWriter() { commit(); }

private:
  explicit ScopedObjWriter(const ObjWriter &base) : ObjWriter(base) {}

  uint32_t *cursor_reg_ = nullptr;
  bool terminate_on_exit_ = false;
};

/// Key-invalidated cached ObjBatch that rebuilds cold on key miss and burst-copies
/// pre-packed sprites into ObjWriter every frame on hit.
template <typename Key, uint16_t Capacity> class CachedObjBatch {
public:
  constexpr CachedObjBatch() = default;

  void invalidate() { valid_ = false; }
  bool valid() const { return valid_; }
  uint16_t size() const { return batch_.size(); }
  static constexpr uint16_t capacity() { return Capacity; }
  ObjBatch<Capacity> &batch() { return batch_; }
  const ObjBatch<Capacity> &batch() const { return batch_; }

  template <void (*Rebuild)(ObjBatch<Capacity> &)>
  [[gnu::always_inline]] inline void render(ObjWriter &out, const Key &key) {
    if (!valid_ || !(key_ == key)) [[unlikely]] {
      rebuild_fn_cold<Rebuild>(out.x_bias(), out.y_bias(), key);
    }
    out.write(batch_);
  }

  template <typename Fn, typename... Args>
  [[gnu::always_inline]] inline void render(ObjWriter &out, const Key &key,
                                            Fn &&, Args &&...args) {
    using F = sprite::detail::remove_cvref_t<Fn>;
    static_assert(
        __is_empty(F),
        "CachedObjBatch::render() requires a captureless lambda (pass state "
        "as trailing args) or render<fn>(). Capturing lambdas spill locals "
        "onto the 68000 stack even on cache hits; use render_capturing() only "
        "on cold paths.");
    if (!valid_ || !(key_ == key)) [[unlikely]] {
      rebuild_stateless_cold<F, sprite::detail::cold_arg_t<Args>...>(
          out.x_bias(), out.y_bias(), key, static_cast<Args &&>(args)...);
    }
    out.write(batch_);
  }

  /// Explicit escape hatch for cold paths that need a capturing lambda.
  /// Avoid on hot per-frame paths: GCC builds the closure on the 68000 stack
  /// even when the cache hits.
  template <typename Fn>
  [[gnu::always_inline]] inline void
  render_capturing(ObjWriter &out, const Key &key, Fn &&rebuild) {
    if (!valid_ || !(key_ == key)) [[unlikely]] {
      rebuild_capturing_cold(out.x_bias(), out.y_bias(), key,
                             static_cast<Fn &&>(rebuild));
    }
    out.write(batch_);
  }

private:
  template <void (*Rebuild)(ObjBatch<Capacity> &)>
  [[gnu::noinline, gnu::cold]] void
  rebuild_fn_cold(int16_t x_bias, int16_t y_bias, const Key &key) {
    batch_.set_bias(x_bias, y_bias);
    batch_.clear();
    Rebuild(batch_);
    key_ = key;
    valid_ = true;
  }

  template <typename Fn, typename... ColdArgs>
  [[gnu::noinline, gnu::cold]] void
  rebuild_stateless_cold(int16_t x_bias, int16_t y_bias, const Key &key,
                         ColdArgs... args) {
    batch_.set_bias(x_bias, y_bias);
    batch_.clear();
    Fn{}(batch_, static_cast<ColdArgs &&>(args)...);
    key_ = key;
    valid_ = true;
  }

  template <typename Fn>
  [[gnu::noinline, gnu::cold]] void
  rebuild_capturing_cold(int16_t x_bias, int16_t y_bias, const Key &key,
                         Fn &&rebuild) {
    batch_.set_bias(x_bias, y_bias);
    batch_.clear();
    rebuild(batch_);
    key_ = key;
    valid_ = true;
  }

  ObjBatch<Capacity> batch_{};
  Key key_{};
  bool valid_ = false;
};

/// Dirty-flag cached ObjBatch that rebuilds cold only when marked dirty and
/// burst-copies cached sprites into ObjWriter on clean frames.
template <uint16_t Capacity> class DirtyObjBatch {
public:
  constexpr DirtyObjBatch() = default;
  constexpr DirtyObjBatch(int16_t x_bias, int16_t y_bias)
      : batch_(x_bias, y_bias) {}

  void mark_dirty() { clean_ = false; }
  void invalidate() { clean_ = false; }
  bool dirty() const { return !clean_; }
  uint16_t size() const { return batch_.size(); }
  static constexpr uint16_t capacity() { return Capacity; }
  ObjBatch<Capacity> &batch() { return batch_; }
  const ObjBatch<Capacity> &batch() const { return batch_; }

  template <void (*Rebuild)(ObjBatch<Capacity> &)>
  [[gnu::always_inline]] inline void render(ObjWriter &out) {
    if (!clean_) [[unlikely]] {
      rebuild_fn_cold<Rebuild>(out.x_bias(), out.y_bias());
    }
    out.write(batch_);
  }

  template <typename Fn, typename... Args>
  [[gnu::always_inline]] inline void render(ObjWriter &out, Fn &&,
                                            Args &&...args) {
    using F = sprite::detail::remove_cvref_t<Fn>;
    static_assert(
        __is_empty(F),
        "DirtyObjBatch::render() requires a captureless lambda (pass state as "
        "trailing args) or render<fn>(). Capturing lambdas spill locals onto "
        "the 68000 stack even on clean frames; use render_capturing() only on "
        "cold paths.");
    if (!clean_) [[unlikely]] {
      rebuild_stateless_cold<F, sprite::detail::cold_arg_t<Args>...>(
          out.x_bias(), out.y_bias(), static_cast<Args &&>(args)...);
    }
    out.write(batch_);
  }

  /// Explicit escape hatch for cold paths that need a capturing lambda.
  /// Avoid on hot per-frame paths: GCC builds the closure on the 68000 stack
  /// even on clean frames.
  template <typename Fn>
  [[gnu::always_inline]] inline void render_capturing(ObjWriter &out,
                                                      Fn &&rebuild) {
    if (!clean_) [[unlikely]] {
      rebuild_capturing_cold(out.x_bias(), out.y_bias(),
                             static_cast<Fn &&>(rebuild));
    }
    out.write(batch_);
  }

private:
  template <void (*Rebuild)(ObjBatch<Capacity> &)>
  [[gnu::noinline, gnu::cold]] void rebuild_fn_cold(int16_t x_bias,
                                                    int16_t y_bias) {
    batch_.set_bias(x_bias, y_bias);
    batch_.clear();
    Rebuild(batch_);
    clean_ = true;
  }

  template <typename Fn, typename... ColdArgs>
  [[gnu::noinline, gnu::cold]] void
  rebuild_stateless_cold(int16_t x_bias, int16_t y_bias, ColdArgs... args) {
    batch_.set_bias(x_bias, y_bias);
    batch_.clear();
    Fn{}(batch_, static_cast<ColdArgs &&>(args)...);
    clean_ = true;
  }

  template <typename Fn>
  [[gnu::noinline, gnu::cold]] void
  rebuild_capturing_cold(int16_t x_bias, int16_t y_bias, Fn &&rebuild) {
    batch_.set_bias(x_bias, y_bias);
    batch_.clear();
    rebuild(batch_);
    clean_ = true;
  }

  ObjBatch<Capacity> batch_{};
  bool clean_ = false;
};

/// Refresh-throttled ObjBatch that rebuilds once every `(refresh_mask + 1)`
/// frames (power-of-2 mask) and burst-copies cached sprites on all other frames.
template <uint16_t Capacity> class ThrottledObjBatch {
public:
  constexpr ThrottledObjBatch() = default;
  constexpr ThrottledObjBatch(int16_t x_bias, int16_t y_bias)
      : batch_(x_bias, y_bias) {}

  void invalidate() { valid_ = false; }
  bool valid() const { return valid_; }
  uint16_t size() const { return batch_.size(); }
  static constexpr uint16_t capacity() { return Capacity; }
  ObjBatch<Capacity> &batch() { return batch_; }
  const ObjBatch<Capacity> &batch() const { return batch_; }

  template <void (*Rebuild)(ObjBatch<Capacity> &)>
  [[gnu::always_inline]] inline void render(ObjWriter &out, uint32_t frame,
                                            uint8_t refresh_mask) {
    if (!valid_ || ((frame & refresh_mask) == 0u)) [[unlikely]] {
      rebuild_fn_cold<Rebuild>(out.x_bias(), out.y_bias());
    }
    out.write(batch_);
  }

  template <typename Fn, typename... Args>
  [[gnu::always_inline]] inline void render(ObjWriter &out, uint32_t frame,
                                            uint8_t refresh_mask, Fn &&,
                                            Args &&...args) {
    using F = sprite::detail::remove_cvref_t<Fn>;
    static_assert(
        __is_empty(F),
        "ThrottledObjBatch::render() requires a captureless lambda (pass state "
        "as trailing args) or render<fn>(). Capturing lambdas spill locals "
        "onto the 68000 stack even on non-refresh frames; use "
        "render_capturing() only on cold paths.");
    if (!valid_ || ((frame & refresh_mask) == 0u)) [[unlikely]] {
      rebuild_stateless_cold<F, sprite::detail::cold_arg_t<Args>...>(
          out.x_bias(), out.y_bias(), static_cast<Args &&>(args)...);
    }
    out.write(batch_);
  }

  /// Explicit escape hatch for cold paths that need a capturing lambda.
  /// Avoid on hot per-frame paths: GCC builds the closure on the 68000 stack
  /// even on non-refresh frames.
  template <typename Fn>
  [[gnu::always_inline]] inline void
  render_capturing(ObjWriter &out, uint32_t frame, uint8_t refresh_mask,
                   Fn &&rebuild) {
    if (!valid_ || ((frame & refresh_mask) == 0u)) [[unlikely]] {
      rebuild_capturing_cold(out.x_bias(), out.y_bias(),
                             static_cast<Fn &&>(rebuild));
    }
    out.write(batch_);
  }

private:
  template <void (*Rebuild)(ObjBatch<Capacity> &)>
  [[gnu::noinline, gnu::cold]] void rebuild_fn_cold(int16_t x_bias,
                                                    int16_t y_bias) {
    batch_.set_bias(x_bias, y_bias);
    batch_.clear();
    Rebuild(batch_);
    valid_ = true;
  }

  template <typename Fn, typename... ColdArgs>
  [[gnu::noinline, gnu::cold]] void
  rebuild_stateless_cold(int16_t x_bias, int16_t y_bias, ColdArgs... args) {
    batch_.set_bias(x_bias, y_bias);
    batch_.clear();
    Fn{}(batch_, static_cast<ColdArgs &&>(args)...);
    valid_ = true;
  }

  template <typename Fn>
  [[gnu::noinline, gnu::cold]] void
  rebuild_capturing_cold(int16_t x_bias, int16_t y_bias, Fn &&rebuild) {
    batch_.set_bias(x_bias, y_bias);
    batch_.clear();
    rebuild(batch_);
    valid_ = true;
  }

  ObjBatch<Capacity> batch_{};
  bool valid_ = false;
};

class SpriteBatch {
public:
  explicit SpriteBatch(ObjBuffer buf = ObjBuffer::Front) : buf_(buf) {}

  SpriteBatch(const SpriteBatch &) = delete;
  SpriteBatch &operator=(const SpriteBatch &) = delete;

  void begin(ObjBuffer buf = ObjBuffer::Front) {
    buf_ = buf;
    count_ = 0u;
    ended_ = false;
  }

  ObjBuffer buffer() const { return buf_; }

  void draw_ext(int16_t x, int16_t y, uint32_t tile, uint8_t palette,
                uint8_t priority, uint8_t width_blocks, uint8_t height_blocks,
                SpriteFlip flip = SpriteFlip::None, bool use_offset = false) {
    if (count_ >= kMaxSprites ||
        (!use_offset &&
         sprite::is_offscreen(x, y, width_blocks, height_blocks))) {
      return;
    }
    sprite::set_ext(count_++, x, y, tile, palette, priority, width_blocks,
                    height_blocks, flip, buf_, use_offset);
  }

  void draw(int16_t x, int16_t y, uint32_t tile, uint8_t palette = 0,
            uint8_t priority = 7, SpriteFlip flip = SpriteFlip::None) {
    draw_ext(x, y, tile, palette, priority, 1u, 1u, flip, false);
  }

  void draw(const Sprite &spr) {
    const uint8_t w = (spr.w_tiles > 0u) ? spr.w_tiles : 1u;
    const uint8_t h = (spr.h_tiles > 0u) ? spr.h_tiles : 1u;
    if (w == 1u && h == 1u) {
      draw_ext(spr.x, spr.y, spr.tile, spr.palette, spr.priority, 1u, 1u,
               spr.flip, spr.use_offset);
    } else {
      draw_meta(spr.x, spr.y, spr.tile, w, h, spr.palette, spr.priority,
                spr.flip, spr.use_offset);
    }
  }

  void draw_block(const SpriteBlockSheet &sheet, uint16_t frame, int16_t x,
                  int16_t y, uint8_t palette = 0u, uint8_t priority = 7u,
                  SpriteFlip flip = SpriteFlip::None, bool use_offset = false) {
    draw_ext(x, y, sheet.frame_tile(frame), palette, priority, sheet.block_w,
             sheet.block_h, flip, use_offset);
  }

  void draw_meta(const MetaSprite &meta, int16_t x, int16_t y,
                 uint8_t palette = kInheritPalette, uint8_t priority = 7u,
                 SpriteFlip flip = SpriteFlip::None) {
    sprite::detail::draw_meta_sprite_to(*this, meta, x, y, palette, priority,
                                        flip);
  }

  void draw_meta(int16_t x, int16_t y, uint32_t first_tile, uint8_t w_tiles,
                 uint8_t h_tiles, uint8_t pal, uint8_t prio = 7,
                 SpriteFlip flip = SpriteFlip::None, bool use_offset = false) {
    const bool hflip = (static_cast<uint16_t>(flip) &
                        static_cast<uint16_t>(SpriteFlip::X)) != 0;
    const bool vflip = (static_cast<uint16_t>(flip) &
                        static_cast<uint16_t>(SpriteFlip::Y)) != 0;

    for (uint8_t ty = 0; ty < h_tiles; ++ty) {
      const uint8_t src_y = vflip ? static_cast<uint8_t>(h_tiles - 1 - ty) : ty;
      for (uint8_t tx = 0; tx < w_tiles; ++tx) {
        const uint8_t src_x =
            hflip ? static_cast<uint8_t>(w_tiles - 1 - tx) : tx;
        const uint32_t tile =
            first_tile + math::mulu16(src_y, w_tiles) + src_x;
        draw_ext(static_cast<int16_t>(x + tx * 16),
                 static_cast<int16_t>(y + ty * 16), tile, pal, prio, 1u, 1u,
                 flip, use_offset);
      }
    }
  }

  void end() {
    if (!ended_) {
      sprite::end(count_, buf_);
      ended_ = true;
    }
  }

  [[nodiscard]] uint32_t count() const { return count_; }

private:
  ObjBuffer buf_ = ObjBuffer::Front;
  uint32_t count_ = 0u;
  bool ended_ = false;
};

class ScopedSpriteBatch : public SpriteBatch {
public:
  explicit ScopedSpriteBatch(ObjBuffer buf = ObjBuffer::Front,
                             bool swap_on_end = false)
      : swap_on_end_(swap_on_end) {
    begin(buf);
  }
  ~ScopedSpriteBatch() {
    end();
    if (swap_on_end_ && buffer() == ObjBuffer::Back) {
      sprite::swap_banks();
    }
  }

private:
  bool swap_on_end_ = false;
};

} // namespace cps2

#endif // CPS2_SDK_SPRITE_H

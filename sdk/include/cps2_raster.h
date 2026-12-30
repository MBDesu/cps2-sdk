#pragma once
#ifndef CPS2_SDK_RASTER_H
#define CPS2_SDK_RASTER_H

#include "cps2_asm.h"
#include "cps2_hw.h"
#include "cps2_math.h"
#include "cps2_palette.h"

#include <stdint.h>

namespace cps2 {

namespace raster {

inline constexpr uint16_t kFrameStartVdump = 259u;
inline constexpr uint16_t kVisibleStartOffset = 19u;

// Register a fast C callback invoked on 68000 Level 4 Autovector ($70) when a
// CPS-B scanline counter reaches 0. Overrides cps2::on_raster() while non-null.
inline void set_callback(void (*fn)()) {
  __cps2_raster_cb = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(fn));
}

// Arm CPS-B raster counter 0 ($800150) or 1 ($800152) for a visible scanline
// [0..223]. Hardware frame_start reloads counters at vdump == 259 (19 lines
// before visible line 0 at vdump == 16), so when reload_now == false the
// counter reloads at vdump 259 and fires cleanly at `visible_line`.
inline void set_scanline(uint16_t visible_line, uint8_t counter = 0u,
                         bool reload_now = false) {
  const uint16_t target_count =
      static_cast<uint16_t>((visible_line + kVisibleStartOffset) & 0x1ffu);
  const uint16_t val =
      static_cast<uint16_t>(target_count | (reload_now ? 0x8000u : 0u));
  if ((counter & 1u) != 0u) {
    cpsb().raster_cnt1 = val;
  } else {
    cpsb().raster_cnt0 = val;
  }
}

// Re-arm a counter mid-frame relative to the current scanline (`delta_lines`
// ahead). Sets CPS-B bit 15 so the countdown starts immediately.
inline void set_relative_scanline(uint16_t delta_lines, uint8_t counter = 0u) {
  const uint16_t val = static_cast<uint16_t>(0x8000u | (delta_lines & 0x1ffu));
  if ((counter & 1u) != 0u) {
    cpsb().raster_cnt1 = val;
  } else {
    cpsb().raster_cnt0 = val;
  }
}

// Disable CPS-B raster counter (0x01ff sentinel prevents firing during 262-line frame).
inline void disable(uint8_t counter = 0u) {
  if ((counter & 1u) != 0u) {
    cpsb().raster_cnt1 = 0x81ffu;
  } else {
    cpsb().raster_cnt0 = 0x81ffu;
  }
}

inline void disable_all() {
  disable(0u);
  disable(1u);
  set_callback(nullptr);
}

// Set horizontal IRQ delay in pixels (9-bit CPS-B pixel counter #2,
// 2 master 16MHz ticks per pixel).
inline void set_hpos_delay(uint16_t pixels) {
  cpsb().raster_hpos = static_cast<uint16_t>(pixels & 0x01ffu);
}

// Current CPS2 vdump scanline (0..261; visible active display is 16..239)
// assuming CPS-B raster counter 1 holds its idle 0x01ff reload sentinel
// reloaded at frame_start (vdump == 259).
inline uint16_t current_mame_scanline() {
  const uint16_t from_frame_start = static_cast<uint16_t>(
      (0x01ffu - (cpsb().raster_cnt1 & 0x01ffu)) & 0x01ffu);
  return (from_frame_start >= 3u)
             ? static_cast<uint16_t>(from_frame_start - 3u)
             : static_cast<uint16_t>(from_frame_start + kFrameStartVdump);
}

inline int16_t current_visible_scanline() {
  return static_cast<int16_t>(current_mame_scanline()) - 16;
}

struct SplitEntry {
  uint16_t visible_line; // 0..223 (kept sorted ascending by SplitTable::add)
  void (*callback)();
};

// Multi-split scanline IRQ scheduler for up to 16 mid-frame raster splits.
template <uint8_t MaxSplits = 16u> class SplitTable {
public:
  void clear() {
    count_ = 0u;
    frame_top_cb_ = nullptr;
  }

  // Optional callback invoked cleanly at top of frame inside arm_frame() before
  // arming the first split (ideal for resetting scroll/rowscroll after splits).
  void set_frame_top(void (*cb)()) { frame_top_cb_ = cb; }

  bool add(uint16_t visible_line, void (*cb)()) {
    if (cb == nullptr || visible_line >= static_cast<uint16_t>(kScreenHeight)) {
      return false;
    }
    uint8_t pos = 0u;
    while (pos < count_ && entries_[pos].visible_line < visible_line) {
      ++pos;
    }
    if (pos < count_ && entries_[pos].visible_line == visible_line) {
      entries_[pos].callback = cb;
      return true;
    }
    if (count_ >= MaxSplits) {
      return false;
    }
    for (uint8_t i = count_; i > pos; --i) {
      entries_[i] = entries_[i - 1u];
    }
    entries_[pos] = {visible_line, cb};
    ++count_;
    return true;
  }

  // Call at the start/end of VBlank to arm the first split for the upcoming frame.
  void arm_frame(uint8_t counter = 0u) {
    if (frame_top_cb_ != nullptr) {
      frame_top_cb_();
    }
    active_instance() = this;
    counter_ = counter & 1u;
    index_ = 0u;
    if (count_ == 0u) {
      disable(counter_);
      return;
    }
    set_callback(&SplitTable::isr_dispatch);
    set_scanline(entries_[0].visible_line, counter_, false);
  }

private:
  static SplitTable *&active_instance() {
    static SplitTable *inst = nullptr;
    return inst;
  }

  static void isr_dispatch() {
    SplitTable *self = active_instance();
    if (self == nullptr || self->index_ >= self->count_) {
      return;
    }
    const uint8_t cur = self->index_++;
    self->entries_[cur].callback();
    if (self->index_ < self->count_) {
      const uint16_t cur_line = self->entries_[cur].visible_line;
      const uint16_t next_line = self->entries_[self->index_].visible_line;
      if (next_line > cur_line) {
        set_relative_scanline(static_cast<uint16_t>(next_line - cur_line),
                              self->counter_);
      }
    }
  }

  SplitEntry entries_[MaxSplits]{};
  void (*frame_top_cb_)() = nullptr;
  uint8_t count_ = 0u;
  uint8_t index_ = 0u;
  uint8_t counter_ = 0u;
};

enum class ScrollSplitMask : uint8_t {
  None = 0u,
  Scroll1X = 1u << 0,
  Scroll1Y = 1u << 1,
  Scroll2X = 1u << 2,
  Scroll2Y = 1u << 3,
  Scroll3X = 1u << 4,
  Scroll3Y = 1u << 5,
  RowScroll = 1u << 6,
  Scroll1 = Scroll1X | Scroll1Y,
  Scroll2 = Scroll2X | Scroll2Y,
  Scroll3 = Scroll3X | Scroll3Y,
};

constexpr ScrollSplitMask operator|(ScrollSplitMask a, ScrollSplitMask b) {
  return static_cast<ScrollSplitMask>(static_cast<uint8_t>(a) |
                                      static_cast<uint8_t>(b));
}
constexpr ScrollSplitMask operator&(ScrollSplitMask a, ScrollSplitMask b) {
  return static_cast<ScrollSplitMask>(static_cast<uint8_t>(a) &
                                      static_cast<uint8_t>(b));
}
constexpr ScrollSplitMask operator^(ScrollSplitMask a, ScrollSplitMask b) {
  return static_cast<ScrollSplitMask>(static_cast<uint8_t>(a) ^
                                      static_cast<uint8_t>(b));
}
constexpr ScrollSplitMask operator~(ScrollSplitMask a) {
  return static_cast<ScrollSplitMask>(~static_cast<uint8_t>(a));
}
constexpr ScrollSplitMask &operator|=(ScrollSplitMask &a, ScrollSplitMask b) {
  return a = a | b;
}
constexpr ScrollSplitMask &operator&=(ScrollSplitMask &a, ScrollSplitMask b) {
  return a = a & b;
}
constexpr bool any(ScrollSplitMask a) { return static_cast<uint8_t>(a) != 0u; }

struct ScrollSplit {
  uint16_t visible_line = 0u;
  ScrollSplitMask mask = ScrollSplitMask::None;
  int16_t scroll1_x = 0;
  int16_t scroll1_y = 0;
  int16_t scroll2_x = 0;
  int16_t scroll2_y = 0;
  int16_t scroll3_x = 0;
  int16_t scroll3_y = 0;
  bool rowscroll_enable = false;
};

[[gnu::always_inline]] inline void apply_scroll_split(const ScrollSplit &s) {
  auto &a = cpsa();
  if (any(s.mask & ScrollSplitMask::Scroll1X)) {
    a.scroll1_x = s.scroll1_x;
  }
  if (any(s.mask & ScrollSplitMask::Scroll1Y)) {
    a.scroll1_y = s.scroll1_y;
  }
  if (any(s.mask & ScrollSplitMask::Scroll2X)) {
    a.scroll2_x = s.scroll2_x;
  }
  if (any(s.mask & ScrollSplitMask::Scroll2Y)) {
    a.scroll2_y = s.scroll2_y;
  }
  if (any(s.mask & ScrollSplitMask::Scroll3X)) {
    a.scroll3_x = s.scroll3_x;
  }
  if (any(s.mask & ScrollSplitMask::Scroll3Y)) {
    a.scroll3_y = s.scroll3_y;
  }
  if (any(s.mask & ScrollSplitMask::RowScroll)) {
    a.video_ctrl = s.rowscroll_enable
                       ? static_cast<uint16_t>(a.video_ctrl | 0x0001u)
                       : static_cast<uint16_t>(a.video_ctrl & ~0x0001u);
  }
}

/// Declarative scanline parallax/scroll split table (no custom ISR required).
template <uint8_t MaxBands = 16u> class ParallaxBands {
public:
  void clear() {
    count_ = 0u;
    has_frame_top_ = false;
  }

  void set_frame_top(const ScrollSplit &top) {
    frame_top_ = top;
    has_frame_top_ = true;
  }

  bool add(const ScrollSplit &band) {
    if (band.visible_line >= static_cast<uint16_t>(kScreenHeight)) {
      return false;
    }
    uint8_t pos = 0u;
    while (pos < count_ && bands_[pos].visible_line < band.visible_line) {
      ++pos;
    }
    if (pos < count_ && bands_[pos].visible_line == band.visible_line) {
      bands_[pos] = band;
      return true;
    }
    if (count_ >= MaxBands) {
      return false;
    }
    for (uint8_t i = count_; i > pos; --i) {
      bands_[i] = bands_[i - 1u];
    }
    bands_[pos] = band;
    ++count_;
    return true;
  }

  bool add_scroll1_x(uint16_t visible_line, int16_t x) {
    ScrollSplit s{};
    s.visible_line = visible_line;
    s.mask = ScrollSplitMask::Scroll1X;
    s.scroll1_x = x;
    return add(s);
  }

  bool add_scroll2_x(uint16_t visible_line, int16_t x) {
    ScrollSplit s{};
    s.visible_line = visible_line;
    s.mask = ScrollSplitMask::Scroll2X;
    s.scroll2_x = x;
    return add(s);
  }

  bool add_scroll3_x(uint16_t visible_line, int16_t x) {
    ScrollSplit s{};
    s.visible_line = visible_line;
    s.mask = ScrollSplitMask::Scroll3X;
    s.scroll3_x = x;
    return add(s);
  }

  uint8_t count() const { return count_; }
  const ScrollSplit &band(uint8_t idx) const { return bands_[idx]; }
  ScrollSplit &band(uint8_t idx) { return bands_[idx]; }

  void arm_frame(uint8_t counter = 0u) {
    if (has_frame_top_) {
      apply_scroll_split(frame_top_);
    }
    active_instance() = this;
    counter_ = counter & 1u;
    index_ = 0u;
    if (count_ == 0u) {
      disable(counter_);
      return;
    }
    set_callback(&ParallaxBands::isr_dispatch);
    set_scanline(bands_[0].visible_line, counter_, false);
  }

private:
  static ParallaxBands *&active_instance() {
    static ParallaxBands *inst = nullptr;
    return inst;
  }

  static void isr_dispatch() {
    ParallaxBands *self = active_instance();
    if (self == nullptr || self->index_ >= self->count_) {
      return;
    }
    const uint8_t cur = self->index_++;
    apply_scroll_split(self->bands_[cur]);
    if (self->index_ < self->count_) {
      const uint16_t cur_line = self->bands_[cur].visible_line;
      const uint16_t next_line = self->bands_[self->index_].visible_line;
      if (next_line > cur_line) {
        set_relative_scanline(static_cast<uint16_t>(next_line - cur_line),
                              self->counter_);
      }
    }
  }

  ScrollSplit bands_[MaxBands]{};
  ScrollSplit frame_top_{};
  bool has_frame_top_ = false;
  uint8_t count_ = 0u;
  uint8_t index_ = 0u;
  uint8_t counter_ = 0u;
};

} // namespace raster

namespace debug {

// Tint the Scroll 3 backdrop color immediately (requires video::set_background).
inline void set_raster_bar(uint16_t color) {
  palette::set_entry(PalPage::Scroll3, 31u, 1u, color);
  palette::commit();
}

// Measures CPU scanlines consumed inside its scope (and optionally draws a
// color bar on Scroll 3 backdrop while active).
class ScopedRasterBar {
public:
  explicit ScopedRasterBar(uint16_t *out_lines = nullptr,
                           uint16_t tint_color = 0u,
                           uint16_t restore_color = 0u)
      : out_lines_(out_lines), restore_color_(restore_color),
        tint_active_(tint_color != 0u),
        start_line_(raster::current_mame_scanline()) {
    if (tint_active_) {
      set_raster_bar(tint_color);
    }
  }

  ~ScopedRasterBar() {
    const uint16_t end_line = raster::current_mame_scanline();
    if (tint_active_) {
      set_raster_bar(restore_color_);
    }
    if (out_lines_ != nullptr) {
      *out_lines_ = (end_line >= start_line_)
                        ? static_cast<uint16_t>(end_line - start_line_)
                        : static_cast<uint16_t>(end_line + 262u - start_line_);
    }
  }

  ScopedRasterBar(const ScopedRasterBar &) = delete;
  ScopedRasterBar &operator=(const ScopedRasterBar &) = delete;

private:
  uint16_t *out_lines_ = nullptr;
  uint16_t restore_color_ = 0u;
  bool tint_active_ = false;
  uint16_t start_line_ = 0u;
};

} // namespace debug

namespace rowscroll {

inline volatile int16_t *table(uint32_t table_addr = kRowScrollRamAddr) {
  return reinterpret_cast<volatile int16_t *>(table_addr);
}

inline void enable(uint32_t table_addr = kRowScrollRamAddr,
                   uint16_t start_line = 0u) {
  auto &a = cpsa();
  a.rowscroll_base = static_cast<uint16_t>((table_addr >> 8) & 0xffffu);
  a.rowscroll_start = start_line;
  a.video_ctrl = static_cast<uint16_t>(a.video_ctrl | 0x0001u);
}

inline void disable() {
  cpsa().video_ctrl = static_cast<uint16_t>(cpsa().video_ctrl & ~0x0001u);
}

inline void set_line(uint16_t visible_y, int16_t dx,
                     uint32_t table_addr = kRowScrollRamAddr) {
  // Visible line `sy` reads MAME line `sy + 16` from `rowscroll_base`.
  table(table_addr)[(visible_y + 16u) & 0x3ffu] = dx;
}

inline void fill_range(uint16_t y0, uint16_t y1_excl, int16_t dx,
                       uint32_t table_addr = kRowScrollRamAddr) {
  if (y1_excl <= y0) {
    return;
  }
  volatile int16_t *tbl = table(table_addr);
  if (static_cast<uint32_t>(y1_excl) + 16u <= 1024u) {
    const uint16_t count = static_cast<uint16_t>(y1_excl - y0);
    const uint16_t udx = static_cast<uint16_t>(dx);
    const uint32_t pair = (static_cast<uint32_t>(udx) << 16) | udx;
    volatile int16_t *dst = &tbl[y0 + 16u];
    const uint16_t longs = count >> 1;
    if (longs != 0u) {
      asm_ops::fill32(dst, pair, longs);
    }
    if ((count & 1u) != 0u) {
      dst[count - 1u] = dx;
    }
    return;
  }
  for (uint16_t y = y0; y < y1_excl; ++y) {
    tbl[(y + 16u) & 0x3ffu] = dx;
  }
}

inline void clear(uint32_t table_addr = kRowScrollRamAddr) {
  fill_range(0u, static_cast<uint16_t>(kScreenHeight), 0, table_addr);
}

// Fill visible rows [y0, y1_excl) with `amplitude * sin((phase + y * freq_step))`
// using the ROM Q8.8 sine LUT from cps2_math.h.
inline void fill_sine_wave(uint8_t phase, int16_t amplitude, uint8_t freq_step,
                           uint16_t y0 = 0u,
                           uint16_t y1_excl = static_cast<uint16_t>(kScreenHeight),
                           uint32_t table_addr = kRowScrollRamAddr) {
  volatile int16_t *tbl = table(table_addr);
  uint8_t ang = static_cast<uint8_t>(phase + y0 * freq_step);
  for (uint16_t y = y0; y < y1_excl; ++y) {
    const int16_t dx = static_cast<int16_t>(
        math::muls16(amplitude, math::sin_raw(ang)) >> 8);
    tbl[(y + 16u) & 0x3ffu] = dx;
    ang = static_cast<uint8_t>(ang + freq_step);
  }
}

// Fill visible rows [y0, y1_excl) with an exact linear ramp from `dx_top` to
// `dx_bottom` using one hardware udivmod16 setup and zero division in the loop.
inline void fill_linear(int16_t dx_top, int16_t dx_bottom, uint16_t y0,
                        uint16_t y1_excl,
                        uint32_t table_addr = kRowScrollRamAddr) {
  if (y1_excl <= y0) {
    return;
  }
  const uint16_t height = static_cast<uint16_t>(y1_excl - y0);
  if (height == 1u) {
    set_line(y0, dx_top, table_addr);
    return;
  }
  if (height == 2u) {
    set_line(y0, dx_top, table_addr);
    set_line(static_cast<uint16_t>(y0 + 1u), dx_bottom, table_addr);
    return;
  }
  const uint16_t denom = static_cast<uint16_t>(height - 1u);
  const int32_t total_delta =
      static_cast<int32_t>(dx_bottom) - static_cast<int32_t>(dx_top);
  const bool neg = (total_delta < 0);
  const uint32_t abs_delta =
      static_cast<uint32_t>(neg ? -total_delta : total_delta);
  const auto dm = math::udivmod16(abs_delta, denom);
  const int16_t q =
      neg ? static_cast<int16_t>(-static_cast<int16_t>(dm.quot))
          : static_cast<int16_t>(dm.quot);
  const int16_t r_step = static_cast<int16_t>(dm.rem);
  const int16_t r_adj = neg ? int16_t(-1) : int16_t(1);

  volatile int16_t *tbl = table(table_addr);
  int16_t cur = dx_top;
  int16_t rem = 0;
  for (uint16_t y = y0; y < y1_excl; ++y) {
    tbl[(y + 16u) & 0x3ffu] = cur;
    cur = static_cast<int16_t>(cur + q);
    rem = static_cast<int16_t>(rem + r_step);
    if (rem >= static_cast<int16_t>(denom)) {
      rem = static_cast<int16_t>(rem - static_cast<int16_t>(denom));
      cur = static_cast<int16_t>(cur + r_adj);
    }
  }
}

// Fill visible rows [y0, y1_excl) with a perspective-floor scroll ramp from
// `(camera_x * top_scale_q8) >> 8` to `(camera_x * bottom_scale_q8) >> 8`.
inline void fill_perspective(int16_t camera_x, int16_t top_scale_q8,
                             int16_t bottom_scale_q8, uint16_t y0,
                             uint16_t y1_excl,
                             uint32_t table_addr = kRowScrollRamAddr) {
  const int16_t dx_top =
      static_cast<int16_t>(math::muls16(camera_x, top_scale_q8) >> 8);
  const int16_t dx_bottom =
      static_cast<int16_t>(math::muls16(camera_x, bottom_scale_q8) >> 8);
  fill_linear(dx_top, dx_bottom, y0, y1_excl, table_addr);
}

} // namespace rowscroll

} // namespace cps2

#endif // CPS2_SDK_RASTER_H

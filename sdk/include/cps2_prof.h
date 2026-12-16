#pragma once
#ifndef CPS2_SDK_PROF_H
#define CPS2_SDK_PROF_H

#include "cps2_fmt.h"
#include "cps2_hw.h"
#include "cps2_math.h"
#include "cps2_scroll.h"
#include "cps2_sprite.h"

#include <stdint.h>

#ifndef CPS2_PROF_ENABLE
#define CPS2_PROF_ENABLE 1
#endif

namespace cps2::prof {

inline constexpr uint32_t kCyclesPerLine = 1024u;
inline constexpr uint16_t kTotalScanlines = 262u;
inline constexpr uint32_t kCyclesPerFrame = 268288u;
inline constexpr uint16_t kTicks4PerLine = 256u;
inline constexpr uint32_t kFrameTicks4 = 67072u;
inline constexpr uint32_t kVBlankTicks4 = 243u * 256u; // vdump 240 from reload at vdump 259
inline constexpr uint32_t kSafeBudgetTicks4 = 58000u;

enum class DisplayUnit : uint8_t {
  Percent = 0,
  Scanlines = 1,
  Microseconds = 2,
};

struct Config {
  uint8_t counter = 1u;
  bool use_hpos = true;
  bool take_hw = false;
  uint16_t cnt_reload = 0x01ffu;
  uint8_t hpos_reload = 0x00u;
  uint32_t frame_budget_t4 = kSafeBudgetTicks4;
  uint32_t frame_start_t4 = kVBlankTicks4;
};

struct HudConfig {
  DisplayUnit unit = DisplayUnit::Percent;
  bool use_avg = true;
  bool show_max = true;
  bool show_frame = true;
  uint8_t refresh_mask = 0x07u; // rebuild every (mask + 1) frames; 0 = every frame
  uint8_t pal = 0u;
  int8_t step_x = 8;
  int8_t step_y = 9;
  uint8_t priority = 7u;
};

// Configure a CPS-B raster counter ($800150/$800152) with reload 0x01ff so it
// decrements smoothly across all 262 scanlines (511 -> 250) without ever
// reaching 0 or triggering a Level 4 Raster IRQ. Optionally resets $80014e
// (2-pixel hpos counter #2) so hpos_reload == 0x00.
inline void init_hw(uint8_t counter = 1u, bool reset_hpos = true) {
  if ((counter & 1u) != 0u) {
    cpsb().raster_cnt1 = 0x81ffu;
  } else {
    cpsb().raster_cnt0 = 0x81ffu;
  }
  if (reset_hpos) {
    cpsb().raster_hpos = 0x0000u;
  }
}

[[gnu::always_inline]] inline volatile uint16_t *
counter_reg(uint8_t counter = 1u) {
  return ((counter & 1u) != 0u) ? &cpsb().raster_cnt1 : &cpsb().raster_cnt0;
}

[[gnu::always_inline]] inline uint16_t
read_counter_raw(uint8_t counter = 1u) {
  return static_cast<uint16_t>(*counter_reg(counter) & 0x01ffu);
}

// Current scanline [0..261] elapsed since frame_start (vdump 259, with VBlank
// at 243) given `cnt_reload` (0x01ff for SDK `init_hw()`, or e.g. 0x0106).
[[gnu::always_inline]] inline uint16_t
now_scanline(uint8_t counter = 1u, uint16_t cnt_reload = 0x01ffu) {
  return static_cast<uint16_t>((cnt_reload - read_counter_raw(counter)) &
                               0x01ffu);
}

inline constexpr uint16_t delta_scanlines(uint16_t start_line,
                                          uint16_t end_line) {
  if (end_line >= start_line) {
    return static_cast<uint16_t>(end_line - start_line);
  }
  if (start_line < kTotalScanlines) {
    return static_cast<uint16_t>((kTotalScanlines - start_line) + end_line);
  }
  return end_line;
}

[[gnu::always_inline]] inline uint32_t
now_ticks4_reg(const volatile uint16_t *cnt_reg, uint8_t hpos_reload = 0x00u,
               uint16_t cnt_reload = 0x01ffu) {
  uint16_t c1 = static_cast<uint16_t>(*cnt_reg & 0x01ffu);
  uint16_t hraw = cpsb().raster_hpos;
  const uint16_t c2 = static_cast<uint16_t>(*cnt_reg & 0x01ffu);
  if (c1 != c2) {
    c1 = c2;
    hraw = cpsb().raster_hpos;
  }
  const uint32_t line = static_cast<uint32_t>((cnt_reload - c1) & 0x01ffu);
  const uint8_t h = static_cast<uint8_t>(
      hpos_reload - static_cast<uint8_t>((hraw >> 1) & 0xffu));
  return (line << 8) | static_cast<uint32_t>(h);
}

// High-resolution monotonic timestamp in units of 4 master 16MHz cycles (0.25us),
// spanning [0 .. 67071] across a 262-line CPS2 frame. Uses a double-read guard on
// the scanline counter to avoid rollover tearing across scanline boundaries.
[[gnu::always_inline]] inline uint32_t
now_ticks4(uint8_t counter = 1u, uint8_t hpos_reload = 0x00u,
           uint16_t cnt_reload = 0x01ffu) {
  return now_ticks4_reg(counter_reg(counter), hpos_reload, cnt_reload);
}

inline constexpr uint32_t delta_ticks4(uint32_t start_t4, uint32_t end_t4) {
  if (end_t4 >= start_t4) {
    return end_t4 - start_t4;
  }
  if (start_t4 < kFrameTicks4) {
    return (kFrameTicks4 - start_t4) + end_t4;
  }
  return end_t4;
}

inline constexpr uint32_t ticks4_to_cycles(uint32_t ticks4) {
  return ticks4 << 2;
}

inline constexpr uint32_t ticks4_to_us(uint32_t ticks4) {
  return ticks4 >> 2;
}

inline constexpr uint16_t ticks4_to_lines(uint32_t ticks4) {
  return static_cast<uint16_t>(ticks4 >> 8);
}

// Convert ticks4 to tenths of a percent of one 268,288-cycle CPS2 frame
// (e.g. 67072 -> 1000 = 100.0%). Clamped at 9999 (999.9%). Uses a single
// hardware 16x16 mulu.w and shift (zero divu.w and zero libgcc soft math).
[[gnu::always_inline]] inline uint16_t ticks4_to_pct_x10(uint32_t ticks4) {
  if (ticks4 >= 670720u) {
    return 9999u;
  }
  if (ticks4 < 131072u) {
    return static_cast<uint16_t>(
        (math::mulu16(static_cast<uint16_t>(ticks4 >> 1), 1954u) + 32768u) >>
        16);
  }
  const uint16_t q = static_cast<uint16_t>(
      (math::mulu16(static_cast<uint16_t>(ticks4 >> 4), 15634u) + 32768u) >>
      16);
  return (q > 9999u) ? 9999u : q;
}

namespace detail {

inline void write_metric(char *dst, uint32_t ticks4, DisplayUnit unit) {
  switch (unit) {
  case DisplayUnit::Scanlines: {
    const uint16_t lines = ticks4_to_lines(ticks4);
    fmt::u16_right(dst, (lines > 9999u) ? 9999u : lines, 5u);
    dst[5] = 'L';
    break;
  }
  case DisplayUnit::Microseconds: {
    const uint32_t us32 = ticks4_to_us(ticks4);
    const uint16_t us16 = (us32 > 65535u) ? 65535u : static_cast<uint16_t>(us32);
    fmt::u16_right(dst, us16, 5u);
    dst[5] = 'U';
    break;
  }
  case DisplayUnit::Percent:
  default:
    fmt::pct_x10(dst, ticks4_to_pct_x10(ticks4));
    break;
  }
}

inline char to_upper_ascii(char ch) {
  if (ch >= 'a' && ch <= 'z') {
    return static_cast<char>(ch - ('a' - 'A'));
  }
  if (static_cast<uint8_t>(ch) < 0x20u || static_cast<uint8_t>(ch) > 0x5fu) {
    return '?';
  }
  return ch;
}

inline void format_row(char *out, const char *name, uint32_t cur_t4,
                       uint32_t max_t4, DisplayUnit unit, bool show_max) {
  uint8_t i = 0u;
  if (name != nullptr) {
    while (i < 5u && name[i] != '\0') {
      out[i] = to_upper_ascii(name[i]);
      ++i;
    }
  }
  while (i < 5u) {
    out[i++] = ' ';
  }
  out[5] = ' ';
  write_metric(out + 6, cur_t4, unit);
  if (show_max) {
    out[12] = ' ';
    out[13] = 'M';
    write_metric(out + 14, max_t4, unit);
    out[20] = '\0';
  } else {
    out[12] = '\0';
  }
}

inline void format_frame_row(char *out, uint32_t cur_t4, uint32_t max_t4,
                             uint16_t overruns, DisplayUnit unit,
                             bool show_max) {
  format_row(out, "FRM", cur_t4, max_t4, unit, show_max);
  uint8_t pos = show_max ? 20u : 12u;
  out[pos++] = ' ';
  out[pos++] = 'O';
  out[pos++] = ':';
  const uint16_t clamped = (overruns > 999u) ? 999u : overruns;
  fmt::u16_right(out + pos, clamped, 3u);
  out[pos + 3u] = '\0';
}

inline uint32_t ema_update(uint32_t prev, uint32_t sample, bool has_prev) {
  if (!has_prev) {
    return sample;
  }
  return ((prev << 3) - prev + sample + 4u) >> 3;
}

} // namespace detail

struct ZoneStats {
  const char *name = nullptr;
  uint32_t start_t4 = 0u;
  uint32_t accum_t4 = 0u;
  uint32_t last_t4 = 0u;
  uint32_t avg_t4 = 0u;
  uint32_t max_t4 = 0u;
  uint16_t calls_cur = 0u;
  uint16_t calls_last = 0u;
  bool has_avg = false;
};

#if CPS2_PROF_ENABLE

template <uint8_t MaxZones = 8u> class Tracker {
public:
  static constexpr uint8_t kMaxZones = MaxZones;

  void init(const Config &cfg) {
    cfg_ = cfg;
    cfg_.counter &= 1u;
    cfg_.cnt_reload &= 0x01ffu;
    if (cfg_.take_hw) {
      prof::init_hw(cfg_.counter, cfg_.use_hpos);
      cfg_.cnt_reload = 0x01ffu;
      cfg_.hpos_reload = 0x00u;
    }
    cnt_reg_ = counter_reg(cfg_.counter);
  }

  void init_hw(uint8_t counter = 1u, bool use_hpos = true) {
    Config cfg{};
    cfg.counter = counter;
    cfg.use_hpos = use_hpos;
    cfg.take_hw = true;
    cfg.cnt_reload = 0x01ffu;
    cfg.hpos_reload = 0x00u;
    init(cfg);
  }

  void init_readonly(uint8_t counter = 1u, bool use_hpos = true,
                     uint16_t cnt_reload = 0x01ffu,
                     uint8_t hpos_reload = 0x00u) {
    Config cfg{};
    cfg.counter = counter;
    cfg.use_hpos = use_hpos;
    cfg.take_hw = false;
    cfg.cnt_reload = cnt_reload;
    cfg.hpos_reload = hpos_reload;
    init(cfg);
  }

  const Config &config() const { return cfg_; }
  void set_frame_budget(uint32_t budget_ticks4) {
    cfg_.frame_budget_t4 = budget_ticks4;
  }

  void set_zone(uint8_t idx, const char *name) {
    if (idx < MaxZones) {
      zones_[idx].name = name;
      if (idx >= zone_count_) {
        zone_count_ = static_cast<uint8_t>(idx + 1u);
      }
    }
  }

  [[gnu::always_inline]] uint32_t sample_now() const {
    return cfg_.use_hpos
               ? now_ticks4_reg(cnt_reg_, cfg_.hpos_reload, cfg_.cnt_reload)
               : (static_cast<uint32_t>(
                      (cfg_.cnt_reload - static_cast<uint16_t>(*cnt_reg_)) &
                      0x01ffu)
                  << 8);
  }

  void frame_begin() {
    for (uint8_t i = 0u; i < zone_count_; ++i) {
      zones_[i].accum_t4 = 0u;
      zones_[i].calls_cur = 0u;
    }
    in_frame_ = true;
    frame_start_t4_ = sample_now();
  }

  void record_frame_from(uint32_t start_t4, uint32_t extra_missed_frames = 0u) {
    record_frame_sample(delta_ticks4(start_t4, sample_now()),
                        extra_missed_frames);
  }

  void record_frame(uint32_t extra_missed_frames = 0u) {
    record_frame_from(cfg_.frame_start_t4, extra_missed_frames);
  }

  void frame_end(uint32_t extra_missed_frames = 0u) {
    record_frame_sample(delta_ticks4(frame_start_t4_, sample_now()),
                        extra_missed_frames);

    for (uint8_t i = 0u; i < zone_count_; ++i) {
      ZoneStats &z = zones_[i];
      z.last_t4 = z.accum_t4;
      z.calls_last = z.calls_cur;
      z.avg_t4 = detail::ema_update(z.avg_t4, z.accum_t4, z.has_avg);
      z.has_avg = true;
      if (z.accum_t4 > z.max_t4) {
        z.max_t4 = z.accum_t4;
      }
      z.accum_t4 = 0u;
      z.calls_cur = 0u;
    }
    in_frame_ = false;
  }

  [[gnu::always_inline]] void begin(uint8_t idx) {
    if (idx < MaxZones) {
      zones_[idx].start_t4 = sample_now();
    }
  }

  [[gnu::always_inline]] void end(uint8_t idx) {
    if (idx < MaxZones) {
      const uint32_t end_t4 = sample_now();
      ZoneStats &z = zones_[idx];
      const uint32_t dt = delta_ticks4(z.start_t4, end_t4);
      if (idx >= zone_count_) {
        zone_count_ = static_cast<uint8_t>(idx + 1u);
      }
      if (in_frame_) {
        z.accum_t4 += dt;
        ++z.calls_cur;
      } else {
        z.last_t4 = dt;
        z.avg_t4 = detail::ema_update(z.avg_t4, dt, z.has_avg);
        z.has_avg = true;
        if (dt > z.max_t4) {
          z.max_t4 = dt;
        }
        z.calls_last = 1u;
      }
    }
  }

  void reset_peaks() {
    frame_max_t4_ = 0u;
    overruns_ = 0u;
    for (uint8_t i = 0u; i < MaxZones; ++i) {
      zones_[i].max_t4 = 0u;
    }
  }

  void reset_all() {
    frame_start_t4_ = 0u;
    frame_last_t4_ = 0u;
    frame_avg_t4_ = 0u;
    frame_max_t4_ = 0u;
    frames_ = 0u;
    overruns_ = 0u;
    in_frame_ = false;
    for (uint8_t i = 0u; i < MaxZones; ++i) {
      const char *saved_name = zones_[i].name;
      zones_[i] = ZoneStats{};
      zones_[i].name = saved_name;
    }
  }

  uint32_t frame_last_t4() const { return frame_last_t4_; }
  uint32_t frame_avg_t4() const { return frame_avg_t4_; }
  uint32_t frame_max_t4() const { return frame_max_t4_; }
  uint32_t frames() const { return frames_; }
  uint32_t overruns() const { return overruns_; }
  uint8_t zone_count() const { return zone_count_; }

  const ZoneStats &zone(uint8_t idx) const {
    return zones_[(idx < MaxZones) ? idx : 0u];
  }

  [[gnu::noinline]] void draw_scroll1(const ScrollPlane &plane, int col,
                                      int row, const HudConfig &hud = {},
                                      bool force = false) const {
    if (!force && ((frames_ & hud.refresh_mask) != 0u)) {
      return;
    }
    char buf[28];
    int r = row;
    if (hud.show_frame && frames_ > 0u) {
      const uint32_t cur = hud.use_avg ? frame_avg_t4_ : frame_last_t4_;
      const uint16_t ov =
          (overruns_ > 999u) ? 999u : static_cast<uint16_t>(overruns_);
      detail::format_frame_row(buf, cur, frame_max_t4_, ov, hud.unit,
                               hud.show_max);
      plane.print(col, r++, hud.pal, buf);
    }
    for (uint8_t i = 0u; i < zone_count_; ++i) {
      const ZoneStats &z = zones_[i];
      if (z.name == nullptr && z.max_t4 == 0u) {
        continue;
      }
      const char *label = (z.name != nullptr) ? z.name : "ZONE";
      const uint32_t cur = hud.use_avg ? z.avg_t4 : z.last_t4;
      detail::format_row(buf, label, cur, z.max_t4, hud.unit, hud.show_max);
      plane.print(col, r++, hud.pal, buf);
    }
  }

  void draw_scroll1(const ScrollPlane &plane, int col, int row, uint8_t pal,
                    DisplayUnit unit = DisplayUnit::Percent,
                    bool use_avg = false) const {
    HudConfig hud{};
    hud.pal = pal;
    hud.unit = unit;
    hud.use_avg = use_avg;
    hud.refresh_mask = 0u;
    draw_scroll1(plane, col, row, hud, true);
  }

  template <typename Sink>
  [[gnu::noinline]] void draw_obj(Sink &out, int16_t x, int16_t y,
                                  uint32_t font_first_tile,
                                  const HudConfig &hud = {}) const {
    char buf[28];
    int16_t cy = y;
    if (hud.show_frame && frames_ > 0u) {
      const uint32_t cur = hud.use_avg ? frame_avg_t4_ : frame_last_t4_;
      const uint16_t ov =
          (overruns_ > 999u) ? 999u : static_cast<uint16_t>(overruns_);
      detail::format_frame_row(buf, cur, frame_max_t4_, ov, hud.unit,
                               hud.show_max);
      out.draw_text_tiles(x, cy, font_first_tile, buf, hud.pal, hud.step_x,
                          hud.priority);
      cy = static_cast<int16_t>(cy + hud.step_y);
    }
    for (uint8_t i = 0u; i < zone_count_; ++i) {
      const ZoneStats &z = zones_[i];
      if (z.name == nullptr && z.max_t4 == 0u) {
        continue;
      }
      const char *label = (z.name != nullptr) ? z.name : "ZONE";
      const uint32_t cur = hud.use_avg ? z.avg_t4 : z.last_t4;
      detail::format_row(buf, label, cur, z.max_t4, hud.unit, hud.show_max);
      out.draw_text_tiles(x, cy, font_first_tile, buf, hud.pal, hud.step_x,
                          hud.priority);
      cy = static_cast<int16_t>(cy + hud.step_y);
    }
  }

  template <typename Sink>
  void draw_obj(Sink &out, int16_t x, int16_t y, uint32_t font_first_tile,
                uint8_t pal, DisplayUnit unit = DisplayUnit::Percent,
                bool use_avg = false, int8_t step_x = 8, int8_t step_y = 9,
                uint8_t priority = 7u) const {
    HudConfig hud{};
    hud.pal = pal;
    hud.unit = unit;
    hud.use_avg = use_avg;
    hud.step_x = step_x;
    hud.step_y = step_y;
    hud.priority = priority;
    draw_obj(out, x, y, font_first_tile, hud);
  }

#ifdef CPS2_BUILTIN_FONT_FIRST_TILE
  template <typename Sink>
  void draw_obj(Sink &out, int16_t x, int16_t y,
                const HudConfig &hud = {}) const {
    draw_obj(out, x, y, CPS2_BUILTIN_FONT_FIRST_TILE, hud);
  }

  template <typename Sink>
  void draw_obj(Sink &out, int16_t x, int16_t y, uint8_t pal,
                DisplayUnit unit = DisplayUnit::Percent, bool use_avg = false,
                int8_t step_x = 8, int8_t step_y = 9,
                uint8_t priority = 7u) const {
    draw_obj(out, x, y, CPS2_BUILTIN_FONT_FIRST_TILE, pal, unit, use_avg,
             step_x, step_y, priority);
  }
#endif

private:
  void record_frame_sample(uint32_t dt, uint32_t extra_missed_frames) {
    frame_last_t4_ = dt;
    frame_avg_t4_ = detail::ema_update(frame_avg_t4_, dt, frames_ > 0u);
    if (dt > frame_max_t4_) {
      frame_max_t4_ = dt;
    }
    const bool over =
        (cfg_.frame_budget_t4 > 0u && dt >= cfg_.frame_budget_t4);
    if (extra_missed_frames > 0u) {
      overruns_ += extra_missed_frames;
    } else if (over) {
      ++overruns_;
    }
    ++frames_;
  }

  ZoneStats zones_[MaxZones]{};
  Config cfg_{};
  volatile uint16_t *cnt_reg_ = &cpsb().raster_cnt1;
  uint32_t frame_start_t4_ = 0u;
  uint32_t frame_last_t4_ = 0u;
  uint32_t frame_avg_t4_ = 0u;
  uint32_t frame_max_t4_ = 0u;
  uint32_t frames_ = 0u;
  uint32_t overruns_ = 0u;
  uint8_t zone_count_ = 0u;
  bool in_frame_ = false;
};

// Cached, refresh-throttled sprite HUD. Rebuilds packed ObjEntry rows only once
// every `(hud.refresh_mask + 1)` frames in a cold helper and burst-copies cached
// entries into ObjWriter on every other frame.
template <uint16_t Capacity = 96u> class ObjHud {
public:
  void invalidate() { hud_.invalidate(); }
  uint16_t sprite_count() const { return hud_.size(); }

  template <typename TrackerT>
  [[gnu::always_inline]] inline void
  render(ObjWriter &out, const TrackerT &tracker, int16_t x, int16_t y,
         uint32_t font_first_tile, const HudConfig &hud = {}) {
    hud_.render(
        out, tracker.frames(), hud.refresh_mask,
        [](ObjBatch<Capacity> &batch, const TrackerT &tr, int16_t rx,
           int16_t ry, uint32_t font, const HudConfig &hc) {
          tr.draw_obj(batch, rx, ry, font, hc);
        },
        tracker, x, y, font_first_tile, hud);
  }

#ifdef CPS2_BUILTIN_FONT_FIRST_TILE
  template <typename TrackerT>
  [[gnu::always_inline]] inline void
  render(ObjWriter &out, const TrackerT &tracker, int16_t x, int16_t y,
         const HudConfig &hud = {}) {
    render(out, tracker, x, y, CPS2_BUILTIN_FONT_FIRST_TILE, hud);
  }
#endif

private:
  ThrottledObjBatch<Capacity> hud_{};
};

template <typename TrackerT> class ScopedZone {
public:
  [[gnu::always_inline]] ScopedZone(TrackerT &tracker, uint8_t idx)
      : tracker_(tracker), idx_(idx) {
    tracker_.begin(idx_);
  }

  [[gnu::always_inline]] ~ScopedZone() { tracker_.end(idx_); }

  ScopedZone(const ScopedZone &) = delete;
  ScopedZone &operator=(const ScopedZone &) = delete;

private:
  TrackerT &tracker_;
  uint8_t idx_;
};

template <typename TrackerT> class ScopedFrame {
public:
  [[gnu::always_inline]] explicit ScopedFrame(TrackerT &tracker,
                                              uint32_t extra_missed = 0u)
      : tracker_(tracker), extra_missed_(extra_missed) {
    tracker_.frame_begin();
  }

  [[gnu::always_inline]] ~ScopedFrame() { tracker_.frame_end(extra_missed_); }

  ScopedFrame(const ScopedFrame &) = delete;
  ScopedFrame &operator=(const ScopedFrame &) = delete;

private:
  TrackerT &tracker_;
  uint32_t extra_missed_;
};

#else // !CPS2_PROF_ENABLE

template <uint8_t MaxZones = 8u> class Tracker {
public:
  static constexpr uint8_t kMaxZones = MaxZones;

  constexpr void init(const Config &) const {}
  constexpr void init_hw(uint8_t = 1u, bool = true) const {}
  constexpr void init_readonly(uint8_t = 1u, bool = true,
                               uint16_t = 0x01ffu, uint8_t = 0x00u) const {}
  constexpr Config config() const { return Config{}; }
  constexpr void set_frame_budget(uint32_t) const {}
  constexpr void set_zone(uint8_t, const char *) const {}
  constexpr uint32_t sample_now() const { return 0u; }
  constexpr void frame_begin() const {}
  constexpr void record_frame_from(uint32_t, uint32_t = 0u) const {}
  constexpr void record_frame(uint32_t = 0u) const {}
  constexpr void frame_end(uint32_t = 0u) const {}
  constexpr void begin(uint8_t) const {}
  constexpr void end(uint8_t) const {}
  constexpr void reset_peaks() const {}
  constexpr void reset_all() const {}
  constexpr uint32_t frame_last_t4() const { return 0u; }
  constexpr uint32_t frame_avg_t4() const { return 0u; }
  constexpr uint32_t frame_max_t4() const { return 0u; }
  constexpr uint32_t frames() const { return 0u; }
  constexpr uint32_t overruns() const { return 0u; }
  constexpr uint8_t zone_count() const { return 0u; }
  ZoneStats zone(uint8_t) const { return ZoneStats{}; }

  void draw_scroll1(const ScrollPlane &, int, int, const HudConfig & = {},
                    bool = false) const {}
  void draw_scroll1(const ScrollPlane &, int, int, uint8_t,
                    DisplayUnit = DisplayUnit::Percent, bool = false) const {}

  template <typename Sink>
  void draw_obj(Sink &, int16_t, int16_t, uint32_t,
                const HudConfig & = {}) const {}
  template <typename Sink>
  void draw_obj(Sink &, int16_t, int16_t, uint32_t, uint8_t,
                DisplayUnit = DisplayUnit::Percent, bool = false, int8_t = 8,
                int8_t = 9, uint8_t = 7u) const {}

#ifdef CPS2_BUILTIN_FONT_FIRST_TILE
  template <typename Sink>
  void draw_obj(Sink &, int16_t, int16_t, const HudConfig & = {}) const {}
  template <typename Sink>
  void draw_obj(Sink &, int16_t, int16_t, uint8_t,
                DisplayUnit = DisplayUnit::Percent, bool = false, int8_t = 8,
                int8_t = 9, uint8_t = 7u) const {}
#endif
};

template <uint16_t Capacity = 96u> class ObjHud {
public:
  constexpr void invalidate() const {}
  constexpr uint16_t sprite_count() const { return 0u; }

  template <typename TrackerT>
  constexpr void render(ObjWriter &, const TrackerT &, int16_t, int16_t,
                        uint32_t, const HudConfig & = {}) const {}

#ifdef CPS2_BUILTIN_FONT_FIRST_TILE
  template <typename TrackerT>
  constexpr void render(ObjWriter &, const TrackerT &, int16_t, int16_t,
                        const HudConfig & = {}) const {}
#endif
};

template <typename TrackerT> class ScopedZone {
public:
  constexpr ScopedZone(TrackerT &, uint8_t) {}
  ScopedZone(const ScopedZone &) = delete;
  ScopedZone &operator=(const ScopedZone &) = delete;
};

template <typename TrackerT> class ScopedFrame {
public:
  constexpr explicit ScopedFrame(TrackerT &, uint32_t = 0u) {}
  ScopedFrame(const ScopedFrame &) = delete;
  ScopedFrame &operator=(const ScopedFrame &) = delete;
};

#endif // CPS2_PROF_ENABLE

} // namespace cps2::prof

#define CPS2_PROF_CAT_INNER(a, b) a##b
#define CPS2_PROF_CAT(a, b) CPS2_PROF_CAT_INNER(a, b)

#if CPS2_PROF_ENABLE
#define CPS2_PROF_SCOPE(tracker, zone_idx)                                     \
  ::cps2::prof::ScopedZone<decltype(tracker)> CPS2_PROF_CAT(                   \
      _cps2_prof_scope_, __LINE__)(tracker, (zone_idx))
#define CPS2_PROF_FRAME(tracker)                                               \
  ::cps2::prof::ScopedFrame<decltype(tracker)> CPS2_PROF_CAT(                  \
      _cps2_prof_frame_, __LINE__)(tracker)
#else
#define CPS2_PROF_SCOPE(tracker, zone_idx) ((void)0)
#define CPS2_PROF_FRAME(tracker) ((void)0)
#endif

#endif // CPS2_SDK_PROF_H

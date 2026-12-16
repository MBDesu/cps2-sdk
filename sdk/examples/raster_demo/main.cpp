#include "cps2.h"
#include "assets.h"

namespace {

int16_t g_split_scroll_x = 0;

void on_frame_top() {
  cps2::rowscroll::disable();
  cps2::set_scroll2_pos(0, 0);
}

// Level 4 scanline IRQ callback fired at visible line 40 ($70):
// Enables wavy row-scroll and shifts Scroll 2 horizontally below the HUD bar.
void on_hud_split() {
  cps2::rowscroll::enable();
  cps2::set_scroll2_pos(g_split_scroll_x, 0);
}

} // namespace

int main() {
  cps2::video::init(cps2::LayerMask::Scroll1 | cps2::LayerMask::Scroll2 |
                    cps2::LayerMask::Scroll3 | cps2::LayerMask::Obj);
  cps2::video::set_layer_order(cps2::LayerId::Scroll3, cps2::LayerId::Scroll2,
                               cps2::LayerId::Obj, cps2::LayerId::Scroll1);
  cps2::video::set_layer_priorities(
      cps2::LayerPriorities{.obj = 0, .scroll1 = 7, .scroll2 = 2, .scroll3 = 1});

  cps2::video::set_background(cps2::rgb(0x01, 0x01, 0x03));

  // Scroll 1 HUD palette
  cps2::text::set_color(0, cps2::color::kWhite);
  cps2::text::set_color(1, cps2::rgb(0x03, 0x0f, 0x0e));

  // Scroll 2 multi-tint checkerboard palettes
  for (uint8_t s = 0; s < 4u; ++s) {
    cps2::palette::set_entry(cps2::PalPage::Scroll2, s, 1,
                             cps2::rgb(static_cast<uint8_t>(2 + s * 3), 0x05,
                                       static_cast<uint8_t>(0x0f - s * 2)));
  }

  // Hero sprite palette
  cps2::palette::load(cps2::PalPage::Obj, 0u, HERO_SHEET);
  cps2::palette::commit();

  cps2::text::clear();
  cps2::text::print(2, 1, 1, "CPS2 RASTER + ROWSCROLL DEMO");
  cps2::text::print(2, 2, 0, "FRAME:         CPU LINES:");

  // Populate Scroll 2 with alternating visible 16x16 built-in solid/transparent tiles
  for (uint16_t r = 0u; r < 64u; ++r) {
    for (uint16_t c = 0u; c < 64u; ++c) {
      const bool checker = ((r + c) & 1u) == 0u;
      cps2::Scroll2.put(c, r, checker ? cps2::tile::kSolid16 : cps2::tile::kTransparent16,
                        static_cast<uint8_t>(r & 3u));
    }
  }

  cps2::rowscroll::clear();

  cps2::raster::SplitTable<> splits;
  splits.set_frame_top(&on_frame_top);
  splits.add(40u, &on_hud_split);

  cps2::Input input;
  uint8_t phase = 0;
  uint16_t cpu_lines = 0;

  for (;;) {
    cps2::wait_vblank();

    // Arm frame-top reset + visible line 40 split cleanly in one call
    splits.arm_frame();

    {
      cps2::debug::ScopedRasterBar prof(&cpu_lines);

      // Update sine-wave rowscroll for the lower playfield (lines 40..223)
      cps2::rowscroll::fill_sine_wave(phase, 14, 3, 40u, cps2::kScreenHeight);
      phase = static_cast<uint8_t>(phase + 3u);
      g_split_scroll_x = static_cast<int16_t>(g_split_scroll_x + 1);

      input.poll();
      cps2::text::print_uint(9, 2, 0, cps2::frame_count(), 6);
      cps2::text::print_uint(27, 2, 1, cpu_lines, 3);

      // Double-buffered OBJ batch: draw into back bank ($708000) and flip bank
      {
        cps2::ScopedSpriteBatch batch(cps2::ObjBuffer::Back, true);
        batch.draw(184 + (cps2::math::cos_raw(phase) >> 3),
                   120 + (cps2::math::sin_raw(phase) >> 3), HERO_FIRST_TILE,
                   0u, 4u);
      }
    }
  }
}

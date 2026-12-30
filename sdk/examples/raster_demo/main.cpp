#include "cps2.h"
#include "assets.h"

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

  // Scroll 2 multi-tint checkerboard palettes + cyclable entries 1..4 on slot 0
  for (uint8_t s = 0; s < 4u; ++s) {
    cps2::palette::set_entry(cps2::PalPage::Scroll2, s, 1,
                             cps2::rgb(static_cast<uint8_t>(2 + s * 3), 0x05,
                                       static_cast<uint8_t>(0x0f - s * 2)));
  }
  cps2::palette::set_entry(cps2::PalPage::Scroll2, 0, 2,
                           cps2::rgb(0x03, 0x0a, 0x0f));
  cps2::palette::set_entry(cps2::PalPage::Scroll2, 0, 3,
                           cps2::rgb(0x05, 0x0f, 0x0c));
  cps2::palette::set_entry(cps2::PalPage::Scroll2, 0, 4,
                           cps2::rgb(0x0c, 0x07, 0x0f));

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
      cps2::Scroll2.put(c, r,
                        checker ? cps2::tile::kSolid16
                                : cps2::tile::kTransparent16,
                        static_cast<uint8_t>(r & 3u));
    }
  }

  cps2::rowscroll::clear();

  // Declarative raster splits: no custom ISR functions required
  cps2::raster::ParallaxBands<4u> bands;
  {
    cps2::raster::ScrollSplit top{};
    top.mask = cps2::raster::ScrollSplitMask::Scroll2X |
               cps2::raster::ScrollSplitMask::RowScroll;
    top.scroll2_x = 0;
    top.rowscroll_enable = false;
    bands.set_frame_top(top);

    cps2::raster::ScrollSplit mid{};
    mid.visible_line = 40u;
    mid.mask = cps2::raster::ScrollSplitMask::Scroll2X |
               cps2::raster::ScrollSplitMask::RowScroll;
    mid.scroll2_x = 0;
    mid.rowscroll_enable = true;
    bands.add(mid);

    cps2::raster::ScrollSplit floor{};
    floor.visible_line = 160u;
    floor.mask = cps2::raster::ScrollSplitMask::Scroll2X |
                 cps2::raster::ScrollSplitMask::RowScroll;
    floor.scroll2_x = 0;
    floor.rowscroll_enable = true;
    bands.add(floor);
  }

  cps2::PaletteCycle sky_cycle{
      .page = cps2::PalPage::Scroll2,
      .slot = 0u,
      .first_entry = 1u,
      .count = 4u,
      .ticks_per_step = 10u,
  };

  int16_t split_scroll_x = 0;
  uint8_t phase = 0;
  uint16_t cpu_lines = 0;

  for (;;) {
    cps2::wait_vblank();

    bands.band(0u).scroll2_x = split_scroll_x;
    bands.arm_frame();

    {
      cps2::debug::ScopedRasterBar prof(&cpu_lines);

      // Sine-wave band (40..159) + perspective floor ramp (160..223)
      cps2::rowscroll::fill_sine_wave(phase, 14, 3, 40u, 160u);
      cps2::rowscroll::fill_perspective(split_scroll_x, 0x0040, 0x0240, 160u,
                                        cps2::kScreenHeight);
      phase = static_cast<uint8_t>(phase + 3u);
      split_scroll_x = static_cast<int16_t>(split_scroll_x + 1);

      if (sky_cycle.tick()) {
        cps2::palette::commit();
      }

      cps2::text::print_uint(9, 2, 0, cps2::frame_count(), 6);
      cps2::text::print_uint(27, 2, 1, cpu_lines, 3);

      // Double-buffered OBJ batch: draw into back bank ($708000) and flip bank
      {
        cps2::ScopedSpriteBatch batch(cps2::ObjBuffer::Back, true);
        batch.draw(184 + (cps2::math::cos_raw(phase) >> 3),
                   100 + (cps2::math::sin_raw(phase) >> 3), HERO_FIRST_TILE,
                   0u, 4u);
      }
    }
  }
}

#include "cps2.h"
#include "assets.h"

#include <stdint.h>

namespace {
volatile uint32_t g_frame = 0;
cps2::Input g_input;

constexpr int16_t kGroundY = 192; // Bottom-center feet anchor
int16_t g_px = 192;
int16_t g_py = kGroundY;
int16_t g_vy = 0;
bool g_on_ground = true;
bool g_facing_left = false;
bool g_moving = false;
int32_t g_world_x = 0;

struct FighterFramePieces {
  cps2::MetaSpritePiece pieces[6];
};

constexpr FighterFramePieces make_2x3(uint32_t base_tile) {
  return {{
      {-16, -48, base_tile + 0u, 1u, 1u},
      {0, -48, base_tile + 1u, 1u, 1u},
      {-16, -32, base_tile + 2u, 1u, 1u},
      {0, -32, base_tile + 3u, 1u, 1u},
      {-16, -16, base_tile + 4u, 1u, 1u},
      {0, -16, base_tile + 5u, 1u, 1u},
  }};
}

inline constexpr FighterFramePieces kFramePieces[4] = {
    make_2x3(FIGHTER_FIRST_TILE + 0u),
    make_2x3(FIGHTER_FIRST_TILE + 6u),
    make_2x3(FIGHTER_FIRST_TILE + 12u),
    make_2x3(FIGHTER_FIRST_TILE + 18u),
};

inline constexpr cps2::MetaSprite kFrames[4] = {
    {kFramePieces[0].pieces, 6u},
    {kFramePieces[1].pieces, 6u},
    {kFramePieces[2].pieces, 6u},
    {kFramePieces[3].pieces, 6u},
};

inline constexpr cps2::AnimFrame kIdleSeq[] = {
    {&kFrames[0], 24u},
    {&kFrames[1], 14u},
};

inline constexpr cps2::AnimFrame kWalkSeq[] = {
    {&kFrames[2], 7u},
    {&kFrames[3], 9u},
};

inline constexpr cps2::AnimFrame kJumpSeq[] = {
    {&kFrames[2], 1u},
};

cps2::AnimTrack g_anim;
cps2::PaletteFlash g_flash{cps2::PalPage::Obj, 0u, FIGHTER_PALETTE};
} // namespace

void cps2::on_vblank() {
  g_frame = g_frame + 1;
  g_input.poll();

  g_moving = false;
  if (g_input.held(cps2::Button::Right)) {
    g_facing_left = false;
    g_moving = true;
    if (g_px < 248) {
      g_px += 2;
    } else {
      g_world_x += 2;
    }
  }
  if (g_input.held(cps2::Button::Left)) {
    g_facing_left = true;
    g_moving = true;
    if (g_px > 120) {
      g_px -= 2;
    } else {
      g_world_x -= 2;
    }
  }

  if (g_on_ground && g_input.pressed(cps2::Button::B1)) {
    g_vy = -8;
    g_on_ground = false;
  }
  if (g_input.pressed(cps2::Button::B2)) {
    g_flash.trigger(cps2::color::kWhite, 2u, 3u);
  }

  if (!g_on_ground) {
    g_py += g_vy;
    if ((g_frame & 1u) == 0u) {
      ++g_vy;
    }
    if (g_py >= kGroundY) {
      g_py = kGroundY;
      g_vy = 0;
      g_on_ground = true;
    }
  }

  if (!g_on_ground) {
    g_anim.play(kJumpSeq, 1u, false);
  } else if (g_moving) {
    g_anim.play(kWalkSeq, 2u, true);
  } else {
    g_anim.play(kIdleSeq, 2u, true);
  }
  g_anim.tick();
  g_flash.tick();

  cps2::Scroll3.set_pos(static_cast<int16_t>(g_world_x >> 2), 0);
  cps2::Scroll2.set_pos(static_cast<int16_t>(g_world_x), 0);

  cps2::Scroll1.print_hex(cps2::kScr1Left + 9, cps2::kScr1Top + 1, 1,
                          static_cast<uint32_t>(g_world_x), 4);

  {
    cps2::ScopedSpriteBatch batch;
    if (const auto *sp = g_anim.current_sprite()) {
      const auto flip =
          g_facing_left ? cps2::SpriteFlip::X : cps2::SpriteFlip::None;
      batch.draw_meta(*sp, g_px, g_py, 0u, 7u, flip);
    }
  }

  cps2::palette::commit();
}

int main() {
  cps2::video::init(cps2::LayerMask::All);
  cps2::sprite::clear_all();

  constexpr uint16_t space_bg = cps2::rgb(0x01, 0x01, 0x03);
  cps2::palette::set_backdrop(space_bg);

  cps2::palette::load(cps2::PalPage::Obj, 0, FIGHTER_SHEET);
  cps2::palette::load(cps2::PalPage::Scroll2, 0, FLOOR_SHEET);
  cps2::palette::load(cps2::PalPage::Scroll3, 0, STARS_SHEET);

  cps2::palette::set_entry(cps2::PalPage::Scroll1, 0, 1,
                           cps2::rgb(0x0f, 0x0f, 0x0f));
  cps2::palette::set_entry(cps2::PalPage::Scroll1, 1, 1,
                           cps2::rgb(0x04, 0x0f, 0x0e));
  cps2::palette::commit();

  cps2::Scroll3.clear(STARS_SHEET, 0);
  cps2::Scroll2.clear_transparent();
  cps2::Scroll2.fill_rect(0, 12, 64, 1, FLOOR_SHEET, 0, 0);
  cps2::Scroll2.fill_rect(0, 13, 64, 3, FLOOR_SHEET, 1, 0);

  cps2::Scroll1.clear_transparent();
  cps2::Scroll1.print(cps2::kScr1Left + 1, cps2::kScr1Top + 1, 0, "WORLD X:");
  cps2::Scroll1.print(cps2::kScr1Left + 18, cps2::kScr1Top + 1, 0,
                      "B1:JUMP  B2:FLASH");

  for (;;) {
    cps2::halt_until_vblank();
  }
}

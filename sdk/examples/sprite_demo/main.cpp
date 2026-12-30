#include "cps2.h"
#include "assets.h"

#include <stdint.h>

namespace {
struct Shot {
  int16_t x = 0;
  int16_t y = 0;
  int16_t vx = 0;
  bool dead = false;
};

volatile uint32_t g_frame = 0;
cps2::Input g_input;

int16_t g_px = 120;
int16_t g_py = 160;
int16_t g_vy = 0;
bool g_on_ground = true;
bool g_facing_left = false;
bool g_moving = false;
int32_t g_world_x = 0;

int16_t g_target_x = 304;
int16_t g_target_y = 148;
uint16_t g_hits = 0u;

cps2::SpriteAnim g_walk_anim =
    cps2::SpriteAnim::from_sheet(HERO_SHEET, 8, true);
cps2::Pool<Shot, 16u> g_shots;
cps2::PaletteFlash g_target_flash{cps2::PalPage::Obj, 1u, HERO_PALETTE};

constexpr int16_t kGroundY = 160;
} // namespace

void cps2::on_vblank() {
  g_frame = g_frame + 1;
  g_input.poll();

  g_moving = false;
  if (g_input.held(cps2::Button::Right)) {
    g_facing_left = false;
    g_moving = true;
    if (g_px < 240) {
      g_px += 2;
    } else {
      g_world_x += 2;
    }
  }
  if (g_input.held(cps2::Button::Left)) {
    g_facing_left = true;
    g_moving = true;
    if (g_px > 48) {
      g_px -= 2;
    } else {
      g_world_x -= 2;
    }
  }

  if (g_on_ground && g_input.pressed(cps2::Button::B1)) {
    g_vy = -7;
    g_on_ground = false;
  }
  if (g_input.pressed(cps2::Button::B2)) {
    if (Shot *s = g_shots.spawn()) {
      s->x = static_cast<int16_t>(g_facing_left ? (g_px - 8) : (g_px + 12));
      s->y = static_cast<int16_t>(g_py + 2);
      s->vx = g_facing_left ? int16_t(-5) : int16_t(5);
      s->dead = false;
    }
  }

  if (!g_on_ground) {
    g_py += g_vy;
    if ((g_frame & 1u) == 0u) {
      g_vy += 1;
    }
    if (g_py >= kGroundY) {
      g_py = kGroundY;
      g_vy = 0;
      g_on_ground = true;
    }
  }

  if (g_moving) {
    g_walk_anim.tick();
  } else {
    g_walk_anim.reset();
  }

  // Bob target vertically using ROM trig LUT and test Rect16 AABB hits
  const uint8_t bob_ang = static_cast<uint8_t>(g_frame << 1);
  g_target_y = static_cast<int16_t>(142 + (cps2::math::sin_raw(bob_ang) >> 4));
  const cps2::Rect16 target_box{g_target_x, g_target_y, 16, 16};

  g_shots.for_each([&](Shot &s) {
    s.x = static_cast<int16_t>(s.x + s.vx);
    if (s.x < -16 || s.x > cps2::kScreenWidth) {
      s.dead = true;
      return;
    }
    const cps2::Rect16 shot_box{static_cast<int16_t>(s.x + 2),
                                static_cast<int16_t>(s.y + 2), 12, 12};
    if (shot_box.intersects(target_box)) {
      s.dead = true;
      ++g_hits;
      g_target_flash.trigger(cps2::color::kWhite, 2u, 3u);
    }
  });
  g_shots.remove_if([](const Shot &s) { return s.dead; });
  g_target_flash.tick();

  cps2::set_scroll3_pos(static_cast<int16_t>(g_world_x >> 2), 0);
  cps2::set_scroll2_pos(static_cast<int16_t>(g_world_x), 0);

  cps2::Scroll1.print_hex(cps2::kScr1Left + 9, cps2::kScr1Top + 1, 1,
                          static_cast<uint32_t>(g_world_x), 4);
  cps2::Scroll1.print_uint(cps2::kScr1Left + 22, cps2::kScr1Top + 1, 1,
                           g_hits, 4);

  {
    cps2::ScopedSpriteBatch batch;
    const auto flip =
        g_facing_left ? cps2::SpriteFlip::X : cps2::SpriteFlip::None;
    batch.draw(g_px, g_py, g_walk_anim.current_tile(), 0u, 7u, flip);
    batch.draw(g_target_x, g_target_y, HERO_FIRST_TILE, 1u, 6u,
               cps2::SpriteFlip::X);
    g_shots.for_each([&](const Shot &s) {
      batch.draw(s.x, s.y, HERO_FIRST_TILE + 1u, 0u, 7u,
                 s.vx < 0 ? cps2::SpriteFlip::X : cps2::SpriteFlip::None);
    });
  }

  cps2::palette::commit();
}

int main() {
  cps2::video::init(cps2::LayerMask::All);
  cps2::sprite::clear_all();

  constexpr uint16_t space_bg = cps2::rgb(0x01, 0x01, 0x03);
  cps2::palette::set_backdrop(space_bg);

  cps2::palette::load(cps2::PalPage::Obj, 0, HERO_PALETTE);
  cps2::palette::load(cps2::PalPage::Obj, 1, HERO_PALETTE);
  cps2::palette::load(cps2::PalPage::Scroll2, 0, BG_PALETTE);
  cps2::palette::load(cps2::PalPage::Scroll3, 0, STARS_PALETTE);
  cps2::palette::set_entry(cps2::PalPage::Scroll3, 0, 0,
                           cps2::rgb(0x01, 0x01, 0x03));

  cps2::palette::set_entry(cps2::PalPage::Scroll1, 0, 1,
                           cps2::rgb(0x0f, 0x0f, 0x0f));
  cps2::palette::set_entry(cps2::PalPage::Scroll1, 1, 1,
                           cps2::rgb(0x04, 0x0f, 0x0e));
  cps2::palette::commit();

  cps2::Scroll3.clear(static_cast<uint16_t>(BG_FIRST_TILE), 0);
  cps2::Scroll2.clear(0x0011u, 0);
  cps2::Scroll2.fill_rect(0, 12, 64, 4,
                          static_cast<uint16_t>(BG_FIRST_TILE + 1u), 0);

  cps2::Scroll1.clear(' ', 0);
  cps2::Scroll1.print(cps2::kScr1Left + 1, cps2::kScr1Top + 1, 0,
                      "WORLD X:       HITS:      B2:SHOOT");

  for (;;) {
    cps2::halt_until_vblank();
  }
}

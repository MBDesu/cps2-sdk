#include "assets.h"
#include "cps2.h"

#include <stdint.h>

namespace {

constexpr int kPlayLeft = cps2::kScr1Left + 2;
constexpr int kPlayTop = cps2::kScr1Top + 2;
constexpr int kPlayW = 44;
constexpr int kPlayH = 24;
constexpr uint16_t kPlayCells = static_cast<uint16_t>(kPlayW * kPlayH);

constexpr uint16_t kTileBlank = 0x0020u;
constexpr uint16_t kTileWall = 0x0001u;
constexpr uint16_t kTileSolid = 0x0002u;
constexpr uint16_t kTileBonus = static_cast<uint16_t>('+');

constexpr uint8_t kPalText = 0u;
constexpr uint8_t kPalGold = 1u;
constexpr uint8_t kPalWall = 2u;
constexpr uint8_t kPalHead = 3u;
constexpr uint8_t kPalBodyA = 4u;
constexpr uint8_t kPalBodyB = 5u;
constexpr uint8_t kPalApple = 6u;
constexpr uint8_t kPalBonus = 7u;

constexpr uint16_t kBonusDurationFrames = 360u;
constexpr uint8_t kNvramWordStart = 0u;
constexpr uint8_t kNvramMagic = 0x53u;

struct SavedHighScore {
  uint32_t high_score;
};

enum class GameState : uint8_t {
  Title = 0,
  Playing = 1,
  Paused = 2,
  GameOver = 3,
  Victory = 4,
};

enum class Dir : uint8_t {
  Up = 0,
  Right = 1,
  Down = 2,
  Left = 3,
};

struct alignas(2) Point {
  int8_t x;
  int8_t y;
};

volatile bool g_ready = false;
cps2::Input g_input;

GameState g_state = GameState::Title;
uint32_t g_tick_frames = 0u;
uint32_t g_rng_state = 0x13579bdfu;

Point g_body[kPlayCells]{};
uint8_t g_occupied[kPlayCells]{};
uint16_t g_head_idx = 0u;
uint16_t g_tail_idx = 0u;
uint16_t g_length = 0u;

Dir g_dir = Dir::Right;
Dir g_dir_queue[2]{};
uint8_t g_queue_len = 0u;

Point g_apple{};
bool g_has_apple = false;

Point g_bonus{};
bool g_has_bonus = false;
uint16_t g_bonus_timer = 0u;

uint32_t g_score = 0u;
uint32_t g_high_score = 0u;
uint32_t g_saved_high_score = 0u;
uint16_t g_apples_eaten = 0u;
uint8_t g_step_timer = 0u;
uint8_t g_crash_flash = 0u;
bool g_new_high_score = false;

void load_high_score_eeprom() {
  SavedHighScore saved{};
  if (cps2::nvram::load_record(kNvramWordStart, kNvramMagic, saved)) {
    g_high_score = saved.high_score;
    g_saved_high_score = saved.high_score;
  }
}

void save_high_score_eeprom() {
  if (g_high_score <= g_saved_high_score) {
    return;
  }
  const SavedHighScore rec{g_high_score};
  if (cps2::nvram::save_record(kNvramWordStart, kNvramMagic, rec)) {
    g_saved_high_score = g_high_score;
  }
}

constexpr uint16_t cell_index(int8_t x, int8_t y) {
  return static_cast<uint16_t>(static_cast<uint16_t>(y) * kPlayW +
                               static_cast<uint16_t>(x));
}

constexpr bool is_perpendicular(Dir a, Dir b) {
  return (static_cast<uint8_t>(a) & 1u) != (static_cast<uint8_t>(b) & 1u);
}

uint32_t next_rng() {
  uint32_t x = g_rng_state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  g_rng_state = (x != 0u) ? x : 0x6d2b79f5u;
  return g_rng_state;
}

uint8_t current_speed_level() {
  const uint16_t lvl = 1u + (g_apples_eaten / 5u);
  return static_cast<uint8_t>((lvl > 6u) ? 6u : lvl);
}

uint8_t current_step_frames(bool boost) {
  const uint8_t spd = current_speed_level();
  uint8_t delay = static_cast<uint8_t>(9u - spd); // 8 down to 3 frames/step
  if (boost) {
    delay = static_cast<uint8_t>(delay >> 1);
    if (delay < 2u) {
      delay = 2u;
    }
  }
  return delay;
}

void draw_cell(Point p, uint16_t tile, uint8_t pal) {
  cps2::Scroll1.put(kPlayLeft + p.x, kPlayTop + p.y, tile, pal);
}

uint8_t body_pal_for_point(Point p) {
  return ((static_cast<uint8_t>(p.x + p.y) & 1u) == 0u) ? kPalBodyA : kPalBodyB;
}

void clear_playfield() {
  cps2::Scroll1.fill_rect(kPlayLeft, kPlayTop, kPlayW, kPlayH, kTileBlank,
                          kPalText);
}

void draw_border(uint8_t pal) {
  cps2::Scroll1.box(cps2::kScr1Left + 1, cps2::kScr1Top + 1, kPlayW + 2,
                    kPlayH + 2, kTileWall, pal);
}

void clear_row(int row) {
  cps2::Scroll1.fill_rect(cps2::kScr1Left, row, cps2::kScr1Cols, 1, kTileBlank,
                          kPalText);
}

void draw_hud() {
  clear_row(cps2::kScr1Top);
  cps2::Scroll1.print(cps2::kScr1Left + 1, cps2::kScr1Top, kPalText, "SCORE:");
  cps2::Scroll1.print_uint(cps2::kScr1Left + 7, cps2::kScr1Top, kPalGold,
                           g_score, 4);

  cps2::Scroll1.print(cps2::kScr1Left + 14, cps2::kScr1Top, kPalText, "HI:");
  cps2::Scroll1.print_uint(cps2::kScr1Left + 17, cps2::kScr1Top, kPalGold,
                           g_high_score, 4);

  cps2::Scroll1.print(cps2::kScr1Left + 25, cps2::kScr1Top, kPalText, "SPD:");
  cps2::Scroll1.print_uint(cps2::kScr1Left + 29, cps2::kScr1Top, kPalGold,
                           current_speed_level(), 1);

  cps2::Scroll1.print(cps2::kScr1Left + 39, cps2::kScr1Top, kPalText, "LEN:");
  cps2::Scroll1.print_uint(cps2::kScr1Left + 43, cps2::kScr1Top, kPalGold,
                           g_length, 3);
}

void draw_footer(const char *msg, uint8_t pal) {
  const int row = cps2::kScr1Top + cps2::kScr1Rows - 1;
  clear_row(row);
  int len = 0;
  while (msg[len] != '\0') {
    ++len;
  }
  const int col = cps2::kScr1Left + ((cps2::kScr1Cols - len) >> 1);
  cps2::Scroll1.print(col, row, pal, msg);
}

bool spawn_free_cell(Point &out) {
  const uint16_t free_count = static_cast<uint16_t>(
      kPlayCells - g_length - (g_has_apple ? 1u : 0u) -
      (g_has_bonus ? 1u : 0u));
  if (free_count == 0u) {
    return false;
  }
  const uint16_t target = static_cast<uint16_t>(next_rng() % free_count);
  uint16_t seen = 0u;
  for (int8_t y = 0; y < kPlayH; ++y) {
    for (int8_t x = 0; x < kPlayW; ++x) {
      if (g_occupied[cell_index(x, y)] != 0u) {
        continue;
      }
      if (g_has_apple && g_apple.x == x && g_apple.y == y) {
        continue;
      }
      if (g_has_bonus && g_bonus.x == x && g_bonus.y == y) {
        continue;
      }
      if (seen == target) {
        out = Point{x, y};
        return true;
      }
      ++seen;
    }
  }
  return false;
}

void redraw_playfield() {
  clear_playfield();
  draw_border(kPalWall);
  if (g_length > 0u) {
    uint16_t idx = g_tail_idx;
    for (uint16_t i = 0u; i + 1u < g_length; ++i) {
      const Point p = g_body[idx];
      draw_cell(p, kTileSolid, body_pal_for_point(p));
      idx = (idx + 1u >= kPlayCells) ? 0u : static_cast<uint16_t>(idx + 1u);
    }
    draw_cell(g_body[g_head_idx], kTileSolid, kPalHead);
  }
  if (g_has_apple) {
    draw_cell(g_apple, kTileSolid, kPalApple);
  }
  if (g_has_bonus) {
    draw_cell(g_bonus, kTileBonus, kPalBonus);
  }
}

void draw_title_screen() {
  g_state = GameState::Title;
  g_score = 0u;
  g_apples_eaten = 0u;
  g_length = 3u;
  g_has_apple = false;
  g_has_bonus = false;
  draw_border(kPalWall);
  clear_playfield();
  draw_hud();

  cps2::Scroll1.box(kPlayLeft + 8, kPlayTop + 5, 28, 13, kTileWall, kPalWall);
  cps2::Scroll1.print(kPlayLeft + 17, kPlayTop + 7, kPalHead, "CPS2 SNAKE");
  cps2::Scroll1.print(kPlayLeft + 13, kPlayTop + 10, kPalGold,
                      "PRESS START TO PLAY");
  cps2::Scroll1.print(kPlayLeft + 15, kPlayTop + 14, kPalText,
                      "START:PAUSE/MENU");
  draw_footer("PRESS START", kPalGold);
}

void draw_end_overlay(bool victory) {
  const int bx = kPlayLeft + 8;
  const int by = kPlayTop + 7;
  const int bw = 28;
  const int bh = 10;
  cps2::Scroll1.fill_rect(bx, by, bw, bh, kTileBlank, kPalText);
  cps2::Scroll1.box(bx, by, bw, bh, kTileWall,
                    victory ? kPalHead : kPalApple);

  if (victory) {
    cps2::Scroll1.print(bx + 10, by + 2, kPalHead, "YOU WIN!");
  } else {
    cps2::Scroll1.print(bx + 9, by + 2, kPalApple, "GAME OVER");
  }

  cps2::Scroll1.print(bx + 8, by + 4, kPalText, "SCORE:");
  cps2::Scroll1.print_uint(bx + 15, by + 4, kPalGold, g_score, 4);

  if (g_new_high_score) {
    cps2::Scroll1.print(bx + 6, by + 6, kPalBonus, "NEW HIGH SCORE!");
  } else {
    cps2::Scroll1.print(bx + 7, by + 6, kPalText, "HIGH:");
    cps2::Scroll1.print_uint(bx + 13, by + 6, kPalGold, g_high_score, 4);
  }

  cps2::Scroll1.print(bx + 6, by + 8, kPalGold, "START: PLAY AGAIN");
  draw_footer("PRESS START TO RETRY", kPalGold);
}

void start_new_game() {
  g_rng_state ^= (g_tick_frames * 0x9e3779b1u) | 1u;
  for (uint16_t i = 0u; i < kPlayCells; ++i) {
    g_occupied[i] = 0u;
  }

  const int8_t start_y = kPlayH / 2;
  const int8_t start_x = 12;
  g_tail_idx = 0u;
  g_head_idx = 2u;
  g_length = 3u;

  for (uint16_t i = 0u; i < 3u; ++i) {
    const Point p{static_cast<int8_t>(start_x + static_cast<int8_t>(i)),
                  start_y};
    g_body[i] = p;
    g_occupied[cell_index(p.x, p.y)] = 1u;
  }

  g_dir = Dir::Right;
  g_queue_len = 0u;
  g_score = 0u;
  g_apples_eaten = 0u;
  g_step_timer = 0u;
  g_crash_flash = 0u;
  g_new_high_score = false;
  g_has_apple = false;
  g_has_bonus = false;
  g_bonus_timer = 0u;

  g_has_apple = spawn_free_cell(g_apple);
  g_state = GameState::Playing;

  redraw_playfield();
  draw_hud();
}

void trigger_end(bool victory) {
  g_state = victory ? GameState::Victory : GameState::GameOver;
  g_crash_flash = victory ? 0u : 18u;
  if (!victory) {
    draw_cell(g_body[g_head_idx], kTileSolid, kPalApple);
  }
  save_high_score_eeprom();
  draw_hud();
  draw_end_overlay(victory);
}

void step_snake() {
  if (g_queue_len > 0u) {
    g_dir = g_dir_queue[0];
    g_dir_queue[0] = g_dir_queue[1];
    --g_queue_len;
  }

  const Point head = g_body[g_head_idx];
  int8_t nx = head.x;
  int8_t ny = head.y;
  switch (g_dir) {
  case Dir::Up:
    --ny;
    break;
  case Dir::Right:
    ++nx;
    break;
  case Dir::Down:
    ++ny;
    break;
  case Dir::Left:
    --nx;
    break;
  }

  if (nx < 0 || nx >= kPlayW || ny < 0 || ny >= kPlayH) {
    trigger_end(false);
    return;
  }

  const bool ate_apple = (g_has_apple && nx == g_apple.x && ny == g_apple.y);
  const bool ate_bonus = (g_has_bonus && nx == g_bonus.x && ny == g_bonus.y);
  const bool grow = ate_apple;

  if (!grow) {
    const Point tail = g_body[g_tail_idx];
    g_occupied[cell_index(tail.x, tail.y)] = 0u;
    draw_cell(tail, kTileBlank, kPalText);
    g_tail_idx =
        (g_tail_idx + 1u >= kPlayCells) ? 0u
                                        : static_cast<uint16_t>(g_tail_idx + 1u);
  }

  const uint16_t next_cell = cell_index(nx, ny);
  if (g_occupied[next_cell] != 0u) {
    if (!grow) {
      // Restore vacated tail visual before ending so body stays intact
      const uint16_t prev_tail =
          (g_tail_idx == 0u) ? static_cast<uint16_t>(kPlayCells - 1u)
                             : static_cast<uint16_t>(g_tail_idx - 1u);
      g_tail_idx = prev_tail;
      const Point tail = g_body[g_tail_idx];
      g_occupied[cell_index(tail.x, tail.y)] = 1u;
      draw_cell(tail, kTileSolid, body_pal_for_point(tail));
    }
    trigger_end(false);
    return;
  }

  // Turn previous head into a body segment
  draw_cell(head, kTileSolid, body_pal_for_point(head));

  g_head_idx =
      (g_head_idx + 1u >= kPlayCells) ? 0u
                                      : static_cast<uint16_t>(g_head_idx + 1u);
  const Point new_head{nx, ny};
  g_body[g_head_idx] = new_head;
  g_occupied[next_cell] = 1u;
  draw_cell(new_head, kTileSolid, kPalHead);

  bool hud_dirty = false;
  if (ate_apple) {
    ++g_length;
    ++g_apples_eaten;
    g_score += 10u;
    if (g_score > g_high_score) {
      g_high_score = g_score;
      g_new_high_score = true;
    }
    hud_dirty = true;

    if (g_length >= kPlayCells) {
      g_has_apple = false;
      trigger_end(true);
      return;
    }

    g_has_apple = spawn_free_cell(g_apple);
    if (g_has_apple) {
      draw_cell(g_apple, kTileSolid, kPalApple);
    }

    if (!g_has_bonus && (g_apples_eaten % 5u) == 0u) {
      g_has_bonus = spawn_free_cell(g_bonus);
      if (g_has_bonus) {
        g_bonus_timer = kBonusDurationFrames;
        draw_cell(g_bonus, kTileBonus, kPalBonus);
      }
    }
  }

  if (ate_bonus) {
    g_has_bonus = false;
    g_bonus_timer = 0u;
    g_score += 50u;
    if (g_score > g_high_score) {
      g_high_score = g_score;
      g_new_high_score = true;
    }
    hud_dirty = true;
  }

  if (hud_dirty) {
    draw_hud();
  }
}

void update_animated_palettes() {
  const uint8_t wave = static_cast<uint8_t>((g_tick_frames >> 2) & 0x0fu);
  const uint8_t tri =
      (wave < 8u) ? wave : static_cast<uint8_t>(15u - wave); // 0..7
  cps2::palette::set_entry(
      cps2::PalPage::Scroll1, kPalApple, 1,
      cps2::rgb(0x0f, static_cast<uint8_t>(1u + (tri >> 1)), 0x02));

  const uint8_t bwave = static_cast<uint8_t>((g_tick_frames >> 3) & 1u);
  cps2::palette::set_entry(
      cps2::PalPage::Scroll1, kPalBonus, 1,
      bwave ? cps2::rgb(0x04, 0x0f, 0x0f) : cps2::rgb(0x0f, 0x0e, 0x03));

  if (g_crash_flash > 0u) {
    --g_crash_flash;
    const bool flash_red = ((g_crash_flash >> 1) & 1u) != 0u;
    cps2::palette::set_entry(
        cps2::PalPage::Scroll1, kPalWall, 1,
        flash_red ? cps2::rgb(0x0f, 0x03, 0x02) : cps2::rgb(0x03, 0x08, 0x0d));
  }
}

void queue_direction_input() {
  if (g_queue_len >= 2u) {
    return;
  }
  const Dir ref_dir = (g_queue_len > 0u) ? g_dir_queue[g_queue_len - 1u] : g_dir;

  Dir req = ref_dir;
  bool has_req = false;
  if (g_input.pressed(cps2::Button::Up)) {
    req = Dir::Up;
    has_req = true;
  } else if (g_input.pressed(cps2::Button::Down)) {
    req = Dir::Down;
    has_req = true;
  } else if (g_input.pressed(cps2::Button::Left)) {
    req = Dir::Left;
    has_req = true;
  } else if (g_input.pressed(cps2::Button::Right)) {
    req = Dir::Right;
    has_req = true;
  }

  if (has_req && is_perpendicular(req, ref_dir)) {
    g_dir_queue[g_queue_len++] = req;
  }
}

} // namespace

void cps2::on_vblank() {
  if (!g_ready) {
    return;
  }
  ++g_tick_frames;
  g_input.poll();

  switch (g_state) {
  case GameState::Title:
    if (g_input.pressed(cps2::Button::Start) ||
        g_input.pressed(cps2::Button::B1)) {
      start_new_game();
    }
    break;

  case GameState::Playing:
    if (g_input.pressed(cps2::Button::Start)) {
      g_state = GameState::Paused;
      cps2::sound::pause();
      save_high_score_eeprom();
      draw_footer("PAUSED - START TO RESUME", kPalGold);
      break;
    }

    queue_direction_input();

    if (g_has_bonus) {
      if (g_bonus_timer > 0u) {
        --g_bonus_timer;
      }
      if (g_bonus_timer == 0u) {
        g_has_bonus = false;
        draw_cell(g_bonus, kTileBlank, kPalText);
      }
    }

    ++g_step_timer;
    if (g_step_timer >= current_step_frames(g_input.held(cps2::Button::B1))) {
      g_step_timer = 0u;
      step_snake();
    }
    break;

  case GameState::Paused:
    if (g_input.pressed(cps2::Button::Start)) {
      g_state = GameState::Playing;
      cps2::sound::resume();
    }
    break;

  case GameState::GameOver:
  case GameState::Victory:
    if (g_input.pressed(cps2::Button::Start) ||
        g_input.pressed(cps2::Button::B1)) {
      cps2::palette::set_entry(cps2::PalPage::Scroll1, kPalWall, 1,
                               cps2::rgb(0x03, 0x08, 0x0d));
      start_new_game();
    }
    break;
  }

  update_animated_palettes();
  cps2::palette::commit();
}

int main() {
  cps2::video::init(cps2::LayerMask::Scroll3 | cps2::LayerMask::Scroll1 |
                    cps2::LayerMask::Obj);
  cps2::sprite::clear_all();

  constexpr uint16_t kBgNavy = cps2::rgb(0x01, 0x01, 0x03);
  cps2::video::set_background(kBgNavy);

  cps2::palette::set_entry(cps2::PalPage::Scroll1, kPalText, 1,
                           cps2::rgb(0x0f, 0x0f, 0x0f));
  cps2::palette::set_entry(cps2::PalPage::Scroll1, kPalGold, 1,
                           cps2::rgb(0x0f, 0x0d, 0x02));
  cps2::palette::set_entry(cps2::PalPage::Scroll1, kPalWall, 1,
                           cps2::rgb(0x03, 0x08, 0x0d));
  cps2::palette::set_entry(cps2::PalPage::Scroll1, kPalHead, 1,
                           cps2::rgb(0x09, 0x0f, 0x04));
  cps2::palette::set_entry(cps2::PalPage::Scroll1, kPalBodyA, 1,
                           cps2::rgb(0x02, 0x0c, 0x04));
  cps2::palette::set_entry(cps2::PalPage::Scroll1, kPalBodyB, 1,
                           cps2::rgb(0x01, 0x09, 0x03));
  cps2::palette::set_entry(cps2::PalPage::Scroll1, kPalApple, 1,
                           cps2::rgb(0x0f, 0x02, 0x02));
  cps2::palette::set_entry(cps2::PalPage::Scroll1, kPalBonus, 1,
                           cps2::rgb(0x04, 0x0f, 0x0f));
  cps2::palette::commit();

  cps2::Scroll1.clear_transparent();
  load_high_score_eeprom();
  draw_title_screen();

  cps2::sound::init();
  cps2::sound::set_volume(0x7fu);
  cps2::sound::play_bgm(THEME_ID);

  g_ready = true;

  for (;;) {
    cps2::halt_until_vblank();
  }
}

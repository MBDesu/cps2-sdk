#include "cps2_c.h"
#include "cps2.h"
#include "cps2_memops.h"

namespace {
cps2::Input g_c_input;
cps2::Input4P g_c_input4p;
cps2::SpriteBatch g_c_batch;
cps2::nvram::BusConfig g_c_nvram_bus;
cps2::Rng g_c_rng;

} // namespace

extern "C" __attribute__((weak)) void cps2_on_vblank(void) {}
extern "C" __attribute__((weak)) void cps2_on_raster(void) {}

void cps2::on_vblank() { cps2_on_vblank(); }
void cps2::on_raster() { cps2_on_raster(); }

extern "C" {

void cps2_halt_until_vblank(void) { cps2::halt_until_vblank(); }
uint32_t cps2_wait_vblank(void) { return cps2::wait_vblank(); }
uint32_t cps2_frame_count(void) { return cps2::frame_count(); }
uint32_t cps2_dropped_frames(void) { return cps2::dropped_frames(); }
void cps2_reset_dropped_frames(void) { cps2::reset_dropped_frames(); }
void cps2_panic(const char *msg) { cps2::panic(msg); }
void cps2_video_init(uint16_t mask) {
  cps2::video::init(static_cast<cps2::LayerMask>(mask));
}
void cps2_video_set_background(uint16_t color) {
  cps2::video::set_background(color);
}
void cps2_scroll2_pos(int16_t x, int16_t y) { cps2::set_scroll2_pos(x, y); }
void cps2_scroll3_pos(int16_t x, int16_t y) { cps2::set_scroll3_pos(x, y); }
void cps2_video_set_layer_order(uint8_t back_l0, uint8_t mid_l1, uint8_t front_l2,
                                uint8_t top_l3, uint16_t enable_mask) {
  cps2::video::set_layer_order(
      static_cast<cps2::LayerId>(back_l0), static_cast<cps2::LayerId>(mid_l1),
      static_cast<cps2::LayerId>(front_l2), static_cast<cps2::LayerId>(top_l3),
      static_cast<cps2::LayerMask>(enable_mask));
}
void cps2_video_set_layer_order_keep_mask(uint8_t back_l0, uint8_t mid_l1,
                                          uint8_t front_l2, uint8_t top_l3) {
  cps2::video::set_layer_order(
      static_cast<cps2::LayerId>(back_l0), static_cast<cps2::LayerId>(mid_l1),
      static_cast<cps2::LayerId>(front_l2), static_cast<cps2::LayerId>(top_l3));
}
void cps2_video_set_layer_priorities(uint8_t obj_pri, uint8_t scr1_pri,
                                     uint8_t scr2_pri, uint8_t scr3_pri) {
  cps2::video::set_layer_priorities(obj_pri, scr1_pri, scr2_pri, scr3_pri);
}
void cps2_video_set_priority_mask(uint8_t group_0_to_3, uint16_t mask) {
  cps2::video::set_priority_mask(group_0_to_3, mask);
}
void cps2_stars_set_enabled(bool stars1, bool stars2) {
  cps2::stars::set_enabled(stars1, stars2);
}
void cps2_stars_set_scroll(uint8_t layer_1_or_2, int16_t x, int16_t y) {
  cps2::stars::set_scroll(layer_1_or_2, x, y);
}

uint16_t cps2_pal_color(uint8_t r, uint8_t g, uint8_t b, uint8_t bright) {
  return cps2::rgb(r, g, b, bright);
}
void cps2_palette_set_backdrop(uint16_t c) { cps2::video::set_background(c); }
void cps2_palette_set_entry(uint8_t p, uint8_t s, uint8_t i, uint16_t c) {
  cps2::palette::set_entry(static_cast<cps2::PalPage>(p), s, i, c);
}
void cps2_palette_load(uint8_t p, uint8_t s, const uint16_t *c16) {
  cps2::palette::load(static_cast<cps2::PalPage>(p), s, c16);
}
void cps2_palette_set_active_bank(uint8_t bank) {
  cps2::palette::set_active_bank(bank);
}
void cps2_palette_commit_bank(uint8_t bank) {
  cps2::palette::commit_bank(bank);
}
void cps2_palette_set_brightness(uint8_t page, uint8_t slot, uint8_t level) {
  cps2::palette::set_brightness(static_cast<cps2::PalPage>(page), slot, level);
}
void cps2_palette_set_screen_brightness(uint8_t level) {
  cps2::palette::set_screen_brightness(level);
}
void cps2_palette_fade_toward(uint8_t page, uint8_t slot, const uint16_t *src16,
                              uint16_t target_color, uint8_t step_0_to_15) {
  cps2::palette::fade_toward(static_cast<cps2::PalPage>(page), slot, src16,
                             target_color, step_0_to_15);
}
void cps2_palette_cycle_range(uint8_t page, uint8_t slot, uint8_t first_entry,
                              uint8_t count, bool reverse) {
  cps2::palette::cycle_range(static_cast<cps2::PalPage>(page), slot,
                             first_entry, count, reverse);
}
void cps2_palette_commit(void) { cps2::palette::commit(); }

void cps2_scroll_clear(uint8_t p, uint16_t tile, uint8_t pal) {
  switch (p) {
  case 2:
    cps2::Scroll2.clear(tile, pal);
    break;
  case 3:
    cps2::Scroll3.clear(tile, pal);
    break;
  default:
    cps2::Scroll1.clear(tile, pal);
    break;
  }
}
void cps2_scroll_put(uint8_t p, int col, int row, uint16_t tile, uint8_t pal) {
  switch (p) {
  case 2:
    cps2::Scroll2.put(col, row, tile, pal);
    break;
  case 3:
    cps2::Scroll3.put(col, row, tile, pal);
    break;
  default:
    cps2::Scroll1.put(col, row, tile, pal);
    break;
  }
}
void cps2_scroll_print(uint8_t p, int col, int row, uint8_t pal,
                       const char *s) {
  switch (p) {
  case 2:
    cps2::Scroll2.print(col, row, pal, s);
    break;
  case 3:
    cps2::Scroll3.print(col, row, pal, s);
    break;
  default:
    cps2::Scroll1.print(col, row, pal, s);
    break;
  }
}
void cps2_scroll_print_hex(uint8_t p, int col, int row, uint8_t pal, uint32_t v,
                           int d) {
  switch (p) {
  case 2:
    cps2::Scroll2.print_hex(col, row, pal, v, d);
    break;
  case 3:
    cps2::Scroll3.print_hex(col, row, pal, v, d);
    break;
  default:
    cps2::Scroll1.print_hex(col, row, pal, v, d);
    break;
  }
}

void cps2_scroll_fill_rect(uint8_t p, int col, int row, int w, int h,
                           uint16_t tile, uint8_t pal) {
  switch (p) {
  case 2:
    cps2::Scroll2.fill_rect(col, row, w, h, tile, pal);
    break;
  case 3:
    cps2::Scroll3.fill_rect(col, row, w, h, tile, pal);
    break;
  default:
    cps2::Scroll1.fill_rect(col, row, w, h, tile, pal);
    break;
  }
}

void cps2_scroll_box(uint8_t p, int col, int row, int w, int h, uint8_t pal) {
  switch (p) {
  case 2:
    cps2::Scroll2.box(col, row, w, h, 0x0001u, pal);
    break;
  case 3:
    cps2::Scroll3.box(col, row, w, h, 0x0001u, pal);
    break;
  default:
    cps2::Scroll1.box(col, row, w, h, 0x0001u, pal);
    break;
  }
}

void cps2_scroll_print_uint(uint8_t p, int col, int row, uint8_t pal,
                            uint32_t v, int min_digits) {
  switch (p) {
  case 2:
    cps2::Scroll2.print_uint(col, row, pal, v, min_digits);
    break;
  case 3:
    cps2::Scroll3.print_uint(col, row, pal, v, min_digits);
    break;
  default:
    cps2::Scroll1.print_uint(col, row, pal, v, min_digits);
    break;
  }
}

void cps2_scroll_print_int(uint8_t p, int col, int row, uint8_t pal,
                           int32_t v, bool show_plus) {
  switch (p) {
  case 2:
    cps2::Scroll2.print_int(col, row, pal, v, show_plus);
    break;
  case 3:
    cps2::Scroll3.print_int(col, row, pal, v, show_plus);
    break;
  default:
    cps2::Scroll1.print_int(col, row, pal, v, show_plus);
    break;
  }
}

void cps2_text_set_color(uint32_t pal, uint16_t color) {
  cps2::text::set_color(pal, color);
}
void cps2_text_clear(uint8_t pal) { cps2::text::clear(pal); }
void cps2_text_clear_row(int row, uint8_t pal) {
  cps2::text::clear_row(row, pal);
}
void cps2_text_print(int col, int row, uint8_t pal, const char *str) {
  cps2::text::print(col, row, pal, str);
}
void cps2_text_print_centered(int row, uint8_t pal, const char *str) {
  cps2::text::print_centered(row, pal, str);
}
void cps2_text_print_uint(int col, int row, uint8_t pal, uint32_t value,
                          int min_digits) {
  cps2::text::print_uint(col, row, pal, value, min_digits);
}
void cps2_text_print_int(int col, int row, uint8_t pal, int32_t value,
                         bool show_plus, int min_digits) {
  cps2::text::print_int(col, row, pal, value, show_plus, min_digits);
}
void cps2_text_print_hex(int col, int row, uint8_t pal, uint32_t value,
                         int digits) {
  cps2::text::print_hex(col, row, pal, value, digits);
}

void cps2_batch_draw_meta(int16_t x, int16_t y, uint32_t first_tile,
                          uint8_t w_tiles, uint8_t h_tiles, uint8_t pal,
                          uint8_t prio, uint8_t flip) {
  g_c_batch.draw_meta(x, y, first_tile, w_tiles, h_tiles, pal, prio,
                      static_cast<cps2::SpriteFlip>(flip));
}

void cps2_anim_reset(Cps2SpriteAnim *a) {
  a->frame = 0;
  a->timer = 0;
  a->finished = false;
}

void cps2_anim_tick(Cps2SpriteAnim *a) {
  if (a->finished || a->frame_count <= 1 || a->ticks_per_frame == 0)
    return;
  if (++a->timer >= a->ticks_per_frame) {
    a->timer = 0;
    if (a->frame + 1 < a->frame_count) {
      ++a->frame;
    } else if (a->loop) {
      a->frame = 0;
    } else {
      a->finished = true;
    }
  }
}

uint32_t cps2_anim_tile(const Cps2SpriteAnim *a) {
  return a->base_tile + static_cast<uint32_t>(a->frame) * a->tiles_per_frame;
}

void cps2_input_poll(void) { g_c_input.poll(); }
bool cps2_input_held(uint16_t btn, int player) {
  return g_c_input.held(static_cast<cps2::Button>(btn), player);
}
bool cps2_input_held_all(uint16_t buttons, int player) {
  return g_c_input.held_all(buttons, player);
}
bool cps2_input_pressed(uint16_t btn, int player) {
  return g_c_input.pressed(static_cast<cps2::Button>(btn), player);
}

bool cps2_input_released(uint16_t button, int player) {
  return g_c_input.released(static_cast<cps2::Button>(button), player);
}

uint16_t cps2_input_held_mask(int player) {
  return g_c_input.held_mask(player);
}

uint16_t cps2_input_pressed_mask(int player) {
  return g_c_input.pressed_mask(player);
}

uint16_t cps2_input_released_mask(int player) {
  return g_c_input.released_mask(player);
}

bool cps2_input_sys_held(uint8_t sys_button) {
  return g_c_input.sys_held(static_cast<cps2::SysButton>(sys_button));
}

bool cps2_input_sys_pressed(uint8_t sys_button) {
  return g_c_input.sys_pressed(static_cast<cps2::SysButton>(sys_button));
}

void cps2_sprite_clear_all(void) { cps2::sprite::clear_all(); }
void cps2_sprite_set_global_offset(int16_t x, int16_t y) {
  cps2::sprite::set_global_offset(x, y);
}
void cps2_sprite_swap_banks(void) { cps2::sprite::swap_banks(); }
void cps2_batch_begin(void) { g_c_batch.begin(cps2::ObjBuffer::Front); }
void cps2_batch_begin_back(void) { g_c_batch.begin(cps2::ObjBuffer::Back); }
void cps2_batch_draw(int16_t x, int16_t y, uint32_t tile, uint8_t pal,
                     uint8_t prio, uint8_t flip) {
  g_c_batch.draw(x, y, tile, pal, prio, static_cast<cps2::SpriteFlip>(flip));
}
void cps2_batch_end(void) { g_c_batch.end(); }

bool cps2_sound_is_ready(void) { return cps2::sound::is_ready(); }

void cps2_sound_send_command(uint16_t cmd, uint8_t param) {
  cps2::sound::send_command(cmd, param);
}

void cps2_sound_play_sfx(uint16_t sfx_id, uint8_t pan) {
  cps2::sound::play_sfx(sfx_id, pan);
}

void cps2_sound_play_sfx_async(uint16_t sfx_id, uint8_t pan, uint8_t vol,
                               uint16_t pitch) {
  cps2::sound::play_sfx_async(sfx_id, pan, vol, pitch);
}

uint8_t cps2_sound_play_sfx_ex(uint16_t sfx_id, uint8_t pan, uint8_t vol,
                               uint16_t pitch) {
  return cps2::sound::play_sfx(sfx_id, pan, vol, pitch);
}

void cps2_sound_play_bgm(uint16_t bgm_id) { cps2::sound::play_bgm(bgm_id); }

void cps2_sound_play_seq(uint8_t seq_id) { cps2::sound::play_seq(seq_id); }

void cps2_sound_stop_seq(void) { cps2::sound::stop_seq(); }

void cps2_sound_stop_all(void) { cps2::sound::stop_all(); }

void cps2_sound_fade_out(uint8_t speed) { cps2::sound::fade_out(speed); }

void cps2_sound_set_volume(uint8_t volume) { cps2::sound::set_volume(volume); }

void cps2_sound_stop_channel(uint8_t ch) { cps2::sound::stop_channel(ch); }

void cps2_sound_set_channel_volume(uint8_t ch, uint8_t vol) {
  cps2::sound::set_channel_volume(ch, vol);
}

void cps2_sound_set_channel_pitch(uint8_t ch, uint16_t pitch) {
  cps2::sound::set_channel_pitch(ch, pitch);
}

bool cps2_sound_is_bgm_playing(void) { return cps2::sound::is_bgm_playing(); }
bool cps2_sound_is_seq_playing(void) { return cps2::sound::is_seq_playing(); }
bool cps2_sound_is_paused(void) { return cps2::sound::is_paused(); }
bool cps2_sound_is_fading(void) { return cps2::sound::is_fading(); }

uint8_t cps2_sound_pan_from_x(int16_t screen_x) {
  return cps2::sound::pan_from_x(screen_x);
}

void cps2_sound_play_sfx_at(uint16_t sfx_id, int16_t screen_x) {
  cps2::sound::play_sfx_at(sfx_id, screen_x);
}

void cps2_sound_init(void) { cps2::sound::init(); }

void cps2_sound_stop_bgm(void) { cps2::sound::stop_bgm(); }

void cps2_sound_pause(void) { cps2::sound::pause(); }

void cps2_sound_resume(void) { cps2::sound::resume(); }

void cps2_scroll_clear_transparent(uint8_t plane, uint8_t pal) {
  if (plane == 1) {
    cps2::Scroll1.clear_transparent(pal);
  } else if (plane == 2) {
    cps2::Scroll2.clear_transparent(pal);
  } else if (plane == 3) {
    cps2::Scroll3.clear_transparent(pal);
  }
}

void cps2_scroll_pos(uint8_t plane, int16_t x, int16_t y) {
  if (plane == 1) {
    cps2::Scroll1.set_pos(x, y);
  } else if (plane == 2) {
    cps2::Scroll2.set_pos(x, y);
  } else if (plane == 3) {
    cps2::Scroll3.set_pos(x, y);
  }
}

void cps2_batch_draw_sprite(const Cps2Sprite *spr) {
  if (!spr) {
    return;
  }
  const uint8_t w = (spr->w_tiles > 0u) ? spr->w_tiles : 1u;
  const uint8_t h = (spr->h_tiles > 0u) ? spr->h_tiles : 1u;
  if (w == 1u && h == 1u) {
    cps2_batch_draw(spr->x, spr->y, spr->tile, spr->palette, spr->priority,
                    spr->flip);
  } else {
    cps2_batch_draw_meta(spr->x, spr->y, spr->tile, w, h, spr->palette,
                         spr->priority, spr->flip);
  }
}

void cps2_meta_anim_init(Cps2SpriteAnim *anim, uint32_t base_tile,
                         uint16_t frame_count, uint8_t w_tiles, uint8_t h_tiles,
                         uint8_t ticks_per_frame, bool loop) {
  if (!anim) {
    return;
  }
  anim->base_tile = base_tile;
  anim->frame_count = frame_count;
  anim->tiles_per_frame =
      static_cast<uint16_t>(static_cast<uint16_t>(w_tiles) * h_tiles);
  anim->ticks_per_frame = ticks_per_frame;
  anim->loop = loop;
  anim->frame = 0;
  anim->timer = 0;
  anim->finished = false;
}

void cps2_palette_load_sheet(uint8_t page, uint8_t slot,
                             const Cps2TileSheet *sheet) {
  if (!sheet || !sheet->palette) {
    return;
  }
  cps2_palette_load(page, slot, sheet->palette);
}

uint32_t cps2_sheet_tile(const Cps2TileSheet *sheet, uint32_t offset) {
  if (!sheet) {
    return 0u;
  }
  const uint32_t clamped =
      (sheet->tile_count > 0u && offset >= sheet->tile_count)
          ? (sheet->tile_count - 1u)
          : offset;
  return sheet->first_tile + clamped;
}

void cps2_scroll_clear_sheet(uint8_t plane, const Cps2TileSheet *sheet,
                             uint8_t pal, uint32_t tile_offset) {
  cps2_scroll_clear(plane,
                    static_cast<uint16_t>(cps2_sheet_tile(sheet, tile_offset)),
                    pal);
}

void cps2_scroll_fill_rect_sheet(uint8_t plane, int col, int row, int width,
                                 int height, const Cps2TileSheet *sheet,
                                 uint32_t tile_offset, uint8_t pal) {
  cps2_scroll_fill_rect(
      plane, col, row, width, height,
      static_cast<uint16_t>(cps2_sheet_tile(sheet, tile_offset)), pal);
}

void cps2_nvram_set_bus(const Cps2NvramBusConfig *cfg) {
  if (!cfg) {
    g_c_nvram_bus = cps2::nvram::BusConfig{};
    return;
  }
  g_c_nvram_bus.base_mask = cfg->base_mask;
  g_c_nvram_bus.busy_flag_addr = cfg->busy_flag_addr;
  g_c_nvram_bus.shadow16_addr = cfg->shadow16_addr;
  g_c_nvram_bus.shadow16_mask = cfg->shadow16_mask;
  g_c_nvram_bus.shadow8_addr = cfg->shadow8_addr;
  g_c_nvram_bus.shadow8_or = cfg->shadow8_or;
}

uint8_t cps2_nvram_record_word_count(uint8_t payload_bytes) {
  return cps2::nvram::record_word_count(payload_bytes);
}

uint16_t cps2_nvram_read_word(uint8_t word_addr) {
  return cps2::nvram::read_word(word_addr, g_c_nvram_bus);
}

void cps2_nvram_write_word(uint8_t word_addr, uint16_t value) {
  cps2::nvram::write_word(word_addr, value, g_c_nvram_bus);
}

void cps2_nvram_read_words(uint8_t word_start, uint16_t *dst,
                           uint8_t word_count) {
  cps2::nvram::read_words(word_start, dst, word_count, g_c_nvram_bus);
}

void cps2_nvram_write_words(uint8_t word_start, const uint16_t *src,
                            uint8_t word_count) {
  cps2::nvram::write_words(word_start, src, word_count, g_c_nvram_bus);
}

void cps2_nvram_read_bytes(uint8_t byte_offset, void *dst, uint8_t byte_count) {
  cps2::nvram::read_bytes(byte_offset, dst, byte_count, g_c_nvram_bus);
}

void cps2_nvram_write_bytes(uint8_t byte_offset, const void *src,
                            uint8_t byte_count) {
  cps2::nvram::write_bytes(byte_offset, src, byte_count, g_c_nvram_bus);
}

void cps2_nvram_erase_word(uint8_t word_addr) {
  cps2::nvram::erase_word(word_addr, g_c_nvram_bus);
}

void cps2_nvram_erase_all(void) { cps2::nvram::erase_all(g_c_nvram_bus); }

bool cps2_nvram_load_record(uint8_t word_start, uint8_t magic, void *dst,
                            uint8_t payload_bytes) {
  return cps2::nvram::load_record_bytes(word_start, magic, dst, payload_bytes,
                                        g_c_nvram_bus);
}

bool cps2_nvram_save_record(uint8_t word_start, uint8_t magic, const void *src,
                            uint8_t payload_bytes) {
  return cps2::nvram::save_record_bytes(word_start, magic, src, payload_bytes,
                                        g_c_nvram_bus);
}

int16_t cps2_sin_raw(uint8_t angle) { return cps2::math::sin_raw(angle); }
int16_t cps2_cos_raw(uint8_t angle) { return cps2::math::cos_raw(angle); }
uint8_t cps2_atan2_u8(int16_t dy, int16_t dx) {
  return cps2::math::atan2_u8(dy, dx);
}
cps2_fx16_t cps2_fx16_mul(cps2_fx16_t a, cps2_fx16_t b) {
  return (cps2::fx16::from_raw(a) * cps2::fx16::from_raw(b)).raw;
}
cps2_fx32_t cps2_fx32_mul(cps2_fx32_t a, cps2_fx32_t b) {
  return (cps2::fx32::from_raw(a) * cps2::fx32::from_raw(b)).raw;
}
int16_t cps2_lerp_i16(int16_t a, int16_t b, uint16_t t_0_to_256) {
  return cps2::lerp_i16(a, b, t_0_to_256);
}
void cps2_rng_seed(uint32_t s) { g_c_rng.seed(s); }
uint32_t cps2_rng_u32(void) { return g_c_rng.next_u32(); }
uint16_t cps2_rng_range(uint16_t max_excl) { return g_c_rng.range(max_excl); }

void cps2_scroll_blit_column(uint8_t plane, int32_t world_col,
                             int32_t world_row_top, uint16_t count,
                             const Cps2Tilemap *map) {
  const cps2::Tilemap cpp_map{
      map->width, map->height,
      reinterpret_cast<const cps2::TileCell *>(map->cells)};
  switch (plane) {
  case 2:
    cps2::Scroll2.blit_column(world_col, world_row_top, count, cpp_map);
    break;
  case 3:
    cps2::Scroll3.blit_column(world_col, world_row_top, count, cpp_map);
    break;
  default:
    cps2::Scroll1.blit_column(world_col, world_row_top, count, cpp_map);
    break;
  }
}

void cps2_scroll_blit_row(uint8_t plane, int32_t world_col_left,
                          int32_t world_row, uint16_t count,
                          const Cps2Tilemap *map) {
  const cps2::Tilemap cpp_map{
      map->width, map->height,
      reinterpret_cast<const cps2::TileCell *>(map->cells)};
  switch (plane) {
  case 2:
    cps2::Scroll2.blit_row(world_col_left, world_row, count, cpp_map);
    break;
  case 3:
    cps2::Scroll3.blit_row(world_col_left, world_row, count, cpp_map);
    break;
  default:
    cps2::Scroll1.blit_row(world_col_left, world_row, count, cpp_map);
    break;
  }
}

void cps2_batch_draw_block(const Cps2SpriteBlockSheet *sheet, uint16_t frame,
                           int16_t x, int16_t y, uint8_t palette,
                           uint8_t priority, uint8_t flip) {
  const cps2::SpriteBlockSheet cpp_sheet{
      sheet->first_tile,  sheet->block_w,      sheet->block_h,
      sheet->frame_count, sheet->frame_stride, sheet->palette};
  g_c_batch.draw_block(cpp_sheet, frame, x, y, palette, priority,
                       static_cast<cps2::SpriteFlip>(flip));
}

void cps2_raster_set_callback(void (*fn)(void)) {
  cps2::raster::set_callback(fn);
}
void cps2_raster_set_scanline(uint16_t visible_line, uint8_t counter,
                              bool reload_now) {
  cps2::raster::set_scanline(visible_line, counter, reload_now);
}
void cps2_raster_set_relative_scanline(uint16_t delta_lines, uint8_t counter) {
  cps2::raster::set_relative_scanline(delta_lines, counter);
}
void cps2_raster_disable(uint8_t counter) { cps2::raster::disable(counter); }
void cps2_raster_set_hpos_delay(uint16_t pixels) {
  cps2::raster::set_hpos_delay(pixels);
}
void cps2_rowscroll_enable(uint16_t start_line) {
  cps2::rowscroll::enable(cps2::kRowScrollRamAddr, start_line);
}
void cps2_rowscroll_disable(void) { cps2::rowscroll::disable(); }
void cps2_rowscroll_clear(void) { cps2::rowscroll::clear(); }
void cps2_rowscroll_set_line(uint16_t visible_y, int16_t dx) {
  cps2::rowscroll::set_line(visible_y, dx);
}
void cps2_rowscroll_fill_sine(uint8_t phase, int16_t amplitude,
                              uint8_t freq_step, uint16_t y0,
                              uint16_t y1_excl) {
  cps2::rowscroll::fill_sine_wave(phase, amplitude, freq_step, y0, y1_excl);
}
void cps2_rowscroll_fill_linear(int16_t dx_top, int16_t dx_bottom, uint16_t y0,
                                uint16_t y1_excl) {
  cps2::rowscroll::fill_linear(dx_top, dx_bottom, y0, y1_excl);
}
void cps2_rowscroll_fill_perspective(int16_t camera_x, int16_t top_scale_q8,
                                     int16_t bottom_scale_q8, uint16_t y0,
                                     uint16_t y1_excl) {
  cps2::rowscroll::fill_perspective(camera_x, top_scale_q8, bottom_scale_q8,
                                    y0, y1_excl);
}
uint16_t cps2_raster_current_scanline(void) {
  return cps2::raster::current_mame_scanline();
}
void cps2_debug_set_raster_bar(uint16_t color) {
  cps2::debug::set_raster_bar(color);
}

void cps2_prof_init_hw(uint8_t counter, bool reset_hpos) {
  cps2::prof::init_hw(counter, reset_hpos);
}
uint32_t cps2_prof_now_ticks4(uint8_t counter, uint8_t hpos_reload) {
  return cps2::prof::now_ticks4(counter, hpos_reload);
}
uint32_t cps2_prof_delta_ticks4(uint32_t start_t4, uint32_t end_t4) {
  return cps2::prof::delta_ticks4(start_t4, end_t4);
}
uint16_t cps2_prof_now_scanline(uint8_t counter) {
  return cps2::prof::now_scanline(counter);
}
uint16_t cps2_prof_delta_scanlines(uint16_t start_line, uint16_t end_line) {
  return cps2::prof::delta_scanlines(start_line, end_line);
}
uint32_t cps2_prof_ticks4_to_cycles(uint32_t ticks4) {
  return cps2::prof::ticks4_to_cycles(ticks4);
}
uint32_t cps2_prof_ticks4_to_us(uint32_t ticks4) {
  return cps2::prof::ticks4_to_us(ticks4);
}
uint16_t cps2_prof_ticks4_to_lines(uint32_t ticks4) {
  return cps2::prof::ticks4_to_lines(ticks4);
}
uint16_t cps2_prof_ticks4_to_pct_x10(uint32_t ticks4) {
  return cps2::prof::ticks4_to_pct_x10(ticks4);
}

void cps2_board_set_coin_counter(uint8_t player, bool active) {
  cps2::board::set_coin_counter(player, active);
}
void cps2_board_set_coin_lockout(uint8_t player, bool locked) {
  cps2::board::set_coin_lockout(player, locked);
}
void cps2_input4p_poll(void) { g_c_input4p.poll(); }
bool cps2_input4p_held(uint16_t button, int player_3_or_4) {
  return g_c_input4p.held(static_cast<cps2::Button>(button), player_3_or_4);
}
bool cps2_input4p_pressed(uint16_t button, int player_3_or_4) {
  return g_c_input4p.pressed(static_cast<cps2::Button>(button), player_3_or_4);
}

} // extern "C"

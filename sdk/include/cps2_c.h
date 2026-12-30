#pragma once
#ifndef CPS2_SDK_CPS2_C_MODULE
#define CPS2_SDK_CPS2_C_MODULE
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Layer masks
enum {
  CPS2_LAYER_OBJ = 1u << 0,
  CPS2_LAYER_SCR1 = 1u << 1,
  CPS2_LAYER_SCR2 = 1u << 2,
  CPS2_LAYER_SCR3 = 1u << 3,
  CPS2_LAYER_ALL = 0x0fu
};

// Palette pages
enum {
  CPS2_PAL_OBJ = 0,
  CPS2_PAL_SCR1 = 1,
  CPS2_PAL_SCR2 = 2,
  CPS2_PAL_SCR3 = 3
};

// Buttons
enum {
  CPS2_BTN_RIGHT = 1u << 0,
  CPS2_BTN_LEFT = 1u << 1,
  CPS2_BTN_DOWN = 1u << 2,
  CPS2_BTN_UP = 1u << 3,
  CPS2_BTN_B1 = 1u << 4,
  CPS2_BTN_B2 = 1u << 5,
  CPS2_BTN_B3 = 1u << 6,
  CPS2_BTN_B4 = 1u << 7,
  CPS2_BTN_B5 = 1u << 8,
  CPS2_BTN_B6 = 1u << 9,
  CPS2_BTN_START = 1u << 10,
  CPS2_BTN_COIN = 1u << 11
};

// System buttons
enum { CPS2_SYS_SERVICE = 1u << 0, CPS2_SYS_TEST = 1u << 1 };

// Viewport constants
enum {
  CPS2_SCR1_LEFT = 8,
  CPS2_SCR1_TOP = 2,
  CPS2_SCR1_COLS = 48,
  CPS2_SCR1_ROWS = 28,
};

// Sprite flip flags
enum {
  CPS2_SPR_NONE = 0u,
  CPS2_SPR_FLIP_X = 1u << 0,
  CPS2_SPR_FLIP_Y = 1u << 1,
  CPS2_SPR_FLIP_XY = 3u
};

typedef struct Cps2SpriteAnim {
  uint32_t base_tile;
  uint16_t frame_count;
  uint16_t tiles_per_frame;
  uint8_t ticks_per_frame;
  bool loop;
  uint16_t frame;
  uint8_t timer;
  bool finished;
} Cps2SpriteAnim;

void cps2_scroll_fill_rect(uint8_t plane, int col, int row, int width,
                           int height, uint16_t tile, uint8_t pal);
void cps2_scroll_box(uint8_t plane, int col, int row, int width, int height,
                     uint8_t pal);
void cps2_scroll_print_uint(uint8_t plane, int col, int row, uint8_t pal,
                            uint32_t value, int min_digits);
void cps2_scroll_print_int(uint8_t plane, int col, int row, uint8_t pal,
                           int32_t value, bool show_plus);

void cps2_batch_draw_meta(int16_t x, int16_t y, uint32_t first_tile,
                          uint8_t w_tiles, uint8_t h_tiles, uint8_t pal,
                          uint8_t prio, uint8_t flip);
void cps2_anim_reset(Cps2SpriteAnim *anim);
void cps2_anim_tick(Cps2SpriteAnim *anim);
uint32_t cps2_anim_tile(const Cps2SpriteAnim *anim);

// User-implemented VBlank callback
void cps2_on_vblank(void);

// System and Video
void cps2_halt_until_vblank(void);
uint32_t cps2_wait_vblank(void);
uint32_t cps2_frame_count(void);
uint32_t cps2_dropped_frames(void);
void cps2_reset_dropped_frames(void);
void cps2_panic(const char *msg);
void cps2_video_init(uint16_t layer_mask);
void cps2_video_set_background(uint16_t color);
void cps2_scroll2_pos(int16_t x, int16_t y);
void cps2_scroll3_pos(int16_t x, int16_t y);
void cps2_video_set_layer_order(uint8_t back_l0, uint8_t mid_l1, uint8_t front_l2,
                                uint8_t top_l3, uint16_t enable_mask);
void cps2_video_set_layer_order_keep_mask(uint8_t back_l0, uint8_t mid_l1,
                                          uint8_t front_l2, uint8_t top_l3);
void cps2_video_set_layer_priorities(uint8_t obj_pri, uint8_t scr1_pri,
                                     uint8_t scr2_pri, uint8_t scr3_pri);
void cps2_video_set_priority_mask(uint8_t group_0_to_3, uint16_t mask);
void cps2_stars_set_enabled(bool stars1, bool stars2);
void cps2_stars_set_scroll(uint8_t layer_1_or_2, int16_t x, int16_t y);

// Palette
typedef struct Cps2TileSheet {
  uint32_t first_tile;
  uint32_t tile_count;
  const uint16_t *palette;
} Cps2TileSheet;

typedef struct Cps2SpriteBlockSheet {
  uint32_t first_tile;
  uint8_t block_w;
  uint8_t block_h;
  uint16_t frame_count;
  uint32_t frame_stride;
  const uint16_t *palette;
} Cps2SpriteBlockSheet;

typedef struct Cps2TileCell {
  uint16_t tile;
  uint16_t attr;
} Cps2TileCell;

typedef struct Cps2Tilemap {
  uint16_t width;
  uint16_t height;
  const Cps2TileCell *cells;
} Cps2Tilemap;

void cps2_palette_load_sheet(uint8_t page, uint8_t slot,
                             const Cps2TileSheet *sheet);
uint16_t cps2_pal_color(uint8_t r, uint8_t g, uint8_t b, uint8_t bright);
static inline uint16_t cps2_pal_rgb8(uint8_t r8, uint8_t g8, uint8_t b8,
                                     uint8_t bright) {
  return (uint16_t)((((uint16_t)(bright & 0x0fu)) << 12) |
                    (((uint16_t)((r8 >> 4) & 0x0fu)) << 8) |
                    (((uint16_t)((g8 >> 4) & 0x0fu)) << 4) |
                    ((uint16_t)((b8 >> 4) & 0x0fu)));
}
static inline uint16_t cps2_pal_rgb24(uint32_t hex_rrggbb, uint8_t bright) {
  return cps2_pal_rgb8((uint8_t)(hex_rrggbb >> 16),
                       (uint8_t)(hex_rrggbb >> 8), (uint8_t)hex_rrggbb, bright);
}
void cps2_palette_set_backdrop(uint16_t color);
void cps2_palette_set_entry(uint8_t page, uint8_t slot, uint8_t index,
                            uint16_t color);
void cps2_palette_load(uint8_t page, uint8_t slot, const uint16_t *colors16);
void cps2_palette_set_active_bank(uint8_t bank);
void cps2_palette_commit_bank(uint8_t bank);
void cps2_palette_set_brightness(uint8_t page, uint8_t slot, uint8_t level);
void cps2_palette_set_screen_brightness(uint8_t level);
void cps2_palette_fade_toward(uint8_t page, uint8_t slot, const uint16_t *src16,
                              uint16_t target_color, uint8_t step_0_to_15);
void cps2_palette_cycle_range(uint8_t page, uint8_t slot, uint8_t first_entry,
                              uint8_t count, bool reverse);
void cps2_palette_commit(void);

// Scroll Planes (1, 2, 3)
void cps2_scroll_clear(uint8_t plane, uint16_t tile, uint8_t pal);
void cps2_scroll_put(uint8_t plane, int col, int row, uint16_t tile,
                     uint8_t pal);
void cps2_scroll_print(uint8_t plane, int col, int row, uint8_t pal,
                       const char *str);
void cps2_scroll_print_hex(uint8_t plane, int col, int row, uint8_t pal,
                           uint32_t val, int digits);

// Screen-relative Scroll1 text helpers (visible 48x28 coordinates: 0..47, 0..27)
void cps2_text_set_color(uint32_t pal, uint16_t color);
void cps2_text_clear(uint8_t pal);
void cps2_text_clear_row(int row, uint8_t pal);
void cps2_text_print(int col, int row, uint8_t pal, const char *str);
void cps2_text_print_centered(int row, uint8_t pal, const char *str);
void cps2_text_print_uint(int col, int row, uint8_t pal, uint32_t value,
                          int min_digits);
void cps2_text_print_int(int col, int row, uint8_t pal, int32_t value,
                         bool show_plus, int min_digits);
void cps2_text_print_hex(int col, int row, uint8_t pal, uint32_t value,
                         int digits);

// Input
void cps2_input_poll(void);
bool cps2_input_held(uint16_t button, int player);
bool cps2_input_held_all(uint16_t buttons, int player);
bool cps2_input_pressed(uint16_t button, int player);
bool cps2_input_released(uint16_t button, int player);
uint16_t cps2_input_held_mask(int player);
uint16_t cps2_input_pressed_mask(int player);
uint16_t cps2_input_released_mask(int player);
bool cps2_input_sys_held(uint8_t sys_button);
bool cps2_input_sys_pressed(uint8_t sys_button);

// Sprites
typedef struct Cps2Sprite {
  int16_t x;
  int16_t y;
  uint32_t tile;
  uint8_t palette;
  uint8_t priority;
  uint8_t w_tiles;
  uint8_t h_tiles;
  uint8_t flip;
} Cps2Sprite;

void cps2_batch_draw_sprite(const Cps2Sprite *spr);

void cps2_scroll_clear_transparent(uint8_t plane, uint8_t pal);
void cps2_scroll_pos(uint8_t plane, int16_t x, int16_t y);
void cps2_meta_anim_init(Cps2SpriteAnim *anim, uint32_t base_tile,
                         uint16_t frame_count, uint8_t w_tiles, uint8_t h_tiles,
                         uint8_t ticks_per_frame, bool loop);
void cps2_sprite_clear_all(void);
void cps2_sprite_set_global_offset(int16_t x, int16_t y);
void cps2_sprite_swap_banks(void);
void cps2_batch_begin(void);
void cps2_batch_begin_back(void);
void cps2_batch_draw(int16_t x, int16_t y, uint32_t tile, uint8_t pal,
                     uint8_t prio, uint8_t flip);
void cps2_batch_end(void);
uint32_t cps2_sheet_tile(const Cps2TileSheet *sheet, uint32_t offset);
void cps2_scroll_clear_sheet(uint8_t plane, const Cps2TileSheet *sheet,
                             uint8_t pal, uint32_t tile_offset);
void cps2_scroll_fill_rect_sheet(uint8_t plane, int col, int row, int width,
                                 int height, const Cps2TileSheet *sheet,
                                 uint32_t tile_offset, uint8_t pal);
void cps2_scroll_blit_column(uint8_t plane, int32_t world_col,
                             int32_t world_row_top, uint16_t count,
                             const Cps2Tilemap *map);
void cps2_scroll_blit_row(uint8_t plane, int32_t world_col_left,
                          int32_t world_row, uint16_t count,
                          const Cps2Tilemap *map);
void cps2_batch_draw_block(const Cps2SpriteBlockSheet *sheet, uint16_t frame,
                           int16_t x, int16_t y, uint8_t palette,
                           uint8_t priority, uint8_t flip);

// Audio
enum {
  CPS2_PAN_LEFT = 0x00u,
  CPS2_PAN_CENTER = 0x10u,
  CPS2_PAN_RIGHT = 0x20u,
};

enum {
  CPS2_SOUND_CMD_STOP_ALL = 0xff00u,
  CPS2_SOUND_CMD_FADE_OUT = 0xff01u,
  CPS2_SOUND_CMD_PAUSE = 0xff02u,
  CPS2_SOUND_CMD_RESUME = 0xff03u,
  CPS2_SOUND_CMD_STOP_BGM = 0xff04u,
  CPS2_SOUND_CMD_STOP_CHANNEL = 0xff05u,
  CPS2_SOUND_CMD_SET_CH_VOL = 0xff06u,
  CPS2_SOUND_CMD_SET_CH_PITCH = 0xff07u,
  CPS2_SOUND_CMD_PLAY_SEQ = 0xff08u,
  CPS2_SOUND_CMD_STOP_SEQ = 0xff09u,
  CPS2_SOUND_CMD_STEREO = 0xff10u,
  CPS2_SOUND_CMD_MONO = 0xff11u,
};

void cps2_sound_init(void);
uint8_t cps2_sound_pan_from_x(int16_t screen_x);
void cps2_sound_play_sfx_at(uint16_t sfx_id, int16_t screen_x);
bool cps2_sound_is_ready(void);
void cps2_sound_send_command(uint16_t cmd, uint8_t param);
void cps2_sound_play_sfx(uint16_t sfx_id, uint8_t pan);
void cps2_sound_play_sfx_async(uint16_t sfx_id, uint8_t pan, uint8_t vol,
                               uint16_t pitch);
uint8_t cps2_sound_play_sfx_ex(uint16_t sfx_id, uint8_t pan, uint8_t vol,
                               uint16_t pitch);
void cps2_sound_play_bgm(uint16_t bgm_id);
void cps2_sound_play_seq(uint8_t seq_id);
void cps2_sound_stop_seq(void);
void cps2_sound_stop_all(void);
void cps2_sound_fade_out(uint8_t speed);
void cps2_sound_set_volume(uint8_t volume);
void cps2_sound_stop_bgm(void);
void cps2_sound_stop_channel(uint8_t ch);
void cps2_sound_set_channel_volume(uint8_t ch, uint8_t vol);
void cps2_sound_set_channel_pitch(uint8_t ch, uint16_t pitch);
bool cps2_sound_is_bgm_playing(void);
bool cps2_sound_is_seq_playing(void);
bool cps2_sound_is_paused(void);
bool cps2_sound_is_fading(void);
void cps2_sound_pause(void);
void cps2_sound_resume(void);

// NVRAM / 93C46 EEPROM (64 x 16-bit words = 128 bytes)
enum {
  CPS2_NVRAM_WORDS = 64u,
  CPS2_NVRAM_BYTES = 128u,
};

typedef struct Cps2NvramBusConfig {
  uint16_t base_mask;
  uint32_t busy_flag_addr;
  uint32_t shadow16_addr;
  uint16_t shadow16_mask;
  uint32_t shadow8_addr;
  uint8_t shadow8_or;
} Cps2NvramBusConfig;

void cps2_nvram_set_bus(const Cps2NvramBusConfig *cfg);
uint8_t cps2_nvram_record_word_count(uint8_t payload_bytes);
uint16_t cps2_nvram_read_word(uint8_t word_addr);
void cps2_nvram_write_word(uint8_t word_addr, uint16_t value);
void cps2_nvram_read_words(uint8_t word_start, uint16_t *dst,
                           uint8_t word_count);
void cps2_nvram_write_words(uint8_t word_start, const uint16_t *src,
                            uint8_t word_count);
void cps2_nvram_read_bytes(uint8_t byte_offset, void *dst, uint8_t byte_count);
void cps2_nvram_write_bytes(uint8_t byte_offset, const void *src,
                            uint8_t byte_count);
void cps2_nvram_erase_word(uint8_t word_addr);
void cps2_nvram_erase_all(void);
bool cps2_nvram_load_record(uint8_t word_start, uint8_t magic, void *dst,
                            uint8_t payload_bytes);
bool cps2_nvram_save_record(uint8_t word_start, uint8_t magic, const void *src,
                            uint8_t payload_bytes);

// Math and Fixed-point (Q8.8 fx16, Q16.16 fx32, trig LUTs, PRNG)
typedef int16_t cps2_fx16_t;
typedef int32_t cps2_fx32_t;
int16_t cps2_sin_raw(uint8_t angle);
int16_t cps2_cos_raw(uint8_t angle);
uint8_t cps2_atan2_u8(int16_t dy, int16_t dx);
cps2_fx16_t cps2_fx16_mul(cps2_fx16_t a, cps2_fx16_t b);
cps2_fx32_t cps2_fx32_mul(cps2_fx32_t a, cps2_fx32_t b);
int16_t cps2_lerp_i16(int16_t a, int16_t b, uint16_t t_0_to_256);
void cps2_rng_seed(uint32_t s);
uint32_t cps2_rng_u32(void);
uint16_t cps2_rng_range(uint16_t max_excl);

// Raster IRQs and Scroll 2 Row-Scroll
void cps2_on_raster(void);
void cps2_raster_set_callback(void (*fn)(void));
void cps2_raster_set_scanline(uint16_t visible_line, uint8_t counter,
                              bool reload_now);
void cps2_raster_set_relative_scanline(uint16_t delta_lines, uint8_t counter);
void cps2_raster_disable(uint8_t counter);
void cps2_raster_set_hpos_delay(uint16_t pixels);
void cps2_rowscroll_enable(uint16_t start_line);
void cps2_rowscroll_disable(void);
void cps2_rowscroll_clear(void);
void cps2_rowscroll_set_line(uint16_t visible_y, int16_t dx);
void cps2_rowscroll_fill_sine(uint8_t phase, int16_t amplitude,
                              uint8_t freq_step, uint16_t y0,
                              uint16_t y1_excl);
void cps2_rowscroll_fill_linear(int16_t dx_top, int16_t dx_bottom, uint16_t y0,
                                uint16_t y1_excl);
void cps2_rowscroll_fill_perspective(int16_t camera_x, int16_t top_scale_q8,
                                     int16_t bottom_scale_q8, uint16_t y0,
                                     uint16_t y1_excl);
uint16_t cps2_raster_current_scanline(void);
void cps2_debug_set_raster_bar(uint16_t color);

// Hardware Profiler (CPS-B Raster Counters)
void cps2_prof_init_hw(uint8_t counter, bool reset_hpos);
uint32_t cps2_prof_now_ticks4(uint8_t counter, uint8_t hpos_reload);
uint32_t cps2_prof_delta_ticks4(uint32_t start_t4, uint32_t end_t4);
uint16_t cps2_prof_now_scanline(uint8_t counter);
uint16_t cps2_prof_delta_scanlines(uint16_t start_line, uint16_t end_line);
uint32_t cps2_prof_ticks4_to_cycles(uint32_t ticks4);
uint32_t cps2_prof_ticks4_to_us(uint32_t ticks4);
uint16_t cps2_prof_ticks4_to_lines(uint32_t ticks4);
uint16_t cps2_prof_ticks4_to_pct_x10(uint32_t ticks4);

// Board Output and 3P/4P
void cps2_board_set_coin_counter(uint8_t player, bool active);
void cps2_board_set_coin_lockout(uint8_t player, bool locked);
void cps2_input4p_poll(void);
bool cps2_input4p_held(uint16_t button, int player_3_or_4);
bool cps2_input4p_pressed(uint16_t button, int player_3_or_4);

#ifdef __cplusplus
}
#endif
#endif

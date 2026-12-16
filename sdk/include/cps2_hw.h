#pragma once
#ifndef CPS2_SDK_HW_HPP
#define CPS2_SDK_HW_HPP

#include <stdint.h>

extern "C" {
extern volatile uint32_t __cps2_frame_count;
extern volatile uint32_t __cps2_dropped_frames;
extern volatile uint32_t __cps2_last_wait_frame;
extern volatile uint16_t __cps2_vblank_flag;
extern volatile uint32_t __cps2_raster_cb;
}

namespace cps2 {

inline constexpr int kScreenWidth = 384;
inline constexpr int kScreenHeight = 224;

inline constexpr int kScr1Left = 8;
inline constexpr int kScr1Top = 2;
inline constexpr int kScr1Cols = 48;
inline constexpr int kScr1Rows = 28;

struct CpsARegs {
  volatile uint16_t obj_base;        /* +$00: $800100 */
  volatile uint16_t scroll1_base;    /* +$02: $800102 */
  volatile uint16_t scroll2_base;    /* +$04: $800104 */
  volatile uint16_t scroll3_base;    /* +$06: $800106 */
  volatile uint16_t rowscroll_base;  /* +$08: $800108 */
  volatile uint16_t palette_base;    /* +$0a: $80010a */
  volatile uint16_t scroll1_x;       /* +$0c: $80010c */
  volatile uint16_t scroll1_y;       /* +$0e: $80010e */
  volatile uint16_t scroll2_x;       /* +$10: $800110 */
  volatile uint16_t scroll2_y;       /* +$12: $800112 */
  volatile uint16_t scroll3_x;       /* +$14: $800114 */
  volatile uint16_t scroll3_y;       /* +$16: $800116 */
  volatile uint16_t stars1_x;        /* +$18: $800118 */
  volatile uint16_t stars1_y;        /* +$1a: $80011a */
  volatile uint16_t stars2_x;        /* +$1c: $80011c */
  volatile uint16_t stars2_y;        /* +$1e: $80011e */
  volatile uint16_t rowscroll_start; /* +$20: $800120 */
  volatile uint16_t video_ctrl;      /* +$22: $800122 */
};

struct CpsBRegs {
  volatile uint16_t mult1;       /* +$00: $800140 */
  volatile uint16_t mult2;       /* +$02: $800142 */
  volatile uint16_t mult_res_lo; /* +$04: $800144 */
  volatile uint16_t mult_res_hi; /* +$06: $800146 */
  uint16_t _pad0[3];             /* +$08..+$0c */
  volatile uint16_t raster_hpos; /* +$0e: $80014e (counter #2, 2-px units) */
  volatile uint16_t raster_cnt0; /* +$10: $800150 (counter #0, bit15=reload) */
  volatile uint16_t raster_cnt1; /* +$12: $800152 (counter #1, bit15=reload) */
  uint16_t _pad1[9];             /* +$14..+$24 */
  volatile uint16_t layer_ctrl;  /* +$26: $800166 */
  volatile uint16_t pri_mask[4]; /* +$28..+$2e: $800168..$80016e */
  volatile uint16_t pal_ctrl;    /* +$30: $800170 */
  volatile uint16_t board_id;    /* +$32: $800172 */
};
static_assert(__builtin_offsetof(CpsBRegs, layer_ctrl) == 0x26);

struct Cps2ObjRegs {
  volatile uint16_t obj_base;  /* +$00: $400000 */
  uint16_t _pad0;              /* +$02: $400002 */
  volatile uint16_t obj_pri;   /* +$04: $400004 (layer priority thresholds) */
  uint16_t _pad1;              /* +$06: $400006 */
  volatile int16_t obj_x_ofs;  /* +$08: $400008 (signed global X offset) */
  volatile int16_t obj_y_ofs;  /* +$0a: $40000a (signed global Y offset) */
  uint16_t _pad2[2];           /* +$0c..+$0e */
};
static_assert(sizeof(Cps2ObjRegs) == 16u);

inline constexpr uint32_t kPaletteBank0Addr = 0x900000u;
inline constexpr uint32_t kPaletteBank1Addr = 0x902000u;
inline constexpr uint32_t kRowScrollRamAddr = 0x910000u;
inline constexpr uint32_t kObjRamFrontAddr = 0x700000u;
inline constexpr uint32_t kObjRamBackAddr = 0x708000u;

inline CpsARegs &cpsa() { return *reinterpret_cast<CpsARegs *>(0x800100u); }

inline CpsBRegs &cpsb() { return *reinterpret_cast<CpsBRegs *>(0x800140u); }

inline Cps2ObjRegs &cps2_obj() {
  return *reinterpret_cast<Cps2ObjRegs *>(0x400000u);
}

inline volatile uint16_t &reg_in0() {
  return *reinterpret_cast<volatile uint16_t *>(0x804000u);
}

inline volatile uint16_t &reg_in1() {
  return *reinterpret_cast<volatile uint16_t *>(0x804010u);
}

inline volatile uint16_t &reg_in2() {
  return *reinterpret_cast<volatile uint16_t *>(0x804020u);
}

inline volatile uint16_t &reg_in3() {
  return *reinterpret_cast<volatile uint16_t *>(0x804030u);
}

inline volatile uint16_t &reg_board_out() {
  return *reinterpret_cast<volatile uint16_t *>(0x804040u);
}

inline volatile uint16_t &reg_obj_bank() {
  return *reinterpret_cast<volatile uint16_t *>(0x8040e0u);
}

inline volatile uint16_t &reg_obj_pri() {
  return cps2_obj().obj_pri;
}

inline volatile uint16_t *gfx_ram() {
  return reinterpret_cast<volatile uint16_t *>(0x900000u);
}

inline volatile uint16_t *obj_ram() {
  return reinterpret_cast<volatile uint16_t *>(kObjRamFrontAddr);
}

inline volatile uint16_t *obj_ram_back() {
  return reinterpret_cast<volatile uint16_t *>(kObjRamBackAddr);
}

namespace board {

// Bit assignments on CPS2 $804040 board output latch (write-only on HW):
// bit 3 (0x0008): Z80 reset release (1 = running, 0 = held in reset)
// bits 0..2: EEPROM CS/CLK/DI; bits 4..5: coin counters; bits 6..7: coin lockouts
inline uint16_t &shadow_latch() {
  static uint16_t state = 0x0808u; // Z80 running on both high/low byte
  return state;
}

inline void write_latch(uint16_t val) {
  shadow_latch() = val;
  reg_board_out() = val;
}

inline void set_coin_counter(uint8_t player, bool active) {
  const uint16_t bit = static_cast<uint16_t>(1u << (4u + (player & 1u)));
  uint16_t v = shadow_latch();
  v = active ? static_cast<uint16_t>(v | bit) : static_cast<uint16_t>(v & ~bit);
  write_latch(v);
}

inline void set_coin_lockout(uint8_t player, bool locked) {
  const uint16_t bit = static_cast<uint16_t>(1u << (6u + (player & 1u)));
  uint16_t v = shadow_latch();
  v = locked ? static_cast<uint16_t>(v | bit) : static_cast<uint16_t>(v & ~bit);
  write_latch(v);
}

} // namespace board

inline void halt_until_vblank() { __asm__ volatile("stop #0x2000"); }

inline uint32_t frame_count() { return __cps2_frame_count; }
inline uint32_t dropped_frames() { return __cps2_dropped_frames; }
inline void reset_dropped_frames() { __cps2_dropped_frames = 0u; }

// Sleep cleanly until the next VBlank interrupt (handles missed-frame counting
// and avoids Level 4 raster IRQ false-wakeups or pre-STOP race conditions).
// Returns elapsed VBlanks since the previous wait_vblank() call (1 = steady 60Hz).
inline uint32_t wait_vblank() {
  const uint32_t prev = __cps2_last_wait_frame;
  const uint32_t start = __cps2_frame_count;
  if (prev != 0u && start > prev) {
    __cps2_dropped_frames += (start - prev);
  }
  __cps2_vblank_flag = 0u;
  for (;;) {
    __asm__ volatile("move.w #0x2300, %%sr" ::: "cc");
    if (__cps2_vblank_flag != 0u) {
      __asm__ volatile("move.w #0x2000, %%sr" ::: "cc");
      break;
    }
    __asm__ volatile("stop #0x2000" ::: "cc");
  }
  const uint32_t now = __cps2_frame_count;
  __cps2_last_wait_frame = now;
  return (prev != 0u && now > prev) ? (now - prev) : 1u;
}

struct ExceptionFrame {
  uint32_t d[8];
  uint32_t a[7];
  uint16_t vector;
  uint16_t hw[7]; // Group-0 (vec 2/3): [0]=fc_rw, [1..2]=addr, [3]=ir, [4]=sr, [5..6]=pc
                  // Normal (vec >= 4): [0]=sr, [1..2]=pc

  bool is_group0() const { return vector == 2u || vector == 3u; }
  uint16_t sr() const { return is_group0() ? hw[4] : hw[0]; }
  uint32_t pc() const {
    return is_group0()
               ? ((static_cast<uint32_t>(hw[5]) << 16) | hw[6])
               : ((static_cast<uint32_t>(hw[1]) << 16) | hw[2]);
  }
  uint32_t fault_addr() const {
    return is_group0() ? ((static_cast<uint32_t>(hw[1]) << 16) | hw[2]) : 0u;
  }
  uint32_t sp() const {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)) +
           (is_group0() ? 76u : 68u);
  }
};

void panic(const char *msg);
void on_vblank();
void on_raster();

} // namespace cps2

extern "C" void __cps2_on_exception(const cps2::ExceptionFrame *frame);

#ifndef CPS2_ASSERT
#define CPS2_ASSERT(cond)                                                      \
  do {                                                                         \
    if (!(cond)) {                                                             \
      ::cps2::panic("ASSERT FAILED: " #cond);                                  \
    }                                                                          \
  } while (false)
#endif

#endif // CPS2_SDK_HW_HPP

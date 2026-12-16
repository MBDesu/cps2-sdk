#include "cps2_hw.h"
#include "cps2_memops.h"
#include "cps2_palette.h"
#include "cps2_scroll.h"
#include "cps2_sprite.h"

#ifndef CPS2_NO_CRASH_SCREEN

namespace {

const char *exception_name(uint16_t vec) {
  switch (vec) {
  case 2:
    return "BUS ERROR";
  case 3:
    return "ADDRESS ERROR";
  case 4:
    return "ILLEGAL INSTRUCTION";
  case 5:
    return "ZERO DIVIDE";
  case 6:
    return "CHK INSTRUCTION";
  case 7:
    return "TRAPV OVERFLOW";
  case 8:
    return "PRIVILEGE VIOLATION";
  case 10:
    return "LINE-A EMULATOR";
  case 11:
    return "LINE-F EMULATOR";
  default:
    return "EXCEPTION";
  }
}

void print_reg_hex(int col, int row, const char *label, uint32_t val) {
  cps2::Scroll1.print(col, row, 0, label);
  cps2::Scroll1.print_hex(col + 3, row, 1, val, 8);
}

void init_crash_display() {
  cps2::video::init(cps2::LayerMask::Scroll1 | cps2::LayerMask::Scroll3);
  cps2::sprite::clear_all();
  cps2::Scroll1.set_pos(0, 0);
  cps2::Scroll3.set_pos(0, 0);
  cps2::video::set_background(cps2::rgb(0x05, 0x00, 0x00));

  // Subpalette 0: white text; Subpalette 1: yellow hex values
  cps2::palette::set_entry(cps2::PalPage::Scroll1, 0, 1,
                           cps2::rgb(0x0f, 0x0f, 0x0f));
  cps2::palette::set_entry(cps2::PalPage::Scroll1, 1, 1,
                           cps2::rgb(0x0f, 0x0f, 0x02));
  cps2::palette::commit();
  cps2::Scroll1.clear_transparent();
}

} // namespace

extern "C" [[gnu::weak]] void
__cps2_on_exception(const cps2::ExceptionFrame *frame) {
  __asm__ volatile("move.w #0x2700, %%sr" ::: "cc");
  init_crash_display();

  const int x0 = cps2::kScr1Left + 2;
  const int y0 = cps2::kScr1Top + 2;

  cps2::Scroll1.print(x0, y0 + 0, 1, "CPS2 CRASH / EXCEPTION");
  cps2::Scroll1.print(x0, y0 + 2, 0, exception_name(frame->vector));

  cps2::Scroll1.print(x0, y0 + 4, 0, "PC:");
  cps2::Scroll1.print_hex(x0 + 3, y0 + 4, 1, frame->pc(), 8);
  cps2::Scroll1.print(x0 + 13, y0 + 4, 0, "SR:");
  cps2::Scroll1.print_hex(x0 + 16, y0 + 4, 1, frame->sr(), 4);
  cps2::Scroll1.print(x0 + 22, y0 + 4, 0, "SP:");
  cps2::Scroll1.print_hex(x0 + 25, y0 + 4, 1, frame->sp(), 8);

  if (frame->is_group0()) {
    cps2::Scroll1.print(x0, y0 + 5, 0, "FAULT ADDR:");
    cps2::Scroll1.print_hex(x0 + 12, y0 + 5, 1, frame->fault_addr(), 8);
    cps2::Scroll1.print(x0 + 22, y0 + 5, 0, "FC:");
    cps2::Scroll1.print_hex(x0 + 25, y0 + 5, 1, frame->hw[0], 4);
  }

  static constexpr char d_names[8][4] = {"D0:", "D1:", "D2:", "D3:",
                                         "D4:", "D5:", "D6:", "D7:"};
  static constexpr char a_names[7][4] = {"A0:", "A1:", "A2:", "A3:",
                                         "A4:", "A5:", "A6:"};
  for (int i = 0; i < 8; ++i) {
    print_reg_hex(x0, y0 + 7 + i, d_names[i], frame->d[i]);
  }
  for (int i = 0; i < 7; ++i) {
    print_reg_hex(x0 + 16, y0 + 7 + i, a_names[i], frame->a[i]);
  }

  const volatile uint16_t *stk =
      reinterpret_cast<const volatile uint16_t *>(frame->sp());
  cps2::Scroll1.print(x0, y0 + 17, 0, "STACK:");
  for (int i = 0; i < 8; ++i) {
    const int sx = x0 + 7 + (i % 4) * 5;
    const int sy = y0 + 17 + (i / 4);
    cps2::Scroll1.print_hex(sx, sy, 1, stk[i], 4);
  }

  for (;;) {
    __asm__ volatile("stop #0x2700");
  }
}

namespace cps2 {

[[gnu::weak]] void panic(const char *msg) {
  __asm__ volatile("move.w #0x2700, %%sr" ::: "cc");
  init_crash_display();
  const int x0 = cps2::kScr1Left + 2;
  const int y0 = cps2::kScr1Top + 4;
  cps2::Scroll1.print(x0, y0, 1, "CPS2 PANIC");
  if (msg) {
    cps2::Scroll1.print(x0, y0 + 2, 0, msg);
  }
  for (;;) {
    __asm__ volatile("stop #0x2700");
  }
}

} // namespace cps2

#else

namespace cps2 {
[[gnu::weak]] void panic(const char *) {
  __asm__ volatile("move.w #0x2700, %%sr" ::: "cc");
  for (;;) {
    __asm__ volatile("stop #0x2700");
  }
}
} // namespace cps2

#endif

extern "C" [[gnu::used]] void *memcpy(void *dst, const void *src,
                                      unsigned long n) {
  return cps2::detail::fast_memcpy(dst, src, n);
}

extern "C" [[gnu::used]] void *memset(void *dst, int val, unsigned long n) {
  return cps2::detail::fast_memset(dst, val, n);
}

extern "C" [[gnu::used]] void *memmove(void *dst, const void *src,
                                       unsigned long n) {
  return cps2::detail::fast_memmove(dst, src, n);
}

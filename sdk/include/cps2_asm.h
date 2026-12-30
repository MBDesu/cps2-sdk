#pragma once
#ifndef CPS2_SDK_ASM_H
#define CPS2_SDK_ASM_H

#include <stdint.h>

extern "C" {
void cps2_asm_pal_load(volatile void *dst, const void *src);
void cps2_asm_pal_brightness(volatile uint16_t *dst, uint16_t count,
                             uint8_t level);
void cps2_asm_fill32(volatile void *dst, uint32_t value32, uint32_t long_count);
void *cps2_asm_memset(void *dst, int val, unsigned long n);
void cps2_asm_copy32(volatile void *dst, const volatile void *src,
                     uint32_t byte_len);
}

namespace cps2::asm_ops {

/// Copy 16 palette colors (32 bytes) to an even destination via zero-stack ASM.
[[gnu::always_inline]] inline void pal_load(volatile void *dst,
                                            const void *src) {
#if defined(__m68k__)
  register volatile void *r_dst asm("a0") = dst;
  register const void *r_src asm("a1") = src;
  __asm__ volatile("jsr cps2_asm_pal_load_reg"
                   : "+a"(r_dst), "+a"(r_src)
                   :
                   : "cc", "memory");
#else
  cps2_asm_pal_load(dst, src);
#endif
}

/// Set 4-bit brightness nibble [15:12] on `count` palette colors via unrolled ASM.
[[gnu::always_inline]] inline void pal_brightness(volatile uint16_t *dst,
                                                  uint16_t count,
                                                  uint8_t level) {
#if defined(__m68k__)
  register volatile uint16_t *r_dst asm("a0") = dst;
  register uint16_t r_cnt asm("d0") = count;
  register uint8_t r_lvl asm("d1") = level;
  __asm__ volatile("jsr cps2_asm_pal_brightness_reg"
                   : "+a"(r_dst), "+d"(r_cnt), "+d"(r_lvl)
                   :
                   : "cc", "memory");
#else
  cps2_asm_pal_brightness(dst, count, level);
#endif
}

/// Fill `long_count` 32-bit longwords at even `dst` using 128B movem.l bursts.
[[gnu::always_inline]] inline void fill32(volatile void *dst, uint32_t value32,
                                          uint32_t long_count) {
#if defined(__m68k__)
  register volatile void *r_dst asm("a0") = dst;
  register uint32_t r_val asm("d0") = value32;
  register uint32_t r_cnt asm("d1") = long_count;
  __asm__ volatile("jsr cps2_asm_fill32_reg"
                   : "+a"(r_dst), "+d"(r_val), "+d"(r_cnt)
                   :
                   : "a1", "cc", "memory");
#else
  cps2_asm_fill32(dst, value32, long_count);
#endif
}

/// Copy `byte_len & ~3` bytes between even `src` and `dst` via 64B movem.l bursts.
[[gnu::always_inline]] inline void copy32(volatile void *dst,
                                          const volatile void *src,
                                          uint32_t byte_len) {
#if defined(__m68k__)
  register volatile void *r_dst asm("a0") = dst;
  register const volatile void *r_src asm("a1") = src;
  register uint32_t r_len asm("d0") = byte_len;
  __asm__ volatile("jsr cps2_asm_copy32_reg"
                   : "+a"(r_dst), "+a"(r_src), "+d"(r_len)
                   :
                   : "d1", "cc", "memory");
#else
  cps2_asm_copy32(dst, src, byte_len);
#endif
}

} // namespace cps2::asm_ops

#endif // CPS2_SDK_ASM_H

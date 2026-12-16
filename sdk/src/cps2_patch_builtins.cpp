#include "cps2_memops.h"
#include <stdint.h>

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

__asm__(".text\n"
        ".align 2\n"
        ".globl _cps2_patch_rts_stub\n"
        "_cps2_patch_rts_stub:\n"
        "  rts\n");

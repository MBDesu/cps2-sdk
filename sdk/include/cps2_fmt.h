#pragma once
#ifndef CPS2_SDK_FMT_H
#define CPS2_SDK_FMT_H

#include <stdint.h>

namespace cps2::fmt {

inline constexpr uint32_t kPow10U32[10] = {
    1000000000u, 100000000u, 10000000u, 1000000u, 100000u,
    10000u,      1000u,      100u,      10u,      1u,
};

inline constexpr uint16_t kPow10U16[5] = {
    10000u, 1000u, 100u, 10u, 1u,
};

// Format `val` as null-terminated ASCII using 16-bit subtraction tables
// (zero divu.w and zero libgcc helpers). Returns string length.
inline uint8_t u16(char *dst, uint16_t val, uint8_t min_digits = 1u) {
  if (min_digits == 0u) {
    min_digits = 1u;
  } else if (min_digits > 5u) {
    min_digits = 5u;
  }
  uint8_t pos = 0u;
  bool started = false;
  for (uint8_t i = 0u; i < 5u; ++i) {
    const uint16_t p = kPow10U16[i];
    uint8_t d = 0u;
    while (val >= p) {
      val = static_cast<uint16_t>(val - p);
      ++d;
    }
    const uint8_t remaining = static_cast<uint8_t>(5u - i);
    if (d != 0u || started || remaining <= min_digits) {
      dst[pos++] = static_cast<char>('0' + d);
      started = true;
    }
  }
  dst[pos] = '\0';
  return pos;
}

// Write right-aligned, space-padded `width` characters (not null-terminated).
inline void u16_right(char *dst, uint16_t val, uint8_t width) {
  if (width == 0u) {
    return;
  }
  if (width > 5u) {
    for (uint8_t i = 0u; i < width - 5u; ++i) {
      dst[i] = ' ';
    }
    dst += (width - 5u);
    width = 5u;
  }
  uint8_t idx = static_cast<uint8_t>(5u - width);
  uint8_t pos = 0u;
  bool started = false;
  while (idx < 5u) {
    const uint16_t p = kPow10U16[idx];
    uint8_t d = 0u;
    while (val >= p) {
      val = static_cast<uint16_t>(val - p);
      ++d;
    }
    if (d != 0u || started || idx == 4u) {
      dst[pos] = static_cast<char>('0' + d);
      started = true;
    } else {
      dst[pos] = ' ';
    }
    ++idx;
    ++pos;
  }
}

// Format `val` as null-terminated ASCII using power-of-10 subtraction tables
// (zero __udivsi3/__umodsi3 and zero divu.w). Returns string length.
inline uint8_t u32(char *dst, uint32_t val, uint8_t min_digits = 1u) {
  if (val <= 0xffffu && min_digits <= 5u) {
    return u16(dst, static_cast<uint16_t>(val), min_digits);
  }
  if (min_digits == 0u) {
    min_digits = 1u;
  } else if (min_digits > 10u) {
    min_digits = 10u;
  }
  uint8_t pos = 0u;
  bool started = false;
  for (uint8_t i = 0u; i < 10u; ++i) {
    const uint32_t p = kPow10U32[i];
    uint8_t d = 0u;
    while (val >= p) {
      val -= p;
      ++d;
    }
    const uint8_t remaining = static_cast<uint8_t>(10u - i);
    if (d != 0u || started || remaining <= min_digits) {
      dst[pos++] = static_cast<char>('0' + d);
      started = true;
    }
  }
  dst[pos] = '\0';
  return pos;
}

inline uint8_t i32(char *dst, int32_t val, bool show_plus = false,
                   uint8_t min_digits = 1u) {
  uint8_t pos = 0u;
  uint32_t mag = 0u;
  if (val < 0) {
    dst[pos++] = '-';
    mag = static_cast<uint32_t>(-(val + 1)) + 1u;
  } else {
    if (show_plus) {
      dst[pos++] = '+';
    }
    mag = static_cast<uint32_t>(val);
  }
  return static_cast<uint8_t>(pos + u32(dst + pos, mag, min_digits));
}

// Write 6 characters representing tenths of a percent (e.g. " 64.2%").
inline void pct_x10(char *dst, uint16_t val_x10) {
  if (val_x10 > 9999u) {
    val_x10 = 9999u;
  }
  uint8_t d2 = 0u;
  while (val_x10 >= 1000u) {
    val_x10 = static_cast<uint16_t>(val_x10 - 1000u);
    ++d2;
  }
  uint8_t d1 = 0u;
  while (val_x10 >= 100u) {
    val_x10 = static_cast<uint16_t>(val_x10 - 100u);
    ++d1;
  }
  uint8_t d0 = 0u;
  while (val_x10 >= 10u) {
    val_x10 = static_cast<uint16_t>(val_x10 - 10u);
    ++d0;
  }
  dst[0] = (d2 > 0u) ? static_cast<char>('0' + d2) : ' ';
  dst[1] = (d2 > 0u || d1 > 0u) ? static_cast<char>('0' + d1) : ' ';
  dst[2] = static_cast<char>('0' + d0);
  dst[3] = '.';
  dst[4] = static_cast<char>('0' + static_cast<uint8_t>(val_x10));
  dst[5] = '%';
}

inline void hex(char *dst, uint32_t val, uint8_t digits = 4u) {
  if (digits == 0u) {
    dst[0] = '\0';
    return;
  }
  if (digits > 8u) {
    digits = 8u;
  }
  for (uint8_t i = digits; i > 0u; --i) {
    const uint8_t nib = static_cast<uint8_t>(val & 0x0fu);
    dst[i - 1u] =
        static_cast<char>((nib < 10u) ? ('0' + nib) : ('A' + (nib - 10u)));
    val >>= 4;
  }
  dst[digits] = '\0';
}

} // namespace cps2::fmt

#endif // CPS2_SDK_FMT_H

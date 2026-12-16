#pragma once
#ifndef CPS2_SDK_MEMOPS_H
#define CPS2_SDK_MEMOPS_H

#include <stdint.h>

namespace cps2 {

namespace detail {
[[gnu::error("68000 Address Error: 16-bit and 32-bit access at odd address")]]
void odd_address_access_error();
} // namespace detail

template <typename T>
[[gnu::always_inline]] inline T read(uint32_t addr) {
  if constexpr (sizeof(T) > 1u) {
    if (__builtin_constant_p(addr) && ((addr & 1u) != 0u)) {
      detail::odd_address_access_error();
    }
  }
  return *reinterpret_cast<const volatile T *>(addr);
}

template <typename T>
[[gnu::always_inline]] inline void write(uint32_t addr, T val) {
  if constexpr (sizeof(T) > 1u) {
    if (__builtin_constant_p(addr) && ((addr & 1u) != 0u)) {
      detail::odd_address_access_error();
    }
  }
  *reinterpret_cast<volatile T *>(addr) = val;
}

template <typename T>
[[gnu::always_inline]] inline volatile T &ram(uint32_t addr) {
  if constexpr (sizeof(T) > 1u) {
    if (__builtin_constant_p(addr) && ((addr & 1u) != 0u)) {
      detail::odd_address_access_error();
    }
  }
  return *reinterpret_cast<volatile T *>(addr);
}

[[gnu::always_inline]] inline uint8_t read8(uint32_t addr) {
  return read<uint8_t>(addr);
}
[[gnu::always_inline]] inline uint16_t read16(uint32_t addr) {
  return read<uint16_t>(addr);
}
[[gnu::always_inline]] inline uint32_t read32(uint32_t addr) {
  return read<uint32_t>(addr);
}

[[gnu::always_inline]] inline int8_t read_s8(uint32_t addr) {
  return read<int8_t>(addr);
}
[[gnu::always_inline]] inline int16_t read_s16(uint32_t addr) {
  return read<int16_t>(addr);
}
[[gnu::always_inline]] inline int32_t read_s32(uint32_t addr) {
  return read<int32_t>(addr);
}

[[gnu::always_inline]] inline void write8(uint32_t addr, uint8_t val) {
  write<uint8_t>(addr, val);
}
[[gnu::always_inline]] inline void write16(uint32_t addr, uint16_t val) {
  write<uint16_t>(addr, val);
}
[[gnu::always_inline]] inline void write32(uint32_t addr, uint32_t val) {
  write<uint32_t>(addr, val);
}

/// Lightweight, non-volatile handle to a game struct or table in 68k RAM/ROM.
/// Confines `volatile` reads/writes to the boundary so pointers and signatures
/// stay free of `volatile` qualifiers and manual `_padXX` struct arrays.
class RamView {
public:
  constexpr explicit RamView(uint32_t base_addr = 0u) : base_(base_addr) {}

  constexpr uint32_t addr(uint32_t offset = 0u) const { return base_ + offset; }
  constexpr bool valid() const { return base_ != 0u; }

  template <typename T>
  [[gnu::always_inline]] inline T read(uint32_t offset) const {
    return cps2::read<T>(base_ + offset);
  }

  template <typename T>
  [[gnu::always_inline]] inline void write(uint32_t offset, T val) const {
    cps2::write<T>(base_ + offset, val);
  }

  [[gnu::always_inline]] inline uint8_t r8(uint32_t offset) const {
    return read<uint8_t>(offset);
  }
  [[gnu::always_inline]] inline int8_t rs8(uint32_t offset) const {
    return read<int8_t>(offset);
  }
  [[gnu::always_inline]] inline uint16_t r16(uint32_t offset) const {
    return read<uint16_t>(offset);
  }
  [[gnu::always_inline]] inline int16_t rs16(uint32_t offset) const {
    return read<int16_t>(offset);
  }
  [[gnu::always_inline]] inline uint32_t r32(uint32_t offset) const {
    return read<uint32_t>(offset);
  }
  [[gnu::always_inline]] inline int32_t rs32(uint32_t offset) const {
    return read<int32_t>(offset);
  }

  [[gnu::always_inline]] inline void w8(uint32_t offset, uint8_t val) const {
    write<uint8_t>(offset, val);
  }
  [[gnu::always_inline]] inline void w16(uint32_t offset, uint16_t val) const {
    write<uint16_t>(offset, val);
  }
  [[gnu::always_inline]] inline void w32(uint32_t offset, uint32_t val) const {
    write<uint32_t>(offset, val);
  }

  template <typename T>
  [[gnu::always_inline]] inline void set_bits(uint32_t offset, T mask) const {
    write<T>(offset, static_cast<T>(read<T>(offset) | mask));
  }
  template <typename T>
  [[gnu::always_inline]] inline void clear_bits(uint32_t offset, T mask) const {
    write<T>(offset, static_cast<T>(read<T>(offset) & static_cast<T>(~mask)));
  }

  [[gnu::always_inline]] inline void set_bits8(uint32_t offset,
                                               uint8_t mask) const {
    set_bits<uint8_t>(offset, mask);
  }
  [[gnu::always_inline]] inline void set_bits16(uint32_t offset,
                                                uint16_t mask) const {
    set_bits<uint16_t>(offset, mask);
  }
  [[gnu::always_inline]] inline void set_bits32(uint32_t offset,
                                                uint32_t mask) const {
    set_bits<uint32_t>(offset, mask);
  }
  [[gnu::always_inline]] inline void clear_bits8(uint32_t offset,
                                                 uint8_t mask) const {
    clear_bits<uint8_t>(offset, mask);
  }
  [[gnu::always_inline]] inline void clear_bits16(uint32_t offset,
                                                  uint16_t mask) const {
    clear_bits<uint16_t>(offset, mask);
  }
  [[gnu::always_inline]] inline void clear_bits32(uint32_t offset,
                                                  uint32_t mask) const {
    clear_bits<uint32_t>(offset, mask);
  }

  [[gnu::always_inline]] inline RamView at(uint32_t offset) const {
    return RamView(base_ + offset);
  }
  [[gnu::always_inline]] inline RamView deref(uint32_t offset) const {
    return RamView(r32(offset));
  }

private:
  uint32_t base_;
};

/// Non-volatile read-only handle for immutable ROM tables and descriptors.
/// Allows GCC to hoist loads out of loops and cache fields in registers.
class RomView {
public:
  constexpr explicit RomView(uint32_t base_addr = 0u) : base_(base_addr) {}

  constexpr uint32_t addr(uint32_t offset = 0u) const { return base_ + offset; }
  constexpr bool valid() const { return base_ != 0u; }

  template <typename T>
  [[gnu::always_inline]] inline const T *ptr(uint32_t offset = 0u) const {
    return reinterpret_cast<const T *>(base_ + offset);
  }

  template <typename T>
  [[gnu::always_inline]] inline T read(uint32_t offset) const {
    const uint32_t target = base_ + offset;
    if constexpr (sizeof(T) > 1u) {
      if (__builtin_constant_p(target) && ((target & 1u) != 0u)) {
        detail::odd_address_access_error();
      }
    }
    return *reinterpret_cast<const T *>(target);
  }

  [[gnu::always_inline]] inline uint8_t r8(uint32_t offset) const {
    return read<uint8_t>(offset);
  }
  [[gnu::always_inline]] inline int8_t rs8(uint32_t offset) const {
    return read<int8_t>(offset);
  }
  [[gnu::always_inline]] inline uint16_t r16(uint32_t offset) const {
    return read<uint16_t>(offset);
  }
  [[gnu::always_inline]] inline int16_t rs16(uint32_t offset) const {
    return read<int16_t>(offset);
  }
  [[gnu::always_inline]] inline uint32_t r32(uint32_t offset) const {
    return read<uint32_t>(offset);
  }
  [[gnu::always_inline]] inline int32_t rs32(uint32_t offset) const {
    return read<int32_t>(offset);
  }

  [[gnu::always_inline]] inline RomView at(uint32_t offset) const {
    return RomView(base_ + offset);
  }
  [[gnu::always_inline]] inline RomView deref(uint32_t offset) const {
    return RomView(r32(offset));
  }

private:
  uint32_t base_;
};

namespace detail {
template <unsigned long N> struct RawUintForSize {
  using Type = uint32_t;
};
template <> struct RawUintForSize<1u> {
  using Type = uint8_t;
};
template <> struct RawUintForSize<2u> {
  using Type = uint16_t;
};
} // namespace detail

/// Typed handle to a single fixed address in 68k RAM/MMIO (zero-size helper).
template <typename T, uint32_t Addr> struct RamVar {
  static_assert(sizeof(T) == 1u || (Addr & 1u) == 0u,
                "68000 Address Error: 16-bit and 32-bit RamVar addresses must be even");
  static constexpr uint32_t address = Addr;
  using Raw = typename detail::RawUintForSize<sizeof(T)>::Type;

  [[gnu::always_inline]] inline T get() const { return cps2::read<T>(Addr); }
  [[gnu::always_inline]] inline void set(T val) const {
    cps2::write<T>(Addr, val);
  }
  [[gnu::always_inline]] inline operator T() const { return get(); }
  [[gnu::always_inline]] inline T operator=(T val) const {
    set(val);
    return val;
  }
  [[gnu::always_inline]] inline bool operator==(T rhs) const {
    return get() == rhs;
  }
  [[gnu::always_inline]] inline void set_bits(T mask) const {
    set(static_cast<T>(static_cast<Raw>(get()) | static_cast<Raw>(mask)));
  }
  [[gnu::always_inline]] inline void clear_bits(T mask) const {
    set(static_cast<T>(static_cast<Raw>(get()) &
                       static_cast<Raw>(~static_cast<Raw>(mask))));
  }
  [[gnu::always_inline]] inline T operator|=(T mask) const {
    const T next =
        static_cast<T>(static_cast<Raw>(get()) | static_cast<Raw>(mask));
    set(next);
    return next;
  }
  [[gnu::always_inline]] inline T operator&=(T mask) const {
    const T next =
        static_cast<T>(static_cast<Raw>(get()) & static_cast<Raw>(mask));
    set(next);
    return next;
  }
  [[gnu::always_inline]] inline T operator^=(T mask) const {
    const T next =
        static_cast<T>(static_cast<Raw>(get()) ^ static_cast<Raw>(mask));
    set(next);
    return next;
  }
};

} // namespace cps2

namespace cps2::detail {

[[gnu::always_inline]] inline void *fast_memcpy(void *dst, const void *src,
                                                unsigned long n) {
  auto *d = static_cast<uint8_t *>(dst);
  const auto *s = static_cast<const uint8_t *>(src);
  if (n == 0u) {
    return dst;
  }

  const uintptr_t du = reinterpret_cast<uintptr_t>(d);
  const uintptr_t su = reinterpret_cast<uintptr_t>(s);
  if (((du ^ su) & 1u) == 0u) {
    if ((du & 1u) != 0u) {
      *d++ = *s++;
      --n;
    }
    if ((((reinterpret_cast<uintptr_t>(d) ^ reinterpret_cast<uintptr_t>(s)) &
          3u) == 0u) &&
        n >= 4u) {
      if ((reinterpret_cast<uintptr_t>(d) & 2u) != 0u) {
        *reinterpret_cast<uint16_t *>(d) =
            *reinterpret_cast<const uint16_t *>(s);
        d += 2;
        s += 2;
        n -= 2;
      }
      auto *dl = reinterpret_cast<uint32_t *>(d);
      const auto *sl = reinterpret_cast<const uint32_t *>(s);
      while (n >= 16u) {
        dl[0] = sl[0];
        dl[1] = sl[1];
        dl[2] = sl[2];
        dl[3] = sl[3];
        dl += 4;
        sl += 4;
        n -= 16u;
      }
      while (n >= 4u) {
        *dl++ = *sl++;
        n -= 4u;
      }
      d = reinterpret_cast<uint8_t *>(dl);
      s = reinterpret_cast<const uint8_t *>(sl);
    }
    while (n >= 2u) {
      *reinterpret_cast<uint16_t *>(d) =
          *reinterpret_cast<const uint16_t *>(s);
      d += 2;
      s += 2;
      n -= 2u;
    }
    if (n != 0u) {
      *d = *s;
    }
    return dst;
  }

  while (n-- > 0u) {
    *d++ = *s++;
  }
  return dst;
}

[[gnu::always_inline]] inline void *fast_memset(void *dst, int val,
                                                unsigned long n) {
  auto *d = static_cast<uint8_t *>(dst);
  const uint8_t v = static_cast<uint8_t>(val);
  if (n == 0u) {
    return dst;
  }
  if ((reinterpret_cast<uintptr_t>(d) & 1u) != 0u) {
    *d++ = v;
    --n;
  }
  const uint16_t vw = static_cast<uint16_t>((uint16_t(v) << 8) | v);
  if (n >= 4u) {
    if ((reinterpret_cast<uintptr_t>(d) & 2u) != 0u) {
      *reinterpret_cast<uint16_t *>(d) = vw;
      d += 2;
      n -= 2u;
    }
    const uint32_t vl = (uint32_t(vw) << 16) | vw;
    auto *dl = reinterpret_cast<uint32_t *>(d);
    while (n >= 16u) {
      dl[0] = vl;
      dl[1] = vl;
      dl[2] = vl;
      dl[3] = vl;
      dl += 4;
      n -= 16u;
    }
    while (n >= 4u) {
      *dl++ = vl;
      n -= 4u;
    }
    d = reinterpret_cast<uint8_t *>(dl);
  }
  while (n >= 2u) {
    *reinterpret_cast<uint16_t *>(d) = vw;
    d += 2;
    n -= 2u;
  }
  if (n != 0u) {
    *d = v;
  }
  return dst;
}

[[gnu::always_inline]] inline void *fast_memmove(void *dst, const void *src,
                                                 unsigned long n) {
  auto *d = static_cast<uint8_t *>(dst);
  const auto *s = static_cast<const uint8_t *>(src);
  if (n == 0u || d == s) {
    return dst;
  }
  if (d < s) {
    return fast_memcpy(dst, src, n);
  }
  d += n;
  s += n;
  if (((reinterpret_cast<uintptr_t>(d) ^ reinterpret_cast<uintptr_t>(s)) & 1u) ==
      0u) {
    if ((reinterpret_cast<uintptr_t>(d) & 1u) != 0u) {
      *--d = *--s;
      --n;
    }
    if ((((reinterpret_cast<uintptr_t>(d) ^ reinterpret_cast<uintptr_t>(s)) &
          3u) == 0u) &&
        n >= 4u) {
      if ((reinterpret_cast<uintptr_t>(d) & 2u) != 0u) {
        d -= 2;
        s -= 2;
        *reinterpret_cast<uint16_t *>(d) =
            *reinterpret_cast<const uint16_t *>(s);
        n -= 2u;
      }
      auto *dl = reinterpret_cast<uint32_t *>(d);
      const auto *sl = reinterpret_cast<const uint32_t *>(s);
      while (n >= 4u) {
        *--dl = *--sl;
        n -= 4u;
      }
      d = reinterpret_cast<uint8_t *>(dl);
      s = reinterpret_cast<const uint8_t *>(sl);
    }
    while (n >= 2u) {
      d -= 2;
      s -= 2;
      *reinterpret_cast<uint16_t *>(d) =
          *reinterpret_cast<const uint16_t *>(s);
      n -= 2u;
    }
  }
  while (n-- > 0u) {
    *--d = *--s;
  }
  return dst;
}

} // namespace cps2::detail

namespace cps2::mem {

/// Copy `pair_count` 8-byte aligned pairs into a volatile destination using
/// 4x-unrolled 68000 post-increment moves; returns the advanced cursor.
[[gnu::always_inline]] inline volatile uint32_t *
copy_pairs_volatile(volatile uint32_t *dst, const void *src,
                    uint16_t pair_count) {
  const auto *s = static_cast<const uint32_t *>(src);
  volatile uint32_t *d = dst;
  const uint16_t blocks = pair_count >> 2;
  if (blocks != 0u) {
    uint16_t db4 = static_cast<uint16_t>(blocks - 1u);
    asm volatile(
        "1:\n\t"
        "move.l (%[s])+, (%[d])+\n\t"
        "move.l (%[s])+, (%[d])+\n\t"
        "move.l (%[s])+, (%[d])+\n\t"
        "move.l (%[s])+, (%[d])+\n\t"
        "move.l (%[s])+, (%[d])+\n\t"
        "move.l (%[s])+, (%[d])+\n\t"
        "move.l (%[s])+, (%[d])+\n\t"
        "move.l (%[s])+, (%[d])+\n\t"
        "dbra   %[c], 1b\n\t"
        : [s] "+a"(s), [d] "+a"(d), [c] "+d"(db4)
        :
        : "cc", "memory");
  }
  uint16_t tail = pair_count & 3u;
  while (tail-- != 0u) {
    *d++ = *s++;
    *d++ = *s++;
  }
  return d;
}

namespace detail {

[[gnu::noinline]] inline void copy32_movem(volatile uint32_t *d,
                                           const volatile uint32_t *s,
                                           uint16_t chunks32) {
  uint16_t db = static_cast<uint16_t>(chunks32 - 1u);
  asm volatile(
      "1:\n\t"
      "movem.l (%[s])+, %%d0-%%d6/%%a2\n\t"
      "movem.l %%d0-%%d6/%%a2, (%[d])\n\t"
      "lea     32(%[d]), %[d]\n\t"
      "dbra    %[c], 1b\n\t"
      : [s] "+a"(s), [d] "+a"(d), [c] "+d"(db)
      :
      : "d0", "d1", "d2", "d3", "d4", "d5", "d6", "a2", "cc", "memory");
}

} // namespace detail

/// Copy `byte_len` bytes (rounded down to 4-byte longwords) between RAM/ROM
/// buffers or raw 68000 addresses using a 32-byte movem.l burst for larger
/// copies (>= 128B) and 4x-unrolled 32-bit transfers for small copies.
[[gnu::always_inline]] inline void
copy32(volatile void *dst, const volatile void *src, uint32_t byte_len) {
  auto *d = static_cast<volatile uint32_t *>(dst);
  const auto *s = static_cast<const volatile uint32_t *>(src);
  if (byte_len >= 128u) {
    const uint16_t chunks32 = static_cast<uint16_t>(byte_len >> 5);
    detail::copy32_movem(d, s, chunks32);
    const uint32_t copied_words = static_cast<uint32_t>(chunks32) << 3;
    d += copied_words;
    s += copied_words;
    byte_len &= 31u;
  }
  uint16_t chunks = static_cast<uint16_t>(byte_len >> 4);
  for (; chunks != 0u; --chunks) {
    d[0] = s[0];
    d[1] = s[1];
    d[2] = s[2];
    d[3] = s[3];
    d += 4;
    s += 4;
  }
  uint16_t rem = static_cast<uint16_t>((byte_len & 0x0fu) >> 2);
  for (; rem != 0u; --rem) {
    *d++ = *s++;
  }
}

[[gnu::always_inline]] inline void
copy32(uint32_t dst_addr, uint32_t src_addr, uint32_t byte_len) {
  copy32(reinterpret_cast<volatile void *>(dst_addr),
         reinterpret_cast<const volatile void *>(src_addr), byte_len);
}

[[gnu::always_inline]] inline void
copy32(volatile void *dst, uint32_t src_addr, uint32_t byte_len) {
  copy32(dst, reinterpret_cast<const volatile void *>(src_addr), byte_len);
}

[[gnu::always_inline]] inline void
copy32(uint32_t dst_addr, const volatile void *src, uint32_t byte_len) {
  copy32(reinterpret_cast<volatile void *>(dst_addr), src, byte_len);
}

} // namespace cps2::mem

#endif // CPS2_SDK_MEMOPS_H

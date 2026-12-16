#pragma once
#ifndef CPS2_SDK_MATH_H
#define CPS2_SDK_MATH_H

#include <stdint.h>

namespace cps2::math {

struct UDivMod16 {
  uint16_t quot;
  uint16_t rem;
};

struct SDivMod16 {
  int16_t quot;
  int16_t rem;
};

// Hardware 16x16 -> 32 unsigned multiply (mulu.w).
[[gnu::always_inline]] inline uint32_t mulu16(uint16_t a, uint16_t b) {
  uint32_t acc = b;
  asm("mulu.w %1, %0" : "+d"(acc) : "dmi"(a) : "cc");
  return acc;
}

// Hardware 16x16 -> 32 signed multiply (muls.w).
[[gnu::always_inline]] inline int32_t muls16(int16_t a, int16_t b) {
  int32_t acc = b;
  asm("muls.w %1, %0" : "+d"(acc) : "dmi"(a) : "cc");
  return acc;
}

// Hardware 32 / 16 -> 16q : 16r unsigned divide (divu.w).
// Caller must guarantee divisor != 0 and (dividend / divisor) <= 0xffff.
[[nodiscard]] [[gnu::always_inline]] inline UDivMod16 udivmod16(uint32_t dividend,
                                                                uint16_t divisor) {
  asm("divu.w %1, %0" : "+d"(dividend) : "dmi"(divisor) : "cc");
  return {static_cast<uint16_t>(dividend),
          static_cast<uint16_t>(dividend >> 16)};
}

// Hardware 32 / 16 -> 16q : 16r signed divide (divs.w).
// Caller must guarantee divisor != 0 and quotient fits in [-32768..32767].
[[nodiscard]] [[gnu::always_inline]] inline SDivMod16 sdivmod16(int32_t dividend,
                                                                int16_t divisor) {
  asm("divs.w %1, %0" : "+d"(dividend) : "dmi"(divisor) : "cc");
  return {static_cast<int16_t>(dividend),
          static_cast<int16_t>(dividend >> 16)};
}

namespace detail {

struct DivConst16Params {
  uint16_t mul;
  uint8_t shift;
  bool use_add;
};

constexpr DivConst16Params compute_div_const16(uint16_t d) {
  uint8_t l = 1u;
  while ((uint32_t(1u) << l) < d) {
    ++l;
  }
  const uint64_t p1 = uint64_t(1) << (16u + l - 1u);
  const uint64_t m1 = (p1 + d - 1u) / d;
  const uint64_t k_max = 65535u / d;
  if (m1 <= 65535u &&
      (k_max * (m1 * d - p1) + uint64_t(d - 1u) * m1) < p1) {
    return {static_cast<uint16_t>(m1), static_cast<uint8_t>(l - 1u), false};
  }
  const uint64_t p2 = uint64_t(1) << (16u + l);
  const uint64_t m2 = ((p2 + d - 1u) / d) - 65536u;
  return {static_cast<uint16_t>(m2), static_cast<uint8_t>(l - 1u), true};
}

} // namespace detail

// Exact unsigned 16-bit constant division using compile-time shifts and 16x16
// mulu.w (~55-68 cycles instead of ~140 cycles for divu.w).
template <uint16_t D>
[[nodiscard]] [[gnu::always_inline]] constexpr uint16_t div_const(uint16_t x) {
  static_assert(D >= 1u, "div_const divisor must be >= 1");
  if constexpr (D == 1u) {
    return x;
  } else if constexpr ((D & (D - 1u)) == 0u) {
    constexpr uint8_t shift = []() {
      uint8_t s = 0u;
      uint16_t v = D;
      while (v > 1u) {
        v >>= 1;
        ++s;
      }
      return s;
    }();
    return static_cast<uint16_t>(x >> shift);
  } else {
    if (__builtin_is_constant_evaluated()) {
      return static_cast<uint16_t>(x / D);
    }
    constexpr detail::DivConst16Params p = detail::compute_div_const16(D);
    const uint16_t hi = static_cast<uint16_t>(mulu16(x, p.mul) >> 16);
    if constexpr (!p.use_add) {
      return static_cast<uint16_t>(hi >> p.shift);
    } else {
      const uint16_t t = static_cast<uint16_t>(x - hi);
      return static_cast<uint16_t>((hi + (t >> 1)) >> p.shift);
    }
  }
}

// -----------------------------------------------------------------------------
// Scalar helpers
// -----------------------------------------------------------------------------
template <typename T> constexpr T abs_val(T x) { return (x < 0) ? -x : x; }
template <typename T> constexpr T min_val(T a, T b) { return (a < b) ? a : b; }
template <typename T> constexpr T max_val(T a, T b) { return (a > b) ? a : b; }
template <typename T> constexpr T clamp(T v, T lo, T hi) {
  return (v < lo) ? lo : ((v > hi) ? hi : v);
}
template <typename T> constexpr int8_t sign(T x) {
  return (x > 0) ? int8_t(1) : ((x < 0) ? int8_t(-1) : int8_t(0));
}

template <typename T> constexpr T approach(T val, T target, T step) {
  if (val < target) {
    const T next = val + step;
    return (next > target) ? target : next;
  }
  if (val > target) {
    const T next = val - step;
    return (next < target) ? target : next;
  }
  return target;
}

// -----------------------------------------------------------------------------
// 256-angle Trig LUTs (0..255 = 0..360 deg, output Q8.8 in [-256..+256])
// -----------------------------------------------------------------------------
inline constexpr int16_t kSinTable[256] = {
       0,    6,   13,   19,   25,   31,   38,   44,   50,   56,   62,   68,   74,   80,   86,   92,
      98,  104,  109,  115,  121,  126,  132,  137,  142,  147,  152,  157,  162,  167,  172,  177,
     181,  185,  190,  194,  198,  202,  206,  209,  213,  216,  220,  223,  226,  229,  231,  234,
     237,  239,  241,  243,  245,  247,  248,  250,  251,  252,  253,  254,  255,  255,  256,  256,
     256,  256,  256,  255,  255,  254,  253,  252,  251,  250,  248,  247,  245,  243,  241,  239,
     237,  234,  231,  229,  226,  223,  220,  216,  213,  209,  206,  202,  198,  194,  190,  185,
     181,  177,  172,  167,  162,  157,  152,  147,  142,  137,  132,  126,  121,  115,  109,  104,
      98,   92,   86,   80,   74,   68,   62,   56,   50,   44,   38,   31,   25,   19,   13,    6,
       0,   -6,  -13,  -19,  -25,  -31,  -38,  -44,  -50,  -56,  -62,  -68,  -74,  -80,  -86,  -92,
     -98, -104, -109, -115, -121, -126, -132, -137, -142, -147, -152, -157, -162, -167, -172, -177,
    -181, -185, -190, -194, -198, -202, -206, -209, -213, -216, -220, -223, -226, -229, -231, -234,
    -237, -239, -241, -243, -245, -247, -248, -250, -251, -252, -253, -254, -255, -255, -256, -256,
    -256, -256, -256, -255, -255, -254, -253, -252, -251, -250, -248, -247, -245, -243, -241, -239,
    -237, -234, -231, -229, -226, -223, -220, -216, -213, -209, -206, -202, -198, -194, -190, -185,
    -181, -177, -172, -167, -162, -157, -152, -147, -142, -137, -132, -126, -121, -115, -109, -104,
     -98,  -92,  -86,  -80,  -74,  -68,  -62,  -56,  -50,  -44,  -38,  -31,  -25,  -19,  -13,   -6,
};

inline constexpr uint8_t kAtanOctant[33] = {
    0,  1,  3,  4,  5,  6,  8,  9,  10, 11, 12, 13, 15, 16, 17, 18, 19,
    20, 21, 22, 23, 24, 25, 25, 26, 27, 28, 29, 29, 30, 31, 31, 32};

constexpr int16_t sin_raw(uint8_t angle) { return kSinTable[angle]; }
constexpr int16_t cos_raw(uint8_t angle) {
  return kSinTable[static_cast<uint8_t>(angle + 64u)];
}

inline uint8_t atan2_u8(int16_t dy, int16_t dx) {
  if (dx == 0 && dy == 0) {
    return 0;
  }
  const int32_t adx32 = (dx < 0) ? -static_cast<int32_t>(dx) : dx;
  const int32_t ady32 = (dy < 0) ? -static_cast<int32_t>(dy) : dy;
  const uint16_t ax = static_cast<uint16_t>(adx32);
  const uint16_t ay = static_cast<uint16_t>(ady32);

  uint8_t base = 0;
  if (ax >= ay) {
    const uint16_t idx = udivmod16(static_cast<uint32_t>(ay) << 5, ax).quot;
    base = kAtanOctant[idx & 31u];
    if (idx >= 32u) {
      base = 32u;
    }
  } else {
    const uint16_t idx = udivmod16(static_cast<uint32_t>(ax) << 5, ay).quot;
    uint8_t a = (idx >= 32u) ? 32u : kAtanOctant[idx];
    base = static_cast<uint8_t>(64u - a);
  }

  if (dx < 0 && dy >= 0) {
    return static_cast<uint8_t>(128u - base);
  }
  if (dx < 0 && dy < 0) {
    return static_cast<uint8_t>(128u + base);
  }
  if (dx >= 0 && dy < 0) {
    return static_cast<uint8_t>(256u - base);
  }
  return base;
}

} // namespace cps2::math

namespace cps2 {

// Q8.8 signed 16-bit fixed point (range [-128.0, +127.996])
struct fx16 {
  int16_t raw = 0;

  constexpr fx16() = default;
  explicit constexpr fx16(int16_t r) : raw(r) {}

  static constexpr fx16 from_raw(int16_t r) { return fx16(r); }
  static constexpr fx16 from_int(int16_t v) {
    return fx16(static_cast<int16_t>(v << 8));
  }
  constexpr int16_t to_int() const { return static_cast<int16_t>(raw >> 8); }
  constexpr int16_t round() const {
    return static_cast<int16_t>((raw + ((raw >= 0) ? 128 : -128)) >> 8);
  }
  constexpr int16_t frac() const { return static_cast<int16_t>(raw & 0xff); }

  constexpr fx16 operator-() const { return fx16(static_cast<int16_t>(-raw)); }
  constexpr fx16 operator+(fx16 o) const {
    return fx16(static_cast<int16_t>(raw + o.raw));
  }
  constexpr fx16 operator-(fx16 o) const {
    return fx16(static_cast<int16_t>(raw - o.raw));
  }
  fx16 operator*(fx16 o) const {
    return fx16(static_cast<int16_t>(math::muls16(raw, o.raw) >> 8));
  }
  constexpr fx16 operator/(fx16 o) const {
    if (__builtin_is_constant_evaluated()) {
      return fx16(
          static_cast<int16_t>((static_cast<int32_t>(raw) << 8) / o.raw));
    }
    return fx16(math::sdivmod16(static_cast<int32_t>(raw) << 8, o.raw).quot);
  }
  fx16 &operator+=(fx16 o) {
    raw += o.raw;
    return *this;
  }
  fx16 &operator-=(fx16 o) {
    raw -= o.raw;
    return *this;
  }
  fx16 &operator*=(fx16 o) {
    *this = *this * o;
    return *this;
  }
  constexpr bool operator==(fx16 o) const { return raw == o.raw; }
  constexpr bool operator!=(fx16 o) const { return raw != o.raw; }
  constexpr bool operator<(fx16 o) const { return raw < o.raw; }
  constexpr bool operator<=(fx16 o) const { return raw <= o.raw; }
  constexpr bool operator>(fx16 o) const { return raw > o.raw; }
  constexpr bool operator>=(fx16 o) const { return raw >= o.raw; }
};

// Q16.16 signed 32-bit fixed point (range [-32768.0, +32767.99998])
struct fx32 {
  int32_t raw = 0;

  constexpr fx32() = default;
  explicit constexpr fx32(int32_t r) : raw(r) {}

  static constexpr fx32 from_raw(int32_t r) { return fx32(r); }
  static constexpr fx32 from_int(int16_t v) {
    return fx32(static_cast<int32_t>(v) << 16);
  }
  static constexpr fx32 from_fx16(fx16 v) {
    return fx32(static_cast<int32_t>(v.raw) << 8);
  }
  constexpr fx16 to_fx16() const { return fx16(static_cast<int16_t>(raw >> 8)); }
  constexpr int16_t to_int() const { return static_cast<int16_t>(raw >> 16); }
  constexpr int16_t round() const {
    return static_cast<int16_t>((raw + ((raw >= 0) ? 32768 : -32768)) >> 16);
  }

  constexpr fx32 operator-() const { return fx32(-raw); }
  constexpr fx32 operator+(fx32 o) const { return fx32(raw + o.raw); }
  constexpr fx32 operator-(fx32 o) const { return fx32(raw - o.raw); }
  fx32 operator*(fx32 o) const {
    const bool neg = ((raw ^ o.raw) < 0);
    const uint32_t a = (raw < 0)
                           ? (static_cast<uint32_t>(-(raw + 1)) + 1u)
                           : static_cast<uint32_t>(raw);
    const uint32_t b = (o.raw < 0)
                           ? (static_cast<uint32_t>(-(o.raw + 1)) + 1u)
                           : static_cast<uint32_t>(o.raw);
    const uint16_t ah = static_cast<uint16_t>(a >> 16);
    const uint16_t al = static_cast<uint16_t>(a);
    const uint16_t bh = static_cast<uint16_t>(b >> 16);
    const uint16_t bl = static_cast<uint16_t>(b);
    const uint32_t mag = (math::mulu16(ah, bh) << 16) + math::mulu16(ah, bl) +
                         math::mulu16(al, bh) + (math::mulu16(al, bl) >> 16);
    return fx32(neg ? -static_cast<int32_t>(mag) : static_cast<int32_t>(mag));
  }
  constexpr fx32 operator/(fx32 o) const {
    const int64_t n = static_cast<int64_t>(raw) << 16;
    return fx32(static_cast<int32_t>(n / o.raw));
  }
  fx32 &operator+=(fx32 o) {
    raw += o.raw;
    return *this;
  }
  fx32 &operator-=(fx32 o) {
    raw -= o.raw;
    return *this;
  }
  fx32 &operator*=(fx32 o) {
    *this = *this * o;
    return *this;
  }
  constexpr bool operator==(fx32 o) const { return raw == o.raw; }
  constexpr bool operator!=(fx32 o) const { return raw != o.raw; }
  constexpr bool operator<(fx32 o) const { return raw < o.raw; }
  constexpr bool operator<=(fx32 o) const { return raw <= o.raw; }
  constexpr bool operator>(fx32 o) const { return raw > o.raw; }
  constexpr bool operator>=(fx32 o) const { return raw >= o.raw; }
};

constexpr fx16 sin_fx(uint8_t angle) { return fx16::from_raw(math::sin_raw(angle)); }
constexpr fx16 cos_fx(uint8_t angle) { return fx16::from_raw(math::cos_raw(angle)); }

// Linear interpolation helpers (t in 0..256 represents 0.0..1.0)
inline int16_t lerp_i16(int16_t a, int16_t b, uint16_t t_0_to_256) {
  return static_cast<int16_t>(
      a + ((math::muls16(static_cast<int16_t>(b - a),
                         static_cast<int16_t>(t_0_to_256))) >>
           8));
}

inline fx16 lerp(fx16 a, fx16 b, fx16 t) { return a + (b - a) * t; }
inline fx32 lerp(fx32 a, fx32 b, fx32 t) { return a + (b - a) * t; }

// Fast xorshift32 PRNG (avoids division using 16x16->32 multiply for range())
struct Rng {
  uint32_t state = 0x24635342u;

  constexpr void seed(uint32_t s) { state = (s != 0u) ? s : 0x24635342u; }

  uint32_t next_u32() {
    uint32_t x = state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return x;
  }

  uint16_t next_u16() { return static_cast<uint16_t>(next_u32() >> 16); }

  uint16_t range(uint16_t max_excl) {
    if (max_excl == 0u) {
      return 0u;
    }
    return static_cast<uint16_t>(math::mulu16(next_u16(), max_excl) >> 16);
  }

  int16_t range(int16_t lo, int16_t hi_incl) {
    if (hi_incl <= lo) {
      return lo;
    }
    const uint16_t span = static_cast<uint16_t>(hi_incl - lo + 1);
    return static_cast<int16_t>(lo + static_cast<int16_t>(range(span)));
  }
};

// Compile-time power-of-2 ring buffer using bitmask wrap (& kMask) instead of %
template <typename T, uint16_t Pow2Capacity> class RingBuf {
  static_assert(Pow2Capacity > 0u &&
                    (Pow2Capacity & (Pow2Capacity - 1u)) == 0u,
                "RingBuf capacity must be a non-zero power of 2");
  static constexpr uint16_t kMask = Pow2Capacity - 1u;

public:
  static constexpr uint16_t capacity() { return Pow2Capacity; }
  void clear() {
    head_ = 0u;
    count_ = 0u;
  }
  [[nodiscard]] bool empty() const { return count_ == 0u; }
  [[nodiscard]] bool full() const { return count_ == Pow2Capacity; }
  [[nodiscard]] uint16_t size() const { return count_; }

  void push(const T &val) {
    if (count_ < Pow2Capacity) {
      data_[(head_ + count_) & kMask] = val;
      ++count_;
    } else {
      data_[head_] = val;
      head_ = static_cast<uint16_t>((head_ + 1u) & kMask);
    }
  }

  [[nodiscard]] bool pop(T &out) {
    if (count_ == 0u) {
      return false;
    }
    out = data_[head_];
    head_ = static_cast<uint16_t>((head_ + 1u) & kMask);
    --count_;
    return true;
  }

  const T &operator[](uint16_t idx) const {
    return data_[(head_ + idx) & kMask];
  }
  T &operator[](uint16_t idx) { return data_[(head_ + idx) & kMask]; }

private:
  T data_[Pow2Capacity]{};
  uint16_t head_ = 0u;
  uint16_t count_ = 0u;
};

} // namespace cps2

#endif // CPS2_SDK_MATH_H

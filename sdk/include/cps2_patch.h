#pragma once
#include "cps2_memops.h"
#include "cps2_snapshot.h"
#include "cps2_vram.h"
#include <stdint.h>

// readable compiler hints for ROM patches compiled with whole-program -flto:
// - CPS2_COLD keeps rare paths (menus, save states, one-time scans) out of hot
//   per-frame hook frames so caller stack/register usage stays minimal
// - CPS2_HOT marks latency-critical loops
#define CPS2_COLD [[gnu::noinline, gnu::cold]]
#define CPS2_HOT [[gnu::hot]]

namespace cps2::patch {

enum HookFlags : uint32_t {
  None = 0u,
  AfterOrig = 1u << 0, // run stolen original instruction(s) BEFORE handler
  PrivateStack = 1u
      << 1, // switch SP to dedicated PATCH_RAM stack before saving regs
  SaveAllRegs = 1u
      << 2,           // save/restore all d0-d7/a0-a6 (implied by CPS2_HOOK_CTX)
  SkipInit = 1u << 3, // omit per-call _cps2_patch_init_once check
  PassRegs = 1u << 4, // internal: pass HookRegs* (use CPS2_HOOK_CTX)
  SkipOrig = 1u << 5, // replace stolen instruction(s); do not execute them
};

extern "C" void _cps2_patch_rts_stub();

struct HookRegs {
  uint32_t d[8];
  uint32_t a[7];
  uint16_t
      sr; // status register saved at hook entry (low byte restored via RTR)
  uint32_t pc; // return address (defaults to trampoline resume / post-hook PC)

  template <typename T = uint32_t> volatile T *ptr(int reg) const {
    return reinterpret_cast<volatile T *>(a[reg]);
  }
  void set_ptr(int reg, const volatile void *p) {
    a[reg] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));
  }

  uint16_t d16(int reg) const { return static_cast<uint16_t>(d[reg]); }
  int16_t ds16(int reg) const { return static_cast<int16_t>(d[reg]); }
  uint8_t d8(int reg) const { return static_cast<uint8_t>(d[reg]); }
  int8_t ds8(int reg) const { return static_cast<int8_t>(d[reg]); }

  void set_d16(int reg, uint16_t val) {
    d[reg] = (d[reg] & 0xffff0000u) | static_cast<uint32_t>(val);
  }
  void set_d8(int reg, uint8_t val) {
    d[reg] = (d[reg] & 0xffffff00u) | static_cast<uint32_t>(val);
  }

  void set_pc(uint32_t addr) { pc = addr; }
  void return_from_callee() {
    pc = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(&_cps2_patch_rts_stub));
  }
};
static_assert(sizeof(HookRegs) == 66);
static_assert(__builtin_offsetof(HookRegs, sr) == 60);
static_assert(__builtin_offsetof(HookRegs, pc) == 62);

// 12-byte descriptor read by cps2_patcher from the .cps2_hooks ELF section
struct HookDescriptor {
  uint32_t target_addr;  // 68000 ROM address to patch (e.g. 0x001A4C)
  uint32_t handler_addr; // 32-bit 68000 address of handler function
  uint32_t flags;        // Bitmask of HookFlags
};
static_assert(sizeof(HookDescriptor) == 12);

extern "C" {
extern uint8_t _cps2_data_load[];
extern uint8_t _cps2_data_start[];
extern uint8_t _cps2_data_end[];
extern uint8_t _cps2_bss_start[];
extern uint8_t _cps2_bss_end[];

void *memcpy(void *dst, const void *src, unsigned long n);
void *memset(void *dst, int val, unsigned long n);
void *memmove(void *dst, const void *src, unsigned long n);
}

template <bool Enabled> struct HookStackMarker {};
template <> struct HookStackMarker<true> {
  [[gnu::used, gnu::section(".rodata.cps2_keep")]] static inline const uint8_t
      enabled asm("_cps2_use_private_stack") = 1;
};

namespace detail {

[[gnu::used]] inline volatile uint32_t
    patch_init_sentinel asm("_cps2_patch_init_sentinel") = 0u;

[[gnu::noinline, gnu::cold]] inline void patch_init_once_cold() {
  uint32_t *dst32 = reinterpret_cast<uint32_t *>(_cps2_data_start);
  const uint32_t *src32 = reinterpret_cast<const uint32_t *>(_cps2_data_load);
  const uint32_t *data_end32 = reinterpret_cast<const uint32_t *>(
      reinterpret_cast<uintptr_t>(_cps2_data_end) & ~uintptr_t(3u));
  while (dst32 < data_end32) {
    *dst32++ = *src32++;
  }
  uint8_t *dst = reinterpret_cast<uint8_t *>(dst32);
  const uint8_t *src = reinterpret_cast<const uint8_t *>(src32);
  while (dst < _cps2_data_end) {
    *dst++ = *src++;
  }

  uint32_t *bss32 = reinterpret_cast<uint32_t *>(_cps2_bss_start);
  const uint32_t *bss_end32 = reinterpret_cast<const uint32_t *>(
      reinterpret_cast<uintptr_t>(_cps2_bss_end) & ~uintptr_t(3u));
  while (bss32 < bss_end32) {
    *bss32++ = 0u;
  }
  uint8_t *bss = reinterpret_cast<uint8_t *>(bss32);
  while (bss < _cps2_bss_end) {
    *bss++ = 0u;
  }

  patch_init_sentinel = 0x43505332u; // "CPS2"
}

} // namespace detail

// automatically invoked by cps2_patcher trampolines before any hook runs;
// kept as an inline wrapper for backwards compatibility
extern "C" [[gnu::used]] inline void _cps2_patch_init_once() {
  constexpr uint32_t kInitMagic = 0x43505332u; // "CPS2"
  if (detail::patch_init_sentinel == kInitMagic) {
    return;
  }
  detail::patch_init_once_cold();
}

inline void init_once() { _cps2_patch_init_once(); }

namespace detail {

template <auto Impl> struct RegCallAdapter;

template <typename RetPtr, typename ArgD0, typename ArgD1, typename ArgA0,
          RetPtr (*Impl)(ArgD0, ArgD1, ArgA0)>
struct RegCallAdapter<Impl> {
  [[gnu::noinline, gnu::used]] static void thunk() {
    register ArgD0 p_d0 asm("d0");
    register ArgD1 p_d1 asm("d1");
    register ArgA0 p_a0 asm("a0");
    asm volatile("" : "=d"(p_d0), "=d"(p_d1), "=a"(p_a0));
    register RetPtr out asm("a0") = Impl(p_d0, p_d1, p_a0);
    asm volatile("" : "+a"(out));
  }

  [[gnu::always_inline]] static inline RetPtr call(ArgD0 d0_in, ArgD1 d1_in,
                                                   ArgA0 a0_in) {
    register ArgD0 r_d0 asm("d0") = d0_in;
    register ArgD1 r_d1 asm("d1") = d1_in;
    register ArgA0 r_a0 asm("a0") = a0_in;
    asm volatile("jsr %a3"
                 : "+d"(r_d0), "+d"(r_d1), "+a"(r_a0)
                 : "i"(thunk)
                 : "a1", "memory", "cc");
    return r_a0;
  }
};

template <typename RetPtr, typename ArgD0, typename ArgD1, typename ArgA0,
          typename ArgA1, RetPtr (*Impl)(ArgD0, ArgD1, ArgA0, ArgA1)>
struct RegCallAdapter<Impl> {
  [[gnu::noinline, gnu::used]] static void thunk() {
    register ArgD0 p_d0 asm("d0");
    register ArgD1 p_d1 asm("d1");
    register ArgA0 p_a0 asm("a0");
    register ArgA1 p_a1 asm("a1");
    asm volatile("" : "=d"(p_d0), "=d"(p_d1), "=a"(p_a0), "=a"(p_a1));
    register RetPtr out asm("a0") = Impl(p_d0, p_d1, p_a0, p_a1);
    asm volatile("" : "+a"(out));
  }

  [[gnu::always_inline]] static inline RetPtr call(ArgD0 d0_in, ArgD1 d1_in,
                                                   ArgA0 a0_in, ArgA1 a1_in) {
    register ArgD0 r_d0 asm("d0") = d0_in;
    register ArgD1 r_d1 asm("d1") = d1_in;
    register ArgA0 r_a0 asm("a0") = a0_in;
    register ArgA1 r_a1 asm("a1") = a1_in;
    asm volatile("jsr %a4"
                 : "+d"(r_d0), "+d"(r_d1), "+a"(r_a0), "+a"(r_a1)
                 : "i"(thunk)
                 : "memory", "cc");
    return r_a0;
  }
};

} // namespace detail

// invoke a non-inlined 3- or 4-argument C++ function strictly through 68000
// caller-saved registers (d0, d1, a0[, a1]) and return the pointer result in
// a0
template <auto Impl, typename... Args>
[[gnu::always_inline]] inline auto regcall_a0(Args... args) {
  return detail::RegCallAdapter<Impl>::call(args...);
}

// Call a commercial 68000 ROM subroutine from C++ with full register I/O
// (loads D0-D7/A0-A6 from `io`, calls `rom_addr`, writes D0-D7/A0-A6/SR back)
inline void call_rom(uint32_t rom_addr, HookRegs &io) {
  register uint32_t a0_io asm("a0") = reinterpret_cast<uintptr_t>(&io);
  register uint32_t a1_target asm("a1") = rom_addr;
  __asm__ volatile("movem.l %%d2-%%d7/%%a2-%%a6,-(%%sp)\n\t"
                   "move.l %%a0,-(%%sp)\n\t"
                   "pea 1f(%%pc)\n\t"
                   "move.l %%a1,-(%%sp)\n\t"
                   "movem.l (%%a0),%%d0-%%d7\n\t"
                   "movem.l 36(%%a0),%%a1-%%a6\n\t"
                   "movea.l 32(%%a0),%%a0\n\t"
                   "rts\n"
                   "1:\n\t"
                   "move.w %%sr,-(%%sp)\n\t"
                   "move.l %%a0,-(%%sp)\n\t"
                   "movea.l 6(%%sp),%%a0\n\t"
                   "movem.l %%d0-%%d7,(%%a0)\n\t"
                   "movem.l %%a1-%%a6,36(%%a0)\n\t"
                   "move.l (%%sp)+,32(%%a0)\n\t"
                   "move.w (%%sp)+,60(%%a0)\n\t"
                   "addq.l #4,%%sp\n\t"
                   "movem.l (%%sp)+,%%d2-%%d7/%%a2-%%a6\n\t"
                   : "+a"(a0_io), "+a"(a1_target)
                   :
                   : "d0", "d1", "memory", "cc");
}

// Call a commercial 68000 ROM subroutine taking no register inputs/outputs
inline void call_rom(uint32_t rom_addr) {
  HookRegs io{};
  call_rom(rom_addr, io);
}

enum class Reg : uint8_t {
  D0 = 0,
  D1 = 1,
  D2 = 2,
  D3 = 3,
  D4 = 4,
  D5 = 5,
  D6 = 6,
  D7 = 7,
  A0 = 8,
  A1 = 9,
  A2 = 10,
  A3 = 11,
  A4 = 12,
  A5 = 13,
  A6 = 14,
  None = 255,
};

template <Reg R, typename T> struct Arg {
  static_assert(R != Reg::None, "Arg register cannot be Reg::None");
  static constexpr Reg reg = R;
  using Type = T;
};

namespace detail {

template <typename T> inline constexpr bool is_pointer_v = false;
template <typename T> inline constexpr bool is_pointer_v<T *> = true;

template <typename A, typename B> inline constexpr bool is_same_v = false;
template <typename T> inline constexpr bool is_same_v<T, T> = true;

template <Reg R, typename T>
[[gnu::always_inline]] inline void pack_reg(HookRegs &io, T val) {
  static_assert(static_cast<uint8_t>(R) < 15u, "Invalid 68000 register");
  uint32_t raw = 0u;
  if constexpr (is_same_v<T, cps2::RamView> || is_same_v<T, cps2::RomView>) {
    raw = val.addr();
  } else if constexpr (is_pointer_v<T>) {
    raw = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(val));
  } else {
    raw = static_cast<uint32_t>(val);
  }
  if constexpr (static_cast<uint8_t>(R) < 8u) {
    io.d[static_cast<uint8_t>(R)] = raw;
  } else {
    io.a[static_cast<uint8_t>(R) - 8u] = raw;
  }
}

template <Reg R, typename T>
[[gnu::always_inline]] inline T unpack_reg(const HookRegs &io) {
  if constexpr (is_same_v<T, void> || R == Reg::None) {
    return;
  } else {
    static_assert(static_cast<uint8_t>(R) < 15u, "Invalid 68000 register");
    const uint32_t raw = (static_cast<uint8_t>(R) < 8u)
                             ? io.d[static_cast<uint8_t>(R)]
                             : io.a[static_cast<uint8_t>(R) - 8u];
    if constexpr (is_same_v<T, cps2::RamView> || is_same_v<T, cps2::RomView>) {
      return T(raw);
    } else if constexpr (is_pointer_v<T>) {
      return reinterpret_cast<T>(static_cast<uintptr_t>(raw));
    } else if constexpr (is_same_v<T, bool>) {
      return static_cast<uint8_t>(raw) != 0u;
    } else {
      return static_cast<T>(raw);
    }
  }
}

} // namespace detail

/// Strongly typed wrapper around cps2::patch::call_rom() for invoking
/// commercial 68000 ROM subroutines like normal C++ functions.
/// Preserves live A5 game globals unless overridden by an Arg<Reg::A5, ...>.
template <uint32_t Addr, Reg RetReg, typename RetType, typename... ArgSpecs>
struct RomFn {
  static_assert(detail::is_same_v<RetType, void> || RetReg != Reg::None,
                "Non-void RomFn requires a return Reg");
  static constexpr uint32_t address = Addr;
  static constexpr bool kOverridesA5 =
      (false || ... || (ArgSpecs::reg == Reg::A5));

  static inline RetType call(typename ArgSpecs::Type... args) {
    HookRegs io{};
    if constexpr (!kOverridesA5) {
      __asm__ volatile("move.l %%a5, %0" : "=rm"(io.a[5]));
    }
    (detail::pack_reg<ArgSpecs::reg>(io, args), ...);
    call_rom(Addr, io);
    return detail::unpack_reg<RetReg, RetType>(io);
  }

  static inline RetType call_with_regs(HookRegs &io,
                                       typename ArgSpecs::Type... args) {
    (detail::pack_reg<ArgSpecs::reg>(io, args), ...);
    call_rom(Addr, io);
    return detail::unpack_reg<RetReg, RetType>(io);
  }
};

template <uint32_t Addr, typename... ArgSpecs>
using RomProc = RomFn<Addr, Reg::None, void, ArgSpecs...>;

} // namespace cps2::patch

namespace cps2::m68k {

template <unsigned long N> struct Code {
  uint8_t bytes[N]{};
  static constexpr unsigned long size = N;
};

constexpr Code<2> word(uint16_t w) {
  return {{static_cast<uint8_t>((w >> 8) & 0xffu),
           static_cast<uint8_t>(w & 0xffu)}};
}

constexpr Code<4> longword(uint32_t l) {
  return {{static_cast<uint8_t>((l >> 24) & 0xffu),
           static_cast<uint8_t>((l >> 16) & 0xffu),
           static_cast<uint8_t>((l >> 8) & 0xffu),
           static_cast<uint8_t>(l & 0xffu)}};
}

template <unsigned long A, unsigned long B>
constexpr Code<A + B> operator+(const Code<A> &a, const Code<B> &b) {
  Code<A + B> out{};
  for (unsigned long i = 0; i < A; ++i)
    out.bytes[i] = a.bytes[i];
  for (unsigned long i = 0; i < B; ++i)
    out.bytes[A + i] = b.bytes[i];
  return out;
}

// common 68000 instructions
constexpr Code<2> nop() { return word(0x4e71u); }
constexpr Code<2> rts() { return word(0x4e75u); }
constexpr Code<2> rte() { return word(0x4e73u); }
constexpr Code<2> illegal() { return word(0x4afcu); }
constexpr Code<2> moveq(int8_t imm, uint8_t dn) {
  return word(static_cast<uint16_t>(0x7000u | ((dn & 7u) << 9) |
                                    static_cast<uint8_t>(imm)));
}
constexpr Code<2> bra_s(int8_t disp) {
  return word(static_cast<uint16_t>(0x6000u | static_cast<uint8_t>(disp)));
}
constexpr Code<4> bra_w(int16_t disp) {
  return word(0x6000u) + word(static_cast<uint16_t>(disp));
}
constexpr Code<6> jmp(uint32_t abs_addr) {
  return word(0x4ef9u) + longword(abs_addr);
}
constexpr Code<6> jsr(uint32_t abs_addr) {
  return word(0x4eb9u) + longword(abs_addr);
}
constexpr Code<2> trap(uint8_t vec) {
  return word(static_cast<uint16_t>(0x4e40u | (vec & 0x0fu)));
}

} // namespace cps2::m68k

namespace cps2::patch {

template <unsigned long N> struct RawPatchEntry {
  uint32_t target_addr;
  uint32_t byte_len;
  uint8_t data[N];
};

template <unsigned long Count, unsigned long N>
constexpr RawPatchEntry<Count * N> make_patch(uint32_t addr,
                                              const m68k::Code<N> &code) {
  static_assert(Count > 0u, "PATCH repeat count must be >= 1");
  RawPatchEntry<Count * N> entry{addr, static_cast<uint32_t>(Count * N), {}};
  for (unsigned long c = 0; c < Count; ++c) {
    for (unsigned long i = 0; i < N; ++i) {
      entry.data[c * N + i] = code.bytes[i];
    }
  }
  return entry;
}

template <typename... Bytes>
constexpr m68k::Code<sizeof...(Bytes)> bytes(Bytes... vals) {
  static_assert(sizeof...(Bytes) > 0u, "bytes() requires at least one byte");
  return {{static_cast<uint8_t>(vals)...}};
}

template <unsigned long N>
constexpr m68k::Code<N - 1u> ascii(const char (&str)[N]) {
  static_assert(N > 1u, "ascii() requires a non-empty string literal");
  m68k::Code<N - 1u> out{};
  for (unsigned long i = 0; i < N - 1u; ++i) {
    out.bytes[i] = static_cast<uint8_t>(str[i]);
  }
  return out;
}

template <unsigned long N> constexpr m68k::Code<N> cstr(const char (&str)[N]) {
  m68k::Code<N> out{};
  for (unsigned long i = 0; i < N; ++i) {
    out.bytes[i] = static_cast<uint8_t>(str[i]);
  }
  return out;
}

} // namespace cps2::patch

// -----------------------------------------------------------------------------
// Internal preprocessor helpers (not part of the public API)
// -----------------------------------------------------------------------------

// two-stage token pasting so __LINE__ expands before concatenation, producing
// unique static descriptor variable names per declaration line
#define CPS2_DETAIL_CONCAT_IMPL(a, b) a##b
#define CPS2_DETAIL_CONCAT(a, b) CPS2_DETAIL_CONCAT_IMPL(a, b)

// variadic arity dispatchers used to give public macros optional trailing args:
//   - SELECT_2_OR_3: 2 args -> selects M2, 3 args -> selects M3
//   - SELECT_1_OR_2: 1 arg  -> selects M1, 2 args -> selects M2
#define CPS2_DETAIL_SELECT_2_OR_3(_1, _2, _3, NAME, ...) NAME
#define CPS2_DETAIL_SELECT_1_OR_2(_1, _2, NAME, ...) NAME

// Implementation of PATCH(addr, code[, count]) -> .cps2_patches (encrypted)
#define CPS2_DETAIL_PATCH_3(addr_expr, code_expr, count_expr)                  \
  static_assert(((static_cast<uint32_t>(addr_expr)) & 1u) == 0u,               \
                "PATCH address must be 16-bit aligned");                       \
  [[gnu::used, gnu::section(".cps2_patches"), gnu::aligned(1)]]                \
  static const auto CPS2_DETAIL_CONCAT(cps2_patch_, __COUNTER__) =             \
      ::cps2::patch::make_patch<(count_expr)>(                                 \
          static_cast<uint32_t>(addr_expr), (code_expr))

#define CPS2_DETAIL_PATCH_2(addr_expr, code_expr)                              \
  CPS2_DETAIL_PATCH_3(addr_expr, code_expr, 1u)

// Implementation of PATCH_ASM(addr, asm_body[, max_bytes]) -> .cps2_patches
#define CPS2_DETAIL_PATCH_ASM_3(addr_expr, asm_body, max_bytes_expr)           \
  static_assert(((static_cast<uint32_t>(addr_expr)) & 1u) == 0u,               \
                "PATCH_ASM address must be 16-bit aligned");                   \
  static_assert(((static_cast<uint32_t>(max_bytes_expr)) & 1u) == 0u,          \
                "PATCH_ASM max_bytes must be even");                           \
  [[gnu::used, gnu::noinline, gnu::section(".cps2_patch_asm_discard")]]        \
  static void CPS2_DETAIL_CONCAT(cps2_patch_asm_, __COUNTER__)() {             \
    __asm__ volatile(".pushsection .cps2_patches, \"a\", @progbits\n\t"        \
                     ".long %c0\n\t"                                           \
                     ".long 99991f - 99990f\n\t"                               \
                     "99990:\n\t"                                              \
                     :                                                         \
                     : "i"(static_cast<uint32_t>(addr_expr)));                 \
    __asm__ volatile(asm_body);                                                \
    __asm__ volatile(                                                          \
        "\n\t99991:\n\t"                                                       \
        ".if (99991b - 99990b) & 1\n\t"                                        \
        ".error \"PATCH_ASM payload must have even byte length\"\n\t"          \
        ".endif\n\t"                                                           \
        ".if %c0 && ((99991b - 99990b) > %c0)\n\t"                             \
        ".error \"PATCH_ASM payload exceeds max_bytes\"\n\t"                   \
        ".endif\n\t"                                                           \
        ".popsection\n\t"                                                      \
        :                                                                      \
        : "i"(static_cast<uint32_t>(max_bytes_expr)));                         \
  }                                                                            \
  using CPS2_DETAIL_CONCAT(cps2_patch_asm_decl_, __COUNTER__) = void

#define CPS2_DETAIL_PATCH_ASM_2(addr_expr, asm_body)                           \
  CPS2_DETAIL_PATCH_ASM_3(addr_expr, asm_body, 0u)

// implementation of PATCH_DATA(addr, data[, count]) -> .cps2_data_patches
// (unencrypted ROM data; odd or even addresses allowed).
#define CPS2_DETAIL_PATCH_DATA_3(addr_expr, data_expr, count_expr)             \
  [[gnu::used, gnu::section(".cps2_data_patches"), gnu::aligned(1)]]           \
  static const auto CPS2_DETAIL_CONCAT(cps2_data_patch_, __COUNTER__) =        \
      ::cps2::patch::make_patch<(count_expr)>(                                 \
          static_cast<uint32_t>(addr_expr), (data_expr))

#define CPS2_DETAIL_PATCH_DATA_2(addr_expr, data_expr)                         \
  CPS2_DETAIL_PATCH_DATA_3(addr_expr, data_expr, 1u)

// implementation of CPS2_HOOK_CTX(target_addr, fn_name[, flags])
#define CPS2_DETAIL_HOOK_CTX_3(target_addr_expr, fn_name, flags_expr)          \
  static_assert(((static_cast<uint32_t>(target_addr_expr)) & 1u) == 0u,        \
                "CPS2_HOOK_CTX target_addr must be 16-bit aligned");           \
  static_assert(sizeof(::cps2::patch::HookStackMarker<                         \
                       ((static_cast<uint32_t>(flags_expr)) &                  \
                        ::cps2::patch::PrivateStack) != 0u>) != 0);            \
  static void fn_name(::cps2::patch::HookRegs *regs);                          \
  [[gnu::used, gnu::section(".cps2_hooks")]]                                   \
  static const ::cps2::patch::HookDescriptor CPS2_DETAIL_CONCAT(               \
      cps2_hook_desc_, __COUNTER__){                                           \
      static_cast<uint32_t>(target_addr_expr),                                 \
      static_cast<uint32_t>(reinterpret_cast<uintptr_t>(+fn_name)),            \
      ::cps2::patch::SaveAllRegs | ::cps2::patch::PassRegs |                   \
          static_cast<uint32_t>(flags_expr),                                   \
  };                                                                           \
  static void fn_name(::cps2::patch::HookRegs *regs)

#define CPS2_DETAIL_HOOK_CTX_2(target_addr_expr, fn_name)                      \
  CPS2_DETAIL_HOOK_CTX_3(target_addr_expr, fn_name, ::cps2::patch::None)

// implementation of CPS2_HOOK(target_addr, fn_name[, flags])
#define CPS2_DETAIL_HOOK_3(target_addr_expr, fn_name, flags_expr)              \
  static_assert(((static_cast<uint32_t>(target_addr_expr)) & 1u) == 0u,        \
                "CPS2_HOOK target_addr must be 16-bit aligned");               \
  static_assert(                                                               \
      ((static_cast<uint32_t>(flags_expr)) & ::cps2::patch::PassRegs) == 0u,   \
      "Use CPS2_HOOK_CTX when passing HookRegs*");                             \
  static_assert(sizeof(::cps2::patch::HookStackMarker<                         \
                       ((static_cast<uint32_t>(flags_expr)) &                  \
                        ::cps2::patch::PrivateStack) != 0u>) != 0);            \
  static void fn_name();                                                       \
  [[gnu::used, gnu::section(".cps2_hooks")]]                                   \
  static const ::cps2::patch::HookDescriptor CPS2_DETAIL_CONCAT(               \
      cps2_hook_desc_, __COUNTER__){                                           \
      static_cast<uint32_t>(target_addr_expr),                                 \
      static_cast<uint32_t>(reinterpret_cast<uintptr_t>(+fn_name)),            \
      static_cast<uint32_t>(flags_expr),                                       \
  };                                                                           \
  static void fn_name()

#define CPS2_DETAIL_HOOK_2(target_addr_expr, fn_name)                          \
  CPS2_DETAIL_HOOK_3(target_addr_expr, fn_name, ::cps2::patch::None)

// implementation of CPS2_VBLANK_HOOK(fn_name[, flags])
#if defined(CPS2_AUTO_VBLANK_ADDR)
#define CPS2_DETAIL_VBLANK_HOOK_2(fn_name, flags_expr)                         \
  static_assert(                                                               \
      ((static_cast<uint32_t>(flags_expr)) & ::cps2::patch::PrivateStack) ==   \
          0u,                                                                  \
      "CPS2_VBLANK_HOOK runs on the 68000 Supervisor Stack (SSP) and must "    \
      "not use PrivateStack");                                                 \
  CPS2_DETAIL_HOOK_3(CPS2_AUTO_VBLANK_ADDR, fn_name, flags_expr)
#else
#define CPS2_DETAIL_VBLANK_HOOK_2(fn_name, flags_expr)                         \
  static_assert(                                                               \
      ((static_cast<uint32_t>(flags_expr)) & ::cps2::patch::PrivateStack) ==   \
          0u,                                                                  \
      "CPS2_VBLANK_HOOK runs on the 68000 Supervisor Stack (SSP) and must "    \
      "not use PrivateStack");                                                 \
  CPS2_DETAIL_HOOK_3(0u, fn_name, flags_expr)
#endif

#define CPS2_DETAIL_VBLANK_HOOK_1(fn_name)                                     \
  CPS2_DETAIL_VBLANK_HOOK_2(fn_name, ::cps2::patch::None)

#define CPS2_DETAIL_HOOK_REPLACE_3(target_addr_expr, fn_name, flags_expr)      \
  CPS2_DETAIL_HOOK_3(target_addr_expr, fn_name,                                \
                     ::cps2::patch::SkipOrig |                                 \
                         static_cast<uint32_t>(flags_expr))

#define CPS2_DETAIL_HOOK_REPLACE_2(target_addr_expr, fn_name)                  \
  CPS2_DETAIL_HOOK_3(target_addr_expr, fn_name, ::cps2::patch::SkipOrig)

#define CPS2_DETAIL_HOOK_REPLACE_CTX_3(target_addr_expr, fn_name, flags_expr)  \
  CPS2_DETAIL_HOOK_CTX_3(target_addr_expr, fn_name,                            \
                         ::cps2::patch::SkipOrig |                             \
                             static_cast<uint32_t>(flags_expr))

#define CPS2_DETAIL_HOOK_REPLACE_CTX_2(target_addr_expr, fn_name)              \
  CPS2_DETAIL_HOOK_CTX_3(target_addr_expr, fn_name, ::cps2::patch::SkipOrig)

// -----------------------------------------------------------------------------
// Public ROM patching and hook macros
// -----------------------------------------------------------------------------

// overwrite 68000 program ROM (encrypted opcode/immediate space) at a 16-bit
// aligned address. Optional 3rd argument repeats `code` `count` times
//   PATCH(addr, code)
//   PATCH(addr, code, count)
#define PATCH(...)                                                             \
  CPS2_DETAIL_SELECT_2_OR_3(__VA_ARGS__, CPS2_DETAIL_PATCH_3,                  \
                            CPS2_DETAIL_PATCH_2)(__VA_ARGS__)

// Assemble raw 68000 mnemonics directly into .cps2_patches (encrypted code
// space). Relative branches resolve to labels inside `asm_body` (use absolute
// `jmp`/`jsr 0x00xxxxxx` for external ROM targets); 68000 signed 16-bit
// displacements (e.g. `-0x6156(a5)`) are validated by m68k-elf-as. Avoid GAS
// numeric labels 99990/99991; both `%a5` and bare `a5` work under
// cps2_add_patch. Optional 3rd arg enforces byte length <= max_bytes.
//   PATCH_ASM(addr, "...")
//   PATCH_ASM(addr, "...", max_bytes)
#define PATCH_ASM(...)                                                         \
  CPS2_DETAIL_SELECT_2_OR_3(__VA_ARGS__, CPS2_DETAIL_PATCH_ASM_3,              \
                            CPS2_DETAIL_PATCH_ASM_2)(__VA_ARGS__)

// Overwrite encrypted program ROM bytes [start_addr, end_addr) with NOP
// (0x4e71) instructions. Both bounds must be 16-bit aligned with end_addr >
// start_addr.
#define PATCH_NOP_RANGE(start_addr, end_addr)                                  \
  static_assert(((static_cast<uint32_t>(start_addr)) & 1u) == 0u,              \
                "PATCH_NOP_RANGE start must be 16-bit aligned");               \
  static_assert(((static_cast<uint32_t>(end_addr)) & 1u) == 0u,                \
                "PATCH_NOP_RANGE end must be 16-bit aligned");                 \
  static_assert(static_cast<uint32_t>(end_addr) >                              \
                    static_cast<uint32_t>(start_addr),                         \
                "PATCH_NOP_RANGE requires end > start");                       \
  PATCH(                                                                       \
      (start_addr), ::cps2::m68k::nop(),                                       \
      ((static_cast<uint32_t>(end_addr) - static_cast<uint32_t>(start_addr)) / \
       2u))

// Overwrite unencrypted ROM data (strings, tables, palettes) at any byte
// address. Optional 3rd argument repeats `data` `count` times
//   PATCH_DATA(addr, data)
//   PATCH_DATA(addr, data, count)
#define PATCH_DATA(...)                                                        \
  CPS2_DETAIL_SELECT_2_OR_3(__VA_ARGS__, CPS2_DETAIL_PATCH_DATA_3,             \
                            CPS2_DETAIL_PATCH_DATA_2)(__VA_ARGS__)

// inject a C++ hook at `target_addr` saving/restoring only ABI caller-saved
// registers (d0-d1/a0-a1). Optional 3rd argument supplies HookFlags
//   CPS2_HOOK(target_addr, fn_name[, flags]) { ... }
#define CPS2_HOOK(...)                                                         \
  CPS2_DETAIL_SELECT_2_OR_3(__VA_ARGS__, CPS2_DETAIL_HOOK_3,                   \
                            CPS2_DETAIL_HOOK_2)(__VA_ARGS__)

// inject a C++ hook at `target_addr` saving all registers (d0-d7/a0-a6) and
// passing `cps2::patch::HookRegs *regs` to the handler for inspection/mutation
//   CPS2_HOOK_CTX(target_addr, fn_name[, flags]) { ... }
#define CPS2_HOOK_CTX(...)                                                     \
  CPS2_DETAIL_SELECT_2_OR_3(__VA_ARGS__, CPS2_DETAIL_HOOK_CTX_3,               \
                            CPS2_DETAIL_HOOK_CTX_2)(__VA_ARGS__)

// inject a once-per-frame hook at the auto-discovered CPS2_AUTO_VBLANK_ADDR
// site (runs on SSP; PrivateStack is disallowed)
//   CPS2_VBLANK_HOOK(fn_name[, flags]) { ... }
#define CPS2_VBLANK_HOOK(...)                                                  \
  CPS2_DETAIL_SELECT_1_OR_2(__VA_ARGS__, CPS2_DETAIL_VBLANK_HOOK_2,            \
                            CPS2_DETAIL_VBLANK_HOOK_1)(__VA_ARGS__)

// Replace stolen instruction(s) at `target_addr` without re-executing them
#define CPS2_HOOK_REPLACE(...)                                                 \
  CPS2_DETAIL_SELECT_2_OR_3(__VA_ARGS__, CPS2_DETAIL_HOOK_REPLACE_3,           \
                            CPS2_DETAIL_HOOK_REPLACE_2)(__VA_ARGS__)

#define CPS2_HOOK_REPLACE_CTX(...)                                             \
  CPS2_DETAIL_SELECT_2_OR_3(__VA_ARGS__, CPS2_DETAIL_HOOK_REPLACE_CTX_3,       \
                            CPS2_DETAIL_HOOK_REPLACE_CTX_2)(__VA_ARGS__)

// Shorthand replace macros using PrivateStack + SaveAllRegs
#define PATCH_REPLACE(target_addr, fn_name)                                    \
  CPS2_HOOK_REPLACE(target_addr, fn_name,                                      \
                    ::cps2::patch::PrivateStack | ::cps2::patch::SaveAllRegs)

#define PATCH_REPLACE_REGS(target_addr, fn_name)                               \
  CPS2_HOOK_REPLACE_CTX(target_addr, fn_name, ::cps2::patch::PrivateStack)

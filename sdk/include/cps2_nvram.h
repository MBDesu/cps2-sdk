#pragma once
#ifndef CPS2_SDK_NVRAM_H
#define CPS2_SDK_NVRAM_H

#include "cps2_hw.h"
#include "cps2_memops.h"

#include <stdint.h>

namespace cps2::nvram {

inline constexpr uint8_t kWordCount = 64u;  // 93C46: 64 x 16-bit words
inline constexpr uint8_t kByteSize = 128u;  // 128 bytes total
inline constexpr uint8_t kChecksumSeed = 0xa5u;

/// Configuration for the shared CPS2 board output register (0x804040).
///
/// - Homebrew projects can omit this parameter (the default preserves
///   0x0808 so the QSound Z80 stays out of reset).
/// - ROM patches should supply the base game's VBlank busy flag and output
///   shadow RAM addresses so EEPROM transfers never conflict with the game's
///   VBlank register writes or coin/audio control bits.
struct BusConfig {
  uint16_t base_mask = 0x0808u;     // Fixed bits preserved on 0x804040
  uint32_t busy_flag_addr = 0u;     // Optional game RAM byte set to 1 while active
  uint32_t shadow16_addr = 0u;      // Optional 16-bit game shadow for 0x804040
  uint16_t shadow16_mask = 0x7f33u; // Mask applied to shadow16_addr
  uint32_t shadow8_addr = 0u;       // Optional 8-bit shadow (e.g. Z80 reset byte)
  uint8_t shadow8_or = 0x08u;       // Bits forced set on shadow8_addr
};

namespace detail {

inline constexpr uint16_t kEepromCs = 0x4000u;
inline constexpr uint16_t kEepromClk = 0x2000u;
inline constexpr uint16_t kEepromDi = 0x1000u;
inline constexpr uint16_t kEepromPinMask = 0x7000u;

inline constexpr uint16_t kCmdRead = 0x0180u;
inline constexpr uint16_t kCmdWrite = 0x0140u;
inline constexpr uint16_t kCmdErase = 0x01c0u;
inline constexpr uint16_t kCmdEwen = 0x0130u;
inline constexpr uint16_t kCmdEral = 0x0120u;
inline constexpr uint16_t kCmdEwds = 0x0100u;

inline void write_latch(uint16_t eeprom_bits, const BusConfig &cfg) {
  uint16_t base = cfg.base_mask;
  if (cfg.shadow16_addr != 0u) {
    base = static_cast<uint16_t>(
        base | (cps2::read16(cfg.shadow16_addr) & cfg.shadow16_mask));
  }
  if (cfg.shadow8_addr != 0u) {
    base = static_cast<uint16_t>(
        base | static_cast<uint16_t>(cps2::read8(cfg.shadow8_addr) |
                                     cfg.shadow8_or));
  }
  cps2::reg_board_out() =
      static_cast<uint16_t>(base | (eeprom_bits & kEepromPinMask));
}

inline void pulse_clk(uint16_t eeprom_bits, const BusConfig &cfg) {
  write_latch(static_cast<uint16_t>(eeprom_bits | kEepromClk), cfg);
  write_latch(static_cast<uint16_t>(eeprom_bits & ~kEepromClk), cfg);
}

inline void send_bits(uint16_t &state, uint32_t val, uint8_t count,
                      const BusConfig &cfg) {
  for (uint8_t i = count; i > 0u; --i) {
    if ((val >> (i - 1u)) & 1u) {
      state = static_cast<uint16_t>(state | kEepromDi);
    } else {
      state = static_cast<uint16_t>(state & ~kEepromDi);
    }
    write_latch(state, cfg);
    pulse_clk(state, cfg);
  }
}

inline void send_cmd(uint16_t cmd9, const BusConfig &cfg) {
  uint16_t state = kEepromCs;
  write_latch(state, cfg);
  send_bits(state, cmd9, 9u, cfg);
}

inline void end_cmd(const BusConfig &cfg) {
  write_latch(0u, cfg);
  pulse_clk(0u, cfg);
}

inline void wait_ready(const BusConfig &cfg) {
  uint16_t state = kEepromCs;
  write_latch(state, cfg);
  for (uint32_t i = 0u; i < 40000u; ++i) {
    pulse_clk(state, cfg);
    if ((cps2::reg_in2() & 1u) != 0u) {
      break;
    }
  }
  end_cmd(cfg);
}

inline uint16_t read_word_raw(uint8_t addr, const BusConfig &cfg) {
  send_cmd(static_cast<uint16_t>(kCmdRead | (addr & 0x3fu)), cfg);
  uint16_t val = 0u;
  for (uint8_t i = 0u; i < 16u; ++i) {
    pulse_clk(kEepromCs, cfg);
    val = static_cast<uint16_t>((val << 1) | (cps2::reg_in2() & 1u));
  }
  end_cmd(cfg);
  return val;
}

inline void erase_word_raw(uint8_t addr, const BusConfig &cfg) {
  send_cmd(static_cast<uint16_t>(kCmdErase | (addr & 0x3fu)), cfg);
  end_cmd(cfg);
  wait_ready(cfg);
}

inline void write_word_raw(uint8_t addr, uint16_t data, const BusConfig &cfg) {
  const uint8_t a = addr & 0x3fu;
  // Erase before write so both real 93C46 silicon and emulators program cleanly.
  erase_word_raw(a, cfg);

  uint16_t state = kEepromCs;
  write_latch(state, cfg);
  send_bits(state, static_cast<uint32_t>(kCmdWrite | a), 9u, cfg);
  send_bits(state, data, 16u, cfg);
  end_cmd(cfg);
  wait_ready(cfg);
}

struct ReadSession {
  const BusConfig &cfg;
  explicit ReadSession(const BusConfig &c) : cfg(c) {
    if (cfg.busy_flag_addr != 0u) {
      cps2::write8(cfg.busy_flag_addr, 1u);
    }
  }
  ~ReadSession() {
    if (cfg.busy_flag_addr != 0u) {
      cps2::write8(cfg.busy_flag_addr, 0u);
    }
  }
};

struct WriteSession {
  const BusConfig &cfg;
  explicit WriteSession(const BusConfig &c) : cfg(c) {
    if (cfg.busy_flag_addr != 0u) {
      cps2::write8(cfg.busy_flag_addr, 1u);
    }
    send_cmd(kCmdEwen, cfg);
    end_cmd(cfg);
  }
  ~WriteSession() {
    send_cmd(kCmdEwds, cfg);
    end_cmd(cfg);
    if (cfg.busy_flag_addr != 0u) {
      cps2::write8(cfg.busy_flag_addr, 0u);
    }
  }
};

} // namespace detail

/// Number of 16-bit EEPROM words needed to store a checksummed record with
/// `payload_bytes` bytes (1-byte magic + payload + optional 0-pad + 1-byte XOR
/// checksum).
[[nodiscard]] constexpr uint8_t record_word_count(uint8_t payload_bytes) {
  return static_cast<uint8_t>((static_cast<uint16_t>(payload_bytes) + 3u) >> 1);
}

/// Read a single 16-bit word (addr in 0..63) from the 93C46 EEPROM.
[[nodiscard]] inline uint16_t read_word(uint8_t word_addr,
                                        const BusConfig &cfg = {}) {
  detail::ReadSession session(cfg);
  return detail::read_word_raw(word_addr, cfg);
}

/// Erase and write a single 16-bit word (addr in 0..63) to the 93C46 EEPROM.
inline void write_word(uint8_t word_addr, uint16_t value,
                       const BusConfig &cfg = {}) {
  detail::WriteSession session(cfg);
  detail::write_word_raw(word_addr, value, cfg);
}

/// Read `word_count` consecutive 16-bit words starting at `word_start`.
inline void read_words(uint8_t word_start, uint16_t *dst, uint8_t word_count,
                       const BusConfig &cfg = {}) {
  if (dst == nullptr || word_count == 0u || word_start >= kWordCount) {
    return;
  }
  const uint8_t avail = static_cast<uint8_t>(kWordCount - word_start);
  const uint8_t count = (word_count > avail) ? avail : word_count;
  detail::ReadSession session(cfg);
  for (uint8_t i = 0u; i < count; ++i) {
    dst[i] = detail::read_word_raw(static_cast<uint8_t>(word_start + i), cfg);
  }
}

/// Write `word_count` consecutive 16-bit words starting at `word_start` inside
/// a single EWEN/EWDS programming session.
inline void write_words(uint8_t word_start, const uint16_t *src,
                        uint8_t word_count, const BusConfig &cfg = {}) {
  if (src == nullptr || word_count == 0u || word_start >= kWordCount) {
    return;
  }
  const uint8_t avail = static_cast<uint8_t>(kWordCount - word_start);
  const uint8_t count = (word_count > avail) ? avail : word_count;
  detail::WriteSession session(cfg);
  for (uint8_t i = 0u; i < count; ++i) {
    detail::write_word_raw(static_cast<uint8_t>(word_start + i), src[i], cfg);
  }
}

/// Erase a single 16-bit word (resets to 0xFFFF).
inline void erase_word(uint8_t word_addr, const BusConfig &cfg = {}) {
  detail::WriteSession session(cfg);
  detail::erase_word_raw(word_addr, cfg);
}

/// Erase the entire 93C46 EEPROM (all 64 words reset to 0xFFFF).
inline void erase_all(const BusConfig &cfg = {}) {
  detail::WriteSession session(cfg);
  detail::send_cmd(detail::kCmdEral, cfg);
  detail::end_cmd(cfg);
  detail::wait_ready(cfg);
}

/// Read `byte_count` big-endian bytes starting at `byte_offset` (0..127).
inline void read_bytes(uint8_t byte_offset, void *dst, uint8_t byte_count,
                       const BusConfig &cfg = {}) {
  if (dst == nullptr || byte_count == 0u || byte_offset >= kByteSize) {
    return;
  }
  const uint8_t avail = static_cast<uint8_t>(kByteSize - byte_offset);
  uint8_t rem = (byte_count > avail) ? avail : byte_count;
  uint8_t pos = byte_offset;
  auto *out = static_cast<uint8_t *>(dst);

  detail::ReadSession session(cfg);
  if ((pos & 1u) != 0u) {
    const uint16_t w = detail::read_word_raw(static_cast<uint8_t>(pos >> 1), cfg);
    *out++ = static_cast<uint8_t>(w & 0xffu);
    ++pos;
    --rem;
  }
  while (rem >= 2u) {
    const uint16_t w = detail::read_word_raw(static_cast<uint8_t>(pos >> 1), cfg);
    *out++ = static_cast<uint8_t>(w >> 8);
    *out++ = static_cast<uint8_t>(w & 0xffu);
    pos = static_cast<uint8_t>(pos + 2u);
    rem = static_cast<uint8_t>(rem - 2u);
  }
  if (rem == 1u) {
    const uint16_t w = detail::read_word_raw(static_cast<uint8_t>(pos >> 1), cfg);
    *out = static_cast<uint8_t>(w >> 8);
  }
}

/// Write `byte_count` big-endian bytes starting at `byte_offset` (0..127).
/// Automatically read-modify-writes partial edge words when unaligned.
inline void write_bytes(uint8_t byte_offset, const void *src,
                        uint8_t byte_count, const BusConfig &cfg = {}) {
  if (src == nullptr || byte_count == 0u || byte_offset >= kByteSize) {
    return;
  }
  const uint8_t avail = static_cast<uint8_t>(kByteSize - byte_offset);
  uint8_t rem = (byte_count > avail) ? avail : byte_count;
  uint8_t pos = byte_offset;
  const auto *in = static_cast<const uint8_t *>(src);

  detail::WriteSession session(cfg);
  if ((pos & 1u) != 0u) {
    const uint8_t addr = static_cast<uint8_t>(pos >> 1);
    const uint16_t cur = detail::read_word_raw(addr, cfg);
    detail::write_word_raw(
        addr, static_cast<uint16_t>((cur & 0xff00u) | *in++), cfg);
    ++pos;
    --rem;
  }
  while (rem >= 2u) {
    const uint16_t w =
        static_cast<uint16_t>((uint16_t(in[0]) << 8) | uint16_t(in[1]));
    detail::write_word_raw(static_cast<uint8_t>(pos >> 1), w, cfg);
    in += 2;
    pos = static_cast<uint8_t>(pos + 2u);
    rem = static_cast<uint8_t>(rem - 2u);
  }
  if (rem == 1u) {
    const uint8_t addr = static_cast<uint8_t>(pos >> 1);
    const uint16_t cur = detail::read_word_raw(addr, cfg);
    detail::write_word_raw(
        addr, static_cast<uint16_t>((uint16_t(*in) << 8) | (cur & 0x00ffu)),
        cfg);
  }
}

/// Load a magic-tagged, XOR-checksummed byte record starting at `word_start`.
/// Leaves `dst` untouched and returns `false` if magic or checksum fails.
/// Uses zero stack buffer so it is safe even on small game-task USP stacks.
[[nodiscard]] inline bool load_record_bytes(uint8_t word_start, uint8_t magic,
                                            void *dst, uint8_t payload_bytes,
                                            const BusConfig &cfg = {}) {
  if (payload_bytes > kByteSize - 2u || (payload_bytes > 0u && dst == nullptr)) {
    return false;
  }
  const uint8_t words = record_word_count(payload_bytes);
  if (word_start >= kWordCount || words > static_cast<uint8_t>(kWordCount - word_start)) {
    return false;
  }

  detail::ReadSession session(cfg);

  // Pass 1: verify magic on word 0 (fast exit on blank EEPROM) and checksum.
  const uint16_t w0 = detail::read_word_raw(word_start, cfg);
  if (static_cast<uint8_t>(w0 >> 8) != magic) {
    return false;
  }

  uint8_t cs = static_cast<uint8_t>(kChecksumSeed ^ magic);
  uint16_t last_w = w0;
  if (words > 1u) {
    cs ^= static_cast<uint8_t>(w0 & 0xffu);
    for (uint8_t i = 1u; i < static_cast<uint8_t>(words - 1u); ++i) {
      const uint16_t w =
          detail::read_word_raw(static_cast<uint8_t>(word_start + i), cfg);
      cs ^= static_cast<uint8_t>(w >> 8);
      cs ^= static_cast<uint8_t>(w & 0xffu);
    }
    last_w =
        detail::read_word_raw(static_cast<uint8_t>(word_start + words - 1u), cfg);
    cs ^= static_cast<uint8_t>(last_w >> 8);
  }
  if (static_cast<uint8_t>(last_w & 0xffu) != cs) {
    return false;
  }

  // Pass 2: record is valid; unpack payload bytes into dst.
  if (payload_bytes == 0u) {
    return true;
  }
  auto *out = static_cast<uint8_t *>(dst);
  uint8_t written = 0u;
  out[written++] = static_cast<uint8_t>(w0 & 0xffu);
  for (uint8_t i = 1u; i < words && written < payload_bytes; ++i) {
    const uint16_t w =
        detail::read_word_raw(static_cast<uint8_t>(word_start + i), cfg);
    out[written++] = static_cast<uint8_t>(w >> 8);
    if (written < payload_bytes) {
      out[written++] = static_cast<uint8_t>(w & 0xffu);
    }
  }
  return true;
}

/// Save a magic-tagged, XOR-checksummed byte record starting at `word_start`.
/// Layout: [magic][payload_bytes...][optional 0x00 pad][xor_checksum].
inline bool save_record_bytes(uint8_t word_start, uint8_t magic,
                              const void *src, uint8_t payload_bytes,
                              const BusConfig &cfg = {}) {
  if (payload_bytes > kByteSize - 2u || (payload_bytes > 0u && src == nullptr)) {
    return false;
  }
  const uint8_t words = record_word_count(payload_bytes);
  if (word_start >= kWordCount || words > static_cast<uint8_t>(kWordCount - word_start)) {
    return false;
  }

  const auto *in = static_cast<const uint8_t *>(src);
  uint8_t cs = static_cast<uint8_t>(kChecksumSeed ^ magic);
  for (uint8_t i = 0u; i < payload_bytes; ++i) {
    cs ^= in[i];
  }

  const uint8_t total_bytes = static_cast<uint8_t>(words << 1);
  auto byte_at = [&](uint8_t idx) -> uint8_t {
    if (idx == 0u) {
      return magic;
    }
    if (idx <= payload_bytes) {
      return in[idx - 1u];
    }
    if (idx == static_cast<uint8_t>(total_bytes - 1u)) {
      return cs;
    }
    return 0x00u;
  };

  detail::WriteSession session(cfg);
  for (uint8_t i = 0u; i < words; ++i) {
    const uint8_t hi = byte_at(static_cast<uint8_t>(i << 1));
    const uint8_t lo = byte_at(static_cast<uint8_t>((i << 1) | 1u));
    detail::write_word_raw(static_cast<uint8_t>(word_start + i),
                           static_cast<uint16_t>((uint16_t(hi) << 8) | lo),
                           cfg);
  }
  return true;
}

/// Load a typed POD struct from a checksummed EEPROM record at `word_start`.
template <typename T>
[[nodiscard]] inline bool load_record(uint8_t word_start, uint8_t magic, T &out,
                                      const BusConfig &cfg = {}) {
  static_assert(sizeof(T) <= kByteSize - 2u,
                "EEPROM record payload exceeds 93C46 capacity (max 126 bytes)");
  return load_record_bytes(word_start, magic, &out,
                           static_cast<uint8_t>(sizeof(T)), cfg);
}

/// Save a typed POD struct into a checksummed EEPROM record at `word_start`.
template <typename T>
inline bool save_record(uint8_t word_start, uint8_t magic, const T &in,
                        const BusConfig &cfg = {}) {
  static_assert(sizeof(T) <= kByteSize - 2u,
                "EEPROM record payload exceeds 93C46 capacity (max 126 bytes)");
  return save_record_bytes(word_start, magic, &in,
                           static_cast<uint8_t>(sizeof(T)), cfg);
}

} // namespace cps2::nvram

#endif // CPS2_SDK_NVRAM_H

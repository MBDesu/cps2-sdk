#pragma once
#ifndef CPS2_SDK_COMM_HPP
#define CPS2_SDK_COMM_HPP

#include <stdint.h>
#include "cps2_hw.h"

namespace cps2 {
namespace comm {

// Capcom CPS2 TOURNAMENT Communication Board (ssf2tb hardware):
//   - Presence: $804030 (reg_in3) bit 15 == 0 when comm board is installed.
//   - $620001 (low byte of $620000): NEC uPD71051C USART Data (R: pop RX, W: TX)
//   - $620009 (low byte of $620008): PAL16L8BCN Signal Route Latch (W only)
//   - $620021 (low byte of $620020): NEC uPD71051C USART Status (R) / Control (W)

inline constexpr uint32_t kUsartDataAddr = 0x620001u;
inline constexpr uint32_t kRouteCtrlAddr = 0x620009u;
inline constexpr uint32_t kUsartCtrlAddr = 0x620021u;

inline constexpr uint8_t kStatusTxReady = 0x01u;
inline constexpr uint8_t kStatusRxReady = 0x02u;
inline constexpr uint8_t kStatusTxEmpty = 0x04u;
inline constexpr uint8_t kStatusParityErr = 0x08u;
inline constexpr uint8_t kStatusOverrunErr = 0x10u;
inline constexpr uint8_t kStatusFramingErr = 0x20u;
inline constexpr uint8_t kStatusAnyError =
    kStatusParityErr | kStatusOverrunErr | kStatusFramingErr;

inline constexpr uint8_t kLowBaudFlag = 0x10u;

enum class RouteMode : uint8_t {
  Disabled = 0x00u,    // Disconnected, flushes RX FIFO
  SlaveRelay = 0x01u,  // RX=IN, TX->IN, IN->OUT, OUT->IN (daisy-chain relay)
  HeadOut = 0x02u,     // RX=OUT, TX->OUT, IN disconnected (head board normal)
  ProbeIn = 0x03u,     // RX=IN, TX->IN, OUT disconnected (head loopback probe)
};

inline volatile uint8_t &reg_data() {
  return *reinterpret_cast<volatile uint8_t *>(kUsartDataAddr);
}

inline volatile uint8_t &reg_route() {
  return *reinterpret_cast<volatile uint8_t *>(kRouteCtrlAddr);
}

inline volatile uint8_t &reg_status_ctrl() {
  return *reinterpret_cast<volatile uint8_t *>(kUsartCtrlAddr);
}

// Returns true if the CPS2 TOURNAMENT Communication Board is attached.
inline bool present() {
  return (reg_in3() & 0x8000u) == 0u;
}

inline uint8_t status() {
  return reg_status_ctrl();
}

inline bool tx_ready() {
  return (status() & kStatusTxReady) != 0u;
}

inline bool rx_ready() {
  return (status() & kStatusRxReady) != 0u;
}

inline bool tx_empty() {
  return (status() & kStatusTxEmpty) != 0u;
}

inline uint8_t read_byte() {
  return reg_data();
}

inline void write_byte(uint8_t value) {
  reg_data() = value;
}

inline void set_route(RouteMode mode, bool low_baud = false) {
  uint8_t val = static_cast<uint8_t>(mode) & 0x03u;
  if (low_baud) {
    val |= kLowBaudFlag;
  }
  reg_route() = val;
}

inline void clear_errors() {
  // TxEN(0x01) | DTR(0x02) | RxEN(0x04) | ER(0x10) | RTS(0x20)
  reg_status_ctrl() = 0x37u;
}

inline void flush_rx(uint16_t max_bytes = 256u) {
  uint16_t n = 0u;
  while (rx_ready() && n < max_bytes) {
    (void)read_byte();
    ++n;
  }
}

// Standard NEC uPD71051C (i8251-compatible) reset and 8N1 async x16 init.
// Leaves the board in RouteMode::Disabled until caller selects a route.
inline void init(bool low_baud = false) {
  set_route(RouteMode::Disabled, low_baud);
  reg_status_ctrl() = 0x00u;
  reg_status_ctrl() = 0x00u;
  reg_status_ctrl() = 0x00u;
  reg_status_ctrl() = 0x40u; // Internal Reset (IR)
  reg_status_ctrl() = 0x4Eu; // 1 stop bit, no parity, 8-bit, async x16
  reg_status_ctrl() = 0x37u; // TxEN | DTR | RxEN | ER | RTS
  flush_rx();
}

// Probes IN port in RouteMode::ProbeIn. On the Head cabinet (which has the
// physical IN loopback plug or no remote host configured), the probe byte
// echoes back immediately to local RX.
inline bool probe_head(uint8_t probe_byte = 0xA5u, uint32_t max_spins = 256u) {
  set_route(RouteMode::ProbeIn);
  flush_rx();
  for (uint32_t i = 0u; i < max_spins && !tx_ready(); ++i) {
  }
  if (!tx_ready()) {
    return false;
  }
  write_byte(probe_byte);
  for (uint32_t i = 0u; i < max_spins; ++i) {
    if (rx_ready()) {
      return read_byte() == probe_byte;
    }
  }
  return false;
}

} // namespace comm
} // namespace cps2

#endif // CPS2_SDK_COMM_HPP

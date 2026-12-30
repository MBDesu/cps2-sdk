#pragma once
#ifndef CPS2_SDK_SNAPSHOT_H
#define CPS2_SDK_SNAPSHOT_H

#include "cps2_memops.h"

#include <stdint.h>

namespace cps2 {

struct SnapshotRegion {
  uint32_t addr;
  uint32_t size;
};

namespace detail {

[[gnu::always_inline]] constexpr uint32_t snapshot_align2(uint32_t n) {
  return (n + 1u) & ~1u;
}

template <SnapshotRegion... Regions>
constexpr uint32_t snapshot_total_bytes() {
  uint32_t sum = 0u;
  ((sum += snapshot_align2(Regions.size)), ...);
  return sum;
}

[[gnu::always_inline]] inline void
snapshot_copy_region(volatile void *dst, const volatile void *src,
                     uint32_t size) {
  if (size >= 4u) {
    cps2::mem::copy32(dst, src, size);
  }
  const uint32_t tail4 = size & ~3u;
  auto *d8 = static_cast<volatile uint8_t *>(dst);
  const auto *s8 = static_cast<const volatile uint8_t *>(src);
  if ((size & 2u) != 0u) {
    *reinterpret_cast<volatile uint16_t *>(d8 + tail4) =
        *reinterpret_cast<const volatile uint16_t *>(s8 + tail4);
  }
  if ((size & 1u) != 0u) {
    const uint32_t tail1 = size & ~1u;
    d8[tail1] = s8[tail1];
  }
}

template <SnapshotRegion... Regions>
[[gnu::always_inline]] constexpr bool snapshot_validate_regions() {
  bool ok = true;
  ((ok = ok && (Regions.size < 2u || (Regions.addr & 1u) == 0u)), ...);
  return ok;
}

} // namespace detail

/// Compile-time sized RAM/VRAM snapshot across an arbitrary list of regions:
///   cps2::Snapshot<{0xff8000u, 0x200u}, {0xff8400u, 0x800u}> snap;
template <SnapshotRegion... Regions> class Snapshot {
  static_assert(detail::snapshot_validate_regions<Regions...>(),
                "68000 Address Error: Snapshot regions with size >= 2 must have "
                "even addresses");

public:
  static constexpr uint8_t region_count() {
    return static_cast<uint8_t>(sizeof...(Regions));
  }
  static constexpr uint32_t total_bytes() {
    return detail::snapshot_total_bytes<Regions...>();
  }

  void save() {
    uint32_t off = 0u;
    (([&]() {
       if constexpr (Regions.size > 0u) {
         detail::snapshot_copy_region(
             storage_ + off,
             reinterpret_cast<const volatile void *>(Regions.addr),
             Regions.size);
         off += detail::snapshot_align2(Regions.size);
       }
     }()),
     ...);
    valid_ = true;
  }

  bool restore() const {
    if (!valid_) {
      return false;
    }
    uint32_t off = 0u;
    (([&]() {
       if constexpr (Regions.size > 0u) {
         detail::snapshot_copy_region(
             reinterpret_cast<volatile void *>(Regions.addr), storage_ + off,
             Regions.size);
         off += detail::snapshot_align2(Regions.size);
       }
     }()),
     ...);
    return true;
  }

  bool valid() const { return valid_; }
  void clear() { valid_ = false; }

private:
  static constexpr uint32_t kStorageBytes =
      total_bytes() > 0u ? total_bytes() : 4u;
  alignas(4) uint8_t storage_[kStorageBytes]{};
  bool valid_ = false;
};

/// Non-owning runtime-table snapshot view backed by caller-provided storage.
class SnapshotView {
public:
  constexpr SnapshotView() = default;
  constexpr SnapshotView(const SnapshotRegion *regions, uint8_t count,
                         void *storage, uint32_t capacity)
      : regions_(regions), count_(count),
        storage_(static_cast<uint8_t *>(storage)), capacity_(capacity) {}

  static inline uint32_t required_bytes(const SnapshotRegion *regions,
                                        uint8_t count) {
    if (regions == nullptr) {
      return 0u;
    }
    uint32_t sum = 0u;
    for (uint8_t i = 0u; i < count; ++i) {
      sum += detail::snapshot_align2(regions[i].size);
    }
    return sum;
  }

  bool save() {
    if (regions_ == nullptr || storage_ == nullptr) {
      return false;
    }
    if (required_bytes(regions_, count_) > capacity_) {
      return false;
    }
    uint32_t off = 0u;
    for (uint8_t i = 0u; i < count_; ++i) {
      const SnapshotRegion &r = regions_[i];
      if (r.size > 0u) {
        detail::snapshot_copy_region(
            storage_ + off, reinterpret_cast<const volatile void *>(r.addr),
            r.size);
        off += detail::snapshot_align2(r.size);
      }
    }
    valid_ = true;
    return true;
  }

  bool restore() const {
    if (!valid_ || regions_ == nullptr || storage_ == nullptr) {
      return false;
    }
    uint32_t off = 0u;
    for (uint8_t i = 0u; i < count_; ++i) {
      const SnapshotRegion &r = regions_[i];
      if (r.size > 0u) {
        detail::snapshot_copy_region(reinterpret_cast<volatile void *>(r.addr),
                                     storage_ + off, r.size);
        off += detail::snapshot_align2(r.size);
      }
    }
    return true;
  }

  bool valid() const { return valid_; }
  void clear() { valid_ = false; }

private:
  const SnapshotRegion *regions_ = nullptr;
  uint8_t count_ = 0u;
  uint8_t *storage_ = nullptr;
  uint32_t capacity_ = 0u;
  bool valid_ = false;
};

} // namespace cps2

#endif // CPS2_SDK_SNAPSHOT_H

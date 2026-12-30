#pragma once
#ifndef CPS2_SDK_POOL_H
#define CPS2_SDK_POOL_H

#include <stdint.h>

namespace cps2 {

/// Signed 16-bit axis-aligned bounding box for hurtboxes, hitboxes, and triggers.
struct Rect16 {
  int16_t x = 0;
  int16_t y = 0;
  int16_t w = 0;
  int16_t h = 0;

  constexpr int16_t left() const { return x; }
  constexpr int16_t right() const { return static_cast<int16_t>(x + w); }
  constexpr int16_t top() const { return y; }
  constexpr int16_t bottom() const { return static_cast<int16_t>(y + h); }
  constexpr bool empty() const { return w <= 0 || h <= 0; }

  constexpr bool contains(int16_t px, int16_t py) const {
    return !empty() && px >= x && px < right() && py >= y && py < bottom();
  }

  constexpr bool intersects(const Rect16 &other) const {
    return !empty() && !other.empty() && x < other.right() &&
           right() > other.x && y < other.bottom() && bottom() > other.y;
  }

  constexpr Rect16 offset(int16_t dx, int16_t dy) const {
    return Rect16{static_cast<int16_t>(x + dx), static_cast<int16_t>(y + dy), w,
                  h};
  }

  constexpr Rect16 flipped_x(int16_t origin_x = 0) const {
    const int16_t rel_right = static_cast<int16_t>(x - origin_x + w);
    return Rect16{static_cast<int16_t>(origin_x - rel_right), y, w, h};
  }
};

namespace detail {

template <bool UseByteIndex> struct PoolIndexSelector {
  using Type = uint16_t;
  static constexpr uint16_t kInvalid = 0xffffu;
};

template <> struct PoolIndexSelector<true> {
  using Type = uint8_t;
  static constexpr uint8_t kInvalid = 0xffu;
};

} // namespace detail

/// Fixed-capacity O(1) object pool with dense active iteration and zero heap
/// allocations (for bullets, enemies, particles, and pickups on 68000).
template <typename T, uint16_t Capacity> class Pool {
  static_assert(Capacity >= 1u && Capacity < 0xffffu,
                "Pool Capacity must be in [1, 65534]");
  static constexpr bool kSmall = (Capacity < 0xffu);
  using Idx = typename detail::PoolIndexSelector<kSmall>::Type;
  static constexpr Idx kInvalid = detail::PoolIndexSelector<kSmall>::kInvalid;

public:
  constexpr Pool() { clear(); }

  static constexpr uint16_t capacity() { return Capacity; }
  uint16_t active_count() const { return active_count_; }
  bool empty() const { return active_count_ == 0u; }
  bool full() const { return active_count_ >= Capacity; }

  void clear() {
    active_count_ = 0u;
    for (uint16_t i = 0u; i < Capacity; ++i) {
      active_[i] = false;
      next_free_[i] =
          (i + 1u < Capacity) ? static_cast<Idx>(i + 1u) : kInvalid;
      dense_pos_[i] = 0u;
    }
    free_head_ = 0u;
  }

  T *spawn() {
    if (free_head_ == kInvalid) {
      return nullptr;
    }
    const Idx slot = free_head_;
    free_head_ = next_free_[slot];
    active_[slot] = true;
    const uint16_t dense_i = active_count_++;
    dense_[dense_i] = slot;
    dense_pos_[slot] = static_cast<Idx>(dense_i);
    items_[slot] = T{};
    return &items_[slot];
  }

  void despawn_index(uint16_t slot_idx) {
    if (slot_idx >= Capacity || !active_[slot_idx]) {
      return;
    }
    active_[slot_idx] = false;
    const uint16_t pos = dense_pos_[slot_idx];
    const uint16_t last_pos = --active_count_;
    if (pos != last_pos) {
      const Idx moved_slot = dense_[last_pos];
      dense_[pos] = moved_slot;
      dense_pos_[moved_slot] = static_cast<Idx>(pos);
    }
    next_free_[slot_idx] = free_head_;
    free_head_ = static_cast<Idx>(slot_idx);
  }

  void despawn(const T *ptr) {
    if (ptr == nullptr || ptr < items_ || ptr >= (items_ + Capacity)) {
      return;
    }
    despawn_index(static_cast<uint16_t>(ptr - items_));
  }

  bool is_active(uint16_t slot_idx) const {
    return slot_idx < Capacity && active_[slot_idx];
  }

  T &operator[](uint16_t slot_idx) { return items_[slot_idx]; }
  const T &operator[](uint16_t slot_idx) const { return items_[slot_idx]; }

  T &active_at(uint16_t dense_idx) { return items_[dense_[dense_idx]]; }
  const T &active_at(uint16_t dense_idx) const {
    return items_[dense_[dense_idx]];
  }

  /// Iterate all active items (tolerant of the callback despawning items).
  template <typename Fn> void for_each(Fn &&fn) {
    uint16_t i = active_count_;
    while (i > 0u) {
      --i;
      if (i < active_count_) {
        fn(items_[dense_[i]]);
      }
    }
  }

  /// Iterate all active items and despawn those for which `pred(item)` is true.
  template <typename Pred> void remove_if(Pred &&pred) {
    uint16_t i = active_count_;
    while (i > 0u) {
      --i;
      const uint16_t slot = dense_[i];
      if (pred(items_[slot])) {
        despawn_index(slot);
      }
    }
  }

private:
  T items_[Capacity]{};
  Idx dense_[Capacity]{};
  Idx dense_pos_[Capacity]{};
  Idx next_free_[Capacity]{};
  bool active_[Capacity]{};
  Idx free_head_ = 0u;
  uint16_t active_count_ = 0u;
};

} // namespace cps2

#endif // CPS2_SDK_POOL_H

#include "cps2_input.h"
#include "cps2_patch.h"
#include "cps2_sprite.h"

namespace {

inline constexpr cps2::RomView kRomHeader{0x001000u};
inline constexpr cps2::Field<uint32_t, 0u> kRomWordField{};

cps2::Input g_input;
cps2::ThrottledObjBatch<32> g_banner;
bool g_show_banner = true;
uint32_t g_frames = 0u;

} // namespace

// Runs once per frame right after the base game's VBlank handler.
// Toggle the overlay with P1 Start; caches packed banner sprites and rebuilds
// only once every 4 frames in a cold helper to minimize per-frame CPU overhead.
CPS2_VBLANK_HOOK(on_vblank, cps2::patch::AfterOrig) {
  ++g_frames;
  g_input.poll();

  if (g_input.pressed(cps2::Button::Start)) {
    g_show_banner = !g_show_banner;
    if (g_show_banner) {
      g_banner.invalidate();
    }
  }
  if (!g_show_banner) {
    return;
  }

  const uint32_t rom_word = kRomHeader[kRomWordField];
  if (auto obj = cps2::ScopedObjWriter::from_tail(0x700000u); obj.valid()) {
    g_banner.render(
        obj, g_frames, 0x03u,
        [](cps2::ObjBatch<32> &b, uint32_t frames, uint32_t word) {
          b.draw_text(16, 16, "CPS2 PATCH OK");
          b.draw_uint(16, 32, frames, 0u, 6u);
          b.draw_text(16, 48, "ROM:");
          b.draw_hex(56, 48, word, 0u, 8u);
        },
        g_frames, rom_word);
  }
}

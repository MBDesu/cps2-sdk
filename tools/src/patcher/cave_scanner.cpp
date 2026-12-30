#include "patcher/cave_scanner.h"
#include "common/binary_io.h"
#include "common/gfx_codec.h"
#include "patcher/m68k_decoder.h"

#include <algorithm>
#include <stdexcept>

namespace {

std::vector<uint8_t> buildProgBackedMask(const LoadedBaseSet &base) {
  const size_t n = base.encryptedProg.size();
  if (!base.game) {
    return std::vector<uint8_t>(n, 1u);
  }
  std::vector<uint8_t> backed(n, 0u);
  for (uint16_t i = 0; i < base.game->romCount; ++i) {
    const auto &r = CPS2::Lut::kRoms[base.game->romStart + i];
    if (r.region != CPS2::Lut::Region::Program) {
      continue;
    }
    const size_t lo = std::min<size_t>(r.offset, n);
    const size_t hi = std::min<size_t>(static_cast<size_t>(r.offset) + r.size, n);
    if (hi > lo) {
      std::fill(backed.begin() + static_cast<std::ptrdiff_t>(lo),
                backed.begin() + static_cast<std::ptrdiff_t>(hi), 1u);
    }
  }
  return backed;
}

} // namespace

bool isProgRangeBacked(const LoadedBaseSet &base, uint32_t start,
                       uint32_t end) {
  if (end <= start || end > base.encryptedProg.size()) {
    return false;
  }
  if (!base.game) {
    return true;
  }
  const auto backed = buildProgBackedMask(base);
  for (uint32_t i = start; i < end; ++i) {
    if (!backed[i]) {
      return false;
    }
  }
  return true;
}

CodeCave validateCodeCave(const LoadedBaseSet &base, uint32_t origin,
                          uint32_t length, uint32_t minSize) {
  if ((origin & 1u) != 0u || (length & 1u) != 0u) {
    throw std::runtime_error(
        "Explicit code cave origin and length must be even-aligned");
  }
  if (length < minSize) {
    throw std::runtime_error("Explicit code cave length is too small (< " +
                             std::to_string(minSize) + " bytes)");
  }
  const uint64_t end64 = static_cast<uint64_t>(origin) + length;
  if (end64 > base.encryptedProg.size()) {
    throw std::runtime_error("Explicit code cave is outside Program ROM bounds");
  }
  const uint32_t end = static_cast<uint32_t>(end64);
  if (!isProgRangeBacked(base, origin, end)) {
    throw std::runtime_error(
        "Explicit code cave extends into unbacked Program ROM space (no ROM "
        "file maps those addresses in this game's LUT)");
  }
  return CodeCave{origin, end};
}

CodeCave findTailCodeCave(const LoadedBaseSet &base, uint32_t minSize,
                          uint32_t safetyMargin) {
  const uint32_t progSize = static_cast<uint32_t>(base.encryptedProg.size());
  const uint32_t encStart =
      std::min<uint32_t>(base.keyFile.lowerLimit * 2u, progSize);
  const uint32_t encEnd =
      std::min<uint32_t>(base.keyFile.upperLimit * 2u, progSize);

  const auto backed = buildProgBackedMask(base);

  auto findBestRun =
      [&](const std::vector<uint8_t> &buf, uint32_t rangeStart,
          uint32_t rangeEnd, bool pickLargest) -> std::optional<CodeCave> {
    if (rangeEnd <= rangeStart + safetyMargin * 2u + minSize) {
      return std::nullopt;
    }
    std::optional<CodeCave> best;
    uint32_t i = rangeStart;
    while (i < rangeEnd) {
      if (!backed[i]) {
        ++i;
        continue;
      }
      const uint8_t b = buf[i];
      if (b != 0xff && b != 0x00) {
        ++i;
        continue;
      }
      uint32_t runEnd = i + 1u;
      while (runEnd < rangeEnd && backed[runEnd] && buf[runEnd] == b) {
        ++runEnd;
      }
      const uint32_t runLen = runEnd - i;
      if (runLen >= minSize + safetyMargin * 2u) {
        const uint32_t alignedStart = (i + safetyMargin + 0x0fu) & ~0x0fu;
        const uint32_t alignedEnd = (runEnd - safetyMargin) & ~0x0fu;
        if (alignedEnd > alignedStart &&
            (alignedEnd - alignedStart) >= minSize) {
          const CodeCave cand{alignedStart, alignedEnd};
          if (!best || !pickLargest || cand.size() >= best->size()) {
            best = cand;
          }
        }
      }
      i = runEnd;
    }
    return best;
  };

  // Prefer caves inside the encrypted opcode region (preserves existing tail
  // cave placement for games whose encrypted ROM has trailing free space).
  if (auto cave = findBestRun(base.encryptedProg, encStart, encEnd, false))
    return *cave;
  if (auto cave = findBestRun(base.decryptedProg, encStart, encEnd, false))
    return *cave;

  // Fallback: CPS2 hardware and jtcps2 bypass Feistel decryption for opcode
  // fetches outside [lowerLimit*2, upperLimit*2), executing raw 68000 opcodes
  // directly from ROM-backed Program space (e.g. mvsc 0x100000..0x3FFFFF).
  std::optional<CodeCave> unencBest =
      findBestRun(base.encryptedProg, encEnd, progSize, true);
  if (encStart > 0x400u) {
    if (auto lowCave =
            findBestRun(base.encryptedProg, 0x400u, encStart, true)) {
      if (!unencBest || lowCave->size() > unencBest->size()) {
        unencBest = lowCave;
      }
    }
  }
  if (unencBest)
    return *unencBest;

  throw std::runtime_error(
      "No contiguous code cave (>= " + std::to_string(minSize) +
      " bytes of uniform 0x00/0xFF) found in ROM-backed Program ROM. If this "
      "ROM uses non-uniform unused padding (e.g. early CPS2 games like ssf2t), "
      "pass --cave-origin / --cave-length (or CAVE_ORIGIN / CAVE_LENGTH in "
      "cps2_add_patch).");
}

std::optional<DiscoveredVBlank> findVBlankHookSite(const LoadedBaseSet &base) {
  if (base.encryptedProg.size() < 0x400) {
    return std::nullopt;
  }

  uint32_t pc = readBE32(&base.encryptedProg[0x000068]);
  const uint32_t encByteStart = base.keyFile.lowerLimit * 2u;
  const uint32_t encByteEnd =
      std::min<uint32_t>(base.keyFile.upperLimit * 2u,
                         static_cast<uint32_t>(base.decryptedProg.size()));

  if ((pc & 1u) != 0 || pc < encByteStart || pc + 6 > encByteEnd) {
    return std::nullopt;
  }

  DiscoveredVBlank info{};
  info.vectorAddr = pc;

  if (readBE16(&base.decryptedProg[pc]) == 0x4ef9) {
    const uint32_t target = readBE32(&base.decryptedProg[pc + 2]);
    if ((target & 1u) == 0 && target >= encByteStart &&
        target + 6 <= encByteEnd) {
      pc = target;
    }
  }

  auto findFirstJsrInFunc = [&](uint32_t entry) -> std::optional<uint32_t> {
    uint32_t cur = entry;
    for (int step = 0; step < 96 && cur + 6 <= encByteEnd; ++step) {
      const uint16_t op = readBE16(&base.decryptedProg[cur]);
      if (op == 0x4eb9) {
        return cur;
      }
      const auto inst = inspectM68kInstruction(base.decryptedProg, cur);
      if (inst.byteLen == 0 || inst.endsBlock) {
        break;
      }
      cur += inst.byteLen;
    }
    return std::nullopt;
  };

  if (auto jsrAddr = findFirstJsrInFunc(pc)) {
    info.hookAddr = *jsrAddr;
    info.isJsr = true;
    return info;
  }

  uint32_t cursor = pc;
  std::optional<uint32_t> fallbackAddr;
  for (int step = 0; step < 64 && cursor + 6 <= encByteEnd; ++step) {
    const uint16_t op = readBE16(&base.decryptedProg[cursor]);
    if ((op & 0xff00u) == 0x6100u) {
      const uint8_t disp8 = op & 0xffu;
      const int32_t disp =
          (disp8 == 0x00)
              ? static_cast<int16_t>(readBE16(&base.decryptedProg[cursor + 2]))
              : static_cast<int8_t>(disp8);
      const uint32_t target =
          static_cast<uint32_t>(static_cast<int32_t>(cursor + 2) + disp);
      if ((target & 1u) == 0 && target >= encByteStart &&
          target + 6 <= encByteEnd) {
        if (auto jsrAddr = findFirstJsrInFunc(target)) {
          info.hookAddr = *jsrAddr;
          info.isJsr = true;
          return info;
        }
      }
    }

    if (!fallbackAddr) {
      uint32_t span = 0;
      bool safe = true;
      while (span < 6 && cursor + span + 2 <= encByteEnd) {
        const auto inst =
            inspectM68kInstruction(base.decryptedProg, cursor + span);
        if (inst.byteLen == 0 || inst.isPcRelative ||
            (inst.endsBlock && span + inst.byteLen < 6)) {
          safe = false;
          break;
        }
        span += inst.byteLen;
      }
      if (safe && span >= 6) {
        fallbackAddr = cursor;
      }
    }

    const auto inst = inspectM68kInstruction(base.decryptedProg, cursor);
    if (inst.byteLen == 0 || inst.endsBlock) {
      break;
    }
    cursor += inst.byteLen;
  }

  if (fallbackAddr) {
    info.hookAddr = *fallbackAddr;
    info.isJsr = false;
    return info;
  }
  return std::nullopt;
}

std::vector<uint8_t> readInterleavedGfxFromLut(const LoadedBaseSet &base) {
  if (base.game->gfxSize == 0) {
    throw std::runtime_error("Game has gfxSize == 0 in LUT: " + base.setPrefix);
  }

  std::vector<uint8_t> rawGfx(base.game->gfxSize, 0xff);
  bool foundAny = false;

  for (uint16_t i = 0; i < base.game->romCount; ++i) {
    const auto &r = CPS2::Lut::kRoms[base.game->romStart + i];
    if (r.region != CPS2::Lut::Region::Graphics) {
      continue;
    }
    foundAny = true;

    const ZipEntryData *entry = findZipRomEntry(base.allEntries, r);
    if (!entry || entry->data.size() < r.fileOffset + r.size) {
      throw std::runtime_error("Missing or truncated Graphics ROM '" +
                               std::string(r.name) + "' for set '" +
                               base.setPrefix + "'");
    }

    const uint32_t stride = (r.stride == 0) ? 2u : r.stride;
    uint32_t dst = r.offset;
    for (uint32_t src = 0; src + 1 < r.size; src += 2, dst += stride) {
      if (dst + 1 >= rawGfx.size()) {
        break;
      }
      const uint8_t b0 = entry->data[r.fileOffset + src + 0];
      const uint8_t b1 = entry->data[r.fileOffset + src + 1];
      rawGfx[dst + 0] = r.wordSwap ? b0 : b1;
      rawGfx[dst + 1] = r.wordSwap ? b1 : b0;
    }
  }

  if (!foundAny) {
    throw std::runtime_error("No Graphics ROMs defined in LUT for: " +
                             base.setPrefix);
  }

  auto *words = reinterpret_cast<uint64_t *>(rawGfx.data());
  unshuffle64Banked(words, rawGfx.size() / sizeof(uint64_t));

  std::vector<uint8_t> decoded;
  unpackPlanar4bpp(rawGfx.data(), rawGfx.size(), decoded);
  return decoded;
}

std::vector<GfxCave> findAllGfxCaves(const std::vector<uint8_t> &decodedGfx,
                                     uint32_t minPixels) {
  constexpr uint32_t kAlign = 2048u;
  std::vector<GfxCave> caves;

  size_t i = 0;
  while (i < decodedGfx.size()) {
    const uint8_t px = decodedGfx[i];
    size_t runEnd = i + 1;
    while (runEnd < decodedGfx.size() && decodedGfx[runEnd] == px) {
      ++runEnd;
    }
    const uint32_t alignedStart =
        static_cast<uint32_t>((i + kAlign - 1u) & ~(kAlign - 1u));
    const uint32_t alignedEnd = static_cast<uint32_t>(runEnd & ~(kAlign - 1u));
    if (alignedEnd > alignedStart && (alignedEnd - alignedStart) >= minPixels) {
      caves.push_back(GfxCave{alignedStart, alignedEnd});
    }
    i = runEnd;
  }
  return caves;
}

void writePatchedGfxToLut(LoadedBaseSet &base,
                          const std::vector<uint8_t> &decodedGfx) {
  const uint32_t gfxBytes = base.game->gfxSize;
  std::vector<uint8_t> rawGfx(gfxBytes, 0xff);

  packPlanar4bpp(decodedGfx, rawGfx.data(), gfxBytes);

  auto *words = reinterpret_cast<uint64_t *>(rawGfx.data());
  shuffle64Banked(words, rawGfx.size() / sizeof(uint64_t));

  for (uint16_t i = 0; i < base.game->romCount; ++i) {
    const auto &r = CPS2::Lut::kRoms[base.game->romStart + i];
    if (r.region != CPS2::Lut::Region::Graphics) {
      continue;
    }
    ZipEntryData *entry = findZipRomEntry(base.allEntries, r);
    if (!entry || entry->data.size() < r.fileOffset + r.size) {
      throw std::runtime_error("Cannot write back missing Graphics ROM: " +
                               std::string(r.name));
    }
    const uint32_t stride = (r.stride == 0) ? 2u : r.stride;
    uint32_t src = r.offset;
    for (uint32_t dst = 0; dst + 1 < r.size; dst += 2, src += stride) {
      if (src + 1 >= rawGfx.size()) {
        break;
      }
      const uint8_t b0 = rawGfx[src + 0];
      const uint8_t b1 = rawGfx[src + 1];
      entry->data[r.fileOffset + dst + 0] = r.wordSwap ? b0 : b1;
      entry->data[r.fileOffset + dst + 1] = r.wordSwap ? b1 : b0;
    }
  }
}

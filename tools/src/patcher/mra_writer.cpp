#include "patcher/mra_writer.h"
#include "common/binary_io.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace {

bool isEightBitLaneSet(const std::vector<const CPS2::Lut::RomDesc *> &roms) {
  for (const auto *r : roms) {
    if ((r->offset & 1u) != 0u) {
      return true;
    }
  }
  return false;
}

std::string buildMraMapAttr(const CPS2::Lut::RomDesc &r, bool eightBitLanes) {
  const uint32_t stride = r.stride;
  const uint32_t lane = r.offset & (stride - 1u);
  const uint32_t msbPos = (stride - 1u) - lane;
  std::string map(stride, '0');
  if (eightBitLanes) {
    map[msbPos] = '1';
  } else if (stride == 2u) {
    map[0] = r.wordSwap ? '1' : '2';
    map[1] = r.wordSwap ? '2' : '1';
  } else {
    map[msbPos - 1u] = r.wordSwap ? '1' : '2';
    map[msbPos] = r.wordSwap ? '2' : '1';
  }
  return map;
}

void emitDiffPatches(std::ofstream &out, const uint8_t *origData,
                     const uint8_t *newData, size_t len,
                     uint32_t mraBaseOffset) {
  size_t i = 0;
  while (i < len) {
    if (origData[i] == newData[i]) {
      ++i;
      continue;
    }
    const size_t runStart = i;
    while (i < len) {
      if (origData[i] != newData[i]) {
        ++i;
        continue;
      }
      size_t same = 0;
      while (i + same < len && origData[i + same] == newData[i + same] &&
             same <= 8) {
        ++same;
      }
      if (same <= 8 && i + same < len) {
        i += same;
      } else {
        break;
      }
    }
    char offBuf[32];
    std::snprintf(offBuf, sizeof(offBuf), "0x%08x",
                  static_cast<uint32_t>(mraBaseOffset + runStart));
    out << "        <patch offset=\"" << offBuf << "\">";
    for (size_t p = runStart; p < i; ++p) {
      if (p > runStart)
        out << ' ';
      char hex[4];
      std::snprintf(hex, sizeof(hex), "%02x", newData[p]);
      out << hex;
    }
    out << "</patch>\n";
  }
}

void emitLutRegionParts(std::ofstream &out,
                        const std::vector<const CPS2::Lut::RomDesc *> &roms,
                        uint32_t &mraOffset) {
  const bool eightBitLanes = isEightBitLaneSet(roms);
  size_t idx = 0;
  while (idx < roms.size()) {
    const auto &first = *roms[idx];

    if (first.region == CPS2::Lut::Region::AudioZ80) {
      uint32_t chipSize = first.fileOffset + first.size;
      size_t next = idx + 1;
      while (next < roms.size() && roms[next]->name == first.name &&
             roms[next]->crc32 == first.crc32) {
        chipSize =
            std::max(chipSize, roms[next]->fileOffset + roms[next]->size);
        ++next;
      }
      char crcBuf[16];
      std::snprintf(crcBuf, sizeof(crcBuf), "%08x", first.crc32);
      out << "        <part name=\"" << first.name << "\" crc=\"" << crcBuf
          << "\"/>\n";
      mraOffset += chipSize;
      idx = next;
      continue;
    }

    if ((first.region == CPS2::Lut::Region::Program && first.wordSwap != 0) ||
        first.stride <= 1u) {
      char crcBuf[16];
      std::snprintf(crcBuf, sizeof(crcBuf), "%08x", first.crc32);
      out << "        <part name=\"" << first.name << "\" crc=\"" << crcBuf
          << "\"/>\n";
      mraOffset += first.size;
      ++idx;
      continue;
    }

    if (first.stride == 2u && !eightBitLanes) {
      char crcBuf[16];
      std::snprintf(crcBuf, sizeof(crcBuf), "%08x", first.crc32);
      out << "        <interleave output=\"16\">\n"
          << "            <part name=\"" << first.name << "\" crc=\"" << crcBuf
          << "\" map=\"" << (first.wordSwap ? "12" : "21") << "\"/>\n"
          << "        </interleave>\n";
      mraOffset += first.size;
      ++idx;
      continue;
    }

    const uint32_t stride = first.stride;
    const uint32_t stepBytes = eightBitLanes ? 1u : 2u;
    const size_t expectedGroupCount = stride / stepBytes;
    const uint32_t groupBase = first.offset & ~(stride - 1u);

    size_t groupEnd = idx;
    while (groupEnd < roms.size() && (groupEnd - idx) < expectedGroupCount &&
           roms[groupEnd]->stride == stride &&
           roms[groupEnd]->size == first.size &&
           (roms[groupEnd]->offset & ~(stride - 1u)) == groupBase) {
      ++groupEnd;
    }

    out << "        <interleave output=\"" << (stride * 8u) << "\">\n";
    for (size_t p = idx; p < groupEnd; ++p) {
      const auto &r = *roms[p];
      char crcBuf[16];
      std::snprintf(crcBuf, sizeof(crcBuf), "%08x", r.crc32);
      out << "            <part name=\"" << r.name << "\" crc=\"" << crcBuf
          << "\" map=\"" << buildMraMapAttr(r, eightBitLanes) << "\"/>\n";
      mraOffset += r.size;
    }
    out << "        </interleave>\n";
    idx = groupEnd;
  }
}

} // namespace

std::vector<uint8_t> buildMraGfxStream(const LoadedBaseSet &base) {
  const auto &g = *base.game;
  std::vector<const CPS2::Lut::RomDesc *> gfxRoms;
  for (uint16_t i = 0; i < g.romCount; ++i) {
    const auto &r = CPS2::Lut::kRoms[g.romStart + i];
    if (r.region == CPS2::Lut::Region::Graphics) {
      gfxRoms.push_back(&r);
    }
  }

  const bool eightBitLanes = isEightBitLaneSet(gfxRoms);
  std::vector<uint8_t> stream(g.gfxSize, 0xff);

  for (const auto *rp : gfxRoms) {
    const auto &r = *rp;
    const ZipEntryData *entry = findZipRomEntry(base.allEntries, r);
    if (!entry || entry->data.size() < r.fileOffset + r.size) {
      throw std::runtime_error("Missing or truncated GFX ROM '" +
                               std::string(r.name) +
                               "' while building MRA GFX stream");
    }

    if (r.stride <= 1u) {
      std::memcpy(&stream[r.offset], &entry->data[r.fileOffset], r.size);
    } else if (eightBitLanes) {
      for (uint32_t b = 0; b < r.size; ++b) {
        stream[r.offset + b * r.stride] = entry->data[r.fileOffset + b];
      }
    } else {
      const uint32_t stepWords = r.stride / 2u;
      for (uint32_t w = 0; w + 1 < r.size; w += 2) {
        const size_t dst = r.offset + static_cast<size_t>(w) * stepWords;
        stream[dst + 0] = entry->data[r.fileOffset + w + 0];
        stream[dst + 1] = entry->data[r.fileOffset + w + 1];
      }
    }
  }

  return stream;
}

void writePatchedMra(const LoadedBaseSet &base,
                     const std::vector<uint8_t> &origEncryptedProg,
                     const std::vector<uint8_t> &origGfxStream,
                     const std::vector<uint8_t> &patchedGfxStream,
                     const MraOptions &opts) {
  const auto &g = *base.game;

  const uint32_t mraAudioBytes = std::min<uint32_t>(g.audioSize, 0x40000u);
  const auto hdr = buildJtcps2Header(g.progSize, mraAudioBytes, g.sampleSize,
                                     g.gfxSize, g.cpsBConfig);

  std::ofstream out(opts.outMraPath);
  if (!out.is_open()) {
    throw std::runtime_error("Failed to open output MRA: " +
                             opts.outMraPath.string());
  }

  const std::string modSetName =
      opts.setName.empty() ? opts.outMraPath.stem().string() : opts.setName;
  const std::string displayName = opts.displayName.empty()
                                      ? (std::string(g.setName) + " [Patched]")
                                      : opts.displayName;

  auto inferRegion = [](std::string_view setName,
                        std::string_view parentName) -> std::string {
    if (parentName.empty() || setName.size() <= parentName.size()) {
      return "Europe";
    }
    switch (setName[parentName.size()]) {
    case 'u':
      return "USA";
    case 'j':
      return "Japan";
    case 'a':
      return "Asia";
    case 'h':
      return "Hispanic";
    case 'b':
      return "Brazil";
    default:
      return "Europe";
    }
  };

  const std::string regionStr =
      opts.region.empty() ? inferRegion(g.setName, g.parentName) : opts.region;

  std::string zipAttr = modSetName + ".zip|" + std::string(g.setName) + ".zip|";
  if (!g.parentName.empty() && g.parentName != g.setName) {
    zipAttr += std::string(g.parentName) + ".zip|";
  }
  zipAttr += "qsound.zip";

  auto collectRegion = [&](CPS2::Lut::Region reg) {
    std::vector<const CPS2::Lut::RomDesc *> list;
    for (uint16_t i = 0; i < g.romCount; ++i) {
      const auto &r = CPS2::Lut::kRoms[g.romStart + i];
      if (r.region == reg) {
        list.push_back(&r);
      }
    }
    return list;
  };

  const std::string yearStr = opts.year.empty() ? "1997" : opts.year;
  const std::string manufacturerStr =
      opts.manufacturer.empty() ? "Capcom" : opts.manufacturer;

  out << "<misterromdescription>\n";
  if (!opts.author.empty() || !opts.webpage.empty() || !opts.source.empty() ||
      !opts.twitter.empty()) {
    out << "    <about";
    if (!opts.author.empty())
      out << " author=\"" << opts.author << "\"";
    if (!opts.webpage.empty())
      out << " webpage=\"" << opts.webpage << "\"";
    if (!opts.source.empty())
      out << " source=\"" << opts.source << "\"";
    if (!opts.twitter.empty())
      out << " twitter=\"" << opts.twitter << "\"";
    out << "/>\n";
  }
  out << "    <name>" << displayName << "</name>\n";
  out << "    <setname>" << modSetName << "</setname>\n";
  out << "    <rbf>jtcps2</rbf>\n";
  out << "    <year>" << yearStr << "</year>\n";
  out << "    <manufacturer>" << manufacturerStr << "</manufacturer>\n";
  out << "    <players>" << opts.players << "</players>\n";
  if (!opts.joystick.empty())
    out << "    <joystick>" << opts.joystick << "</joystick>\n";
  out << "    <rotation>"
      << ((g.rotation == 90 || g.rotation == 270) ? "vertical" : "horizontal")
      << "</rotation>\n";
  out << "    <region>" << regionStr << "</region>\n";
  out << "    <platform>CPS-2</platform>\n";
  if (!opts.category.empty())
    out << "    <category>" << opts.category << "</category>\n";
  if (!opts.mraAuthor.empty())
    out << "    <mraauthor>" << opts.mraAuthor << "</mraauthor>\n";

  out << "    <rom index=\"0\" zip=\"" << zipAttr
      << "\" type=\"merged\" md5=\"None\" address=\"0x30000000\">\n";

  writeJtcps2HeaderPart(out, hdr);

  uint32_t mraOffset = static_cast<uint32_t>(hdr.size());
  out << "        <!-- key - starts at 0x" << std::hex << mraOffset << std::dec
      << " -->\n";
  emitLutRegionParts(out, collectRegion(CPS2::Lut::Region::Key), mraOffset);

  out << "        <!-- maincpu - starts at 0x" << std::hex << mraOffset
      << std::dec << " -->\n";
  const uint32_t progMraBase = mraOffset;
  const auto progRoms = collectRegion(CPS2::Lut::Region::Program);
  std::vector<uint8_t> origSwappedProg(g.progSize, 0xff);
  std::vector<uint8_t> newSwappedProg(g.progSize, 0xff);
  for (const auto *rp : progRoms) {
    const auto &r = *rp;
    for (uint32_t b = 0; b + 1 < r.size; b += 2) {
      origSwappedProg[r.offset + b + 0] =
          r.wordSwap ? origEncryptedProg[r.offset + b + 1]
                     : origEncryptedProg[r.offset + b + 0];
      origSwappedProg[r.offset + b + 1] =
          r.wordSwap ? origEncryptedProg[r.offset + b + 0]
                     : origEncryptedProg[r.offset + b + 1];
      newSwappedProg[r.offset + b + 0] =
          r.wordSwap ? base.encryptedProg[r.offset + b + 1]
                     : base.encryptedProg[r.offset + b + 0];
      newSwappedProg[r.offset + b + 1] =
          r.wordSwap ? base.encryptedProg[r.offset + b + 0]
                     : base.encryptedProg[r.offset + b + 1];
    }
  }
  emitLutRegionParts(out, progRoms, mraOffset);
  emitDiffPatches(out, origSwappedProg.data(), newSwappedProg.data(),
                  g.progSize, progMraBase);

  out << "        <!-- audiocpu - starts at 0x" << std::hex << mraOffset
      << std::dec << " -->\n";
  emitLutRegionParts(out, collectRegion(CPS2::Lut::Region::AudioZ80),
                     mraOffset);

  out << "        <!-- qsound - starts at 0x" << std::hex << mraOffset
      << std::dec << " -->\n";
  emitLutRegionParts(out, collectRegion(CPS2::Lut::Region::QSoundSample),
                     mraOffset);

  out << "        <!-- gfx - starts at 0x" << std::hex << mraOffset << std::dec
      << " -->\n";
  const uint32_t gfxMraBase = mraOffset;
  emitLutRegionParts(out, collectRegion(CPS2::Lut::Region::Graphics),
                     mraOffset);
  if (!origGfxStream.empty() &&
      origGfxStream.size() == patchedGfxStream.size()) {
    emitDiffPatches(out, origGfxStream.data(), patchedGfxStream.data(),
                    patchedGfxStream.size(), gfxMraBase);
  }

  writeMraFooter(out, opts, mraOffset);
}

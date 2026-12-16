#include "packer/homebrew_rom.h"
#include "common/binary_io.h"
#include "common/crypter.h"
#include "common/elf.h"
#include "common/gfx_codec.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>

void encryptHomebrewProg(std::vector<uint8_t> &progBytes,
                         const HomebrewEncryptOptions &opts,
                         const fs::path &outDir, const std::string &romName,
                         HomebrewRomManifest *manifest) {
  if (!opts.enabled) {
    return;
  }
  if (opts.elfPath.empty()) {
    throw std::runtime_error("--encrypt requires --elf <game.elf>");
  }

  const auto isCode = buildElfCodeMask(opts.elfPath, progBytes.size());

  CPS2::KeyFile kf{};
  std::array<uint8_t, 20> keyFileBytes{};

  if (!opts.keyFilePath.empty()) {
    const auto rawKey = readFile(opts.keyFilePath);
    if (rawKey.size() < 20) {
      throw std::runtime_error("Key file must be at least 20 bytes: " +
                               opts.keyFilePath.string());
    }
    std::memcpy(keyFileBytes.data(), rawKey.data(), 20);
    kf = CPS2::CPS2Crypt::parseKeyBytes(rawKey);
  } else {
    const uint32_t k0 = opts.hasCustomKey ? opts.customK0 : 0x12345678u;
    const uint32_t k1 = opts.hasCustomKey ? opts.customK1 : 0x9abcdef0u;

    std::array<uint16_t, 10> keyWords{};
    keyWords[0] = static_cast<uint16_t>((k0 >> 16) & 0xffffu);
    keyWords[1] = static_cast<uint16_t>(k0 & 0xffffu);
    keyWords[2] = static_cast<uint16_t>((k1 >> 16) & 0xffffu);
    keyWords[3] = static_cast<uint16_t>(k1 & 0xffffu);
    keyWords[7] = 0x4000u;
    keyWords[9] = 0x0000u;

    keyFileBytes = CPS2::CPS2Crypt::encodeKeyWords(keyWords);
    kf.masterKey[0] = k0;
    kf.masterKey[1] = k1;
    kf.lowerLimit = 0;
    kf.upperLimit = 0x800000;
  }

  const std::string keyName = romName + ".key";
  writeFile(outDir / keyName, keyFileBytes.data(), keyFileBytes.size());
  if (manifest) {
    manifest->keyFile = HomebrewRomPart{
        keyName,
        static_cast<uint32_t>(keyFileBytes.size()),
        computeCrc32(keyFileBytes.data(), keyFileBytes.size()),
    };
  }

  std::vector<uint8_t> encryptedProg;
  CPS2::CPS2Crypt::encrypt(progBytes, encryptedProg, kf, isCode);
  std::vector<uint8_t> verifyDec;
  CPS2::CPS2Crypt::decrypt(encryptedProg, verifyDec, kf);
  for (size_t w = 0; w < isCode.size(); ++w) {
    if (isCode[w] != 0 && (verifyDec[w * 2] != progBytes[w * 2] ||
                           verifyDec[w * 2 + 1] != progBytes[w * 2 + 1])) {
      throw std::runtime_error("CPS2Crypt round-trip mismatch at word " +
                               std::to_string(w));
    }
  }
  progBytes = std::move(encryptedProg);
}

size_t writeHomebrewProgRom(std::vector<uint8_t> progBytes,
                            const fs::path &outDir, const std::string &romName,
                            HomebrewRomManifest *manifest) {
  constexpr size_t kMinProgChipBytes = 0x80000;
  if (progBytes.size() < kMinProgChipBytes) {
    progBytes.resize(kMinProgChipBytes, 0xff);
  }

  std::vector<uint8_t> swappedProg(progBytes.size());
  for (size_t i = 0; i < progBytes.size(); i += 2) {
    swappedProg[i + 0] = progBytes[i + 1];
    swappedProg[i + 1] = progBytes[i + 0];
  }
  const std::string progName = romName + ".03";
  writeFile(outDir / progName, swappedProg.data(), swappedProg.size());
  if (manifest) {
    manifest->progFile = HomebrewRomPart{
        progName,
        static_cast<uint32_t>(swappedProg.size()),
        computeCrc32(swappedProg.data(), swappedProg.size()),
    };
  }
  return swappedProg.size();
}

void writeInterleavedGfxRoms(const std::vector<uint8_t> &decodedGfx,
                             const fs::path &outDir, const std::string &romName,
                             HomebrewRomManifest *manifest) {
  constexpr size_t kTotalGfxBytes = 0x2000000;
  std::vector<uint8_t> padded(kTotalGfxBytes * 2, 0x0f);
  const size_t copyPixels = std::min(decodedGfx.size(), padded.size());
  if (copyPixels > 0) {
    std::memcpy(padded.data(), decodedGfx.data(), copyPixels);
  }

  std::vector<uint64_t> planarWords(kTotalGfxBytes / sizeof(uint64_t), 0);
  uint8_t *planar = reinterpret_cast<uint8_t *>(planarWords.data());

  packPlanar4bpp(padded, planar, kTotalGfxBytes);
  shuffle64Banked(planarWords.data(), planarWords.size());

  struct ChipMap {
    const char *suffix;
    size_t baseOffset;
  };
  static constexpr ChipMap kChips[] = {
      {".13", 0x0000000}, {".15", 0x0000002}, {".17", 0x0000004},
      {".19", 0x0000006}, {".14", 0x1000000}, {".16", 0x1000002},
      {".18", 0x1000004}, {".20", 0x1000006},
  };

  constexpr size_t kChipBytes = 0x400000;
  std::vector<uint8_t> chipBuf(kChipBytes, 0);

  for (size_t chipIdx = 0; chipIdx < std::size(kChips); ++chipIdx) {
    const auto &chip = kChips[chipIdx];
    size_t dst = 0;
    for (size_t src = chip.baseOffset; src < chip.baseOffset + 0x1000000;
         src += 8) {
      chipBuf[dst + 0] = planar[src + 1];
      chipBuf[dst + 1] = planar[src + 0];
      dst += 2;
    }
    const std::string chipName = romName + chip.suffix;
    writeFile(outDir / chipName, chipBuf.data(), kChipBytes);
    if (manifest) {
      manifest->gfxFiles[chipIdx] = HomebrewRomPart{
          chipName,
          static_cast<uint32_t>(kChipBytes),
          computeCrc32(chipBuf.data(), kChipBytes),
      };
    }
  }
}

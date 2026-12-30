#pragma once
#ifndef MODULE_PATCHER_ROM_SET_H
#define MODULE_PATCHER_ROM_SET_H

#include "common/crypter.h"
#include "cps2_lut_generated.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

struct ZipEntryData {
  std::string filename;
  std::string archivePath;
  uint32_t crc32 = 0;
  std::vector<uint8_t> data;
};

struct LoadedBaseSet {
  std::string setPrefix;
  const CPS2::Lut::GameDesc *game = nullptr;
  std::vector<uint8_t> encryptedProg;
  std::vector<uint8_t> decryptedProg;
  std::vector<ZipEntryData> allEntries;
  CPS2::KeyFile keyFile{};
  std::array<uint8_t, 20> rawKeyBytes{};
};

ZipEntryData *findZipRomEntry(std::vector<ZipEntryData> &entries,
                              const CPS2::Lut::RomDesc &r,
                              std::string_view preferredSubdir = {});

const ZipEntryData *findZipRomEntry(const std::vector<ZipEntryData> &entries,
                                    const CPS2::Lut::RomDesc &r,
                                    std::string_view preferredSubdir = {});

LoadedBaseSet loadBaseZipSet(const fs::path &zipPath,
                             const fs::path &keyOverride = {},
                             std::string_view gameOverride = {},
                             const fs::path &parentZipPath = {});

void writePatchedZipSet(LoadedBaseSet &base, const fs::path &outZipPath);

#endif // MODULE_PATCHER_ROM_SET_H

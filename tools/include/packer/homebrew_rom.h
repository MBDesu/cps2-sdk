#pragma once
#ifndef MODULE_PACKER_HOMEBREW_ROM_H
#define MODULE_PACKER_HOMEBREW_ROM_H

#include "common/globals.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct HomebrewRomPart {
  std::string name;
  uint32_t size = 0;
  uint32_t crc32 = 0;
};

struct HomebrewRomManifest {
  std::optional<HomebrewRomPart> keyFile;
  HomebrewRomPart progFile;
  std::vector<HomebrewRomPart> audioFiles;
  std::vector<HomebrewRomPart> qsoundFiles;
  std::array<HomebrewRomPart, 8> gfxFiles; // .13,.15,.17,.19,.14,.16,.18,.20
};

struct HomebrewEncryptOptions {
  bool enabled = false;
  fs::path elfPath;
  fs::path keyFilePath;
  bool hasCustomKey = false;
  u32 customK0 = 0;
  u32 customK1 = 0;
};

void encryptHomebrewProg(std::vector<uint8_t> &progBytes,
                         const HomebrewEncryptOptions &opts,
                         const fs::path &outDir, const std::string &romName,
                         HomebrewRomManifest *manifest = nullptr);

size_t writeHomebrewProgRom(std::vector<uint8_t> progBytes,
                            const fs::path &outDir, const std::string &romName,
                            HomebrewRomManifest *manifest = nullptr);

void writeInterleavedGfxRoms(const std::vector<uint8_t> &decodedGfx,
                             const fs::path &outDir, const std::string &romName,
                             HomebrewRomManifest *manifest = nullptr);

#endif // MODULE_PACKER_HOMEBREW_ROM_H

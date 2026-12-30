#pragma once
#ifndef MODULE_COMMON_ASSETS_HEADER_H
#define MODULE_COMMON_ASSETS_HEADER_H

#include "common/gfx_codec.h"
#include "common/tilemap_importer.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct SoundHeaderEntry {
  std::string symbol;
  uint16_t id = 0;
  bool isBgm = false;
};

struct SeqHeaderEntry {
  std::string symbol;
  uint8_t id = 0;
};

void writeAssetsHeader(
    const fs::path &headerPath, const std::vector<PackedSheet> &sheets,
    const std::vector<SoundHeaderEntry> &sounds = {},
    std::optional<uint32_t> builtinFontFirstTile = std::nullopt,
    const std::vector<PackedTilemap> &tilemaps = {},
    const std::vector<SeqHeaderEntry> &seqs = {});

void writeAssetsAsmHeader(
    const fs::path &asmHeaderPath, const std::vector<PackedSheet> &sheets,
    const std::vector<SoundHeaderEntry> &sounds = {},
    std::optional<uint32_t> builtinFontFirstTile = std::nullopt,
    const std::vector<PackedTilemap> &tilemaps = {},
    const std::vector<SeqHeaderEntry> &seqs = {});

#endif // MODULE_COMMON_ASSETS_HEADER_H

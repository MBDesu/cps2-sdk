#pragma once
#ifndef MODULE_COMMON_TILEMAP_IMPORTER_H
#define MODULE_COMMON_TILEMAP_IMPORTER_H

#include "common/gfx_codec.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct TilemapSpec {
  std::string symbol;
  fs::path mapPath;
  std::string tilesetSymbol;
  uint8_t palette = 0;
};

struct PackedTilemap {
  std::string symbol;
  uint16_t width = 0;
  uint16_t height = 0;
  std::vector<uint16_t> tiles;
  std::vector<uint16_t> attrs;
};

PackedTilemap parseTilemapCsv(const std::string &symbol, const std::string &csv,
                              uint32_t firstTile, uint32_t firstGid = 1u,
                              uint8_t palette = 0u);

PackedTilemap parseTilemapJson(const std::string &symbol,
                               const std::string &json, uint32_t firstTile,
                               uint8_t palette = 0u);

PackedTilemap importTilemap(const TilemapSpec &spec,
                            const std::vector<PackedSheet> &sheets);

#endif // MODULE_COMMON_TILEMAP_IMPORTER_H

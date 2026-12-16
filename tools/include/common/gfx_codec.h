#pragma once
#ifndef MODULE_COMMON_GFX_CODEC_H
#define MODULE_COMMON_GFX_CODEC_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct PngSheetSpec {
  std::string symbol;
  fs::path pngPath;
  int tileSize = 16;
  bool isSprite = false;
  uint32_t blockW = 0;
  uint32_t blockH = 0;
};

struct PackedSheet {
  std::string symbol;
  uint32_t firstTile = 0;
  uint32_t tileCount = 0;
  uint32_t tilesX = 0;
  uint32_t blockW = 0;
  uint32_t blockH = 0;
  uint32_t frameCount = 0;
  uint32_t frameStride = 0;
  std::array<uint16_t, 16> palette{};
};

PackedSheet importPngSheet(const PngSheetSpec &spec,
                           std::vector<uint8_t> &decodedGfx,
                           size_t baseOffset);

// Pack an indexed 16x16-tile grid (width = tilesX*16, height = tilesY*16)
// into CPS2 16-tile-aligned multi-block sprite layout (row stride 16 tiles).
PackedSheet packSpriteBlockIndexed(const std::string &symbol,
                                   const uint8_t *indexedPixels, int imgW,
                                   int imgH, uint32_t blockW, uint32_t blockH,
                                   std::vector<uint8_t> &decodedGfx,
                                   size_t baseOffset);

void packPlanar4bpp(const std::vector<uint8_t> &decodedPixels,
                    uint8_t *planarOut, size_t planarBytes);
void unpackPlanar4bpp(const uint8_t *planarIn, size_t planarBytes,
                      std::vector<uint8_t> &decodedPixelsOut);
void shuffle64Banked(uint64_t *planarWords, size_t totalWords);
void unshuffle64Banked(uint64_t *planarWords, size_t totalWords);

#endif // MODULE_COMMON_GFX_CODEC_H

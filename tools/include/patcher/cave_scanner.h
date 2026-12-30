#pragma once
#ifndef MODULE_PATCHER_CAVE_SCANNER_H
#define MODULE_PATCHER_CAVE_SCANNER_H

#include "patcher/rom_set.h"

#include <cstdint>
#include <optional>
#include <vector>

struct CodeCave {
  uint32_t start = 0;
  uint32_t end = 0;
  uint32_t size() const { return end - start; }
};

struct GfxCave {
  uint32_t startPixel = 0;
  uint32_t endPixel = 0;
  uint32_t pixelCount() const { return endPixel - startPixel; }
  uint32_t byteSize() const { return pixelCount() / 2u; }
  uint32_t tile16Count() const { return pixelCount() / 256u; }
  uint32_t firstTile16() const { return startPixel / 256u; }
};

struct DiscoveredVBlank {
  uint32_t vectorAddr = 0;
  uint32_t hookAddr = 0;
  bool isJsr = false;
};

bool isProgRangeBacked(const LoadedBaseSet &base, uint32_t start, uint32_t end);

CodeCave validateCodeCave(const LoadedBaseSet &base, uint32_t origin,
                          uint32_t length, uint32_t minSize = 0x400);

CodeCave findTailCodeCave(const LoadedBaseSet &base, uint32_t minSize = 0x400,
                          uint32_t safetyMargin = 0x100);

std::optional<DiscoveredVBlank> findVBlankHookSite(const LoadedBaseSet &base);

std::vector<uint8_t> readInterleavedGfxFromLut(const LoadedBaseSet &base);

std::vector<GfxCave> findAllGfxCaves(const std::vector<uint8_t> &decodedGfx,
                                     uint32_t minPixels = 2048u);

void writePatchedGfxToLut(LoadedBaseSet &base,
                          const std::vector<uint8_t> &decodedGfx);

#endif // MODULE_PATCHER_CAVE_SCANNER_H

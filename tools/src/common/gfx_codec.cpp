#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "common/gfx_codec.h"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace {

void appendTile8x8(std::vector<uint8_t> &out,
                   const std::array<uint8_t, 64> &px) {
  const size_t base = out.size();
  out.resize(base + 128, 0x0f);
  for (int y = 0; y < 8; ++y) {
    for (int x = 0; x < 8; ++x) {
      const uint8_t c = px[y * 8 + x] & 0x0f;
      out[base + y * 16 + x] = c;
      out[base + y * 16 + 8 + x] = c;
    }
  }
}

void appendTile16x16(std::vector<uint8_t> &out,
                     const std::array<uint8_t, 256> &px) {
  const size_t base = out.size();
  out.resize(base + 256, 0x0f);
  for (int i = 0; i < 256; ++i) {
    out[base + i] = px[i] & 0x0f;
  }
}

void appendTile32x32(std::vector<uint8_t> &out,
                     const std::array<uint8_t, 1024> &px) {
  const size_t base = out.size();
  out.resize(base + 1024, 0x0f);
  for (int i = 0; i < 1024; ++i) {
    out[base + i] = px[i] & 0x0f;
  }
}

void shuffle64(uint64_t *buf, size_t len) {
  if (len <= 2) {
    return;
  }
  len /= 2;
  for (size_t i = 0; i < len / 2; ++i) {
    std::swap(buf[len / 2 + i], buf[len + i]);
  }
  shuffle64(buf, len);
  shuffle64(buf + len, len);
}

void unshuffle64(uint64_t *buf, size_t len) {
  if (len <= 2) {
    return;
  }
  len /= 2;
  unshuffle64(buf, len);
  unshuffle64(buf + len, len);
  for (size_t i = 0; i < len / 2; ++i) {
    std::swap(buf[len / 2 + i], buf[len + i]);
  }
}

} // namespace

PackedSheet importPngSheet(const PngSheetSpec &spec,
                           std::vector<uint8_t> &decodedGfx,
                           size_t baseOffset) {
  int w = 0, h = 0, channels = 0;
  unsigned char *rgba =
      stbi_load(spec.pngPath.string().c_str(), &w, &h, &channels, 4);
  if (!rgba) {
    throw std::runtime_error("Failed to load PNG: " + spec.pngPath.string());
  }

  if (w % spec.tileSize != 0 || h % spec.tileSize != 0) {
    stbi_image_free(rgba);
    throw std::runtime_error("PNG dimensions must be multiples of tile size: " +
                             spec.pngPath.string());
  }

  const int tilesX = w / spec.tileSize;
  const int tilesY = h / spec.tileSize;

  if (spec.blockW > 0 || spec.blockH > 0) {
    if (spec.tileSize != 16 || spec.blockW == 0 || spec.blockW > 16 ||
        spec.blockH == 0 || spec.blockH > 16 ||
        (static_cast<uint32_t>(tilesX) % spec.blockW) != 0 ||
        (static_cast<uint32_t>(tilesY) % spec.blockH) != 0) {
      stbi_image_free(rgba);
      throw std::runtime_error(
          "Multi-block sprite PNG dimensions must be multiples of blockW*16 x "
          "blockH*16 (1..16 blocks): " +
          spec.pngPath.string());
    }
  }

  PackedSheet result;
  result.symbol = spec.symbol;
  result.tilesX = static_cast<uint32_t>(tilesX);
  const uint32_t stride = (spec.tileSize == 8)    ? 128u
                          : (spec.tileSize == 16) ? 256u
                                                  : 1024u;
  const uint32_t alignTiles =
      (spec.blockW > 0 || (spec.isSprite && spec.tileSize == 16 && tilesX == 16))
          ? 16u
          : 1u;
  const uint32_t alignBytes = stride * alignTiles;
  const size_t relOffset = decodedGfx.size() - baseOffset;
  const size_t rem = relOffset % alignBytes;
  if (rem != 0) {
    decodedGfx.resize(decodedGfx.size() + (alignBytes - rem), 0x0f);
  }
  result.firstTile =
      static_cast<uint32_t>((decodedGfx.size() - baseOffset) / stride);

  std::vector<uint16_t> pal;
  pal.push_back(0x0000);
  result.palette.fill(0x0000);

  auto quantizeColor = [&](uint8_t r, uint8_t g, uint8_t b,
                           uint8_t a) -> uint8_t {
    if (a < 128) {
      return 0x0f;
    }
    const uint16_t c12 = static_cast<uint16_t>(0xf000u | ((r >> 4) << 8) |
                                               ((g >> 4) << 4) | (b >> 4));
    for (size_t i = 0; i < pal.size(); ++i) {
      if (pal[i] == c12) {
        return static_cast<uint8_t>(i);
      }
    }
    if (pal.size() >= 15) {
      return 14;
    }
    const uint8_t idx = static_cast<uint8_t>(pal.size());
    pal.push_back(c12);
    result.palette[idx] = c12;
    return idx;
  };

  if (spec.blockW > 0 && spec.blockH > 0) {
    std::vector<uint8_t> indexed(static_cast<size_t>(w) * h, 0x0f);
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        const size_t p = (static_cast<size_t>(y) * w + x) * 4u;
        indexed[static_cast<size_t>(y) * w + x] =
            quantizeColor(rgba[p + 0], rgba[p + 1], rgba[p + 2], rgba[p + 3]);
      }
    }
    const auto savedPal = result.palette;
    result = packSpriteBlockIndexed(spec.symbol, indexed.data(), w, h,
                                    spec.blockW, spec.blockH, decodedGfx,
                                    baseOffset);
    result.palette = savedPal;
    stbi_image_free(rgba);
    return result;
  }

  for (int ty = 0; ty < tilesY; ++ty) {
    for (int tx = 0; tx < tilesX; ++tx) {
      if (spec.tileSize == 8) {
        std::array<uint8_t, 64> tile{};
        for (int y = 0; y < 8; ++y) {
          for (int x = 0; x < 8; ++x) {
            const size_t p = ((ty * 8 + y) * w + (tx * 8 + x)) * 4;
            tile[y * 8 + x] = quantizeColor(rgba[p + 0], rgba[p + 1],
                                            rgba[p + 2], rgba[p + 3]);
          }
        }
        appendTile8x8(decodedGfx, tile);
      } else if (spec.tileSize == 16) {
        std::array<uint8_t, 256> tile{};
        for (int y = 0; y < 16; ++y) {
          for (int x = 0; x < 16; ++x) {
            const size_t p = ((ty * 16 + y) * w + (tx * 16 + x)) * 4;
            tile[y * 16 + x] = quantizeColor(rgba[p + 0], rgba[p + 1],
                                             rgba[p + 2], rgba[p + 3]);
          }
        }
        appendTile16x16(decodedGfx, tile);
      } else {
        std::array<uint8_t, 1024> tile{};
        for (int y = 0; y < 32; ++y) {
          for (int x = 0; x < 32; ++x) {
            const size_t p = ((ty * 32 + y) * w + (tx * 32 + x)) * 4;
            tile[y * 32 + x] = quantizeColor(rgba[p + 0], rgba[p + 1],
                                             rgba[p + 2], rgba[p + 3]);
          }
        }
        appendTile32x32(decodedGfx, tile);
      }
      result.tileCount++;
    }
  }

  stbi_image_free(rgba);
  return result;
}

PackedSheet packSpriteBlockIndexed(const std::string &symbol,
                                   const uint8_t *indexedPixels, int imgW,
                                   int imgH, uint32_t blockW, uint32_t blockH,
                                   std::vector<uint8_t> &decodedGfx,
                                   size_t baseOffset) {
  if (blockW == 0 || blockW > 16 || blockH == 0 || blockH > 16 ||
      imgW <= 0 || imgH <= 0 ||
      (imgW % static_cast<int>(blockW * 16u)) != 0 ||
      (imgH % static_cast<int>(blockH * 16u)) != 0) {
    throw std::runtime_error("Invalid dimensions for multi-block sprite");
  }

  constexpr uint32_t kStride = 256u;
  constexpr uint32_t kAlignBytes = kStride * 16u;
  const size_t relOffset = decodedGfx.size() - baseOffset;
  const size_t rem = relOffset % kAlignBytes;
  if (rem != 0) {
    decodedGfx.resize(decodedGfx.size() + (kAlignBytes - rem), 0x0f);
  }

  PackedSheet result;
  result.symbol = symbol;
  result.firstTile =
      static_cast<uint32_t>((decodedGfx.size() - baseOffset) / kStride);
  result.blockW = blockW;
  result.blockH = blockH;
  result.tilesX = 16u;
  const uint32_t framesX = static_cast<uint32_t>(imgW) / (blockW * 16u);
  const uint32_t framesY = static_cast<uint32_t>(imgH) / (blockH * 16u);
  result.frameCount = framesX * framesY;
  result.frameStride = blockH * 16u;

  std::array<uint8_t, 256> blankTile{};
  blankTile.fill(0x0f);

  for (uint32_t fy = 0; fy < framesY; ++fy) {
    for (uint32_t fx = 0; fx < framesX; ++fx) {
      for (uint32_t tr = 0; tr < blockH; ++tr) {
        const uint32_t ty = fy * blockH + tr;
        for (uint32_t tc = 0; tc < blockW; ++tc) {
          const uint32_t tx = fx * blockW + tc;
          std::array<uint8_t, 256> tile{};
          for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
              tile[y * 16 + x] =
                  indexedPixels[(ty * 16u + y) * static_cast<uint32_t>(imgW) +
                                (tx * 16u + x)] &
                  0x0fu;
            }
          }
          appendTile16x16(decodedGfx, tile);
          ++result.tileCount;
        }
        // Pad row up to 16-tile hardware stride so flipX/flipY stay aligned
        for (uint32_t tc = blockW; tc < 16u; ++tc) {
          appendTile16x16(decodedGfx, blankTile);
          ++result.tileCount;
        }
      }
    }
  }
  return result;
}

void packPlanar4bpp(const std::vector<uint8_t> &decodedPixels,
                    uint8_t *planarOut, size_t planarBytes) {
  const size_t maxBytes = std::min<size_t>(planarBytes, decodedPixels.size() / 2u);
  for (size_t i = 0; i + 3 < maxBytes; i += 4) {
    const size_t pxBase = i * 2u;
    uint8_t p0 = 0, p1 = 0, p2 = 0, p3 = 0;
    for (int bit = 0; bit < 8; ++bit) {
      const int shift = 7 - bit;
      const uint8_t val = decodedPixels[pxBase + bit] & 0x0fu;
      p1 |= static_cast<uint8_t>(((val >> 0) & 1u) << shift);
      p0 |= static_cast<uint8_t>(((val >> 1) & 1u) << shift);
      p3 |= static_cast<uint8_t>(((val >> 2) & 1u) << shift);
      p2 |= static_cast<uint8_t>(((val >> 3) & 1u) << shift);
    }
    planarOut[i + 0] = p0;
    planarOut[i + 1] = p1;
    planarOut[i + 2] = p2;
    planarOut[i + 3] = p3;
  }
}

void unpackPlanar4bpp(const uint8_t *planarIn, size_t planarBytes,
                      std::vector<uint8_t> &decodedPixelsOut) {
  decodedPixelsOut.assign(planarBytes * 2u, 0x0f);
  for (size_t i = 0; i + 3 < planarBytes; i += 4) {
    const uint8_t p0 = planarIn[i + 0];
    const uint8_t p1 = planarIn[i + 1];
    const uint8_t p2 = planarIn[i + 2];
    const uint8_t p3 = planarIn[i + 3];
    const size_t pxBase = i * 2u;
    for (int bit = 0; bit < 8; ++bit) {
      const int shift = 7 - bit;
      decodedPixelsOut[pxBase + bit] = static_cast<uint8_t>(
          (((p1 >> shift) & 1u) << 0) | (((p0 >> shift) & 1u) << 1) |
          (((p3 >> shift) & 1u) << 2) | (((p2 >> shift) & 1u) << 3));
    }
  }
}

void shuffle64Banked(uint64_t *planarWords, size_t totalWords) {
  constexpr size_t kBankWords = 0x200000 / sizeof(uint64_t);
  for (size_t wOff = 0; wOff + kBankWords <= totalWords; wOff += kBankWords) {
    shuffle64(planarWords + wOff, kBankWords);
  }
}

void unshuffle64Banked(uint64_t *planarWords, size_t totalWords) {
  constexpr size_t kBankWords = 0x200000 / sizeof(uint64_t);
  for (size_t wOff = 0; wOff + kBankWords <= totalWords; wOff += kBankWords) {
    unshuffle64(planarWords + wOff, kBankWords);
  }
}

#include "common/assets_header.h"
#include "common/gfx_codec.h"
#include "common/tilemap_importer.h"
#include "test_harness.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

void runGfxCodecTests() {
  // Check planar interleaving round-trip:
  std::vector<uint8_t> pixels(512);
  for (size_t i = 0; i < pixels.size(); ++i) {
    pixels[i] = static_cast<uint8_t>(i & 0x0fu);
  }

  std::vector<uint8_t> planar(pixels.size() / 2, 0);
  packPlanar4bpp(pixels, planar.data(), planar.size());

  std::vector<uint8_t> unpacked;
  unpackPlanar4bpp(planar.data(), planar.size(), unpacked);
  TEST_CHECK(unpacked == pixels);

  // Check shuffle64Banked / unshuffle64Banked round-trip on power-of-2 word count.
  std::vector<uint64_t> words(32);
  for (size_t i = 0; i < words.size(); ++i) {
    words[i] = 0x0123456789abcdefULL ^ (i * 0x102030405060708ULL);
  }
  const auto origWords = words;
  shuffle64Banked(words.data(), words.size());
  unshuffle64Banked(words.data(), words.size());
  TEST_CHECK(words == origWords);

  // Check hardware single-entry multi-block sprite packing:
  // 2 frames horizontal (64x32 image = 2 frames of 2x2 blocks -> 2*16 = 32 px wide per frame)
  std::vector<uint8_t> decoded(256, 0x0f); // unaligned 1-tile prefix
  std::vector<uint8_t> blockImg(64 * 32, 0x01);
  // Paint frame 1 top-left pixel with color 5 so we can verify stride offset
  blockImg[32] = 0x05;
  const auto blkSheet = packSpriteBlockIndexed("BOSS", blockImg.data(), 64, 32,
                                               2, 2, decoded, 0);
  TEST_CHECK((blkSheet.firstTile & 0x0fu) == 0u);
  TEST_CHECK(blkSheet.firstTile == 16u);
  TEST_CHECK(blkSheet.blockW == 2u && blkSheet.blockH == 2u);
  TEST_CHECK(blkSheet.frameCount == 2u);
  TEST_CHECK(blkSheet.frameStride == 32u); // blockH * 16
  // Frame 1 starts at tile firstTile + 32 = 48
  TEST_CHECK(decoded[static_cast<size_t>(blkSheet.firstTile + blkSheet.frameStride) *
                     256u] == 0x05u);

  // Check Tiled CSV + JSON tilemap parsing and flip bit decoding:
  const auto csvMap =
      parseTilemapCsv("MAP1", "0,1,2147483650\n1073741825,2,0\n", 100u, 1u, 3u);
  TEST_CHECK(csvMap.width == 3u && csvMap.height == 2u);
  TEST_CHECK(csvMap.tiles[0] == 0u && csvMap.attrs[0] == 0u);
  TEST_CHECK(csvMap.tiles[1] == 100u && csvMap.attrs[1] == 3u);
  TEST_CHECK(csvMap.tiles[2] == 101u && csvMap.attrs[2] == (3u | 0x0020u)); // H-flip
  TEST_CHECK(csvMap.tiles[3] == 100u && csvMap.attrs[3] == (3u | 0x0040u)); // V-flip

  const std::string tmj =
      R"({"width":2,"height":2,"tilesets":[{"firstgid":1}],"layers":[{"data":[0,3221225473,2,1]}]})";
  const auto jsonMap = parseTilemapJson("MAP2", tmj, 200u, 5u);
  TEST_CHECK(jsonMap.width == 2u && jsonMap.height == 2u);
  TEST_CHECK(jsonMap.tiles[0] == 0u);
  TEST_CHECK(jsonMap.tiles[1] == 200u &&
             jsonMap.attrs[1] == (5u | 0x0020u | 0x0040u)); // H+V flip
  TEST_CHECK(jsonMap.tiles[2] == 201u && jsonMap.attrs[2] == 5u);

  // Check Motorola ASM assets header generation (--asm-header):
  {
    const auto tmpPath =
        std::filesystem::temp_directory_path() / "cps2_test_assets.inc";
    PackedSheet sh{};
    sh.symbol = "HERO";
    sh.firstTile = 42u;
    sh.tileCount = 8u;
    sh.blockW = 2u;
    sh.blockH = 2u;
    sh.frameCount = 2u;
    sh.frameStride = 32u;
    sh.palette[0] = 0xf000u;
    sh.palette[1] = 0xffffu;
    std::vector<SoundHeaderEntry> snds = {{"JUMP", 3u, false}, {"STAGE1", 1u, true}};
    std::vector<SeqHeaderEntry> seqs = {{"THEME", 2u}};
    writeAssetsAsmHeader(tmpPath, {sh}, snds, 1000u, {csvMap}, seqs);

    std::ifstream in(tmpPath);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();
    std::filesystem::remove(tmpPath);

    TEST_CHECK(text.find("CPS2_BUILTIN_FONT_FIRST_TILE    equ     1000") !=
               std::string::npos);
    TEST_CHECK(text.find("HERO_FIRST_TILE equ     42") != std::string::npos);
    TEST_CHECK(text.find("HERO_FRAME_STRIDE equ   32") != std::string::npos);
    TEST_CHECK(text.find("HERO_PALETTE_DATA macro") != std::string::npos);
    TEST_CHECK(text.find("dc.w    $f000,$ffff,") != std::string::npos);
    TEST_CHECK(text.find("MAP1_CELLS_DATA macro") != std::string::npos);
    TEST_CHECK(text.find("JUMP_ID equ     $03") != std::string::npos);
    TEST_CHECK(text.find("STAGE1_ID equ     $0201") != std::string::npos);
    TEST_CHECK(text.find("THEME_SEQ_ID equ     2") != std::string::npos);
  }
}

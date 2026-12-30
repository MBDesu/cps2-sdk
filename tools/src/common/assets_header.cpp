#include "common/assets_header.h"

#include <cstdio>
#include <fstream>
#include <stdexcept>

void writeAssetsHeader(const fs::path &headerPath,
                       const std::vector<PackedSheet> &sheets,
                       const std::vector<SoundHeaderEntry> &sounds,
                       std::optional<uint32_t> builtinFontFirstTile,
                       const std::vector<PackedTilemap> &tilemaps,
                       const std::vector<SeqHeaderEntry> &seqs) {
  std::ofstream out(headerPath);
  if (!out.is_open()) {
    throw std::runtime_error("Failed to open assets header: " +
                             headerPath.string());
  }

  out << "#pragma once\n#include <stdint.h>\n\n";
  if (!sheets.empty() || !tilemaps.empty()) {
    out << "#ifdef __cplusplus\n";
    out << "#include \"cps2_palette.h\"\n";
    out << "#endif\n\n";
  }
  if (builtinFontFirstTile) {
    out << "#define CPS2_BUILTIN_FONT_FIRST_TILE " << *builtinFontFirstTile
        << "u\n";
    out << "#define CPS2_BUILTIN_FONT_TILE_COUNT 65u\n";
    out << "#define CPS2_BUILTIN_FONT_SOLID_TILE "
        << (*builtinFontFirstTile + 64u) << "u\n\n";
  }
  for (const auto &s : sheets) {
    out << "#define " << s.symbol << "_FIRST_TILE " << s.firstTile << "u\n";
    out << "#define " << s.symbol << "_TILE_COUNT " << s.tileCount << "u\n";
    if (s.blockW > 0u && s.blockH > 0u) {
      out << "#define " << s.symbol << "_BLOCK_W " << s.blockW << "u\n";
      out << "#define " << s.symbol << "_BLOCK_H " << s.blockH << "u\n";
      out << "#define " << s.symbol << "_FRAME_COUNT " << s.frameCount << "u\n";
      out << "#define " << s.symbol << "_FRAME_STRIDE " << s.frameStride
          << "u\n";
    }
    out << "#ifdef __cplusplus\n";
    out << "inline constexpr uint16_t " << s.symbol << "_PALETTE[16] = {";
    for (int i = 0; i < 16; ++i) {
      if (i > 0)
        out << ", ";
      char hexBuf[16];
      std::snprintf(hexBuf, sizeof(hexBuf), "0x%04Xu", s.palette[i]);
      out << hexBuf;
    }
    out << "};\n";
    out << "inline constexpr cps2::TileSheet " << s.symbol << "_SHEET{"
        << s.symbol << "_FIRST_TILE, " << s.symbol << "_TILE_COUNT, "
        << s.symbol << "_PALETTE};\n";
    if (s.blockW > 0u && s.blockH > 0u) {
      out << "inline constexpr cps2::SpriteBlockSheet " << s.symbol
          << "_BLOCKS{" << s.symbol << "_FIRST_TILE, " << s.blockW << "u, "
          << s.blockH << "u, " << s.frameCount << "u, " << s.frameStride
          << "u, " << s.symbol << "_PALETTE};\n";
    }
    out << "#else\n";
    out << "static const uint16_t " << s.symbol << "_PALETTE[16] = {";
    for (int i = 0; i < 16; ++i) {
      if (i > 0)
        out << ", ";
      char hexBuf[16];
      std::snprintf(hexBuf, sizeof(hexBuf), "0x%04Xu", s.palette[i]);
      out << hexBuf;
    }
    out << "};\n";
    out << "#if defined(CPS2_SDK_CPS2_C_MODULE)\n";
    out << "static const Cps2TileSheet " << s.symbol << "_SHEET = {" << s.symbol
        << "_FIRST_TILE, " << s.symbol << "_TILE_COUNT, " << s.symbol
        << "_PALETTE};\n";
    if (s.blockW > 0u && s.blockH > 0u) {
      out << "static const Cps2SpriteBlockSheet " << s.symbol << "_BLOCKS = {"
          << s.symbol << "_FIRST_TILE, " << s.blockW << "u, " << s.blockH
          << "u, " << s.frameCount << "u, " << s.frameStride << "u, "
          << s.symbol << "_PALETTE};\n";
    }
    out << "#endif\n";
    out << "#endif\n\n";
  }
  for (const auto &tm : tilemaps) {
    out << "#define " << tm.symbol << "_WIDTH " << tm.width << "u\n";
    out << "#define " << tm.symbol << "_HEIGHT " << tm.height << "u\n";
    out << "#ifdef __cplusplus\n";
    out << "inline constexpr cps2::TileCell " << tm.symbol << "_CELLS["
        << tm.tiles.size() << "] = {\n";
    for (size_t i = 0; i < tm.tiles.size(); ++i) {
      if ((i % 8u) == 0u)
        out << "    ";
      char buf[32];
      std::snprintf(buf, sizeof(buf), "{0x%04Xu,0x%04Xu}", tm.tiles[i],
                    tm.attrs[i]);
      out << buf;
      if (i + 1 < tm.tiles.size())
        out << ",";
      if ((i % 8u) == 7u || i + 1 == tm.tiles.size())
        out << "\n";
    }
    out << "};\n";
    out << "inline constexpr cps2::Tilemap " << tm.symbol << "_MAP{"
        << tm.width << "u, " << tm.height << "u, " << tm.symbol << "_CELLS};\n";
    out << "#else\n";
    out << "#if defined(CPS2_SDK_CPS2_C_MODULE)\n";
    out << "static const Cps2TileCell " << tm.symbol << "_CELLS["
        << tm.tiles.size() << "] = {\n";
    for (size_t i = 0; i < tm.tiles.size(); ++i) {
      if ((i % 8u) == 0u)
        out << "    ";
      char buf[32];
      std::snprintf(buf, sizeof(buf), "{0x%04Xu,0x%04Xu}", tm.tiles[i],
                    tm.attrs[i]);
      out << buf;
      if (i + 1 < tm.tiles.size())
        out << ",";
      if ((i % 8u) == 7u || i + 1 == tm.tiles.size())
        out << "\n";
    }
    out << "};\n";
    out << "static const Cps2Tilemap " << tm.symbol << "_MAP = {" << tm.width
        << "u, " << tm.height << "u, " << tm.symbol << "_CELLS};\n";
    out << "#endif\n";
    out << "#endif\n\n";
  }
  for (const auto &snd : sounds) {
    const uint16_t cmdId =
        snd.isBgm ? static_cast<uint16_t>(0x0200u | snd.id) : snd.id;
    out << "#define " << snd.symbol << "_ID 0x" << std::hex << std::uppercase
        << cmdId << std::dec << "u\n";
  }
  for (const auto &sq : seqs) {
    out << "#define " << sq.symbol << "_SEQ_ID "
        << static_cast<unsigned>(sq.id) << "u\n";
  }
}

void writeAssetsAsmHeader(const fs::path &asmHeaderPath,
                          const std::vector<PackedSheet> &sheets,
                          const std::vector<SoundHeaderEntry> &sounds,
                          std::optional<uint32_t> builtinFontFirstTile,
                          const std::vector<PackedTilemap> &tilemaps,
                          const std::vector<SeqHeaderEntry> &seqs) {
  if (asmHeaderPath.has_parent_path()) {
    fs::create_directories(asmHeaderPath.parent_path());
  }
  std::ofstream out(asmHeaderPath);
  if (!out.is_open()) {
    throw std::runtime_error("Failed to open ASM assets header: " +
                             asmHeaderPath.string());
  }

  out << "; Auto-generated by cps2-sdk (vasmm68k_mot Motorola syntax)\n";
  out << "        ifnd    CPS2_ASSETS_INC\n";
  out << "CPS2_ASSETS_INC equ     1\n\n";

  if (builtinFontFirstTile) {
    out << "CPS2_BUILTIN_FONT_FIRST_TILE    equ     " << *builtinFontFirstTile
        << "\n";
    out << "CPS2_BUILTIN_FONT_TILE_COUNT    equ     65\n";
    out << "CPS2_BUILTIN_FONT_SOLID_TILE    equ     "
        << (*builtinFontFirstTile + 64u) << "\n\n";
  }

  for (const auto &s : sheets) {
    out << s.symbol << "_FIRST_TILE equ     " << s.firstTile << "\n";
    out << s.symbol << "_TILE_COUNT equ     " << s.tileCount << "\n";
    if (s.blockW > 0u && s.blockH > 0u) {
      out << s.symbol << "_BLOCK_W    equ     " << s.blockW << "\n";
      out << s.symbol << "_BLOCK_H    equ     " << s.blockH << "\n";
      out << s.symbol << "_FRAME_COUNT equ    " << s.frameCount << "\n";
      out << s.symbol << "_FRAME_STRIDE equ   " << s.frameStride << "\n";
    }
    out << s.symbol << "_PALETTE_DATA macro\n";
    for (int row = 0; row < 2; ++row) {
      out << "        dc.w    ";
      for (int i = 0; i < 8; ++i) {
        if (i > 0)
          out << ",";
        char hexBuf[16];
        std::snprintf(hexBuf, sizeof(hexBuf), "$%04x",
                      s.palette[row * 8 + i]);
        out << hexBuf;
      }
      out << "\n";
    }
    out << "        endm\n\n";
  }

  for (const auto &tm : tilemaps) {
    out << tm.symbol << "_WIDTH      equ     " << tm.width << "\n";
    out << tm.symbol << "_HEIGHT     equ     " << tm.height << "\n";
    out << tm.symbol << "_CELL_COUNT equ     " << tm.tiles.size() << "\n";
    out << tm.symbol << "_CELLS_DATA macro\n";
    for (size_t i = 0; i < tm.tiles.size(); ++i) {
      if ((i % 4u) == 0u)
        out << "        dc.w    ";
      char buf[32];
      std::snprintf(buf, sizeof(buf), "$%04x,$%04x", tm.tiles[i], tm.attrs[i]);
      out << buf;
      if ((i % 4u) != 3u && i + 1 < tm.tiles.size()) {
        out << ",";
      } else {
        out << "\n";
      }
    }
    out << "        endm\n\n";
  }

  for (const auto &snd : sounds) {
    const uint16_t cmdId =
        snd.isBgm ? static_cast<uint16_t>(0x0200u | snd.id) : snd.id;
    char hexBuf[16];
    std::snprintf(hexBuf, sizeof(hexBuf),
                  (cmdId >= 0x100u) ? "$%04x" : "$%02x", cmdId);
    out << snd.symbol << "_ID equ     " << hexBuf << "\n";
  }
  for (const auto &sq : seqs) {
    out << sq.symbol << "_SEQ_ID equ     " << static_cast<unsigned>(sq.id)
        << "\n";
  }

  out << "\n        endif   ; CPS2_ASSETS_INC\n";
}

#include "common/tilemap_importer.h"
#include "common/binary_io.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>

namespace {

std::pair<uint16_t, uint16_t> decodeTiledGid(uint64_t rawGid, uint32_t firstTile,
                                             uint32_t firstGid, uint8_t palette) {
  constexpr uint64_t kFlipH = 0x80000000ULL;
  constexpr uint64_t kFlipV = 0x40000000ULL;
  constexpr uint64_t kFlipD = 0x20000000ULL;
  const uint32_t gid = static_cast<uint32_t>(rawGid & ~(kFlipH | kFlipV | kFlipD));
  if (gid == 0u || gid < firstGid) {
    return {0u, 0u};
  }
  const uint16_t tile = static_cast<uint16_t>(firstTile + (gid - firstGid));
  uint16_t attr = static_cast<uint16_t>(palette & 0x1fu);
  if ((rawGid & kFlipH) != 0ULL) {
    attr |= 0x0020u; // CPS2 X-flip
  }
  if ((rawGid & kFlipV) != 0ULL) {
    attr |= 0x0040u; // CPS2 Y-flip
  }
  return {tile, attr};
}

bool extractJsonUInt(const std::string &json, const std::string &key,
                     uint64_t &outVal) {
  const std::string pat = "\"" + key + "\"";
  size_t pos = json.find(pat);
  if (pos == std::string::npos) {
    return false;
  }
  pos = json.find(':', pos + pat.size());
  if (pos == std::string::npos) {
    return false;
  }
  ++pos;
  while (pos < json.size() &&
         std::isspace(static_cast<unsigned char>(json[pos]))) {
    ++pos;
  }
  if (pos >= json.size() ||
      (!std::isdigit(static_cast<unsigned char>(json[pos])) &&
       json[pos] != '-')) {
    return false;
  }
  size_t end = pos;
  while (end < json.size() &&
         (std::isdigit(static_cast<unsigned char>(json[end])) ||
          json[end] == '-')) {
    ++end;
  }
  outVal = std::stoull(json.substr(pos, end - pos));
  return true;
}

} // namespace

PackedTilemap parseTilemapCsv(const std::string &symbol, const std::string &csv,
                              uint32_t firstTile, uint32_t firstGid,
                              uint8_t palette) {
  PackedTilemap out;
  out.symbol = symbol;

  std::istringstream iss(csv);
  std::string line;
  uint16_t rows = 0;
  uint16_t cols = 0;

  while (std::getline(iss, line)) {
    while (!line.empty() &&
           (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
      line.pop_back();
    }
    if (line.empty()) {
      continue;
    }
    std::istringstream rowStream(line);
    std::string tok;
    uint16_t rowCols = 0;
    while (std::getline(rowStream, tok, ',')) {
      if (tok.empty()) {
        continue;
      }
      const int64_t signedVal = std::stoll(tok);
      const uint64_t raw = (signedVal <= 0) ? 0ULL : static_cast<uint64_t>(signedVal);
      const auto [tile, attr] = decodeTiledGid(raw, firstTile, firstGid, palette);
      out.tiles.push_back(tile);
      out.attrs.push_back(attr);
      ++rowCols;
    }
    if (rowCols == 0) {
      continue;
    }
    if (cols == 0) {
      cols = rowCols;
    } else if (rowCols != cols) {
      throw std::runtime_error("Inconsistent CSV row width in tilemap " +
                               symbol);
    }
    ++rows;
  }

  if (cols == 0 || rows == 0) {
    throw std::runtime_error("Empty CSV tilemap: " + symbol);
  }
  out.width = cols;
  out.height = rows;
  return out;
}

PackedTilemap parseTilemapJson(const std::string &symbol,
                               const std::string &json, uint32_t firstTile,
                               uint8_t palette) {
  uint64_t w = 0, h = 0, firstGid = 1;
  if (!extractJsonUInt(json, "width", w) ||
      !extractJsonUInt(json, "height", h) || w == 0 || h == 0) {
    throw std::runtime_error("Tiled JSON missing width/height: " + symbol);
  }
  (void)extractJsonUInt(json, "firstgid", firstGid);

  size_t dataKey = json.find("\"data\"");
  if (dataKey == std::string::npos) {
    throw std::runtime_error("Tiled JSON missing \"data\" array: " + symbol);
  }
  size_t openBracket = json.find('[', dataKey);
  size_t closeBracket = json.find(']', openBracket);
  if (openBracket == std::string::npos || closeBracket == std::string::npos) {
    throw std::runtime_error("Malformed \"data\" array in Tiled JSON: " +
                             symbol);
  }

  PackedTilemap out;
  out.symbol = symbol;
  out.width = static_cast<uint16_t>(w);
  out.height = static_cast<uint16_t>(h);
  const size_t total = static_cast<size_t>(w * h);
  out.tiles.reserve(total);
  out.attrs.reserve(total);

  size_t p = openBracket + 1;
  while (p < closeBracket) {
    while (p < closeBracket &&
           !std::isdigit(static_cast<unsigned char>(json[p])) &&
           json[p] != '-') {
      ++p;
    }
    if (p >= closeBracket) {
      break;
    }
    size_t end = p;
    while (end < closeBracket &&
           (std::isdigit(static_cast<unsigned char>(json[end])) ||
            json[end] == '-')) {
      ++end;
    }
    const int64_t signedVal = std::stoll(json.substr(p, end - p));
    const uint64_t raw =
        (signedVal <= 0) ? 0ULL : static_cast<uint64_t>(signedVal);
    const auto [tile, attr] =
        decodeTiledGid(raw, firstTile, static_cast<uint32_t>(firstGid), palette);
    out.tiles.push_back(tile);
    out.attrs.push_back(attr);
    p = end;
  }

  if (out.tiles.size() != total) {
    throw std::runtime_error("Tiled JSON data length does not match width*height: " +
                             symbol);
  }
  return out;
}

PackedTilemap importTilemap(const TilemapSpec &spec,
                            const std::vector<PackedSheet> &sheets) {
  const PackedSheet *ts = nullptr;
  for (const auto &s : sheets) {
    if (s.symbol == spec.tilesetSymbol) {
      ts = &s;
      break;
    }
  }
  if (!ts) {
    throw std::runtime_error("Unknown tileset symbol '" + spec.tilesetSymbol +
                             "' for tilemap " + spec.symbol);
  }
  const auto bytes = readFile(spec.mapPath);
  const std::string text(bytes.begin(), bytes.end());
  auto ext = spec.mapPath.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (ext == ".tmj" || ext == ".json") {
    return parseTilemapJson(spec.symbol, text, ts->firstTile, spec.palette);
  }
  return parseTilemapCsv(spec.symbol, text, ts->firstTile, 1u, spec.palette);
}

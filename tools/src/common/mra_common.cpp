#include "common/mra_common.h"
#include "common/binary_io.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string_view>

void loadMraMetaJson(const fs::path &jsonPath, MraOptions &opts) {
  const auto bytes = readFile(jsonPath);
  const std::string text(reinterpret_cast<const char *>(bytes.data()),
                         bytes.size());

  auto extractString = [&](std::string_view key, std::string &dst) {
    const std::string needle = "\"" + std::string(key) + "\"";
    size_t pos = text.find(needle);
    if (pos == std::string::npos)
      return;
    pos = text.find(':', pos + needle.size());
    if (pos == std::string::npos)
      return;
    size_t q1 = text.find('"', pos + 1);
    if (q1 == std::string::npos)
      return;
    std::string val;
    for (size_t i = q1 + 1; i < text.size(); ++i) {
      if (text[i] == '\\' && i + 1 < text.size()) {
        val.push_back(text[++i]);
      } else if (text[i] == '"') {
        dst = std::move(val);
        return;
      } else {
        val.push_back(text[i]);
      }
    }
  };

  auto extractInt = [&](std::string_view key, int &dst) {
    const std::string needle = "\"" + std::string(key) + "\"";
    size_t pos = text.find(needle);
    if (pos == std::string::npos)
      return;
    pos = text.find(':', pos + needle.size());
    if (pos == std::string::npos)
      return;
    size_t p = pos + 1;
    while (p < text.size() && (text[p] == ' ' || text[p] == '\t' ||
                               text[p] == '\r' || text[p] == '\n')) {
      ++p;
    }
    if (p < text.size() &&
        (std::isdigit(static_cast<unsigned char>(text[p])) || text[p] == '-')) {
      dst = std::stoi(text.substr(p));
    }
  };

  if (opts.displayName.empty())
    extractString("name", opts.displayName);
  if (opts.setName.empty())
    extractString("setname", opts.setName);
  if (opts.zipName.empty())
    extractString("zip", opts.zipName);
  extractString("author", opts.author);
  extractString("webpage", opts.webpage);
  extractString("source", opts.source);
  extractString("twitter", opts.twitter);
  extractString("mraauthor", opts.mraAuthor);
  extractString("year", opts.year);
  extractString("manufacturer", opts.manufacturer);
  extractInt("players", opts.players);
  extractString("joystick", opts.joystick);
  extractString("region", opts.region);
  extractString("category", opts.category);
  extractString("buttons_names", opts.buttonsNames);
  extractString("buttons_default", opts.buttonsDefault);
  extractInt("buttons_count", opts.buttonsCount);
  extractInt("nvram_index", opts.nvramIndex);
  extractInt("nvram_size", opts.nvramSize);
  extractString("rom_index2_hex", opts.romIndex2Hex);
}

std::array<uint8_t, 44> buildJtcps2Header(uint32_t progBytes,
                                          uint32_t audioBytes,
                                          uint32_t sampleBytes,
                                          uint32_t gfxBytes,
                                          const uint8_t cpsBConfig[28]) {
  const uint16_t audioEndUnit = static_cast<uint16_t>(progBytes >> 18);
  const uint16_t sampleEndUnit =
      static_cast<uint16_t>(audioEndUnit + (audioBytes >> 18));
  const uint16_t gfxEndUnit =
      static_cast<uint16_t>(sampleEndUnit + (sampleBytes >> 18));
  const uint16_t totalEndUnit =
      static_cast<uint16_t>(gfxEndUnit + (gfxBytes >> 18));

  std::array<uint8_t, 44> hdr{};
  hdr[0] = static_cast<uint8_t>((audioEndUnit >> 8) & 0xffu);
  hdr[1] = static_cast<uint8_t>(audioEndUnit & 0xffu);
  hdr[2] = static_cast<uint8_t>((sampleEndUnit >> 8) & 0xffu);
  hdr[3] = static_cast<uint8_t>(sampleEndUnit & 0xffu);
  hdr[4] = static_cast<uint8_t>((gfxEndUnit >> 8) & 0xffu);
  hdr[5] = static_cast<uint8_t>(gfxEndUnit & 0xffu);
  hdr[6] = static_cast<uint8_t>((totalEndUnit >> 8) & 0xffu);
  hdr[7] = static_cast<uint8_t>(totalEndUnit & 0xffu);
  std::memset(&hdr[8], 0xff, 8);
  std::memcpy(&hdr[16], cpsBConfig, 28);
  return hdr;
}

void writeJtcps2HeaderPart(std::ostream &out,
                           const std::array<uint8_t, 44> &hdr) {
  out << "        <part>\n";
  for (size_t row = 0; row < hdr.size(); row += 8) {
    out << "        ";
    const size_t cols = std::min<size_t>(8, hdr.size() - row);
    for (size_t col = 0; col < cols; ++col) {
      if (col > 0)
        out << ' ';
      char hex[4];
      std::snprintf(hex, sizeof(hex), "%02x", hdr[row + col]);
      out << hex;
    }
    out << "\n";
  }
  out << "        </part>\n";
}

void writeMraFooter(std::ostream &out, const MraOptions &opts,
                    uint32_t fwMraOffset) {
  out << "        <!-- QSound firmware - starts at 0x" << std::hex << fwMraOffset
      << std::dec << " -->\n";
  out << "        <part name=\"dl-1425.bin\" crc=\"d6cf5ef5\" "
         "length=\"0x2000\"/>\n";
  out << "    </rom>\n";
  out << "    <rom index=\"1\">\n";
  out << "        <part>00</part>\n";
  out << "    </rom>\n";
  if (!opts.romIndex2Hex.empty()) {
    out << "    <rom index=\"2\">\n";
    out << "        <part>" << opts.romIndex2Hex << "</part>\n";
    out << "    </rom>\n";
  }
  if (opts.nvramSize > 0) {
    out << "    <nvram index=\"" << opts.nvramIndex << "\" size=\""
        << opts.nvramSize << "\"/>\n";
  }
  out << "    <buttons names=\"" << opts.buttonsNames << "\" default=\""
      << opts.buttonsDefault << "\" count=\"" << opts.buttonsCount << "\"/>\n";
  out << "</misterromdescription>\n";
}

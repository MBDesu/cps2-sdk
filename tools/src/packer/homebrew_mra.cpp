#include "packer/homebrew_mra.h"

#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace {

uint32_t align256k(uint32_t n) { return (n + 0x3ffffu) & ~0x3ffffu; }

void writePartTag(std::ostream &out, const HomebrewRomPart &part) {
  char crcBuf[16];
  std::snprintf(crcBuf, sizeof(crcBuf), "%08x", part.crc32);
  out << "        <part name=\"" << part.name << "\" crc=\"" << crcBuf
      << "\"/>\n";
}

} // namespace

void writeHomebrewMra(const HomebrewRomManifest &manifest,
                      const MraOptions &opts) {
  if (opts.outMraPath.has_parent_path()) {
    fs::create_directories(opts.outMraPath.parent_path());
  }

  std::ofstream out(opts.outMraPath);
  if (!out.is_open()) {
    throw std::runtime_error("Failed to open output MRA: " +
                             opts.outMraPath.string());
  }

  const std::string setName =
      opts.setName.empty() ? opts.outMraPath.stem().string() : opts.setName;
  const std::string displayName =
      opts.displayName.empty() ? setName : opts.displayName;
  const std::string zipName =
      opts.zipName.empty() ? (setName + ".zip") : opts.zipName;
  const std::string manufacturer =
      opts.manufacturer.empty() ? "Homebrew" : opts.manufacturer;
  const std::string region = opts.region.empty() ? "World" : opts.region;

  const uint32_t progRaw = manifest.progFile.size;
  const uint32_t progPadded = align256k(progRaw);

  uint32_t audioRaw = 0;
  for (const auto &part : manifest.audioFiles) {
    audioRaw += part.size;
  }
  const uint32_t audioPadded = align256k(audioRaw);

  uint32_t sampleRaw = 0;
  for (const auto &part : manifest.qsoundFiles) {
    sampleRaw += part.size;
  }
  const uint32_t samplePadded = align256k(sampleRaw);

  uint32_t gfxTotal = 0;
  for (const auto &part : manifest.gfxFiles) {
    gfxTotal += part.size;
  }

  const auto hdr = buildJtcps2Header(progPadded, audioPadded, samplePadded,
                                     gfxTotal, kDefaultCpsBConfig.data());

  out << "<misterromdescription>\n";
  if (!opts.author.empty() || !opts.webpage.empty() || !opts.source.empty() ||
      !opts.twitter.empty()) {
    out << "    <about";
    if (!opts.author.empty())
      out << " author=\"" << opts.author << "\"";
    if (!opts.webpage.empty())
      out << " webpage=\"" << opts.webpage << "\"";
    if (!opts.source.empty())
      out << " source=\"" << opts.source << "\"";
    if (!opts.twitter.empty())
      out << " twitter=\"" << opts.twitter << "\"";
    out << "/>\n";
  }
  out << "    <name>" << displayName << "</name>\n";
  out << "    <setname>" << setName << "</setname>\n";
  out << "    <rbf>jtcps2</rbf>\n";
  if (!opts.year.empty())
    out << "    <year>" << opts.year << "</year>\n";
  out << "    <manufacturer>" << manufacturer << "</manufacturer>\n";
  out << "    <players>" << opts.players << "</players>\n";
  if (!opts.joystick.empty())
    out << "    <joystick>" << opts.joystick << "</joystick>\n";
  out << "    <rotation>horizontal</rotation>\n";
  out << "    <region>" << region << "</region>\n";
  out << "    <platform>CPS-2</platform>\n";
  if (!opts.category.empty())
    out << "    <category>" << opts.category << "</category>\n";
  if (!opts.mraAuthor.empty())
    out << "    <mraauthor>" << opts.mraAuthor << "</mraauthor>\n";

  out << "    <rom index=\"0\" zip=\"" << zipName
      << "|qsound.zip\" type=\"merged\" md5=\"None\" address=\"0x30000000\">\n";

  writeJtcps2HeaderPart(out, hdr);

  uint32_t mraOffset = static_cast<uint32_t>(hdr.size());

  out << "        <!-- key - starts at 0x" << std::hex << mraOffset << std::dec
      << " -->\n";
  if (manifest.keyFile.has_value()) {
    writePartTag(out, *manifest.keyFile);
  } else {
    out << "        <part repeat=\"20\">ff</part>\n";
  }
  mraOffset += 20u;

  out << "        <!-- maincpu - starts at 0x" << std::hex << mraOffset
      << std::dec << " -->\n";
  writePartTag(out, manifest.progFile);
  if (progPadded > progRaw) {
    out << "        <part repeat=\"0x" << std::hex << (progPadded - progRaw)
        << std::dec << "\">ff</part>\n";
  }
  mraOffset += progPadded;

  out << "        <!-- audiocpu - starts at 0x" << std::hex << mraOffset
      << std::dec << " -->\n";
  for (const auto &part : manifest.audioFiles) {
    writePartTag(out, part);
  }
  if (audioPadded > audioRaw) {
    out << "        <part repeat=\"0x" << std::hex << (audioPadded - audioRaw)
        << std::dec << "\">ff</part>\n";
  }
  mraOffset += audioPadded;

  out << "        <!-- qsound - starts at 0x" << std::hex << mraOffset
      << std::dec << " -->\n";
  for (const auto &part : manifest.qsoundFiles) {
    writePartTag(out, part);
  }
  if (samplePadded > sampleRaw) {
    out << "        <part repeat=\"0x" << std::hex
        << (samplePadded - sampleRaw) << std::dec << "\">00</part>\n";
  }
  mraOffset += samplePadded;

  out << "        <!-- gfx - starts at 0x" << std::hex << mraOffset << std::dec
      << " -->\n";
  static constexpr const char *kGfxMaps[4] = {"00000021", "00002100",
                                              "00210000", "21000000"};
  for (size_t group = 0; group < 2u; ++group) {
    out << "        <interleave output=\"64\">\n";
    for (size_t lane = 0; lane < 4u; ++lane) {
      const auto &part = manifest.gfxFiles[group * 4u + lane];
      char crcBuf[16];
      std::snprintf(crcBuf, sizeof(crcBuf), "%08x", part.crc32);
      out << "            <part name=\"" << part.name << "\" crc=\"" << crcBuf
          << "\" map=\"" << kGfxMaps[lane] << "\"/>\n";
    }
    out << "        </interleave>\n";
  }
  mraOffset += gfxTotal;

  writeMraFooter(out, opts, mraOffset);
}

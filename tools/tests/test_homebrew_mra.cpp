#include "common/binary_io.h"
#include "common/mra_common.h"
#include "packer/homebrew_mra.h"
#include "test_harness.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

namespace fs = std::filesystem;

HomebrewRomManifest makeBaseManifest(bool encrypted, uint32_t progSize,
                                     size_t audioChips, uint32_t qsoundSize) {
  HomebrewRomManifest m;
  if (encrypted) {
    m.keyFile = HomebrewRomPart{"hb.key", 20u, 0x11223344u};
  }
  m.progFile = HomebrewRomPart{"hb.03", progSize, 0xabcdef01u};
  if (audioChips >= 1u) {
    m.audioFiles.push_back(HomebrewRomPart{"hb.01", 0x20000u, 0x22334455u});
  }
  if (audioChips >= 2u) {
    m.audioFiles.push_back(HomebrewRomPart{"hb.02", 0x20000u, 0x33445566u});
  }
  if (qsoundSize > 0u) {
    if (qsoundSize <= 0x400000u) {
      m.qsoundFiles.push_back(HomebrewRomPart{"hb.11", qsoundSize, 0x44556677u});
    } else {
      m.qsoundFiles.push_back(HomebrewRomPart{"hb.11", 0x400000u, 0x44556677u});
      m.qsoundFiles.push_back(
          HomebrewRomPart{"hb.12", qsoundSize - 0x400000u, 0x55667788u});
    }
  }
  static constexpr const char *kGfxSuffix[8] = {".13", ".15", ".17", ".19",
                                                ".14", ".16", ".18", ".20"};
  for (size_t i = 0; i < 8u; ++i) {
    m.gfxFiles[i] = HomebrewRomPart{
        std::string("hb") + kGfxSuffix[i], 0x400000u,
        static_cast<uint32_t>(0xa0000000u + i)};
  }
  return m;
}

std::string readTextFile(const fs::path &p) {
  const auto bytes = readFile(p);
  return std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

void testCrc32StandardVector() {
  const char *msg = "123456789";
  const uint32_t crc =
      computeCrc32(reinterpret_cast<const uint8_t *>(msg), std::strlen(msg));
  TEST_CHECK(crc == 0xcbf43926u);
}

void testSnakeLikeEncryptedAudioMra() {
  const fs::path mraPath = fs::temp_directory_path() / "cps2_test_snake.mra";
  fs::remove(mraPath);

  const auto manifest = makeBaseManifest(true, 0x80000u, 1u, 0x400000u);
  MraOptions opts;
  opts.outMraPath = mraPath;
  opts.zipName = "snake.zip";
  writeHomebrewMra(manifest, opts);

  const std::string xml = readTextFile(mraPath);
  fs::remove(mraPath);

  TEST_CHECK(xml.find("zip=\"snake.zip|qsound.zip\"") != std::string::npos);
  TEST_CHECK(xml.find("00 02 00 03 00 13 00 93") != std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.key\" crc=\"11223344\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.03\" crc=\"abcdef01\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<!-- audiocpu - starts at 0x80040 -->") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.01\" crc=\"22334455\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part repeat=\"0x20000\">ff</part>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<!-- qsound - starts at 0xc0040 -->") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.11\" crc=\"44556677\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<interleave output=\"16\">") == std::string::npos);
  TEST_CHECK(xml.find("<interleave output=\"64\">") != std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.13\" crc=\"a0000000\" map=\"00000021\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.15\" crc=\"a0000001\" map=\"00002100\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.17\" crc=\"a0000002\" map=\"00210000\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.19\" crc=\"a0000003\" map=\"21000000\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.20\" crc=\"a0000007\" map=\"21000000\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<!-- QSound firmware - starts at 0x24c0040 -->") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part name=\"dl-1425.bin\" crc=\"d6cf5ef5\" length=\"0x2000\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<nvram index=\"2\" size=\"128\"/>") !=
             std::string::npos);
}

void testUnencryptedNoAudioMra() {
  const fs::path mraPath =
      fs::temp_directory_path() / "cps2_test_cpp_hello.mra";
  fs::remove(mraPath);

  const auto manifest = makeBaseManifest(false, 0x80000u, 0u, 0u);
  MraOptions opts;
  opts.outMraPath = mraPath;
  writeHomebrewMra(manifest, opts);

  const std::string xml = readTextFile(mraPath);
  fs::remove(mraPath);

  TEST_CHECK(xml.find("00 02 00 02 00 02 00 82") != std::string::npos);
  TEST_CHECK(xml.find("<part repeat=\"20\">ff</part>") != std::string::npos);
  TEST_CHECK(xml.find("<!-- gfx - starts at 0x80040 -->") !=
             std::string::npos);
  TEST_CHECK(xml.find("<!-- QSound firmware - starts at 0x2080040 -->") !=
             std::string::npos);
}

void testMaxAudioAndMetaJsonMra() {
  const fs::path metaPath = fs::temp_directory_path() / "cps2_test_meta.json";
  const fs::path mraPath = fs::temp_directory_path() / "cps2_test_max.mra";
  fs::remove(metaPath);
  fs::remove(mraPath);

  {
    std::ofstream ofs(metaPath);
    ofs << "{\n"
        << "  \"name\": \"Homebrew Test Game\",\n"
        << "  \"setname\": \"hbtest\",\n"
        << "  \"author\": \"TestAuthor\",\n"
        << "  \"year\": \"2026\",\n"
        << "  \"manufacturer\": \"TestStudio\",\n"
        << "  \"buttons_names\": \"Shoot,Boost,Pause,Coin\"\n"
        << "}\n";
  }

  const auto manifest = makeBaseManifest(true, 0x80000u, 2u, 0x800000u);
  MraOptions opts;
  opts.outMraPath = mraPath;
  loadMraMetaJson(metaPath, opts);
  writeHomebrewMra(manifest, opts);

  const std::string xml = readTextFile(mraPath);
  fs::remove(metaPath);
  fs::remove(mraPath);

  TEST_CHECK(xml.find("<name>Homebrew Test Game</name>") != std::string::npos);
  TEST_CHECK(xml.find("<setname>hbtest</setname>") != std::string::npos);
  TEST_CHECK(xml.find("author=\"TestAuthor\"") != std::string::npos);
  TEST_CHECK(xml.find("<year>2026</year>") != std::string::npos);
  TEST_CHECK(xml.find("<manufacturer>TestStudio</manufacturer>") !=
             std::string::npos);
  TEST_CHECK(xml.find("names=\"Shoot,Boost,Pause,Coin\"") !=
             std::string::npos);
  TEST_CHECK(xml.find("00 02 00 03 00 23 00 a3") != std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.01\" crc=\"22334455\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.02\" crc=\"33445566\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part repeat=\"0x") == std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.11\" crc=\"44556677\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<part name=\"hb.12\" crc=\"55667788\"/>") !=
             std::string::npos);
  TEST_CHECK(xml.find("<interleave output=\"16\">") == std::string::npos);
}

} // namespace

void runHomebrewMraTests() {
  testCrc32StandardVector();
  testSnakeLikeEncryptedAudioMra();
  testUnencryptedNoAudioMra();
  testMaxAudioAndMetaJsonMra();
}

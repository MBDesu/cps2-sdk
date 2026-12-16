#pragma once
#ifndef MODULE_COMMON_MRA_COMMON_H
#define MODULE_COMMON_MRA_COMMON_H

#include <array>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <string>

namespace fs = std::filesystem;

struct MraOptions {
  fs::path outMraPath;
  fs::path metaJsonPath;

  std::string displayName;
  std::string setName;
  std::string zipName;
  std::string author;
  std::string webpage;
  std::string source;
  std::string twitter;
  std::string mraAuthor;
  std::string year;
  std::string manufacturer;
  int players = 2;
  std::string joystick = "8-way";
  std::string region;
  std::string category = "Arcade";
  std::string buttonsNames =
      "Button 1,Button 2,Button 3,Button 4,Button 5,Button 6,Start,Coin";
  std::string buttonsDefault = "Y,X,B,A,L,R,Select,Start,-";
  int buttonsCount = 6;
  int nvramIndex = 2;
  int nvramSize = 128;
  std::string romIndex2Hex;
  bool extraRam = false;
};

inline constexpr std::array<uint8_t, 28> kDefaultCpsBConfig = {
    0x32, 0xff, 0x00, 0x02, 0x04, 0x06, 0x26, 0x28, 0x2a, 0x2c,
    0x2e, 0x00, 0x00, 0x30, 0x02, 0x04, 0x08, 0x30, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xfc, 0xff, 0xff, 0xff,
};

void loadMraMetaJson(const fs::path &jsonPath, MraOptions &opts);

std::array<uint8_t, 44> buildJtcps2Header(uint32_t progBytes,
                                          uint32_t audioBytes,
                                          uint32_t sampleBytes,
                                          uint32_t gfxBytes,
                                          const uint8_t cpsBConfig[28]);

void writeJtcps2HeaderPart(std::ostream &out,
                           const std::array<uint8_t, 44> &hdr);

void writeMraFooter(std::ostream &out, const MraOptions &opts,
                    uint32_t fwMraOffset);

#endif // MODULE_COMMON_MRA_COMMON_H

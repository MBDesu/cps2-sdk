#pragma once
#ifndef MODULE_PACKER_AUDIO_PACKER_H
#define MODULE_PACKER_AUDIO_PACKER_H

#include "common/assets_header.h"
#include "packer/homebrew_rom.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct WavSpec {
  bool isBgm = false;
  std::string symbol;
  fs::path wavPath;
  bool hasLoopStart = false;
  double loopStartSec = 0.0;
};

struct PackedSound {
  bool isBgm = false;
  std::string symbol;
  uint16_t id = 0;
  uint16_t bank = 0x8000;
  uint16_t startAddr = 0;
  uint16_t endAddr = 0;
  uint16_t loopLen = 0;
  uint16_t pitch = 0x1000;
  uint8_t chunkCount = 1;
  uint16_t lastEndAddr = 0;
  uint16_t lastTicks = 0;
  uint8_t loopChunk = 0;
  bool hasCustomLoop = false;
  uint16_t loopStartAddr = 0;
  uint16_t loopFirstTicks = 0;
};

struct SeqSpec {
  std::string symbol;
  fs::path path;
};

struct PackedSequence {
  std::string symbol;
  uint8_t id = 0;
  uint8_t bank = 0;
  uint16_t addr = 0;
  uint8_t flags = 0;
};

struct PackedAudioSet {
  std::vector<PackedSound> sounds;
  std::vector<uint8_t> qsoundBytes;
  std::vector<PackedSequence> sequences;
  std::vector<std::vector<uint8_t>> seqBankBytes;

  std::vector<SoundHeaderEntry> headerEntries() const;
  std::vector<SeqHeaderEntry> seqHeaderEntries() const;
};

std::vector<uint8_t> decodeWavToQSoundPcm(const fs::path &wavPath, bool isBgm,
                                          uint16_t *outPitch = nullptr);

PackedAudioSet packQSoundAudio(const std::vector<WavSpec> &wavSpecs,
                               const fs::path &baseQSoundPath,
                               const std::vector<SeqSpec> &seqSpecs = {});

void writeZ80AndQSoundRoms(const PackedAudioSet &audio,
                            const fs::path &customZ80Path,
                            const fs::path &outDir, const std::string &romName,
                            HomebrewRomManifest *manifest = nullptr);

#endif // MODULE_PACKER_AUDIO_PACKER_H

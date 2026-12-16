#pragma once
#ifndef MODULE_PACKER_SEQ_CONVERTER_H
#define MODULE_PACKER_SEQ_CONVERTER_H

#include "packer/audio_packer.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct SeqEvent {
  std::vector<uint8_t> bytes;
};

struct SeqProgram {
  std::string symbol;
  std::vector<SeqEvent> events;
  bool loop = false;
  size_t loopEventIndex = 0;
};

struct SequenceBankLayout {
  std::vector<PackedSequence> sequences;
  // Each element corresponds to Z80 ROM banks 0..3 (0x10000..0x1FFFF).
  std::vector<std::vector<uint8_t>> bankBytes;
};

uint16_t modPeriodToQSoundPitch(uint16_t period, int8_t finetune = 0);
uint16_t noteNameToQSoundPitch(const std::string &note,
                               const std::string &baseNote = "C-4",
                               uint16_t basePitch = 0x1000u);

SeqProgram convertModToSequence(const fs::path &modPath,
                                const std::string &symbol,
                                PackedAudioSet &audioSet);

SeqProgram convertJsonToSequence(const fs::path &jsonPath,
                                 const std::string &symbol,
                                 PackedAudioSet &audioSet);

SeqProgram convertSeqSpecToProgram(const SeqSpec &spec,
                                   PackedAudioSet &audioSet);

SequenceBankLayout layoutSequencesInBanks(const std::vector<SeqProgram> &programs);

#endif // MODULE_PACKER_SEQ_CONVERTER_H

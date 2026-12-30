#pragma once
#ifndef MODULE_PATCHER_M68K_DECODER_H
#define MODULE_PATCHER_M68K_DECODER_H

#include <cstdint>
#include <span>

struct DecodedM68kInst {
  uint8_t byteLen = 0;
  bool isPcRelative = false;
  bool endsBlock = false;
  bool hasOddWordAccess = false;
  uint32_t oddAccessAddr = 0;
};

DecodedM68kInst inspectM68kInstruction(std::span<const uint8_t> rom,
                                       uint32_t addr);

#endif // MODULE_PATCHER_M68K_DECODER_H

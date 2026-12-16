#pragma once
#ifndef MODULE_PATCHER_PATCH_INJECTOR_H
#define MODULE_PATCHER_PATCH_INJECTOR_H

#include "common/elf.h"
#include "patcher/cave_scanner.h"
#include "patcher/rom_set.h"

#include <cstdint>
#include <vector>

struct EmittedTrampoline {
  uint32_t targetAddr = 0;
  uint32_t handlerAddr = 0;
  uint32_t trampAddr = 0;
  uint32_t trampSize = 0;
};

struct PatchStats {
  uint32_t elfBytes = 0;        // .text + .rodata + .data payload in ROM cave
  uint32_t trampolineBytes = 0; // generated trampolines + inline JSR/NOP sites
  std::vector<EmittedTrampoline> trampolines;
  uint32_t totalProgBytes() const { return elfBytes + trampolineBytes; }
};

PatchStats applyElfPatchToBaseSet(LoadedBaseSet &base, const CodeCave &cave,
                                  const LoadedPatchElf &patchElf);

#endif // MODULE_PATCHER_PATCH_INJECTOR_H

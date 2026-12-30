#pragma once
#ifndef MODULE_COMMON_ELF_H
#define MODULE_COMMON_ELF_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct ElfHookDesc {
  uint32_t targetAddr = 0;
  uint32_t handlerAddr = 0;
  uint32_t flags = 0;
};

struct ElfRawPatch {
  uint32_t targetAddr = 0;
  bool isCode = true; // true = encrypted (.cps2_patches), false = raw data (.cps2_data_patches)
  std::vector<uint8_t> bytes;
};

struct ElfSymbol {
  uint32_t addr = 0;
  uint32_t size = 0;
  std::string name;
  std::string kind; // "fn" or "data"
};

struct LoadedPatchElf {
  struct Segment {
    uint32_t vaddr = 0;
    bool isCode = false;
    std::vector<uint8_t> bytes;
  };
  std::vector<Segment> loadSegments;
  std::vector<ElfHookDesc> hooks;
  std::vector<ElfRawPatch> rawPatches;
  std::vector<ElfSymbol> symbols;
  std::vector<ElfSymbol> extraAuditSymbols; // non-STT_FUNC global/weak code symbols
  uint32_t hookStackBaseAddr = 0; // bottom of private stack slot in .bss
  uint32_t hookStackTopAddr = 0;  // top of stack slot in .bss
  uint32_t initOnceAddr = 0;      // _cps2_patch_init_once entry point
  uint32_t initSentinelAddr = 0;  // _cps2_patch_init_sentinel in .bss
  uint32_t dataStartAddr = 0;     // start of .data in RAM (0 if none)
  uint32_t dataEndAddr = 0;       // end of .data in RAM (0 if none)
  uint32_t ramOriginAddr = 0;     // base address of PATCH_RAM / WRAM
  uint32_t dataBytes = 0;         // .data bytes in PATCH_RAM / WRAM
  uint32_t bssBytes = 0;          // .bss bytes in PATCH_RAM / WRAM
  uint32_t ramTotalBytes = 0;     // configured PATCH_RAM or 64KB homebrew WRAM
  uint32_t hookStackBytes = 0;    // reserved PrivateStack bytes in PATCH_RAM
  bool needsInitOnce = true;      // false when .data and .bss are both empty
};

LoadedPatchElf loadPatchElf(const fs::path &elfPath);
std::vector<uint8_t> buildElfCodeMask(const fs::path &elfPath,
                                      size_t romByteSize);
void writeElfSymFile(const fs::path &outPath, const LoadedPatchElf &elf,
                     const std::string &originTag = "homebrew ELF");

#endif // MODULE_COMMON_ELF_H

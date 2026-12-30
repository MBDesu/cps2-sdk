#pragma once
#ifndef MODULE_PATCHER_PATCH_CODEGEN_H
#define MODULE_PATCHER_PATCH_CODEGEN_H

#include "common/elf.h"
#include "patcher/cave_scanner.h"
#include "patcher/patch_injector.h"
#include "patcher/rom_set.h"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace fs = std::filesystem;

void writePatchInfoHeader(const fs::path &outPath, const LoadedBaseSet &base,
                          const CodeCave &cave,
                          const std::optional<DiscoveredVBlank> &vblank);

void writePatchInfoAsmHeader(const fs::path &outPath, const LoadedBaseSet &base,
                             const CodeCave &cave,
                             const std::optional<DiscoveredVBlank> &vblank);

void writePatchLinkerScript(const fs::path &outPath, const CodeCave &cave,
                            uint32_t ramOrigin, uint32_t ramLength,
                            uint32_t hookStackSize, bool warnDefaultRam);

void writePatchSymFile(const fs::path &outPath, const LoadedPatchElf &patchElf,
                       const PatchStats &stats);

#endif // MODULE_PATCHER_PATCH_CODEGEN_H

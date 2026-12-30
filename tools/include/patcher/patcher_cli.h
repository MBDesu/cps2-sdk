#pragma once
#ifndef MODULE_PATCHER_PATCHER_CLI_H
#define MODULE_PATCHER_PATCHER_CLI_H

#include "common/gfx_codec.h"
#include "common/perf_audit.h"
#include "patcher/mra_writer.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct PatcherOptions {
  fs::path baseZipPath;
  fs::path parentZipPath;
  fs::path outZipPath;
  fs::path outLdPath;
  fs::path outInfoHeaderPath;
  fs::path outInfoAsmPath;
  fs::path outSymPath;
  fs::path headerOut;
  fs::path asmHeaderOut;
  fs::path elfPath;
  fs::path keyFilePath;
  fs::path initProjectDir;
  fs::path sdkDir;

  std::string gameOverride;
  std::string projectName;
  bool hasCustomName = false;
  bool scanCaveOnly = false;
  bool scanGfxOnly = false;
  bool builtinFont = false;

  uint32_t ramOrigin = 0x90c000u;
  uint32_t ramLength = 0x004000u;
  bool hasRamOrigin = false;
  uint32_t hookStackSize = 0u; // 0 = auto-size from remaining PATCH_RAM
  uint32_t caveOrigin = 0u;
  uint32_t caveLength = 0u;
  bool hasCaveOrigin = false;
  bool hasCaveLength = false;

  std::vector<PngSheetSpec> pngSpecs;
  MraOptions mraOpts;
  PerfAuditOptions perfAudit;
};

PatcherOptions parsePatcherArgs(int argc, char **argv);
int runPatcher(const PatcherOptions &opts, const fs::path &argv0);

#endif // MODULE_PATCHER_PATCHER_CLI_H

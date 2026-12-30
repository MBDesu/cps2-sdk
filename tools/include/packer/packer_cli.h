#pragma once
#ifndef MODULE_PACKER_PACKER_CLI_H
#define MODULE_PACKER_PACKER_CLI_H

#include "common/gfx_codec.h"
#include "common/globals.h"
#include "common/mra_common.h"
#include "common/perf_audit.h"
#include "common/tilemap_importer.h"
#include "packer/audio_packer.h"

#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct PackerOptions {
  fs::path progPath;
  fs::path elfPath;
  fs::path outDir;
  fs::path outSymPath;
  fs::path headerOut;
  fs::path asmHeaderOut;
  fs::path z80Path;
  fs::path qsoundPath;
  fs::path keyFilePath;
  fs::path initProjectDir;
  fs::path sdkDir;

  std::string romName = "hb";
  bool hasCustomName = false;
  bool doEncrypt = false;
  bool hasCustomKey = false;
  u32 customK0 = 0;
  u32 customK1 = 0;

  std::vector<PngSheetSpec> pngSpecs;
  std::vector<TilemapSpec> tilemapSpecs;
  std::vector<WavSpec> wavSpecs;
  std::vector<SeqSpec> seqSpecs;

  MraOptions mraOpts;
  PerfAuditOptions perfAudit;
};

PackerOptions parsePackerArgs(int argc, char **argv);
int runPacker(const PackerOptions &opts, const fs::path &argv0);

#endif // MODULE_PACKER_PACKER_CLI_H

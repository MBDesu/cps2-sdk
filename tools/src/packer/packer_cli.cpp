#include "packer/packer_cli.h"
#include "common/assets_header.h"
#include "common/binary_io.h"
#include "common/builtin_fonts.h"
#include "common/elf.h"
#include "common/perf_audit.h"
#include "common/scaffold.h"
#include "packer/homebrew_mra.h"
#include "packer/homebrew_rom.h"

#include <iostream>

PackerOptions parsePackerArgs(int argc, char **argv) {
  PackerOptions opts;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--prog" && i + 1 < argc) {
      opts.progPath = argv[++i];
    } else if (arg == "--elf" && i + 1 < argc) {
      opts.elfPath = argv[++i];
    } else if (arg == "--out-dir" && i + 1 < argc) {
      opts.outDir = argv[++i];
    } else if (arg == "--out-sym" && i + 1 < argc) {
      opts.outSymPath = argv[++i];
    } else if (arg == "--name" && i + 1 < argc) {
      opts.romName = argv[++i];
      opts.hasCustomName = true;
    } else if (arg == "--header" && i + 1 < argc) {
      opts.headerOut = argv[++i];
    } else if (arg == "--asm-header" && i + 1 < argc) {
      opts.asmHeaderOut = argv[++i];
    } else if (arg == "--encrypt") {
      opts.doEncrypt = true;
    } else if ((arg == "--png" || arg == "--sprite") && i + 3 < argc) {
      PngSheetSpec spec;
      spec.isSprite = (arg == "--sprite");
      spec.symbol = argv[++i];
      spec.pngPath = argv[++i];
      spec.tileSize = std::stoi(argv[++i]);
      opts.pngSpecs.push_back(std::move(spec));
    } else if (arg == "--sprite-block" && i + 4 < argc) {
      PngSheetSpec spec;
      spec.isSprite = true;
      spec.symbol = argv[++i];
      spec.pngPath = argv[++i];
      spec.tileSize = 16;
      spec.blockW = static_cast<uint32_t>(std::stoul(argv[++i]));
      spec.blockH = static_cast<uint32_t>(std::stoul(argv[++i]));
      opts.pngSpecs.push_back(std::move(spec));
    } else if (arg == "--tilemap" && i + 3 < argc) {
      TilemapSpec tm;
      tm.symbol = argv[++i];
      tm.mapPath = argv[++i];
      tm.tilesetSymbol = argv[++i];
      if (i + 1 < argc && argv[i + 1][0] != '-') {
        tm.palette = static_cast<uint8_t>(std::stoul(argv[++i]));
      }
      opts.tilemapSpecs.push_back(std::move(tm));
    } else if (arg == "--key-file" && i + 1 < argc) {
      opts.keyFilePath = argv[++i];
      opts.doEncrypt = true;
    } else if (arg == "--key" && i + 2 < argc) {
      opts.hasCustomKey = true;
      opts.customK0 = static_cast<u32>(std::stoul(argv[++i], nullptr, 16));
      opts.customK1 = static_cast<u32>(std::stoul(argv[++i], nullptr, 16));
      opts.doEncrypt = true;
    } else if (arg == "--z80" && i + 1 < argc) {
      opts.z80Path = argv[++i];
    } else if (arg == "--qsound" && i + 1 < argc) {
      opts.qsoundPath = argv[++i];
    } else if ((arg == "--sfx" || arg == "--bgm") && i + 2 < argc) {
      WavSpec ws;
      ws.isBgm = (arg == "--bgm");
      ws.symbol = argv[++i];
      ws.wavPath = argv[++i];
      opts.wavSpecs.push_back(std::move(ws));
    } else if (arg == "--bgm-loop-start" && i + 3 < argc) {
      WavSpec ws;
      ws.isBgm = true;
      ws.symbol = argv[++i];
      ws.wavPath = argv[++i];
      ws.hasLoopStart = true;
      ws.loopStartSec = std::stod(argv[++i]);
      opts.wavSpecs.push_back(std::move(ws));
    } else if (arg == "--seq" && i + 2 < argc) {
      SeqSpec sq;
      sq.symbol = argv[++i];
      sq.path = argv[++i];
      opts.seqSpecs.push_back(std::move(sq));
    } else if (arg == "--out-mra" && i + 1 < argc) {
      opts.mraOpts.outMraPath = argv[++i];
    } else if (arg == "--mra-name" && i + 1 < argc) {
      opts.mraOpts.displayName = argv[++i];
    } else if (arg == "--mra-setname" && i + 1 < argc) {
      opts.mraOpts.setName = argv[++i];
    } else if (arg == "--mra-zip" && i + 1 < argc) {
      opts.mraOpts.zipName = argv[++i];
    } else if (arg == "--mra-meta" && i + 1 < argc) {
      opts.mraOpts.metaJsonPath = argv[++i];
    } else if ((arg == "--init" || arg == "--init-homebrew") && i + 1 < argc) {
      opts.initProjectDir = argv[++i];
    } else if (arg == "--sdk-dir" && i + 1 < argc) {
      opts.sdkDir = argv[++i];
    } else if (arg == "--no-perf-audit") {
      opts.perfAudit.enabled = false;
    } else if (arg == "--perf-audit") {
      opts.perfAudit.enabled = true;
    } else if (arg == "--perf-report") {
      opts.perfAudit.enabled = true;
      opts.perfAudit.verboseReport = true;
    } else if (arg == "--perf-strict") {
      opts.perfAudit.enabled = true;
      opts.perfAudit.strict = true;
    } else if (arg == "--perf-max-ram-pct" && i + 1 < argc) {
      opts.perfAudit.maxRamPct =
          static_cast<uint32_t>(std::stoul(argv[++i], nullptr, 0));
    }
  }
  return opts;
}

int runPacker(const PackerOptions &opts, const fs::path &argv0) {
  if (!opts.initProjectDir.empty()) {
    ScaffoldOptions sopts;
    sopts.isPatch = false;
    sopts.targetDir = opts.initProjectDir;
    sopts.projectName = opts.hasCustomName ? opts.romName : "";
    sopts.sdkDir =
        opts.sdkDir.empty() ? resolveDefaultSdkDir(argv0) : opts.sdkDir;
    generateProjectScaffold(sopts);
    return 0;
  }

  const bool headerOnly =
      opts.progPath.empty() &&
      (!opts.headerOut.empty() || !opts.asmHeaderOut.empty());
  if ((!headerOnly && (opts.progPath.empty() || opts.outDir.empty()))) {
    std::cerr
        << "Usage:\n"
        << "  Pack homebrew ROM:\n"
        << "    cps2_packer --prog <game.bin> --out-dir <dir> [--elf "
           "<game.elf>]\n"
        << "                [--name <hb>] [--header <assets.h>] "
           "[--asm-header <assets.inc>] [--out-sym <hb.sym>]\n"
        << "                [--perf-report] [--perf-strict] "
           "[--no-perf-audit] [--perf-max-ram-pct <N>]\n"
        << "                [--out-mra <out.mra>] [--mra-name <name>] "
           "[--mra-setname <set>]\n"
        << "                [--mra-zip <archive.zip>] [--mra-meta <meta.json>]\n"
        << "                [--encrypt] [--key <K0> <K1>] [--key-file <path>]\n"
        << "                [--sprite <SYM> <file.png> <16>] [--png <SYM> "
           "<file.png> <8|16|32>]\n"
        << "                [--sprite-block <SYM> <file.png> <W_blocks> "
           "<H_blocks>]\n"
        << "                [--tilemap <SYM> <map.csv|map.tmj> <TILESET_SYM> "
           "[pal]]\n"
        << "                [--z80 <driver.bin>] [--qsound <samples.bin>]\n"
        << "                [--sfx <SYM> <file.wav>] [--bgm <SYM> "
           "<file.wav>]\n"
        << "                [--bgm-loop-start <SYM> <file.wav> <seconds>]\n"
        << "                [--seq <SYM> <file.mod|file.seq.json>]\n"
        << "  Generate C/C++ assets header only:\n"
        << "    cps2_packer --header <assets.h> [--sprite ...] [--png ...] "
           "[--sfx ...] [--bgm ...] [--seq ...]\n"
        << "  Scaffold project:\n"
        << "    cps2_packer --init <dir> [--name <hb>] [--sdk-dir <dir>]\n";
    return 1;
  }

  constexpr size_t kScrollGfxBase = 0x1000000;
  std::vector<uint8_t> decodedGfx;
  std::vector<PackedSheet> packedSheets;

  for (const auto &spec : opts.pngSpecs) {
    if (spec.isSprite) {
      packedSheets.push_back(importPngSheet(spec, decodedGfx, 0));
    }
  }

  if (decodedGfx.size() < kScrollGfxBase) {
    decodedGfx.resize(kScrollGfxBase, 0x0f);
  }
  const auto fontTiles = buildBuiltinFontRegion();
  decodedGfx.insert(decodedGfx.end(), fontTiles.begin(), fontTiles.end());

  for (const auto &spec : opts.pngSpecs) {
    if (!spec.isSprite) {
      packedSheets.push_back(importPngSheet(spec, decodedGfx, kScrollGfxBase));
    }
  }

  std::vector<PackedTilemap> packedTilemaps;
  packedTilemaps.reserve(opts.tilemapSpecs.size());
  for (const auto &tm : opts.tilemapSpecs) {
    packedTilemaps.push_back(importTilemap(tm, packedSheets));
  }

  if (headerOnly) {
    PackedAudioSet audio;
    if (!opts.wavSpecs.empty() || !opts.seqSpecs.empty() ||
        !opts.qsoundPath.empty()) {
      audio = packQSoundAudio(opts.wavSpecs, opts.qsoundPath, opts.seqSpecs);
    }
    if (!opts.headerOut.empty()) {
      if (opts.headerOut.has_parent_path()) {
        fs::create_directories(opts.headerOut.parent_path());
      }
      writeAssetsHeader(opts.headerOut, packedSheets, audio.headerEntries(),
                        std::nullopt, packedTilemaps, audio.seqHeaderEntries());
    }
    if (!opts.asmHeaderOut.empty()) {
      writeAssetsAsmHeader(opts.asmHeaderOut, packedSheets,
                           audio.headerEntries(), std::nullopt, packedTilemaps,
                           audio.seqHeaderEntries());
    }
    return 0;
  }

  fs::create_directories(opts.outDir);
  auto progBytes = readFile(opts.progPath);
  if (progBytes.size() & 1u) {
    progBytes.push_back(0x00);
  }

  HomebrewRomManifest manifest;

  HomebrewEncryptOptions encOpts;
  encOpts.enabled = opts.doEncrypt;
  encOpts.elfPath = opts.elfPath;
  encOpts.keyFilePath = opts.keyFilePath;
  encOpts.hasCustomKey = opts.hasCustomKey;
  encOpts.customK0 = opts.customK0;
  encOpts.customK1 = opts.customK1;
  encryptHomebrewProg(progBytes, encOpts, opts.outDir, opts.romName, &manifest);

  const auto audio =
      packQSoundAudio(opts.wavSpecs, opts.qsoundPath, opts.seqSpecs);

  if (!opts.headerOut.empty()) {
    writeAssetsHeader(opts.headerOut, packedSheets, audio.headerEntries(),
                      std::nullopt, packedTilemaps, audio.seqHeaderEntries());
  }
  if (!opts.asmHeaderOut.empty()) {
    writeAssetsAsmHeader(opts.asmHeaderOut, packedSheets, audio.headerEntries(),
                         std::nullopt, packedTilemaps,
                         audio.seqHeaderEntries());
  }

  writeZ80AndQSoundRoms(audio, opts.z80Path, opts.outDir, opts.romName,
                        &manifest);
  const size_t progSize = writeHomebrewProgRom(
      std::move(progBytes), opts.outDir, opts.romName, &manifest);
  writeInterleavedGfxRoms(decodedGfx, opts.outDir, opts.romName, &manifest);

  if (!opts.mraOpts.outMraPath.empty()) {
    MraOptions mraOpts = opts.mraOpts;
    if (!mraOpts.metaJsonPath.empty()) {
      loadMraMetaJson(mraOpts.metaJsonPath, mraOpts);
    }
    writeHomebrewMra(manifest, mraOpts);
  }

  std::cout << "Packed CPS2 ROM set '" << opts.romName << "' into "
            << opts.outDir << " (" << progSize << "B prog"
            << (opts.doEncrypt ? ", encrypted" : "");
  if (!opts.mraOpts.outMraPath.empty()) {
    std::cout << ", mra=" << opts.mraOpts.outMraPath;
  }
  std::cout << ")\n";

  if (!opts.elfPath.empty()) {
    const auto hbElf = loadPatchElf(opts.elfPath);
    if (!opts.outSymPath.empty()) {
      writeElfSymFile(opts.outSymPath, hbElf, "homebrew ELF");
    }
    if (opts.perfAudit.enabled) {
      PerfAuditOptions auditOpts = opts.perfAudit;
      auditOpts.isPatch = false;
      auditOpts.progUsedBytes = static_cast<uint32_t>(progSize);
      const auto audit = auditElfPerformance(hbElf, auditOpts);
      const std::string formatted = formatPerfAuditReport(audit, auditOpts);
      if (!formatted.empty()) {
        std::cerr << formatted;
      }
      if (audit.hasFatalError() ||
          (auditOpts.strict && audit.hasStrictFailure())) {
        return 1;
      }
    }
  }
  return 0;
}

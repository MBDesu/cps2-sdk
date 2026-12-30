#include "patcher/patcher_cli.h"
#include "common/assets_header.h"
#include "common/builtin_fonts.h"
#include "common/elf.h"
#include "common/scaffold.h"
#include "patcher/cave_scanner.h"
#include "patcher/patch_codegen.h"
#include "patcher/patch_injector.h"
#include "patcher/rom_set.h"

#include <cstdio>
#include <cstring>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace {

uint32_t packPatchGfxAssets(LoadedBaseSet &base, const PatcherOptions &opts) {
  auto decodedGfx = readInterleavedGfxFromLut(base);
  const auto gfxCaves = findAllGfxCaves(decodedGfx);
  if (gfxCaves.empty()) {
    throw std::runtime_error("No unused GFX cave found in " + base.setPrefix);
  }
  const auto &bestCave = gfxCaves.back();

  bool hasScrollTiles = false;
  for (const auto &spec : opts.pngSpecs) {
    if (!spec.isSprite) {
      hasScrollTiles = true;
      break;
    }
  }

  const uint32_t totalGfxBytes = static_cast<uint32_t>(decodedGfx.size() / 2u);
  const uint32_t scrollBankStartBytes =
      (totalGfxBytes > 0x1000000u)  ? 0x800000u
      : (totalGfxBytes > 0x400000u) ? 0x400000u
                                    : 0u;
  const uint32_t scrollBankEndBytes =
      std::min<uint32_t>(totalGfxBytes, scrollBankStartBytes + 0x800000u);
  const uint32_t scrollBankStartPx = scrollBankStartBytes * 2u;
  const uint32_t scrollBankEndPx = scrollBankEndBytes * 2u;

  uint32_t bestScrollStart = 0u;
  uint32_t bestScrollEnd = 0u;
  if (hasScrollTiles) {
    for (const auto &c : gfxCaves) {
      const uint32_t s = std::max(c.startPixel, scrollBankStartPx);
      const uint32_t e = std::min(c.endPixel, scrollBankEndPx);
      if (e > s && (e - s) > (bestScrollEnd - bestScrollStart)) {
        bestScrollStart = s;
        bestScrollEnd = e;
      }
    }
    if (bestScrollEnd <= bestScrollStart) {
      throw std::runtime_error(
          "No unused Scroll GFX cave found in hardware scroll bank for " +
          base.setPrefix);
    }
  }

  uint32_t gfxCursor = bestCave.startPixel;
  uint32_t scrollCursor = bestScrollStart;
  const bool shareScrollCave = hasScrollTiles &&
                               bestScrollStart >= bestCave.startPixel &&
                               bestScrollEnd <= bestCave.endPixel;
  std::vector<PackedSheet> packedSheets;
  for (const auto &spec : opts.pngSpecs) {
    if (!spec.isSprite) {
      continue;
    }
    std::vector<uint8_t> tmpSheetGfx;
    auto sheet = importPngSheet(spec, tmpSheetGfx, 0);
    const uint32_t stride = (spec.tileSize == 8)    ? 128u
                            : (spec.tileSize == 16) ? 256u
                                                    : 1024u;
    const uint32_t alignTiles =
        (spec.tileSize == 16 && sheet.tilesX == 16u) ? 16u : 1u;
    const uint32_t alignBytes = stride * alignTiles;
    gfxCursor = (gfxCursor + alignBytes - 1u) & ~(alignBytes - 1u);
    if (gfxCursor + tmpSheetGfx.size() > bestCave.endPixel) {
      throw std::runtime_error("Custom PNG sheets exceed GFX cave size");
    }
    std::memcpy(&decodedGfx[gfxCursor], tmpSheetGfx.data(), tmpSheetGfx.size());
    sheet.firstTile = gfxCursor / stride;
    packedSheets.push_back(sheet);
    gfxCursor += static_cast<uint32_t>(tmpSheetGfx.size());
  }

  std::optional<uint32_t> builtinFontFirstTile;
  if (opts.builtinFont) {
    const auto fontGfx = buildBuiltinSpriteFont16x16();
    gfxCursor = (gfxCursor + 255u) & ~255u;
    if (gfxCursor + fontGfx.size() > bestCave.endPixel) {
      throw std::runtime_error("Built-in font exceeds GFX cave size");
    }
    std::memcpy(&decodedGfx[gfxCursor], fontGfx.data(), fontGfx.size());
    builtinFontFirstTile = gfxCursor / 256u;
    gfxCursor += static_cast<uint32_t>(fontGfx.size());
  }

  if (shareScrollCave) {
    scrollCursor = std::max(scrollCursor, gfxCursor);
  }
  for (const auto &spec : opts.pngSpecs) {
    if (spec.isSprite) {
      continue;
    }
    std::vector<uint8_t> tmpSheetGfx;
    auto sheet = importPngSheet(spec, tmpSheetGfx, 0);
    const uint32_t stride = (spec.tileSize == 8)    ? 128u
                            : (spec.tileSize == 16) ? 256u
                                                    : 1024u;
    scrollCursor = (scrollCursor + stride - 1u) & ~(stride - 1u);
    if (scrollCursor + tmpSheetGfx.size() > bestScrollEnd) {
      throw std::runtime_error("Custom Scroll PNG sheets exceed GFX cave size");
    }
    std::memcpy(&decodedGfx[scrollCursor], tmpSheetGfx.data(),
                tmpSheetGfx.size());
    sheet.firstTile = (scrollCursor - scrollBankStartPx) / stride;
    packedSheets.push_back(sheet);
    scrollCursor += static_cast<uint32_t>(tmpSheetGfx.size());
  }

  const uint32_t spriteModifiedBytes = (gfxCursor - bestCave.startPixel) / 2u;
  const uint32_t scrollModifiedBytes =
      (hasScrollTiles && !shareScrollCave)
          ? (scrollCursor - bestScrollStart) / 2u
          : 0u;
  const uint32_t modifiedGfxBytes =
      spriteModifiedBytes + scrollModifiedBytes;

  if (!opts.headerOut.empty()) {
    writeAssetsHeader(opts.headerOut, packedSheets, {}, builtinFontFirstTile);
  }
  if (!opts.asmHeaderOut.empty()) {
    writeAssetsAsmHeader(opts.asmHeaderOut, packedSheets, {},
                         builtinFontFirstTile);
  }
  if (!opts.scanCaveOnly) {
    writePatchedGfxToLut(base, decodedGfx);
  }
  return modifiedGfxBytes;
}

} // namespace

PatcherOptions parsePatcherArgs(int argc, char **argv) {
  PatcherOptions opts;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--base-zip" && i + 1 < argc) {
      opts.baseZipPath = argv[++i];
    } else if (arg == "--parent-zip" && i + 1 < argc) {
      opts.parentZipPath = argv[++i];
    } else if (arg == "--out-zip" && i + 1 < argc) {
      opts.outZipPath = argv[++i];
    } else if (arg == "--out-ld" && i + 1 < argc) {
      opts.outLdPath = argv[++i];
    } else if (arg == "--out-info-header" && i + 1 < argc) {
      opts.outInfoHeaderPath = argv[++i];
    } else if (arg == "--out-info-asm" && i + 1 < argc) {
      opts.outInfoAsmPath = argv[++i];
    } else if (arg == "--out-sym" && i + 1 < argc) {
      opts.outSymPath = argv[++i];
    } else if (arg == "--header" && i + 1 < argc) {
      opts.headerOut = argv[++i];
    } else if (arg == "--asm-header" && i + 1 < argc) {
      opts.asmHeaderOut = argv[++i];
    } else if (arg == "--elf" && i + 1 < argc) {
      opts.elfPath = argv[++i];
    } else if (arg == "--key-file" && i + 1 < argc) {
      opts.keyFilePath = argv[++i];
    } else if (arg == "--game" && i + 1 < argc) {
      opts.gameOverride = argv[++i];
    } else if (arg == "--name" && i + 1 < argc) {
      opts.projectName = argv[++i];
      opts.hasCustomName = true;
    } else if (arg == "--scan-cave") {
      opts.scanCaveOnly = true;
    } else if (arg == "--scan-gfx") {
      opts.scanGfxOnly = true;
    } else if (arg == "--builtin-font") {
      opts.builtinFont = true;
    } else if (arg == "--ram-origin" && i + 1 < argc) {
      opts.ramOrigin = static_cast<uint32_t>(std::stoul(argv[++i], nullptr, 16));
      opts.hasRamOrigin = true;
    } else if (arg == "--ram-length" && i + 1 < argc) {
      opts.ramLength = static_cast<uint32_t>(std::stoul(argv[++i], nullptr, 16));
    } else if (arg == "--hook-stack-size" && i + 1 < argc) {
      opts.hookStackSize =
          static_cast<uint32_t>(std::stoul(argv[++i], nullptr, 16));
    } else if (arg == "--cave-origin" && i + 1 < argc) {
      opts.caveOrigin =
          static_cast<uint32_t>(std::stoul(argv[++i], nullptr, 16));
      opts.hasCaveOrigin = true;
    } else if (arg == "--cave-length" && i + 1 < argc) {
      opts.caveLength =
          static_cast<uint32_t>(std::stoul(argv[++i], nullptr, 16));
      opts.hasCaveLength = true;
    } else if ((arg == "--png" || arg == "--sprite") && i + 3 < argc) {
      PngSheetSpec spec;
      spec.isSprite = (arg == "--sprite");
      spec.symbol = argv[++i];
      spec.pngPath = argv[++i];
      spec.tileSize = std::stoi(argv[++i]);
      opts.pngSpecs.push_back(std::move(spec));
    } else if (arg == "--out-mra" && i + 1 < argc) {
      opts.mraOpts.outMraPath = argv[++i];
    } else if (arg == "--mra-name" && i + 1 < argc) {
      opts.mraOpts.displayName = argv[++i];
    } else if (arg == "--mra-setname" && i + 1 < argc) {
      opts.mraOpts.setName = argv[++i];
    } else if (arg == "--mra-meta" && i + 1 < argc) {
      opts.mraOpts.metaJsonPath = argv[++i];
    } else if ((arg == "--init" || arg == "--init-patch") && i + 1 < argc) {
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
    } else if (arg == "--perf-max-hook-bytes" && i + 1 < argc) {
      opts.perfAudit.maxHookBytes =
          static_cast<uint32_t>(std::stoul(argv[++i], nullptr, 0));
    } else if (arg == "--perf-max-ram-pct" && i + 1 < argc) {
      opts.perfAudit.maxRamPct =
          static_cast<uint32_t>(std::stoul(argv[++i], nullptr, 0));
    } else if (arg == "--perf-min-stack" && i + 1 < argc) {
      opts.perfAudit.minHookStackBytes =
          static_cast<uint32_t>(std::stoul(argv[++i], nullptr, 0));
    }
  }
  return opts;
}

int runPatcher(const PatcherOptions &opts, const fs::path &argv0) {
  if (!opts.initProjectDir.empty()) {
    ScaffoldOptions sopts;
    sopts.isPatch = true;
    sopts.targetDir = opts.initProjectDir;
    sopts.projectName = opts.hasCustomName ? opts.projectName : "";
    sopts.sdkDir =
        opts.sdkDir.empty() ? resolveDefaultSdkDir(argv0) : opts.sdkDir;
    sopts.baseZipPath = opts.baseZipPath;
    generateProjectScaffold(sopts);
    return 0;
  }

  if (opts.baseZipPath.empty()) {
    std::cerr
        << "Usage:\n"
        << "  Patch commercial ROM:\n"
        << "    cps2_patcher --base-zip <game.zip> --elf <mod.elf> --out-zip "
           "<out.zip>\n"
        << "                 [--out-mra <out.mra>] [--mra-meta <meta.json>] "
           "[--out-sym <mod.sym>]\n"
        << "                 [--ram-origin <hex>] [--ram-length <hex>] "
           "[--hook-stack-size <hex>]\n"
        << "                 [--cave-origin <hex>] [--cave-length <hex>]\n"
        << "                 [--sprite <SYM> <file.png> <16>] [--header "
           "<assets.h>] [--asm-header <assets.inc>] [--builtin-font]\n"
        << "                 [--key-file <path>] [--game <setname>] "
           "[--parent-zip <parent.zip>]\n"
        << "                 [--perf-report] [--perf-strict] "
           "[--no-perf-audit]\n"
        << "                 [--perf-max-hook-bytes <N>] [--perf-max-ram-pct "
           "<N>] [--perf-min-stack <N>]\n"
        << "  Scan caves / generate build files:\n"
        << "    cps2_patcher --base-zip <game.zip> --scan-cave [--out-ld "
           "<patch.ld>]\n"
        << "                 [--out-info-header <info.h>] [--header "
           "<assets.h>]\n"
        << "    cps2_patcher --base-zip <game.zip> --scan-gfx\n"
        << "  Scaffold project:\n"
        << "    cps2_patcher --init <dir> [--base-zip <game.zip>] [--name "
           "<mod>] [--sdk-dir <dir>]\n";
    return 1;
  }

  auto base = loadBaseZipSet(opts.baseZipPath, opts.keyFilePath,
                             opts.gameOverride, opts.parentZipPath);

  const auto origEncryptedProg = !opts.mraOpts.outMraPath.empty()
                                     ? base.encryptedProg
                                     : std::vector<uint8_t>{};
  const auto origGfxStream = !opts.mraOpts.outMraPath.empty()
                                 ? buildMraGfxStream(base)
                                 : std::vector<uint8_t>{};

  if (opts.hasCaveOrigin != opts.hasCaveLength) {
    throw std::runtime_error(
        "Both --cave-origin and --cave-length must be specified together");
  }
  const auto cave =
      opts.hasCaveOrigin
          ? validateCodeCave(base, opts.caveOrigin, opts.caveLength)
          : findTailCodeCave(base);
  const auto vblank = findVBlankHookSite(base);

  if (!opts.outInfoHeaderPath.empty()) {
    writePatchInfoHeader(opts.outInfoHeaderPath, base, cave, vblank);
  }
  if (!opts.outInfoAsmPath.empty()) {
    writePatchInfoAsmHeader(opts.outInfoAsmPath, base, cave, vblank);
  }

  if (!opts.outLdPath.empty()) {
    writePatchLinkerScript(opts.outLdPath, cave, opts.ramOrigin, opts.ramLength,
                           opts.hookStackSize, !opts.hasRamOrigin);
  }

  uint32_t modifiedGfxBytes = 0;
  if (!opts.pngSpecs.empty() || opts.builtinFont) {
    modifiedGfxBytes = packPatchGfxAssets(base, opts);
  }

  if (opts.scanCaveOnly) {
    const uint32_t encStart = base.keyFile.lowerLimit * 2u;
    const uint32_t encEnd = base.keyFile.upperLimit * 2u;
    const bool inEncrypted = (cave.start >= encStart && cave.end <= encEnd);
    std::cout << "Game: " << base.setPrefix << " (progSize=0x" << std::hex
              << base.game->progSize << ", gfxSize=0x" << base.game->gfxSize
              << ") | Cave: 0x" << cave.start << "..0x" << cave.end << " ("
              << std::dec << cave.size() << " bytes, "
              << (inEncrypted ? "encrypted" : "unencrypted") << ")\n";
    return 0;
  }

  if (opts.scanGfxOnly) {
    const auto decodedGfx = readInterleavedGfxFromLut(base);
    const auto gfxCaves = findAllGfxCaves(decodedGfx);
    std::cout << "Game: " << base.setPrefix << " | GFX size: 0x" << std::hex
              << base.game->gfxSize << std::dec << " bytes ("
              << (decodedGfx.size() / 256u) << " 16x16 tiles)\n";
    if (gfxCaves.empty()) {
      std::cout << "  No unused GFX caves (>= 4 tiles) found.\n";
    } else {
      for (const auto &c : gfxCaves) {
        std::cout << "  GFX Cave: 0x" << std::hex << (c.startPixel / 2u)
                  << "..0x" << (c.endPixel / 2u) << " (" << std::dec
                  << c.byteSize() << " bytes, " << c.tile16Count()
                  << " 16x16 tiles starting at tile 0x" << std::hex
                  << c.firstTile16() << std::dec << ")\n";
      }
    }
    return 0;
  }

  if (opts.elfPath.empty() ||
      (opts.outZipPath.empty() && opts.mraOpts.outMraPath.empty())) {
    throw std::runtime_error(
        "Patch mode requires --elf <mod.elf> and --out-zip <out.zip> and/or "
        "--out-mra <out.mra>");
  }

  const auto patchElf = loadPatchElf(opts.elfPath);
  const auto stats = applyElfPatchToBaseSet(base, cave, patchElf);
  if (!opts.outZipPath.empty()) {
    writePatchedZipSet(base, opts.outZipPath);
  }
  if (!opts.mraOpts.outMraPath.empty()) {
    if (patchElf.ramOriginAddr >= 0x660000u &&
        patchElf.ramOriginAddr < 0x670000u &&
        (patchElf.dataBytes + patchElf.bssBytes > 0u ||
         patchElf.hookStackBytes > 0u)) {
      std::cerr << "[mra warn] PATCH_RAM is in Extra RAM "
                   "(0x660000..0x66ffff), which MiSTer jtcps2 does not map. "
                   "Override --ram-origin / RAM_ORIGIN to unused Work RAM "
                   "(0xffxxxx) for MiSTer or real hardware.\n";
    }
    MraOptions mraOpts = opts.mraOpts;
    if (!mraOpts.metaJsonPath.empty()) {
      loadMraMetaJson(mraOpts.metaJsonPath, mraOpts);
    }
    const auto patchedGfxStream = buildMraGfxStream(base);
    writePatchedMra(base, origEncryptedProg, origGfxStream, patchedGfxStream,
                    mraOpts);
  }
  if (!opts.outSymPath.empty()) {
    writePatchSymFile(opts.outSymPath, patchElf, stats);
  }

  const double cavePct = (100.0 * static_cast<double>(stats.totalProgBytes())) /
                         static_cast<double>(cave.size());
  char pctBuf[32];
  std::snprintf(pctBuf, sizeof(pctBuf), "%.2f%%", cavePct);

  std::cout << "Patched '" << base.setPrefix << "' -> " << opts.outZipPath
            << " (" << patchElf.hooks.size() << " hooks | "
            << stats.totalProgBytes() << "B prog [" << stats.elfBytes
            << "B ELF + " << stats.trampolineBytes << "B trampolines, "
            << pctBuf << " of 0x" << std::hex << cave.start << "..0x"
            << cave.end << std::dec << "]";
  if (modifiedGfxBytes > 0) {
    std::cout << " | " << modifiedGfxBytes << "B GFX";
  }
  const uint32_t usedRam = patchElf.dataBytes + patchElf.bssBytes;
  if (patchElf.ramTotalBytes > 0u || usedRam > 0u) {
    std::cout << " | RAM: " << usedRam << "B";
    if (patchElf.ramTotalBytes > 0u) {
      const double ramPct = (100.0 * static_cast<double>(usedRam)) /
                            static_cast<double>(patchElf.ramTotalBytes);
      char ramPctBuf[32];
      std::snprintf(ramPctBuf, sizeof(ramPctBuf), "%.2f%%", ramPct);
      std::cout << "/" << patchElf.ramTotalBytes << "B (" << ramPctBuf
                << ", .data=" << patchElf.dataBytes
                << "B, .bss=" << patchElf.bssBytes << "B";
      if (patchElf.hookStackBytes > 0u) {
        std::cout << ", stack=" << patchElf.hookStackBytes << "B";
      }
      std::cout << ")";
    } else {
      std::cout << " (.data=" << patchElf.dataBytes
                << "B, .bss=" << patchElf.bssBytes << "B)";
    }
  }
  std::cout << ")\n";

  if (opts.perfAudit.enabled) {
    PerfAuditOptions auditOpts = opts.perfAudit;
    auditOpts.isPatch = true;
    auditOpts.caveTotalBytes = cave.size();
    auditOpts.progUsedBytes = stats.totalProgBytes();
    const auto audit = auditElfPerformance(patchElf, auditOpts);
    const std::string formatted = formatPerfAuditReport(audit, auditOpts);
    if (!formatted.empty()) {
      std::cerr << formatted;
    }
    if (audit.hasFatalError() ||
        (auditOpts.strict && audit.hasStrictFailure())) {
      return 1;
    }
  }
  return 0;
}

#include "patcher/patch_codegen.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unordered_map>
#include <vector>

void writePatchInfoHeader(const fs::path &outPath, const LoadedBaseSet &base,
                          const CodeCave &cave,
                          const std::optional<DiscoveredVBlank> &vblank) {
  std::ofstream hdr(outPath);
  if (!hdr.is_open()) {
    throw std::runtime_error("Failed to write patch info header: " +
                             outPath.string());
  }
  hdr << "#pragma once\n\n";
  hdr << "#define CPS2_PATCH_GAME_NAME \"" << base.setPrefix << "\"\n";
  hdr << "#define CPS2_PATCH_CAVE_START 0x" << std::hex << cave.start << "u\n";
  hdr << "#define CPS2_PATCH_CAVE_END 0x" << cave.end << "u\n";
  if (vblank) {
    hdr << "#define CPS2_AUTO_VBLANK_ADDR 0x" << vblank->hookAddr << "u\n";
  }
  hdr << std::dec;
}

void writePatchLinkerScript(const fs::path &outPath, const CodeCave &cave,
                            uint32_t ramOrigin, uint32_t ramLength,
                            uint32_t hookStackSize, bool warnDefaultRam) {
  if (warnDefaultRam) {
    std::cerr << "cps2_patcher warning: --ram-origin not specified; "
                 "PATCH_RAM defaults to 0x90c000 (GFX/VRAM), which many "
                 "games overwrite. Pass --ram-origin <0x660000|0xffxxxx>.\n";
  }

  std::ofstream ld(outPath);
  if (!ld.is_open()) {
    throw std::runtime_error("Failed to write linker script: " +
                             outPath.string());
  }

  ld << "OUTPUT_FORMAT(\"elf32-m68k\")\n"
     << "OUTPUT_ARCH(m68k)\n"
     << "MEMORY {\n"
     << "  PATCH_ROM (rx)  : ORIGIN = 0x" << std::hex << cave.start
     << ", LENGTH = 0x" << cave.size() << "\n"
     << "  PATCH_RAM (rwx) : ORIGIN = 0x" << ramOrigin << ", LENGTH = 0x"
     << ramLength << "\n"
     << "}\n"
     << "SECTIONS {\n"
     << "  .text : ALIGN(4) { *(.text .text.*) } > PATCH_ROM\n"
     << "  .rodata : ALIGN(4) { KEEP(*(.rodata.cps2_keep*)) *(.rodata .rodata.*) } > PATCH_ROM\n"
     << "  .cps2_hooks : ALIGN(4) { KEEP(*(.cps2_hooks)) } > PATCH_ROM\n"
     << "  .cps2_patches (INFO) : { KEEP(*(.cps2_patches)) }\n"
     << "  .cps2_data_patches (INFO) : { KEEP(*(.cps2_data_patches)) }\n"
     << "  .data : ALIGN(4) {\n"
     << "    _cps2_data_start = .;\n"
     << "    *(.data .data.*)\n"
     << "    . = ALIGN(4);\n"
     << "    _cps2_data_end = .;\n"
     << "  } > PATCH_RAM AT > PATCH_ROM\n"
     << "  _cps2_data_load = LOADADDR(.data);\n"
     << "  .bss (NOLOAD) : ALIGN(4) {\n"
     << "    _cps2_bss_start = .;\n"
     << "    *(.bss .bss.*)\n"
     << "    *(COMMON)\n"
     << "    . = ALIGN(4);\n"
     << "    _cps2_bss_end = .;\n"
     << "    _cps2_ram_end = ORIGIN(PATCH_RAM) + LENGTH(PATCH_RAM);\n"
     << "    _cps2_hook_stack_base = DEFINED(_cps2_use_private_stack) ? . : "
        "0;\n";
  if (hookStackSize > 0u) {
    const uint32_t alignedStack = (hookStackSize + 3u) & ~3u;
    ld << "    _cps2_hook_stack_bytes = DEFINED(_cps2_use_private_stack) ? 0x"
       << std::hex << alignedStack << " : 0;\n"
       << "    . += _cps2_hook_stack_bytes;\n"
       << "    _cps2_hook_stack_top = DEFINED(_cps2_use_private_stack) ? (. - "
          "4) : 0;\n"
       << "  } > PATCH_RAM\n"
       << "  ASSERT(!DEFINED(_cps2_use_private_stack) || "
          "(_cps2_hook_stack_top < _cps2_ram_end),\n"
       << "         \"Error: Patch RAM (.data + .bss + hook stack) "
          "exceeds PATCH_RAM length\")\n";
  } else {
    ld << "    _cps2_hook_stack_avail = (_cps2_ram_end > ABSOLUTE(.)) ? "
          "((_cps2_ram_end - ABSOLUTE(.)) & ~3) : 0;\n"
       << "    _cps2_hook_stack_bytes = DEFINED(_cps2_use_private_stack) ? "
          "_cps2_hook_stack_avail : 0;\n"
       << "    . += _cps2_hook_stack_bytes;\n"
       << "    _cps2_hook_stack_top = DEFINED(_cps2_use_private_stack) ? (. - "
          "4) : 0;\n"
       << "  } > PATCH_RAM\n"
       << "  ASSERT(!DEFINED(_cps2_use_private_stack) || "
          "((_cps2_hook_stack_top - _cps2_hook_stack_base + 4) >= 256),\n"
       << "         \"Error: Insufficient PATCH_RAM left for private hook "
          "stack (need >= 256 bytes after .data + .bss)\")\n";
  }
  ld << "  /DISCARD/ : { *(.comment) *(.note*) *(.cps2_patch_asm_discard*) }\n"
     << "}\n"
     << std::dec;
}

namespace {

std::string sanitizeSymField(std::string s) {
  for (char &ch : s) {
    if (ch == '|' || ch == '\r' || ch == '\n') {
      ch = '/';
    }
  }
  return s;
}

} // namespace

void writePatchSymFile(const fs::path &outPath, const LoadedPatchElf &patchElf,
                       const PatchStats &stats) {
  if (outPath.has_parent_path()) {
    fs::create_directories(outPath.parent_path());
  }
  std::ofstream sym(outPath);
  if (!sym.is_open()) {
    throw std::runtime_error("Failed to write symbol file: " +
                             outPath.string());
  }

  struct Row {
    uint32_t addr;
    std::string label;
    std::string comment;
    std::string kind;
  };
  std::unordered_map<uint32_t, std::string> fnNames;
  for (const auto &s : patchElf.symbols) {
    if (s.kind == "fn") {
      fnNames.emplace(s.addr, s.name);
    }
  }

  std::vector<Row> rows;
  rows.reserve(patchElf.symbols.size() + stats.trampolines.size() * 2u);

  for (const auto &s : patchElf.symbols) {
    char cbuf[64];
    std::snprintf(cbuf, sizeof(cbuf), "patch ELF (%uB)", s.size);
    rows.push_back({s.addr, sanitizeSymField(s.name), cbuf, s.kind});
  }

  for (const auto &t : stats.trampolines) {
    const auto it = fnNames.find(t.handlerAddr);
    char labelBuf[96];
    char commentBuf[96];
    if (it != fnNames.end()) {
      std::snprintf(labelBuf, sizeof(labelBuf), "tramp_%s_%06X",
                    it->second.c_str(), t.targetAddr);
      std::snprintf(commentBuf, sizeof(commentBuf), "Hook @ $%06X -> %s",
                    t.targetAddr, it->second.c_str());
    } else {
      std::snprintf(labelBuf, sizeof(labelBuf), "tramp_%06X", t.targetAddr);
      std::snprintf(commentBuf, sizeof(commentBuf), "Hook @ $%06X -> $%06X",
                    t.targetAddr, t.handlerAddr);
    }
    rows.push_back(
        {t.trampAddr, sanitizeSymField(labelBuf), sanitizeSymField(commentBuf), "fn"});
  }

  std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
    if (a.addr != b.addr)
      return a.addr < b.addr;
    return a.label < b.label;
  });
  rows.erase(std::unique(rows.begin(), rows.end(),
                         [](const Row &a, const Row &b) {
                           return a.addr == b.addr && a.label == b.label;
                         }),
             rows.end());

  sym << "# addr|label|comment|kind\n";
  for (const auto &r : rows) {
    char addrBuf[16];
    std::snprintf(addrBuf, sizeof(addrBuf), "%06X", r.addr);
    sym << addrBuf << "|" << r.label << "|" << r.comment << "|" << r.kind
        << "\n";
  }
}

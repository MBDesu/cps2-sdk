#include "common/elf.h"
#include "common/binary_io.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>

LoadedPatchElf loadPatchElf(const fs::path &elfPath) {
  const auto elf = readFile(elfPath);
  if (elf.size() < 52 || elf[0] != 0x7f || elf[1] != 'E' || elf[2] != 'L' ||
      elf[3] != 'F') {
    throw std::runtime_error("Invalid ELF file: " + elfPath.string());
  }

  const uint32_t e_shoff = readBE32(&elf[32]);
  const uint16_t e_shentsize = readBE16(&elf[46]);
  const uint16_t e_shnum = readBE16(&elf[48]);
  const uint16_t e_shstrndx = readBE16(&elf[50]);

  if (e_shoff == 0 || e_shnum == 0 || e_shstrndx >= e_shnum) {
    throw std::runtime_error("ELF missing section headers: " +
                             elfPath.string());
  }

  const size_t shstrOff = readBE32(
      &elf[e_shoff + static_cast<size_t>(e_shstrndx) * e_shentsize + 16]);

  LoadedPatchElf out;
  std::vector<bool> shIsExec(e_shnum, false);

  for (uint16_t i = 0; i < e_shnum; ++i) {
    const size_t off = e_shoff + static_cast<size_t>(i) * e_shentsize;
    const uint32_t sh_name = readBE32(&elf[off + 0]);
    const uint32_t sh_type = readBE32(&elf[off + 4]);
    const uint32_t sh_flags = readBE32(&elf[off + 8]);
    const uint32_t sh_offset = readBE32(&elf[off + 16]);
    const uint32_t sh_size = readBE32(&elf[off + 20]);
    if (sh_type == 1 && (sh_flags & 0x4u) != 0) {
      shIsExec[i] = true;
    }

    const char *name = reinterpret_cast<const char *>(&elf[shstrOff + sh_name]);
    if (std::strcmp(name, ".cps2_hooks") == 0) {
      if (sh_size % 12 != 0 || sh_offset + sh_size > elf.size()) {
        throw std::runtime_error("Corrupt .cps2_hooks section in ELF");
      }
      for (uint32_t p = 0; p < sh_size; p += 12) {
        out.hooks.push_back({
            readBE32(&elf[sh_offset + p + 0]),
            readBE32(&elf[sh_offset + p + 4]),
            readBE32(&elf[sh_offset + p + 8]),
        });
      }
    } else if (std::strcmp(name, ".cps2_patches") == 0 ||
               std::strcmp(name, ".cps2_data_patches") == 0) {
      const bool isCodePatch = (std::strcmp(name, ".cps2_patches") == 0);
      if (sh_offset + sh_size > elf.size()) {
        throw std::runtime_error(std::string("Corrupt ") + name +
                                 " section in ELF");
      }
      uint32_t p = 0;
      while (p < sh_size) {
        if (p + 8 > sh_size) {
          throw std::runtime_error(std::string("Truncated header in ") + name);
        }
        const uint32_t addr = readBE32(&elf[sh_offset + p + 0]);
        const uint32_t len = readBE32(&elf[sh_offset + p + 4]);
        p += 8;
        if (p + len > sh_size) {
          throw std::runtime_error(std::string("Truncated payload in ") + name);
        }
        ElfRawPatch rp;
        rp.targetAddr = addr;
        rp.isCode = isCodePatch;
        rp.bytes.assign(elf.begin() + sh_offset + p,
                        elf.begin() + sh_offset + p + len);
        out.rawPatches.push_back(std::move(rp));
        p += len;
      }
    }
  }

  uint32_t dataLoadAddr = 0;
  uint32_t dataStart = 0, dataEnd = 0;
  uint32_t bssStart = 0, bssEnd = 0;
  uint32_t ramEnd = 0;
  uint32_t hbSdata = 0, hbEdata = 0, hbSbss = 0, hbEbss = 0;

  for (uint16_t i = 0; i < e_shnum; ++i) {
    const size_t off = e_shoff + static_cast<size_t>(i) * e_shentsize;
    const uint32_t sh_type = readBE32(&elf[off + 4]);
    const uint32_t sh_offset = readBE32(&elf[off + 16]);
    const uint32_t sh_size = readBE32(&elf[off + 20]);
    const uint32_t sh_link = readBE32(&elf[off + 24]);
    const uint32_t sh_entsize = readBE32(&elf[off + 36]);

    if (sh_type == 2 && sh_entsize >= 16 && sh_link < e_shnum) {
      const size_t strOff = readBE32(
          &elf[e_shoff + static_cast<size_t>(sh_link) * e_shentsize + 16]);
      for (uint32_t p = 0; p + 16 <= sh_size; p += sh_entsize) {
        const uint32_t st_name = readBE32(&elf[sh_offset + p + 0]);
        const uint32_t st_value = readBE32(&elf[sh_offset + p + 4]);
        const uint32_t st_size = readBE32(&elf[sh_offset + p + 8]);
        const uint8_t st_info = elf[sh_offset + p + 12];
        const uint16_t st_shndx = readBE16(&elf[sh_offset + p + 14]);
        const uint8_t st_type = st_info & 0x0fu;
        const char *symName =
            reinterpret_cast<const char *>(&elf[strOff + st_name]);

        if (std::strcmp(symName, "_cps2_data_load") == 0 && st_value != 0) {
          dataLoadAddr = st_value;
        } else if (std::strcmp(symName, "_cps2_data_start") == 0) {
          dataStart = st_value;
        } else if (std::strcmp(symName, "_cps2_data_end") == 0) {
          dataEnd = st_value;
        } else if (std::strcmp(symName, "_cps2_bss_start") == 0) {
          bssStart = st_value;
        } else if (std::strcmp(symName, "_cps2_bss_end") == 0) {
          bssEnd = st_value;
        } else if (std::strcmp(symName, "_cps2_hook_stack_base") == 0 &&
                   st_value != 0) {
          out.hookStackBaseAddr = st_value;
        } else if (std::strcmp(symName, "_cps2_hook_stack_top") == 0 &&
                   st_value != 0) {
          out.hookStackTopAddr = st_value;
        } else if (std::strcmp(symName, "_cps2_patch_init_once") == 0 &&
                   st_value != 0) {
          out.initOnceAddr = st_value;
        } else if (std::strcmp(symName, "_cps2_patch_init_sentinel") == 0 &&
                   st_value != 0) {
          out.initSentinelAddr = st_value;
        } else if (std::strcmp(symName, "_cps2_ram_end") == 0 &&
                   st_value != 0) {
          ramEnd = st_value;
        } else if (std::strcmp(symName, "_sdata") == 0) {
          hbSdata = st_value;
        } else if (std::strcmp(symName, "_edata") == 0) {
          hbEdata = st_value;
        } else if (std::strcmp(symName, "_sbss") == 0) {
          hbSbss = st_value;
        } else if (std::strcmp(symName, "_ebss") == 0) {
          hbEbss = st_value;
        }

        const uint8_t st_bind = (st_info >> 4) & 0x0fu;
        if (st_name != 0 && symName[0] != '\0' && symName[0] != '.' &&
            symName[0] != '$' && st_shndx != 0 && st_shndx < 0xff00u) {
          if (st_type == 1u || st_type == 2u) {
            out.symbols.push_back(
                {st_value, st_size, symName, (st_type == 2u) ? "fn" : "data"});
          } else if (st_type == 0u && st_bind != 0u && st_shndx < e_shnum &&
                     shIsExec[st_shndx] &&
                     std::strcmp(symName, "_etext") != 0) {
            out.extraAuditSymbols.push_back({st_value, st_size, symName, "fn"});
          }
        }
      }
    }
  }
  if (dataEnd == 0 && dataStart == 0 && hbEdata >= hbSdata && hbSdata != 0) {
    dataStart = hbSdata;
    dataEnd = hbEdata;
  }
  if (bssEnd == 0 && bssStart == 0 && hbEbss >= hbSbss && hbSbss != 0) {
    bssStart = hbSbss;
    bssEnd = hbEbss;
  }
  out.needsInitOnce = (dataEnd > dataStart) || (bssEnd > bssStart);
  out.dataStartAddr = (dataEnd > dataStart) ? dataStart : 0u;
  out.dataEndAddr = (dataEnd > dataStart) ? dataEnd : 0u;
  out.dataBytes = (dataEnd > dataStart) ? (dataEnd - dataStart) : 0u;
  out.bssBytes = (bssEnd > bssStart) ? (bssEnd - bssStart) : 0u;
  if (out.hookStackTopAddr > out.hookStackBaseAddr) {
    out.hookStackBytes = out.hookStackTopAddr - out.hookStackBaseAddr + 4u;
  }
  const uint32_t ramBase =
      (dataStart != 0u) ? dataStart
                        : ((bssStart != 0u) ? bssStart : out.hookStackBaseAddr);
  out.ramOriginAddr = ramBase;
  if (ramEnd > ramBase && ramBase != 0u) {
    out.ramTotalBytes = ramEnd - ramBase;
  } else if (hbSdata != 0u || hbSbss != 0u) {
    out.ramTotalBytes = 65536u;
  }

  for (uint16_t i = 0; i < e_shnum; ++i) {
    const size_t off = e_shoff + static_cast<size_t>(i) * e_shentsize;
    const uint32_t sh_name = readBE32(&elf[off + 0]);
    const uint32_t sh_type = readBE32(&elf[off + 4]);
    const uint32_t sh_flags = readBE32(&elf[off + 8]);
    const uint32_t sh_addr = readBE32(&elf[off + 12]);
    const uint32_t sh_offset = readBE32(&elf[off + 16]);
    const uint32_t sh_size = readBE32(&elf[off + 20]);

    const char *name = reinterpret_cast<const char *>(&elf[shstrOff + sh_name]);
    if (std::strcmp(name, ".cps2_hooks") == 0 ||
        std::strcmp(name, ".cps2_patches") == 0 ||
        std::strcmp(name, ".cps2_data_patches") == 0) {
      continue;
    }

    if (sh_type == 1 && (sh_flags & 0x2u) != 0 && sh_size > 0) {
      if (sh_offset + sh_size > elf.size()) {
        throw std::runtime_error("Truncated ELF section: " + std::string(name));
      }
      LoadedPatchElf::Segment seg;
      seg.vaddr = (std::strcmp(name, ".data") == 0 && dataLoadAddr != 0)
                      ? dataLoadAddr
                      : sh_addr;
      seg.isCode = (sh_flags & 0x4u) != 0;
      seg.bytes.assign(elf.begin() + sh_offset,
                       elf.begin() + sh_offset + sh_size);
      out.loadSegments.push_back(std::move(seg));
    }
  }

  return out;
}

std::vector<uint8_t> buildElfCodeMask(const fs::path &elfPath,
                                      size_t romByteSize) {
  const auto elf = readFile(elfPath);
  if (elf.size() < 52 || elf[0] != 0x7f || elf[1] != 'E' || elf[2] != 'L' ||
      elf[3] != 'F') {
    throw std::runtime_error("Invalid ELF file: " + elfPath.string());
  }

  const uint32_t e_shoff = readBE32(&elf[32]);
  const uint16_t e_shentsize = readBE16(&elf[46]);
  const uint16_t e_shnum = readBE16(&elf[48]);

  const size_t wordCount = (romByteSize + 1) / 2;
  std::vector<uint8_t> isCode(wordCount, 0);

  for (size_t w = 0; w < std::min<size_t>(4, wordCount); ++w) {
    isCode[w] = 1;
  }

  if (e_shoff == 0 || e_shentsize < 40 ||
      static_cast<size_t>(e_shoff) +
              static_cast<size_t>(e_shnum) * e_shentsize >
          elf.size()) {
    return isCode;
  }

  for (uint16_t i = 0; i < e_shnum; ++i) {
    const size_t off = e_shoff + static_cast<size_t>(i) * e_shentsize;
    const uint32_t sh_type = readBE32(&elf[off + 4]);
    const uint32_t sh_flags = readBE32(&elf[off + 8]);
    const uint32_t sh_addr = readBE32(&elf[off + 12]);
    const uint32_t sh_size = readBE32(&elf[off + 20]);
    if ((sh_flags & 0x4u) != 0 && sh_type == 1) {
      const uint32_t start = std::max<uint32_t>(sh_addr, 0x400);
      const uint32_t end = std::min<uint32_t>(
          sh_addr + sh_size, static_cast<uint32_t>(romByteSize));
      for (uint32_t a = start; a + 1 < end && (a / 2) < wordCount; a += 2) {
        isCode[a / 2] = 1;
      }
    }
  }

  return isCode;
}

void writeElfSymFile(const fs::path &outPath, const LoadedPatchElf &elf,
                     const std::string &originTag) {
  if (outPath.has_parent_path()) {
    fs::create_directories(outPath.parent_path());
  }
  std::ofstream sym(outPath);
  if (!sym.is_open()) {
    throw std::runtime_error("Failed to write symbol file: " +
                             outPath.string());
  }

  auto sanitize = [](std::string s) {
    for (char &ch : s) {
      if (ch == '|' || ch == '\r' || ch == '\n') {
        ch = '/';
      }
    }
    return s;
  };

  struct Row {
    uint32_t addr;
    std::string label;
    std::string comment;
    std::string kind;
  };
  std::vector<Row> rows;
  rows.reserve(elf.symbols.size());
  for (const auto &s : elf.symbols) {
    char cbuf[96];
    std::snprintf(cbuf, sizeof(cbuf), "%s (%uB)", originTag.c_str(), s.size);
    rows.push_back({s.addr, sanitize(s.name), sanitize(cbuf), s.kind});
  }

  std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
    if (a.addr != b.addr) {
      return a.addr < b.addr;
    }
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

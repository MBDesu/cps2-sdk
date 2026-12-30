#include "common/perf_audit.h"
#include "common/binary_io.h"
#include "patcher/m68k_decoder.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
#include <queue>
#include <span>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace {

struct SoftMathDesc {
  const char *name;
  const char *category;
  const char *recommendation;
  bool isFloat;
  bool isInternalAlias;
};

constexpr const char *kRecDivMod32 =
    "use cps2::math::div_const<D>, udivmod16/sdivmod16, cps2::fmt, or "
    "power-of-two shifts";
constexpr const char *kRecMul32 =
    "use 16x16 multiplies (int16_t/uint16_t -> int32_t/uint32_t) or shifts";
constexpr const char *kRecInt64 =
    "avoid 64-bit integer math on 68000; narrow to 16-bit or 32-bit";
constexpr const char *kRecFloat =
    "replace float/double with cps2::fx16 or cps2::fx32 fixed-point";

constexpr SoftMathDesc kSoftMathTable[] = {
    {"__udivsi3", "32-bit div/mod", kRecDivMod32, false, false},
    {"__divsi3", "32-bit div/mod", kRecDivMod32, false, false},
    {"__umodsi3", "32-bit div/mod", kRecDivMod32, false, false},
    {"__modsi3", "32-bit div/mod", kRecDivMod32, false, false},
    {"__udivsi3_internal", "32-bit div/mod", kRecDivMod32, false, true},
    {"__mulsi3", "32-bit mul", kRecMul32, false, false},
    {"__udivdi3", "64-bit int", kRecInt64, false, false},
    {"__divdi3", "64-bit int", kRecInt64, false, false},
    {"__umoddi3", "64-bit int", kRecInt64, false, false},
    {"__moddi3", "64-bit int", kRecInt64, false, false},
    {"__muldi3", "64-bit int", kRecInt64, false, false},
    {"__ashldi3", "64-bit int", kRecInt64, false, false},
    {"__ashrdi3", "64-bit int", kRecInt64, false, false},
    {"__lshrdi3", "64-bit int", kRecInt64, false, false},
    {"__addsf3", "software float", kRecFloat, true, false},
    {"__subsf3", "software float", kRecFloat, true, false},
    {"__mulsf3", "software float", kRecFloat, true, false},
    {"__divsf3", "software float", kRecFloat, true, false},
    {"__adddf3", "software float", kRecFloat, true, false},
    {"__subdf3", "software float", kRecFloat, true, false},
    {"__muldf3", "software float", kRecFloat, true, false},
    {"__divdf3", "software float", kRecFloat, true, false},
    {"__floatsisf", "software float", kRecFloat, true, false},
    {"__floatsidf", "software float", kRecFloat, true, false},
    {"__floatunsisf", "software float", kRecFloat, true, false},
    {"__floatunsidf", "software float", kRecFloat, true, false},
    {"__fixsfsi", "software float", kRecFloat, true, false},
    {"__fixdfsi", "software float", kRecFloat, true, false},
    {"__fixunssfsi", "software float", kRecFloat, true, false},
    {"__fixunsdfsi", "software float", kRecFloat, true, false},
    {"__extendsfdf2", "software float", kRecFloat, true, false},
    {"__truncdfsf2", "software float", kRecFloat, true, false},
    {"__cmpsf2", "software float", kRecFloat, true, false},
    {"__cmpdf2", "software float", kRecFloat, true, false},
    {"__eqsf2", "software float", kRecFloat, true, false},
    {"__nesf2", "software float", kRecFloat, true, false},
    {"__ltsf2", "software float", kRecFloat, true, false},
    {"__lesf2", "software float", kRecFloat, true, false},
    {"__gtsf2", "software float", kRecFloat, true, false},
    {"__gesf2", "software float", kRecFloat, true, false},
    {"__unordsf2", "software float", kRecFloat, true, false},
    {"__unorddf2", "software float", kRecFloat, true, false},
};

const SoftMathDesc *classifySoftMath(const std::string &name) {
  for (const auto &entry : kSoftMathTable) {
    if (name == entry.name) {
      return &entry;
    }
  }
  return nullptr;
}

const LoadedPatchElf::Segment *findCodeSegment(const LoadedPatchElf &elf,
                                               uint32_t addr, uint32_t size) {
  for (const auto &seg : elf.loadSegments) {
    if (!seg.isCode || seg.bytes.empty()) {
      continue;
    }
    const uint64_t end = uint64_t(seg.vaddr) + seg.bytes.size();
    if (addr >= seg.vaddr && uint64_t(addr) + size <= end) {
      return &seg;
    }
  }
  return nullptr;
}

bool isVBlankSymbolName(const std::string &name) {
  return name == "_vblank_handler" || name == "_raster_handler" ||
         name == "_ZN4cps29on_vblankEv" || name == "on_vblank" ||
         name.find("vblank") != std::string::npos ||
         name.find("VBlank") != std::string::npos;
}

bool isMainOrStartName(const std::string &name) {
  return name == "main" || name == "_start";
}

std::string joinNames(const std::vector<std::string> &names,
                      size_t limit = 3u) {
  if (names.empty()) {
    return "";
  }
  std::string out;
  const size_t n = std::min(limit, names.size());
  for (size_t i = 0; i < n; ++i) {
    if (i > 0u) {
      out += ", ";
    }
    out += names[i];
  }
  if (names.size() > limit) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), " (+%zu more)", names.size() - limit);
    out += buf;
  }
  return out;
}

std::string formatBytes(uint32_t bytes) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%uB", bytes);
  return buf;
}

} // namespace

PerfAuditReport auditElfPerformance(const LoadedPatchElf &elf,
                                    const PerfAuditOptions &opts) {
  PerfAuditReport report;
  if (!opts.enabled) {
    return report;
  }

  for (const auto &seg : elf.loadSegments) {
    if (seg.isCode) {
      report.totalCodeBytes += static_cast<uint32_t>(seg.bytes.size());
    }
  }

  report.usedRamBytes = elf.dataBytes + elf.bssBytes;
  report.ramTotalBytes = elf.ramTotalBytes;
  if (report.ramTotalBytes > 0u) {
    report.ramPct = (100.0 * static_cast<double>(report.usedRamBytes)) /
                    static_cast<double>(report.ramTotalBytes);
  }
  if (opts.caveTotalBytes > 0u && opts.progUsedBytes > 0u) {
    report.cavePct = (100.0 * static_cast<double>(opts.progUsedBytes)) /
                     static_cast<double>(opts.caveTotalBytes);
  }
  report.hookStackBytes = elf.hookStackBytes;

  // Gather all code symbols (deduplicated by address for call/frame analysis).
  struct RawCodeSym {
    uint32_t addr;
    uint32_t size;
    std::string name;
    bool fromExtra;
  };
  std::vector<RawCodeSym> allCode;
  std::vector<const ElfSymbol *> dataSyms;

  for (const auto &s : elf.symbols) {
    if (s.kind == "fn") {
      allCode.push_back({s.addr, s.size, s.name, false});
    } else if (s.kind == "data" && s.size > 0u) {
      dataSyms.push_back(&s);
    }
  }
  for (const auto &s : elf.extraAuditSymbols) {
    allCode.push_back({s.addr, s.size, s.name, true});
  }

  std::sort(dataSyms.begin(), dataSyms.end(),
            [](const ElfSymbol *a, const ElfSymbol *b) {
              return a->size > b->size;
            });

  // Index soft-math symbols deduplicated by address (preferring non-internal).
  struct SoftMathEntry {
    uint32_t addr = 0;
    const SoftMathDesc *desc = nullptr;
    std::unordered_set<std::string> callers;
    bool reachableFromHook = false;
  };
  std::unordered_map<uint32_t, SoftMathEntry> softMathByAddr;
  for (const auto &cs : allCode) {
    const SoftMathDesc *desc = classifySoftMath(cs.name);
    if (!desc) {
      continue;
    }
    auto it = softMathByAddr.find(cs.addr);
    if (it == softMathByAddr.end()) {
      softMathByAddr.emplace(cs.addr, SoftMathEntry{cs.addr, desc, {}, false});
    } else if (it->second.desc->isInternalAlias && !desc->isInternalAlias) {
      it->second.desc = desc;
    }
  }

  // Build unique function table indexed by entry address for call-graph/stack.
  std::unordered_set<uint32_t> hookEntries;
  for (const auto &h : elf.hooks) {
    hookEntries.insert(h.handlerAddr);
  }

  std::unordered_map<uint32_t, size_t> funcIndexByAddr;
  for (const auto &cs : allCode) {
    auto it = funcIndexByAddr.find(cs.addr);
    if (it == funcIndexByAddr.end()) {
      FuncAuditEntry f;
      f.addr = cs.addr;
      f.size = cs.size;
      f.name = cs.name;
      f.frameBytes = 4u; // return address from JSR/BSR
      f.isHookEntry = hookEntries.contains(cs.addr);
      f.isVBlankEntry = isVBlankSymbolName(cs.name);
      funcIndexByAddr.emplace(cs.addr, report.functions.size());
      report.functions.push_back(std::move(f));
    } else {
      auto &existing = report.functions[it->second];
      if (cs.size > existing.size) {
        existing.size = cs.size;
      }
      if (!cs.fromExtra &&
          (existing.name.starts_with("_") || cs.name.size() < existing.name.size())) {
        existing.name = cs.name;
      }
      existing.isHookEntry = existing.isHookEntry || hookEntries.contains(cs.addr);
      existing.isVBlankEntry =
          existing.isVBlankEntry || isVBlankSymbolName(cs.name);
    }
  }

  // Adjacency list between function indices in report.functions
  std::vector<std::vector<size_t>> callGraph(report.functions.size());
  std::vector<bool> hasDivInLoop(report.functions.size(), false);

  for (size_t idx = 0; idx < report.functions.size(); ++idx) {
    auto &fn = report.functions[idx];
    if (fn.size == 0u) {
      continue;
    }
    const LoadedPatchElf::Segment *seg = findCodeSegment(elf, fn.addr, fn.size);
    if (!seg) {
      continue;
    }

    uint32_t localAlloc = 0u;
    uint32_t movemAlloc = 0u;
    std::unordered_set<size_t> callees;
    std::vector<uint32_t> divPcs;
    std::vector<std::pair<uint32_t, uint32_t>> backLoops;
    const std::span<const uint8_t> segSpan(seg->bytes);
    const uint32_t baseOff = fn.addr - seg->vaddr;

    for (uint32_t pos = 0; pos + 2 <= fn.size;) {
      const uint32_t pc = fn.addr + pos;
      const uint32_t segOff = baseOff + pos;
      const DecodedM68kInst inst = inspectM68kInstruction(segSpan, segOff);
      const uint32_t step = (inst.byteLen >= 2) ? inst.byteLen : 2u;
      const uint16_t op = readBE16(&seg->bytes[segOff]);

      if (inst.hasOddWordAccess) {
        report.oddWordAccesses.push_back(
            {pc, inst.oddAccessAddr, op, fn.name});
      }

      auto recordTarget = [&](uint32_t target) {
        if (auto smIt = softMathByAddr.find(target);
            smIt != softMathByAddr.end()) {
          smIt->second.callers.insert(fn.name);
        }
        if (auto fIt = funcIndexByAddr.find(target);
            fIt != funcIndexByAddr.end() && fIt->second != idx) {
          callees.insert(fIt->second);
        }
      };

      // Direct calls / tail-calls
      if ((op == 0x4eb9u || op == 0x4ef9u) && pos + 6 <= fn.size) {
        recordTarget(readBE32(&seg->bytes[segOff + 2u]));
      } else if ((op == 0x4ebau || op == 0x6100u) && pos + 4 <= fn.size) {
        const int16_t disp = static_cast<int16_t>(readBE16(&seg->bytes[segOff + 2u]));
        const uint32_t target =
            static_cast<uint32_t>(static_cast<int32_t>(pc + 2u) + disp);
        recordTarget(target);
      } else if ((op & 0xff00u) == 0x6100u && (op & 0x00ffu) != 0x00u &&
                 (op & 0x00ffu) != 0xffu) {
        const int8_t disp = static_cast<int8_t>(op & 0x00ffu);
        const uint32_t target =
            static_cast<uint32_t>(static_cast<int32_t>(pc + 2u) + disp);
        recordTarget(target);
      }

      // Stack allocations: LEA d16(SP),SP / LINK A6,#d16 / ADDA/SUBA/SUBQ / MOVEM.L -(SP)
      if (op == 0x4fefu && pos + 4 <= fn.size) {
        const int16_t disp = static_cast<int16_t>(readBE16(&seg->bytes[segOff + 2u]));
        if (disp < 0) {
          localAlloc = std::max<uint32_t>(localAlloc, static_cast<uint32_t>(-disp));
        }
      } else if (op == 0x4e56u && pos + 4 <= fn.size) {
        const int16_t disp = static_cast<int16_t>(readBE16(&seg->bytes[segOff + 2u]));
        const uint32_t sz =
            4u + ((disp < 0) ? static_cast<uint32_t>(-disp) : 0u);
        localAlloc = std::max<uint32_t>(localAlloc, sz);
      } else if (op == 0xdefcu && pos + 4 <= fn.size) {
        const int16_t imm = static_cast<int16_t>(readBE16(&seg->bytes[segOff + 2u]));
        if (imm < 0) {
          localAlloc = std::max<uint32_t>(localAlloc, static_cast<uint32_t>(-imm));
        }
      } else if (op == 0x9efcu && pos + 4 <= fn.size) {
        const uint16_t imm = readBE16(&seg->bytes[segOff + 2u]);
        localAlloc = std::max<uint32_t>(localAlloc, imm);
      } else if (op == 0xdffcu && pos + 6 <= fn.size) {
        const int32_t imm = static_cast<int32_t>(readBE32(&seg->bytes[segOff + 2u]));
        if (imm < 0 && imm > -0x10000) {
          localAlloc = std::max<uint32_t>(localAlloc, static_cast<uint32_t>(-imm));
        }
      } else if (op == 0x9ffcu && pos + 6 <= fn.size) {
        const uint32_t imm = readBE32(&seg->bytes[segOff + 2u]);
        if (imm < 0x10000u) {
          localAlloc = std::max<uint32_t>(localAlloc, imm);
        }
      } else if ((op & 0xf1ffu) == 0x518fu) {
        const uint32_t q = (op >> 9) & 7u;
        localAlloc = std::max<uint32_t>(localAlloc, (q == 0u) ? 8u : q);
      } else if (op == 0x48e7u && pos + 4 <= fn.size) {
        const uint16_t mask = readBE16(&seg->bytes[segOff + 2u]);
        const uint32_t spill = 4u * static_cast<uint32_t>(std::popcount(mask));
        movemAlloc = std::max<uint32_t>(movemAlloc, spill);
      }

      // MULU/MULS/DIVU/DIVS
      if ((op & 0xf0c0u) == 0xc0c0u || (op & 0xf0c0u) == 0x80c0u) {
        ++fn.mulDivCount;
        if ((op & 0xf0c0u) == 0x80c0u) {
          divPcs.push_back(pc);
        }
      }

      // Backward branches (BRA/Bcc/DBcc) inside function body -> loop bounds
      if ((op & 0xf000u) == 0x6000u && (op & 0xff00u) != 0x6100u) {
        const uint8_t disp8 = static_cast<uint8_t>(op & 0x00ffu);
        int32_t disp = 0;
        bool validBranch = false;
        if (disp8 == 0x00u && pos + 4 <= fn.size) {
          disp = static_cast<int16_t>(readBE16(&seg->bytes[segOff + 2u]));
          validBranch = true;
        } else if (disp8 != 0xffu && disp8 != 0x00u) {
          disp = static_cast<int8_t>(disp8);
          validBranch = true;
        }
        if (validBranch) {
          const uint32_t target =
              static_cast<uint32_t>(static_cast<int32_t>(pc + 2u) + disp);
          if (target >= fn.addr && target <= pc) {
            backLoops.emplace_back(target, pc);
          }
        }
      } else if ((op & 0xf0f8u) == 0x50c8u && pos + 4 <= fn.size) {
        const int16_t disp =
            static_cast<int16_t>(readBE16(&seg->bytes[segOff + 2u]));
        const uint32_t target =
            static_cast<uint32_t>(static_cast<int32_t>(pc + 2u) + disp);
        if (target >= fn.addr && target <= pc) {
          backLoops.emplace_back(target, pc);
        }
      }

      pos += (step <= fn.size - pos) ? step : (fn.size - pos);
    }

    if (!divPcs.empty() && !backLoops.empty()) {
      for (uint32_t dpc : divPcs) {
        for (const auto &[lo, hi] : backLoops) {
          if (dpc >= lo && dpc <= hi) {
            hasDivInLoop[idx] = true;
            break;
          }
        }
        if (hasDivInLoop[idx]) {
          break;
        }
      }
    }

    fn.frameBytes = 4u + localAlloc + movemAlloc;
    callGraph[idx].assign(callees.begin(), callees.end());
  }

  // Determine root functions for reachability and stack-depth estimation.
  std::vector<size_t> roots;
  for (size_t idx = 0; idx < report.functions.size(); ++idx) {
    const auto &fn = report.functions[idx];
    if (fn.isHookEntry || fn.isVBlankEntry ||
        (!opts.isPatch && isMainOrStartName(fn.name))) {
      roots.push_back(idx);
    }
  }

  // BFS reachability from roots
  std::vector<bool> reachableFromRoot(report.functions.size(), false);
  if (!roots.empty()) {
    std::queue<size_t> q;
    for (size_t r : roots) {
      reachableFromRoot[r] = true;
      q.push(r);
    }
    while (!q.empty()) {
      const size_t u = q.front();
      q.pop();
      const uint32_t uAddr = report.functions[u].addr;
      if (auto smIt = softMathByAddr.find(uAddr); smIt != softMathByAddr.end()) {
        smIt->second.reachableFromHook = true;
      }
      for (size_t v : callGraph[u]) {
        if (!reachableFromRoot[v]) {
          reachableFromRoot[v] = true;
          q.push(v);
        }
      }
    }
  }

  // DFS max static stack depth with cycle guard and memoization
  std::vector<uint32_t> memoStack(report.functions.size(), 0u);
  std::vector<uint8_t> dfsState(report.functions.size(), 0u); // 0=unvis,1=active,2=done
  auto computeStack = [&](auto &self, size_t u) -> uint32_t {
    if (dfsState[u] == 2u) {
      return memoStack[u];
    }
    if (dfsState[u] == 1u) {
      return report.functions[u].frameBytes; // cycle break
    }
    dfsState[u] = 1u;
    uint32_t maxChild = 0u;
    for (size_t v : callGraph[u]) {
      maxChild = std::max(maxChild, self(self, v));
    }
    dfsState[u] = 2u;
    memoStack[u] = report.functions[u].frameBytes + maxChild;
    return memoStack[u];
  };

  for (size_t idx = 0; idx < report.functions.size(); ++idx) {
    report.functions[idx].maxCallChainStack = computeStack(computeStack, idx);
  }
  const auto &depthRoots = !roots.empty() ? roots : std::vector<size_t>{};
  for (size_t r : depthRoots) {
    const auto &fn = report.functions[r];
    // For PrivateStack hooks, trampoline saves 60B (MOVEM.L D0-D7/A0-A6 + CCR)
    // onto the private stack before JSR into the C++ hook handler.
    const uint32_t entryOverhead = fn.isHookEntry ? 64u : 0u;
    const uint32_t depth = fn.maxCallChainStack + entryOverhead;
    if (depth > report.maxEstimatedStackBytes) {
      report.maxEstimatedStackBytes = depth;
      report.deepestStackRoot = fn.name;
    }
  }
  if (report.maxEstimatedStackBytes == 0u) {
    for (const auto &fn : report.functions) {
      if (fn.maxCallChainStack > report.maxEstimatedStackBytes) {
        report.maxEstimatedStackBytes = fn.maxCallChainStack;
        report.deepestStackRoot = fn.name;
      }
    }
  }

  // Finalize sorted SoftMathFinding list
  for (const auto &[addr, entry] : softMathByAddr) {
    SoftMathFinding f;
    f.helperName = entry.desc->name;
    f.category = entry.desc->category;
    f.recommendation = entry.desc->recommendation;
    f.isFloat = entry.desc->isFloat;
    f.reachableFromHook = entry.reachableFromHook;
    f.callers.assign(entry.callers.begin(), entry.callers.end());
    std::sort(f.callers.begin(), f.callers.end());
    report.softMath.push_back(std::move(f));
  }
  std::sort(report.softMath.begin(), report.softMath.end(),
            [](const SoftMathFinding &a, const SoftMathFinding &b) {
              if (a.isFloat != b.isFloat) {
                return a.isFloat > b.isFloat;
              }
              return a.helperName < b.helperName;
            });

  // Check oversized hook handlers BEFORE sorting functions by size
  std::vector<const FuncAuditEntry *> oversizedHooks;
  for (const auto &fn : report.functions) {
    if (fn.isHookEntry && opts.maxHookBytes > 0u && fn.size > opts.maxHookBytes) {
      oversizedHooks.push_back(&fn);
    }
  }

  // Evaluate tiered pressure signals
  const bool ramPressure =
      report.ramTotalBytes > 0u &&
      report.ramPct >= static_cast<double>(opts.maxRamPct);
  const bool stackLow =
      opts.isPatch && report.hookStackBytes > 0u &&
      report.hookStackBytes < opts.minHookStackBytes;
  const bool stackTight =
      opts.isPatch && report.hookStackBytes > 0u &&
      (report.maxEstimatedStackBytes * 4u) >= (report.hookStackBytes * 3u);
  const bool cavePressure =
      opts.isPatch && opts.caveTotalBytes > 0u && report.cavePct >= 85.0;
  const bool hasFloat = std::any_of(
      report.softMath.begin(), report.softMath.end(),
      [](const SoftMathFinding &f) { return f.isFloat; });
  const bool hasOversizedHook = !oversizedHooks.empty();
  const bool hasAnyPressure =
      ramPressure || stackLow || stackTight || cavePressure || hasOversizedHook;

  // Tier 2 Warnings (software float OR actual budget/resource pressure)
  if (hasFloat) {
    for (const auto &sm : report.softMath) {
      if (!sm.isFloat) {
        continue;
      }
      std::string msg = "Linked software float helper '" + sm.helperName + "'";
      if (!sm.callers.empty()) {
        msg += " (called by " + joinNames(sm.callers) + ")";
      }
      msg += " - " + sm.recommendation + ".";
      report.warnings.push_back(std::move(msg));
    }
  }

  if (ramPressure) {
    char buf[192];
    std::snprintf(buf, sizeof(buf),
                  "RAM usage is %.1f%% (%uB/%uB, >= %u%% threshold)",
                  report.ramPct, report.usedRamBytes, report.ramTotalBytes,
                  opts.maxRamPct);
    std::string msg(buf);
    if (!dataSyms.empty()) {
      msg += ". Largest buffers: ";
      const size_t n = std::min<size_t>(3u, dataSyms.size());
      for (size_t i = 0; i < n; ++i) {
        if (i > 0u) {
          msg += ", ";
        }
        msg += dataSyms[i]->name + " (" + formatBytes(dataSyms[i]->size) + ")";
      }
    }
    msg += ".";
    report.warnings.push_back(std::move(msg));
  } else if (opts.isPatch && report.ramTotalBytes > 0u && report.ramPct >= 70.0) {
    char buf[160];
    std::snprintf(buf, sizeof(buf),
                  "RAM usage is %.1f%% (%uB/%uB); headroom looks okay for now.",
                  report.ramPct, report.usedRamBytes, report.ramTotalBytes);
    report.notes.emplace_back(buf);
  }

  if (stackLow || stackTight) {
    char buf[256];
    if (stackTight) {
      std::snprintf(
          buf, sizeof(buf),
          "Estimated worst-case hook stack depth (~%uB via %s) uses >= 75%% of "
          "reserved hook stack (%uB); increase HOOK_STACK_SIZE or trim stack buffers.",
          report.maxEstimatedStackBytes,
          report.deepestStackRoot.empty() ? "hook"
                                          : report.deepestStackRoot.c_str(),
          report.hookStackBytes);
    } else {
      std::snprintf(
          buf, sizeof(buf),
          "Reserved private hook stack (%uB) is below %uB minimum; "
          "increase HOOK_STACK_SIZE or free PATCH_RAM.",
          report.hookStackBytes, opts.minHookStackBytes);
    }
    report.warnings.emplace_back(buf);
  }

  if (cavePressure) {
    char buf[160];
    std::snprintf(buf, sizeof(buf),
                  "Code cave usage is %.1f%% (%uB/%uB); close to running out of ROM cave space.",
                  report.cavePct, opts.progUsedBytes, opts.caveTotalBytes);
    report.warnings.emplace_back(buf);
  }

  for (const auto *hk : oversizedHooks) {
    char buf[224];
    std::snprintf(buf, sizeof(buf),
                  "Hook handler '%s' is %uB (> %uB threshold); outline cold paths "
                  "or skip non-essential work on skipped ticks.",
                  hk->name.c_str(), hk->size, opts.maxHookBytes);
    report.warnings.emplace_back(buf);
  }

  // Non-float soft math: Tier 2 warning under pressure, otherwise Tier 1 tame note
  std::vector<const SoftMathFinding *> nonFloatMath;
  for (const auto &sm : report.softMath) {
    if (!sm.isFloat) {
      nonFloatMath.push_back(&sm);
    }
  }
  if (!nonFloatMath.empty()) {
    if (hasAnyPressure) {
      for (const auto *sm : nonFloatMath) {
        std::string msg = "Good place to start: eliminate " + sm->category +
                          " helper '" + sm->helperName + "'";
        if (!sm->callers.empty()) {
          msg += " (called by " + joinNames(sm->callers) + ")";
        }
        msg += " - " + sm->recommendation + ".";
        report.warnings.push_back(std::move(msg));
      }
    } else {
      std::vector<std::string> items;
      for (const auto *sm : nonFloatMath) {
        std::string item = sm->helperName;
        if (!sm->callers.empty()) {
          item += " (called by " + joinNames(sm->callers, 2u) + ")";
        }
        items.push_back(std::move(item));
      }
      std::string msg = "Linked slow 68000 software math (" +
                        joinNames(items, 4u) +
                        "). Looks fine for now, though if you run into frame "
                        "drops later check ";
      msg += nonFloatMath.front()->recommendation + ".";
      report.notes.push_back(std::move(msg));
    }
  }

  // Flag large initialized .data buffers (>= 256B) before sorting functions.
  if (elf.dataEndAddr > elf.dataStartAddr) {
    std::vector<std::string> largeInitData;
    for (const ElfSymbol *ds : dataSyms) {
      if (ds->addr >= elf.dataStartAddr && ds->addr < elf.dataEndAddr &&
          ds->size >= 256u) {
        largeInitData.push_back(ds->name + " (" + formatBytes(ds->size) + ")");
      }
    }
    if (!largeInitData.empty()) {
      std::string msg = "Large initialized .data buffer(s) (" +
                        joinNames(largeInitData, 3u) +
                        ") sit in RAM and are copied from ROM at boot; mark "
                        "const/constexpr if read-only, or zero-initialize so "
                        "they live in .bss.";
      if (ramPressure) {
        report.warnings.push_back(std::move(msg));
      } else {
        report.notes.push_back(std::move(msg));
      }
    }
  }

  // Flag hardware divu.w/divs.w inside loops in hook/VBlank-reachable code.
  {
    std::vector<std::string> loopDivFuncs;
    for (size_t idx = 0; idx < report.functions.size(); ++idx) {
      if (!hasDivInLoop[idx]) {
        continue;
      }
      if (!roots.empty() && !reachableFromRoot[idx]) {
        continue;
      }
      if (softMathByAddr.contains(report.functions[idx].addr)) {
        continue;
      }
      loopDivFuncs.push_back(report.functions[idx].name);
    }
    if (!loopDivFuncs.empty()) {
      std::sort(loopDivFuncs.begin(), loopDivFuncs.end());
      std::string msg = "Hardware divu.w/divs.w (~140+ cyc) inside a loop in " +
                        joinNames(loopDivFuncs, 3u) +
                        "; prefer cps2::math::div_const<D>, shifts, or "
                        "cps2::fmt.";
      if (hasAnyPressure) {
        report.warnings.push_back(std::move(msg));
      } else {
        report.notes.push_back(std::move(msg));
      }
    }
  }

  // Advise SkipInit on secondary hot hooks when .data/.bss init runs on hooks.
  if (opts.isPatch && elf.needsInitOnce && elf.hooks.size() > 1u) {
    const bool anySkipInit = std::any_of(
        elf.hooks.begin(), elf.hooks.end(),
        [](const ElfHookDesc &h) { return (h.flags & (1u << 3)) != 0u; });
    if (!anySkipInit) {
      report.notes.emplace_back(
          "Patch installs multiple hooks without cps2::patch::SkipInit; pass "
          "SkipInit on secondary hot hooks once an earlier hook runs init.");
    }
  }

  for (const auto &odd : report.oddWordAccesses) {
    char buf[256];
    std::snprintf(
        buf, sizeof(buf),
        "Guaranteed 68000 Address Error in '%s' at $%06X: opcode $%04X "
        "accesses odd word/long address $%08X (GCC m68k codegen bug: align "
        "2/4B structs with alignas(2) or avoid u8->u16 bitmask folding).",
        odd.funcName.c_str(), odd.pc, odd.opcode, odd.targetAddr);
    report.errors.emplace_back(buf);
  }

  std::sort(report.functions.begin(), report.functions.end(),
            [](const FuncAuditEntry &a, const FuncAuditEntry &b) {
              if (a.size != b.size) {
                return a.size > b.size;
              }
              return a.addr < b.addr;
            });

  return report;
}

std::string formatPerfAuditReport(const PerfAuditReport &report,
                                  const PerfAuditOptions &opts) {
  if (!opts.enabled) {
    return "";
  }
  if (!opts.verboseReport && report.notes.empty() && report.warnings.empty() &&
      report.errors.empty()) {
    return "";
  }

  std::ostringstream out;
  for (const auto &n : report.notes) {
    out << "[perf note] " << n << "\n";
  }
  for (const auto &w : report.warnings) {
    out << "[perf warn] " << w << "\n";
  }
  for (const auto &e : report.errors) {
    out << "[68000 error] " << e << "\n";
  }

  if (opts.verboseReport) {
    out << "\n=== Static ELF Performance Audit ===\n";
    out << "  Code size     : " << report.totalCodeBytes << "B";
    if (opts.caveTotalBytes > 0u) {
      char buf[48];
      std::snprintf(buf, sizeof(buf), " (%.1f%% of %uB cave)",
                    report.cavePct, opts.caveTotalBytes);
      out << buf;
    }
    out << "\n";

    if (report.ramTotalBytes > 0u) {
      char buf[96];
      std::snprintf(buf, sizeof(buf), "  RAM usage     : %uB / %uB (%.1f%%)\n",
                    report.usedRamBytes, report.ramTotalBytes, report.ramPct);
      out << buf;
    }
    if (report.maxEstimatedStackBytes > 0u) {
      out << "  Est. max stack: " << report.maxEstimatedStackBytes << "B";
      if (!report.deepestStackRoot.empty()) {
        out << " (via " << report.deepestStackRoot << ")";
      }
      if (report.hookStackBytes > 0u) {
        out << " / " << report.hookStackBytes << "B hook stack";
      }
      out << "\n";
    }

    if (report.softMath.empty()) {
      out << "  Software math : none detected (good!)\n";
    } else {
      out << "  Software math :\n";
      for (const auto &sm : report.softMath) {
        out << "    - " << sm.helperName << " [" << sm.category << "]";
        if (!sm.callers.empty()) {
          out << " called by: " << joinNames(sm.callers, 4u);
        }
        out << "\n";
      }
    }

    const size_t topN = std::min<size_t>(10u, report.functions.size());
    if (topN > 0u) {
      out << "  Top " << topN << " functions by code size:\n";
      for (size_t i = 0; i < topN; ++i) {
        const auto &fn = report.functions[i];
        char line[192];
        std::snprintf(line, sizeof(line),
                      "    $%06X  %5uB  stk=%3uB  chain=%4uB  m/d=%2u  %s%s\n",
                      fn.addr, fn.size, fn.frameBytes, fn.maxCallChainStack,
                      fn.mulDivCount, fn.isHookEntry ? "[HOOK] " : "",
                      fn.name.c_str());
        out << line;
      }
    }
  }

  return out.str();
}

#pragma once
#ifndef MODULE_COMMON_PERF_AUDIT_H
#define MODULE_COMMON_PERF_AUDIT_H

#include "common/elf.h"

#include <cstdint>
#include <string>
#include <vector>

struct PerfAuditOptions {
  bool enabled = true;
  bool verboseReport = false;
  bool strict = false;
  bool isPatch = true;
  uint32_t maxHookBytes = 6144u;
  uint32_t maxRamPct = 85u;
  uint32_t minHookStackBytes = 512u;
  uint32_t caveTotalBytes = 0u;
  uint32_t progUsedBytes = 0u;
};

struct SoftMathFinding {
  std::string helperName;
  std::string category;
  std::string recommendation;
  bool isFloat = false;
  bool reachableFromHook = false;
  std::vector<std::string> callers;
};

struct FuncAuditEntry {
  uint32_t addr = 0;
  uint32_t size = 0;
  std::string name;
  uint32_t frameBytes = 0;
  uint32_t maxCallChainStack = 0;
  uint32_t mulDivCount = 0;
  bool isHookEntry = false;
  bool isVBlankEntry = false;
};

struct OddWordAccessFinding {
  uint32_t pc = 0;
  uint32_t targetAddr = 0;
  uint16_t opcode = 0;
  std::string funcName;
};

struct PerfAuditReport {
  std::vector<SoftMathFinding> softMath;
  std::vector<FuncAuditEntry> functions;
  std::vector<OddWordAccessFinding> oddWordAccesses;
  uint32_t totalCodeBytes = 0;
  uint32_t usedRamBytes = 0;
  uint32_t ramTotalBytes = 0;
  double ramPct = 0.0;
  double cavePct = 0.0;
  uint32_t hookStackBytes = 0;
  uint32_t maxEstimatedStackBytes = 0;
  std::string deepestStackRoot;
  std::vector<std::string> notes;
  std::vector<std::string> warnings;
  std::vector<std::string> errors;

  bool hasFatalError() const { return !errors.empty(); }
  bool hasStrictFailure() const { return !warnings.empty() || !errors.empty(); }
};

PerfAuditReport auditElfPerformance(const LoadedPatchElf &elf,
                                    const PerfAuditOptions &opts);

std::string formatPerfAuditReport(const PerfAuditReport &report,
                                  const PerfAuditOptions &opts);

#endif // MODULE_COMMON_PERF_AUDIT_H

#include "common/elf.h"
#include "common/perf_audit.h"
#include "test_harness.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

void appendBe16(std::vector<uint8_t> &buf, uint16_t v) {
  buf.push_back(static_cast<uint8_t>((v >> 8) & 0xffu));
  buf.push_back(static_cast<uint8_t>(v & 0xffu));
}

void appendBe32(std::vector<uint8_t> &buf, uint32_t v) {
  buf.push_back(static_cast<uint8_t>((v >> 24) & 0xffu));
  buf.push_back(static_cast<uint8_t>((v >> 16) & 0xffu));
  buf.push_back(static_cast<uint8_t>((v >> 8) & 0xffu));
  buf.push_back(static_cast<uint8_t>(v & 0xffu));
}

LoadedPatchElf makeCleanPatchElf() {
  LoadedPatchElf elf;
  LoadedPatchElf::Segment seg;
  seg.vaddr = 0x0c0000u;
  seg.isCode = true;
  // 0x0c0000 (hook_handler, 8B): NOP; NOP; RTS
  appendBe16(seg.bytes, 0x4e71u);
  appendBe16(seg.bytes, 0x4e71u);
  appendBe16(seg.bytes, 0x4e75u);
  appendBe16(seg.bytes, 0x4e71u);
  elf.loadSegments.push_back(std::move(seg));

  elf.hooks.push_back({0x010000u, 0x0c0000u, 0u});
  elf.symbols.push_back({0x0c0000u, 8u, "hook_handler", "fn"});
  elf.dataBytes = 256u;
  elf.bssBytes = 512u;
  elf.ramTotalBytes = 8192u;
  elf.hookStackBytes = 2048u;
  return elf;
}

} // namespace

void runPerfAuditTests() {
  // 1. Clean patch ELF produces zero notes/warnings and silent default output.
  {
    const LoadedPatchElf elf = makeCleanPatchElf();
    PerfAuditOptions opts;
    opts.isPatch = true;
    opts.caveTotalBytes = 65536u;
    opts.progUsedBytes = 4096u;
    const auto rep = auditElfPerformance(elf, opts);
    TEST_CHECK(rep.notes.empty());
    TEST_CHECK(rep.warnings.empty());
    TEST_CHECK(!rep.hasStrictFailure());
    TEST_CHECK(formatPerfAuditReport(rep, opts).empty());

    opts.verboseReport = true;
    const std::string verbose = formatPerfAuditReport(rep, opts);
    TEST_CHECK(verbose.find("Static ELF Performance Audit") != std::string::npos);
    TEST_CHECK(verbose.find("none detected") != std::string::npos);
  }

  // 2. Integer __udivsi3 with ample headroom emits Tier 1 [perf note], not warning.
  {
    LoadedPatchElf elf;
    LoadedPatchElf::Segment seg;
    seg.vaddr = 0x0c0000u;
    seg.isCode = true;
    // 0x0c0000 (hook_main, 12B): JSR 0x0c0100; RTS; padding
    appendBe16(seg.bytes, 0x4eb9u);
    appendBe32(seg.bytes, 0x0c0100u);
    appendBe16(seg.bytes, 0x4e75u);
    appendBe16(seg.bytes, 0x4e71u);
    appendBe16(seg.bytes, 0x4e71u);
    seg.bytes.resize(0x110u, 0x4eu);
    elf.loadSegments.push_back(std::move(seg));

    elf.hooks.push_back({0x010000u, 0x0c0000u, 0u});
    elf.symbols.push_back({0x0c0000u, 12u, "hook_main", "fn"});
    elf.symbols.push_back({0x0c0100u, 0u, "__udivsi3", "fn"});
    elf.dataBytes = 512u;
    elf.bssBytes = 512u;
    elf.ramTotalBytes = 8192u;
    elf.hookStackBytes = 2048u;

    PerfAuditOptions opts;
    opts.isPatch = true;
    const auto rep = auditElfPerformance(elf, opts);
    TEST_CHECK(rep.softMath.size() == 1u);
    TEST_CHECK(rep.softMath[0].helperName == "__udivsi3");
    TEST_CHECK(rep.softMath[0].callers.size() == 1u);
    TEST_CHECK(rep.softMath[0].callers[0] == "hook_main");
    TEST_CHECK(rep.softMath[0].reachableFromHook);
    TEST_CHECK(rep.warnings.empty());
    TEST_CHECK(!rep.hasStrictFailure());
    TEST_CHECK(rep.notes.size() == 1u);
    const std::string text = formatPerfAuditReport(rep, opts);
    TEST_CHECK(text.find("[perf note]") != std::string::npos);
    TEST_CHECK(text.find("__udivsi3") != std::string::npos);
    TEST_CHECK(text.find("hook_main") != std::string::npos);
  }

  // 3. Software float helper (__mulsf3) always produces Tier 2 [perf warn].
  {
    LoadedPatchElf elf = makeCleanPatchElf();
    auto &bytes = elf.loadSegments[0].bytes;
    bytes.clear();
    // 0x0c0000 (float_caller, 10B): JSR 0x0c0040; RTS; NOP
    appendBe16(bytes, 0x4eb9u);
    appendBe32(bytes, 0x0c0040u);
    appendBe16(bytes, 0x4e75u);
    appendBe16(bytes, 0x4e71u);
    bytes.resize(0x50u, 0x00u);
    elf.symbols[0].name = "float_caller";
    elf.symbols[0].size = 10u;
    elf.symbols.push_back({0x0c0040u, 0u, "__mulsf3", "fn"});

    PerfAuditOptions opts;
    const auto rep = auditElfPerformance(elf, opts);
    TEST_CHECK(rep.hasStrictFailure());
    TEST_CHECK(!rep.warnings.empty());
    const std::string text = formatPerfAuditReport(rep, opts);
    TEST_CHECK(text.find("[perf warn]") != std::string::npos);
    TEST_CHECK(text.find("__mulsf3") != std::string::npos);
    TEST_CHECK(text.find("float_caller") != std::string::npos);
  }

  // 4. High RAM / deep stack pressure escalates __udivsi3 to Tier 2 [perf warn]
  //    and honors override thresholds / disable flag.
  {
    LoadedPatchElf elf;
    LoadedPatchElf::Segment seg;
    seg.vaddr = 0x0c0000u;
    seg.isCode = true;
    // 0x0c0000 (deep_hook, 16B): LINK A6, #-200; MOVEM.L D2-D7,-(SP); JSR __udivsi3; RTS
    appendBe16(seg.bytes, 0x4e56u);
    appendBe16(seg.bytes, static_cast<uint16_t>(-200));
    appendBe16(seg.bytes, 0x48e7u);
    appendBe16(seg.bytes, 0x3f00u); // 6 regs = 24B
    appendBe16(seg.bytes, 0x4eb9u);
    appendBe32(seg.bytes, 0x0c0080u);
    appendBe16(seg.bytes, 0x4e75u);
    seg.bytes.resize(0x90u, 0x00u);
    elf.loadSegments.push_back(std::move(seg));

    elf.hooks.push_back({0x010000u, 0x0c0000u, 0u});
    elf.symbols.push_back({0x0c0000u, 16u, "deep_hook", "fn"});
    elf.symbols.push_back({0x0c0080u, 0u, "__udivsi3", "fn"});
    elf.symbols.push_back({0xff8000u, 7000u, "g_big_table", "data"});
    elf.dataBytes = 1000u;
    elf.bssBytes = 6400u; // 7400 / 8192 = 90.3%
    elf.ramTotalBytes = 8192u;
    elf.hookStackBytes = 300u; // < 512 min and < depth (~296B >= 75% of 300B)

    PerfAuditOptions opts;
    opts.isPatch = true;
    const auto rep = auditElfPerformance(elf, opts);
    TEST_CHECK(rep.hasStrictFailure());
    TEST_CHECK(rep.warnings.size() >= 3u);
    const std::string text = formatPerfAuditReport(rep, opts);
    TEST_CHECK(text.find("g_big_table") != std::string::npos);
    TEST_CHECK(text.find("Good place to start") != std::string::npos);
    TEST_CHECK(text.find("__udivsi3") != std::string::npos);

    // Relax overrides: RAM ok (<95%), minHookStack ok (128B), disable stack tightness
    // Only stackTight checks 75%; raise hookStackBytes to 1024 to test threshold overrides cleanly
    LoadedPatchElf relaxedElf = elf;
    relaxedElf.hookStackBytes = 1024u;
    PerfAuditOptions relaxedOpts;
    relaxedOpts.isPatch = true;
    relaxedOpts.maxRamPct = 95u;
    relaxedOpts.minHookStackBytes = 128u;
    const auto relaxedRep = auditElfPerformance(relaxedElf, relaxedOpts);
    TEST_CHECK(relaxedRep.warnings.empty());
    TEST_CHECK(!relaxedRep.notes.empty());

    PerfAuditOptions offOpts = opts;
    offOpts.enabled = false;
    const auto offRep = auditElfPerformance(elf, offOpts);
    TEST_CHECK(offRep.warnings.empty());
    TEST_CHECK(offRep.notes.empty());
    TEST_CHECK(formatPerfAuditReport(offRep, offOpts).empty());
  }

  // 5. writeElfSymFile emits sorted deduplicated mbdcps2 .sym rows.
  {
    LoadedPatchElf elf;
    elf.symbols.push_back({0x002000u, 120u, "sub_b", "fn"});
    elf.symbols.push_back({0x001000u, 48u, "main", "fn"});
    elf.symbols.push_back({0x001000u, 48u, "main", "fn"}); // duplicate
    elf.symbols.push_back({0xff0000u, 16u, "g_score", "data"});
    elf.extraAuditSymbols.push_back({0x000100u, 0u, "_start", "fn"});

    const auto tmpSym =
        std::filesystem::temp_directory_path() / "cps2_hb_test_out.sym";
    writeElfSymFile(tmpSym, elf, "homebrew ELF");
    std::ifstream in(tmpSym);
    std::string line, all;
    while (std::getline(in, line)) {
      all += line + "\n";
    }
    std::filesystem::remove(tmpSym);

    TEST_CHECK(all.find("# addr|label|comment|kind\n") != std::string::npos);
    TEST_CHECK(all.find("001000|main|homebrew ELF (48B)|fn\n") != std::string::npos);
    TEST_CHECK(all.find("002000|sub_b|homebrew ELF (120B)|fn\n") != std::string::npos);
    TEST_CHECK(all.find("FF0000|g_score|homebrew ELF (16B)|data\n") != std::string::npos);
    // extraAuditSymbols must not pollute user .sym file
    TEST_CHECK(all.find("_start") == std::string::npos);
    // Duplicate main must appear only once
    const size_t first = all.find("001000|main");
    TEST_CHECK(first != std::string::npos);
    TEST_CHECK(all.find("001000|main", first + 1) == std::string::npos);
  }

  // 6. Large initialized .data symbol (>= 256B) warns/notes, while .bss does not.
  {
    LoadedPatchElf elf = makeCleanPatchElf();
    elf.dataStartAddr = 0xff6000u;
    elf.dataEndAddr = 0xff6400u;
    elf.dataBytes = 1024u;
    elf.bssBytes = 1024u;
    elf.ramTotalBytes = 8192u;
    elf.symbols.push_back({0xff6000u, 512u, "g_mutable_lut", "data"});
    elf.symbols.push_back({0xff6500u, 1024u, "g_zero_bss", "data"});

    PerfAuditOptions opts;
    opts.isPatch = true;
    const auto rep = auditElfPerformance(elf, opts);
    TEST_CHECK(rep.warnings.empty());
    TEST_CHECK(rep.notes.size() == 1u);
    TEST_CHECK(rep.notes[0].find("g_mutable_lut") != std::string::npos);
    TEST_CHECK(rep.notes[0].find("g_zero_bss") == std::string::npos);

    // Escalate to warning under RAM pressure.
    LoadedPatchElf tightElf = elf;
    tightElf.ramTotalBytes = 2048u; // 2048/2048 = 100%
    const auto tightRep = auditElfPerformance(tightElf, opts);
    bool foundDataWarn = false;
    for (const auto &w : tightRep.warnings) {
      if (w.find("g_mutable_lut") != std::string::npos &&
          w.find("const/constexpr") != std::string::npos) {
        foundDataWarn = true;
      }
    }
    TEST_CHECK(foundDataWarn);
  }

  // 7. Hardware divu.w inside backward dbra loop emits note, outside loop does not.
  {
    LoadedPatchElf elf = makeCleanPatchElf();
    auto &bytes = elf.loadSegments[0].bytes;
    bytes.clear();
    // 0x0c0000 (loop_div_fn, 14B):
    //   0c0000: MOVEQ #9, D1          (7209)
    //   0c0002: DIVU.W #10, D0        (80FC 000A)
    //   0c0006: DBRA D1, -4 (->0c0002)(51C9 FFFA)
    //   0c000A: RTS                   (4E75)
    //   0c000C: NOP                   (4E71)
    appendBe16(bytes, 0x7209u);
    appendBe16(bytes, 0x80fcu);
    appendBe16(bytes, 0x000au);
    appendBe16(bytes, 0x51c9u);
    appendBe16(bytes, 0xfffau);
    appendBe16(bytes, 0x4e75u);
    appendBe16(bytes, 0x4e71u);
    elf.symbols[0].name = "loop_div_fn";
    elf.symbols[0].size = 14u;

    PerfAuditOptions opts;
    opts.isPatch = true;
    const auto rep = auditElfPerformance(elf, opts);
    TEST_CHECK(rep.warnings.empty());
    TEST_CHECK(rep.notes.size() == 1u);
    TEST_CHECK(rep.notes[0].find("loop_div_fn") != std::string::npos);
    TEST_CHECK(rep.notes[0].find("divu.w/divs.w") != std::string::npos);

    // Same DIVU.W with NO backward branch must NOT trigger the loop note.
    LoadedPatchElf straightElf = makeCleanPatchElf();
    auto &sbytes = straightElf.loadSegments[0].bytes;
    sbytes.clear();
    appendBe16(sbytes, 0x80fcu);
    appendBe16(sbytes, 0x000au);
    appendBe16(sbytes, 0x4e75u);
    appendBe16(sbytes, 0x4e71u);
    straightElf.symbols[0].name = "straight_div_fn";
    straightElf.symbols[0].size = 8u;
    const auto straightRep = auditElfPerformance(straightElf, opts);
    TEST_CHECK(straightRep.notes.empty());
    TEST_CHECK(straightRep.warnings.empty());
  }

  // 8. Multiple hooks with needsInitOnce and no SkipInit advise SkipInit.
  {
    LoadedPatchElf elf = makeCleanPatchElf();
    elf.needsInitOnce = true;
    elf.hooks.push_back({0x020000u, 0x0c0000u, 0u});

    PerfAuditOptions opts;
    opts.isPatch = true;
    const auto rep = auditElfPerformance(elf, opts);
    TEST_CHECK(rep.notes.size() == 1u);
    TEST_CHECK(rep.notes[0].find("SkipInit") != std::string::npos);

    elf.hooks[1].flags = (1u << 3); // SkipInit set
    const auto repSkip = auditElfPerformance(elf, opts);
    TEST_CHECK(repSkip.notes.empty());
  }

  // 9. Odd-address word/long absolute access is a fatal 68000 Address Error,
  //    while byte ops, LEA, and even-address word ops are clean.
  {
    LoadedPatchElf elf = makeCleanPatchElf();
    auto &bytes = elf.loadSegments[0].bytes;
    bytes.clear();
    // 0c0000: MOVE.B $00FF0607, D1  (1239 00FF 0607) -> legal
    appendBe16(bytes, 0x1239u);
    appendBe16(bytes, 0x00ffu);
    appendBe16(bytes, 0x0607u);
    // 0c0006: LEA    $00FF0607, A0  (41F9 00FF 0607) -> legal
    appendBe16(bytes, 0x41f9u);
    appendBe16(bytes, 0x00ffu);
    appendBe16(bytes, 0x0607u);
    // 0c000C: MOVE.W $00FF0608, D1  (3239 00FF 0608) -> legal (even)
    appendBe16(bytes, 0x3239u);
    appendBe16(bytes, 0x00ffu);
    appendBe16(bytes, 0x0608u);
    // 0c0012: MOVE.W $00FF0607, D1  (3239 00FF 0607) -> FATAL odd word load
    appendBe16(bytes, 0x3239u);
    appendBe16(bytes, 0x00ffu);
    appendBe16(bytes, 0x0607u);
    // 0c0018: RTS                   (4E75)
    appendBe16(bytes, 0x4e75u);
    elf.symbols[0].name = "odd_word_fn";
    elf.symbols[0].size = static_cast<uint32_t>(bytes.size());

    PerfAuditOptions opts;
    opts.isPatch = false;
    const auto rep = auditElfPerformance(elf, opts);
    TEST_CHECK(rep.hasFatalError());
    TEST_CHECK(rep.oddWordAccesses.size() == 1u);
    TEST_CHECK(rep.oddWordAccesses[0].pc == 0x0c0012u);
    TEST_CHECK(rep.oddWordAccesses[0].targetAddr == 0x00ff0607u);
    TEST_CHECK(rep.oddWordAccesses[0].opcode == 0x3239u);
    const std::string text = formatPerfAuditReport(rep, opts);
    TEST_CHECK(text.find("[68000 error]") != std::string::npos);
    TEST_CHECK(text.find("odd_word_fn") != std::string::npos);
  }
}

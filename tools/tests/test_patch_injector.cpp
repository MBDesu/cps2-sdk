#include "common/binary_io.h"
#include "common/crypter.h"
#include "patcher/patch_codegen.h"
#include "patcher/patch_injector.h"
#include "test_harness.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

LoadedBaseSet makeSyntheticBaseSet() {
  LoadedBaseSet base;
  base.setPrefix = "testrom";
  base.rawKeyBytes = CPS2::CPS2Crypt::encodeKey(0x12345678u, 0x9abcdef0u, 0x10000u);
  base.keyFile = CPS2::CPS2Crypt::parseKeyBytes(base.rawKeyBytes);
  base.decryptedProg.assign(0x2000, 0x00);
  base.encryptedProg.assign(0x2000, 0x00);

  // Put three NOPs (6 bytes) at 0x0100, and BRA.S + RTS (4 bytes + 2 bytes NOP) at 0x0200,
  // and MOVEQ #1,D0; RTS; NOP at 0x0300.
  auto putWord = [&](uint32_t addr, uint16_t w) {
    base.decryptedProg[addr] = static_cast<uint8_t>((w >> 8) & 0xffu);
    base.decryptedProg[addr + 1] = static_cast<uint8_t>(w & 0xffu);
  };
  putWord(0x0100, 0x4e71);
  putWord(0x0102, 0x4e71);
  putWord(0x0104, 0x4e71);

  putWord(0x0200, 0x41fa); // LEA ($10,PC), A0 (4B, PC-relative)
  putWord(0x0202, 0x0010);
  putWord(0x0204, 0x4e75); // RTS (2B, endsBlock)

  putWord(0x0300, 0x4e71);
  putWord(0x0302, 0x4e71);
  putWord(0x0304, 0x4e71);

  base.encryptedProg = base.decryptedProg;
  return base;
}

bool containsBytes(const std::vector<uint8_t> &haystack, uint32_t start,
                   uint32_t len, uint16_t wordVal) {
  for (uint32_t a = start; a + 1 < start + len; a += 2) {
    if (readBE16(&haystack[a]) == wordVal) {
      return true;
    }
  }
  return false;
}

} // namespace

void runPatchInjectorTests() {
  // 1. BeforeOrig + PassRegs + PrivateStack emits RTR (0x4e77) and jumps back via stolen bytes.
  {
    auto base = makeSyntheticBaseSet();
    CodeCave cave{0x1000, 0x1800};
    LoadedPatchElf elf;
    elf.hookStackBaseAddr = 0xff8000;
    elf.hookStackTopAddr = 0xff8800;
    elf.needsInitOnce = false;
    elf.hooks.push_back({0x0100, 0x1020, (1u << 1) | (1u << 2) | (1u << 4)});
    elf.symbols.push_back({0x1020, 12, "my_hook_fn", "fn"});

    const auto stats = applyElfPatchToBaseSet(base, cave, elf);
    TEST_CHECK(stats.trampolines.size() == 1);
    const auto &tr = stats.trampolines[0];

    std::vector<uint8_t> dec;
    CPS2::CPS2Crypt::decrypt(base.encryptedProg, dec, base.keyFile);

    // Hook site must start with JMP.L trampAddr
    TEST_CHECK(readBE16(&dec[0x0100]) == 0x4ef9);
    TEST_CHECK(readBE32(&dec[0x0102]) == tr.trampAddr);
    // Trampoline must contain SUBQ.L #2,SP (0x558f), RTR (0x4e77) and tail JMP.L 0x0106
    TEST_CHECK(containsBytes(dec, tr.trampAddr, tr.trampSize, 0x558f));
    TEST_CHECK(containsBytes(dec, tr.trampAddr, tr.trampSize, 0x4e77));
    TEST_CHECK(readBE16(&dec[tr.trampAddr + tr.trampSize - 6]) == 0x4ef9);
    TEST_CHECK(readBE32(&dec[tr.trampAddr + tr.trampSize - 4]) == 0x0106);

    // Verify .sym generation matches mbdcps2 format
    const auto tmpSym =
        std::filesystem::temp_directory_path() / "cps2_test_out.sym";
    writePatchSymFile(tmpSym, elf, stats);
    std::ifstream in(tmpSym);
    std::string line, all;
    while (std::getline(in, line)) {
      all += line + "\n";
    }
    in.close();
    std::filesystem::remove(tmpSym);
    TEST_CHECK(all.find("# addr|label|comment|kind") != std::string::npos);
    TEST_CHECK(all.find("001020|my_hook_fn|") != std::string::npos);
    TEST_CHECK(all.find("|tramp_my_hook_fn_000100|Hook @ $000100 -> my_hook_fn|fn") !=
               std::string::npos);
  }

  // 2. SkipOrig allows hooking over PC-relative + RTS instructions, omits stolen bytes, and ends cleanly with RTR.
  {
    auto base = makeSyntheticBaseSet();
    CodeCave cave{0x1000, 0x1800};
    LoadedPatchElf elf;
    elf.needsInitOnce = false;
    elf.hooks.push_back({0x0200, 0x1040, (1u << 2) | (1u << 4) | (1u << 5)});

    const auto stats = applyElfPatchToBaseSet(base, cave, elf);
    TEST_CHECK(stats.trampolines.size() == 1);
    const auto &tr = stats.trampolines[0];

    std::vector<uint8_t> dec;
    CPS2::CPS2Crypt::decrypt(base.encryptedProg, dec, base.keyFile);
    // Must end with RTR (0x4e77), NOT a trailing JMP.L
    TEST_CHECK(readBE16(&dec[tr.trampAddr + tr.trampSize - 2]) == 0x4e77);
    // Stolen PC-relative opcode 0x41fa must NOT appear inside trampoline
    TEST_CHECK(!containsBytes(dec, tr.trampAddr, tr.trampSize, 0x41fa));
  }

  // 3. Combining SkipOrig and AfterOrig must throw.
  {
    auto base = makeSyntheticBaseSet();
    CodeCave cave{0x1000, 0x1800};
    LoadedPatchElf elf;
    elf.needsInitOnce = false;
    elf.hooks.push_back({0x0300, 0x1040, (1u << 0) | (1u << 5)});
    TEST_THROWS(applyElfPatchToBaseSet(base, cave, elf));
  }
}

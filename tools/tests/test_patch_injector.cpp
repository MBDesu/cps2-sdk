#include "common/binary_io.h"
#include "common/crypter.h"
#include "patcher/cave_scanner.h"
#include "patcher/patch_codegen.h"
#include "patcher/patch_injector.h"
#include "patcher/rom_set.h"
#include "test_harness.h"

#include <miniz.h>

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

  // 4. needsInitOnce with initSentinelAddr inlines CMPI.L/BEQ.S before JSR _cps2_patch_init_once.
  {
    auto base = makeSyntheticBaseSet();
    CodeCave cave{0x1000, 0x1800};
    LoadedPatchElf elf;
    elf.needsInitOnce = true;
    elf.initOnceAddr = 0x1080;
    elf.initSentinelAddr = 0xff730a;
    elf.hooks.push_back({0x0100, 0x1020, 0u});

    const auto stats = applyElfPatchToBaseSet(base, cave, elf);
    TEST_CHECK(stats.trampolines.size() == 1);
    const auto &tr = stats.trampolines[0];

    std::vector<uint8_t> dec;
    CPS2::CPS2Crypt::decrypt(base.encryptedProg, dec, base.keyFile);

    const std::vector<uint16_t> expected{
        0x0cb9, 0x4350, 0x5332, 0x00ff, 0x730a,
        0x6706, 0x4eb9, 0x0000, 0x1080,
    };
    bool found = false;
    for (uint32_t a = tr.trampAddr;
         a + expected.size() * 2 <= tr.trampAddr + tr.trampSize; a += 2) {
      bool match = true;
      for (size_t i = 0; i < expected.size(); ++i) {
        if (readBE16(&dec[a + static_cast<uint32_t>(i * 2)]) != expected[i]) {
          match = false;
          break;
        }
      }
      if (match) {
        found = true;
        break;
      }
    }
    TEST_CHECK(found);
  }

  // 5. needsInitOnce without initSentinelAddr falls back to bare JSR _cps2_patch_init_once.
  {
    auto base = makeSyntheticBaseSet();
    CodeCave cave{0x1000, 0x1800};
    LoadedPatchElf elf;
    elf.needsInitOnce = true;
    elf.initOnceAddr = 0x1080;
    elf.initSentinelAddr = 0;
    elf.hooks.push_back({0x0100, 0x1020, 0u});

    const auto stats = applyElfPatchToBaseSet(base, cave, elf);
    TEST_CHECK(stats.trampolines.size() == 1);
    const auto &tr = stats.trampolines[0];

    std::vector<uint8_t> dec;
    CPS2::CPS2Crypt::decrypt(base.encryptedProg, dec, base.keyFile);

    TEST_CHECK(!containsBytes(dec, tr.trampAddr, tr.trampSize, 0x0cb9));
    bool foundJsr = false;
    for (uint32_t a = tr.trampAddr; a + 6 <= tr.trampAddr + tr.trampSize;
         a += 2) {
      if (readBE16(&dec[a]) == 0x4eb9 && readBE32(&dec[a + 2]) == 0x1080) {
        foundJsr = true;
        break;
      }
    }
    TEST_CHECK(foundJsr);
  }

  // 6. Merged MAME ZIP (e.g. ssf2t.zip) ignores phoenix.key, resolves clone subdirs,
  //    finds tail code cave, and writes a clean non-merged output ZIP.
  {
    const fs::path tmpDir =
        fs::temp_directory_path() / "cps2_sdk_merged_split_test";
    fs::remove_all(tmpDir);
    fs::create_directories(tmpDir);

    struct ZipBuilder {
      static void write(const fs::path &path,
                        const std::vector<std::pair<std::string, std::vector<uint8_t>>> &files) {
        mz_zip_archive z{};
        TEST_CHECK(mz_zip_writer_init_file(&z, path.string().c_str(), 0));
        for (const auto &[name, data] : files) {
          TEST_CHECK(mz_zip_writer_add_mem(&z, name.c_str(), data.data(),
                                           data.size(), MZ_NO_COMPRESSION));
        }
        TEST_CHECK(mz_zip_writer_finalize_archive(&z));
        mz_zip_writer_end(&z);
      }
    };

    const auto encKey =
        CPS2::CPS2Crypt::encodeKey(0x11223344u, 0x55667788u, 0x400000u);
    std::vector<uint8_t> phoenixKey(20u, 0xffu);
    std::vector<uint8_t> validKey(encKey.begin(), encKey.end());

    std::vector<uint8_t> fillerProg(0x80000u, 0xffu);
    std::vector<uint8_t> xj04a(0x80000u, 0xffu);
    xj04a[0] = 0x11u;
    xj04a[1] = 0x22u;
    std::vector<uint8_t> xjr1_04a(0x80000u, 0xffu);
    xjr1_04a[0] = 0x99u;
    xjr1_04a[1] = 0x88u;

    const fs::path mergedZip = tmpDir / "ssf2t.zip";
    ZipBuilder::write(
        mergedZip,
        {
            {"phoenix.key", phoenixKey},
            {"sfxe.03c", fillerProg},
            {"sfxe.04a", fillerProg},
            {"sfxe.05", fillerProg},
            {"sfxe.06a", fillerProg},
            {"sfxe.07", fillerProg},
            {"sfxe.08", fillerProg},
            {"sfx.09", fillerProg},
            {"ssf2t.key", validKey},
            {"ssf2xj.key", validKey},
            {"sfxj.03d", fillerProg},
            {"sfxj.05", fillerProg},
            {"sfxj.06b", fillerProg},
            {"sfxj.07a", fillerProg},
            {"sfxj.08", fillerProg},
            {"ssf2xjr1/sfxj.04a", xjr1_04a},
            {"ssf2xj/sfxj.04a", xj04a},
        });

    auto baseT = loadBaseZipSet(mergedZip);
    TEST_CHECK(baseT.setPrefix == "ssf2t");
    TEST_CHECK(baseT.keyFile.lowerLimit == 0u);
    TEST_CHECK(baseT.keyFile.upperLimit == 0x200000u);
    const auto caveT = findTailCodeCave(baseT);
    TEST_CHECK(caveT.size() >= 0x10000u);
    // ssf2t only has 7 Program ROMs (0x000000..0x37ffff); unbacked 0x380000..0x3fffff must never be picked.
    TEST_CHECK(caveT.end <= 0x380000u);
    TEST_CHECK(isProgRangeBacked(baseT, caveT.start, caveT.end));
    TEST_CHECK(!isProgRangeBacked(baseT, 0x380000u, 0x381000u));
    const auto explicitCave = validateCodeCave(baseT, 0x360100u, 0x1fe00u);
    TEST_CHECK(explicitCave.start == 0x360100u && explicitCave.end == 0x37ff00u);
    bool threwUnbacked = false;
    try {
      (void)validateCodeCave(baseT, 0x380100u, 0x10000u);
    } catch (const std::exception &) {
      threwUnbacked = true;
    }
    TEST_CHECK(threwUnbacked);

    // If all 7 backed ROMs contain non-0x00/non-0xFF data, findTailCodeCave must NOT fall back to unbacked 0x380000+.
    auto packedBase = baseT;
    std::fill(packedBase.encryptedProg.begin(),
              packedBase.encryptedProg.begin() + 0x380000, 0xaau);
    std::fill(packedBase.decryptedProg.begin(),
              packedBase.decryptedProg.begin() + 0x380000, 0xaau);
    bool threwNoBackedCave = false;
    try {
      (void)findTailCodeCave(packedBase);
    } catch (const std::exception &) {
      threwNoBackedCave = true;
    }
    TEST_CHECK(threwNoBackedCave);

    const fs::path outMerged = tmpDir / "out_ssf2t.zip";
    writePatchedZipSet(baseT, outMerged);

    // Output ZIP must contain only ssf2t's clean files (no phoenix.key or clones).
    mz_zip_archive checkZip{};
    TEST_CHECK(mz_zip_reader_init_file(&checkZip, outMerged.string().c_str(), 0));
    const mz_uint outCount = mz_zip_reader_get_num_files(&checkZip);
    TEST_CHECK(outCount == 8u); // 7 program ROMs + ssf2t.key
    bool hasPhoenix = false;
    bool hasSsf2tKey = false;
    for (mz_uint i = 0; i < outCount; ++i) {
      mz_zip_archive_file_stat st{};
      TEST_CHECK(mz_zip_reader_file_stat(&checkZip, i, &st));
      const std::string name(st.m_filename);
      if (name == "phoenix.key")
        hasPhoenix = true;
      if (name == "ssf2t.key")
        hasSsf2tKey = true;
    }
    mz_zip_reader_end(&checkZip);
    TEST_CHECK(!hasPhoenix);
    TEST_CHECK(hasSsf2tKey);

    // Clone selection resolves ssf2xj/sfxj.04a instead of ssf2xjr1/sfxj.04a.
    auto baseXj = loadBaseZipSet(mergedZip, {}, "ssf2xj");
    TEST_CHECK(baseXj.setPrefix == "ssf2xj");
    // wordSwap=1: byte0->[1], byte1->[0]
    TEST_CHECK(baseXj.encryptedProg[0x80000u] == 0x22u);
    TEST_CHECK(baseXj.encryptedProg[0x80001u] == 0x11u);

    // 7. Split child + explicit parent ZIP resolves shared parent ROMs.
    const fs::path splitChildZip = tmpDir / "ssf2tu.zip";
    ZipBuilder::write(splitChildZip,
                      {
                          {"sfxu.03e", fillerProg},
                          {"sfxu.04a", fillerProg},
                          {"sfxu.05", fillerProg},
                          {"sfxu.06b", fillerProg},
                          {"sfxu.07a", fillerProg},
                          {"sfxu.08", fillerProg},
                          {"ssf2tu.key", validKey},
                      });
    auto baseSplit = loadBaseZipSet(splitChildZip, {}, "ssf2tu", mergedZip);
    TEST_CHECK(baseSplit.setPrefix == "ssf2tu");
    const auto caveSplit = findTailCodeCave(baseSplit);
    TEST_CHECK(caveSplit.size() >= 0x10000u);

    // 8. Unencrypted backed Program ROM cave fallback (e.g. mvsc: encEnd=0x100000,
    //    encrypted region packed, free caves only in >= 0x100000).
    {
      LoadedBaseSet unencBase;
      unencBase.setPrefix = "mvsc_synth";
      // upperByteLimit = 0x10000 -> encrypted range is 0x0000..0x10000
      unencBase.rawKeyBytes =
          CPS2::CPS2Crypt::encodeKey(0x12345678u, 0x9abcdef0u, 0x10000u);
      unencBase.keyFile = CPS2::CPS2Crypt::parseKeyBytes(unencBase.rawKeyBytes);
      unencBase.encryptedProg.assign(0x30000u, 0x55u);
      unencBase.decryptedProg.assign(0x30000u, 0x55u);

      // Put three NOPs at 0x0100 inside the encrypted region for hooking.
      for (uint32_t a = 0x0100u; a < 0x0106u; a += 2u) {
        unencBase.decryptedProg[a] = 0x4eu;
        unencBase.decryptedProg[a + 1] = 0x71u;
      }
      // Large 0xFF cave at 0x12000..0x20000 (56 KB) and smaller trailing cave
      // at 0x2F000..0x30000 (4 KB): fallback must pick the largest cave.
      std::fill(unencBase.encryptedProg.begin() + 0x12000,
                unencBase.encryptedProg.begin() + 0x20000, 0xffu);
      std::fill(unencBase.decryptedProg.begin() + 0x12000,
                unencBase.decryptedProg.begin() + 0x20000, 0xffu);
      std::fill(unencBase.encryptedProg.begin() + 0x2f000,
                unencBase.encryptedProg.begin() + 0x30000, 0xffu);
      std::fill(unencBase.decryptedProg.begin() + 0x2f000,
                unencBase.decryptedProg.begin() + 0x30000, 0xffu);

      const auto uCave = findTailCodeCave(unencBase);
      TEST_CHECK(uCave.start >= 0x12000u && uCave.end <= 0x20000u);
      TEST_CHECK(uCave.size() >= 0xd000u);

      const auto explicitUnenc = validateCodeCave(unencBase, 0x12000u, 0x8000u);
      TEST_CHECK(explicitUnenc.start == 0x12000u &&
                 explicitUnenc.end == 0x1a000u);

      // Inject an ELF code segment + trampoline into the unencrypted cave,
      // hooked from an encrypted site at 0x0100.
      LoadedPatchElf elf;
      elf.needsInitOnce = false;
      elf.loadSegments.push_back({uCave.start, true, {0x4e, 0x75}}); // RTS
      elf.hooks.push_back({0x0100u, uCave.start, 0u});

      const auto stats = applyElfPatchToBaseSet(unencBase, uCave, elf);
      TEST_CHECK(stats.trampolines.size() == 1u);
      const auto &tr = stats.trampolines[0];
      TEST_CHECK(tr.trampAddr >= uCave.start && tr.trampAddr < uCave.end);

      // Unencrypted cave bytes must remain raw 68000 opcodes in encryptedProg.
      TEST_CHECK(readBE16(&unencBase.encryptedProg[uCave.start]) == 0x4e75u);
      TEST_CHECK(readBE16(&unencBase.encryptedProg[tr.trampAddr + tr.trampSize - 6]) ==
                 0x4ef9u);
      TEST_CHECK(readBE32(&unencBase.encryptedProg[tr.trampAddr + tr.trampSize - 4]) ==
                 0x0106u);

      // Encrypted hook site at 0x0100 must be encrypted on disk and decrypt to
      // JMP.L trampAddr.
      TEST_CHECK(readBE16(&unencBase.encryptedProg[0x0100u]) != 0x4ef9u);
      std::vector<uint8_t> dec;
      CPS2::CPS2Crypt::decrypt(unencBase.encryptedProg, dec, unencBase.keyFile);
      TEST_CHECK(readBE16(&dec[0x0100u]) == 0x4ef9u);
      TEST_CHECK(readBE32(&dec[0x0102u]) == tr.trampAddr);
      TEST_CHECK(readBE16(&dec[uCave.start]) == 0x4e75u);
    }

    fs::remove_all(tmpDir);
  }
}

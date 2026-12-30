#include "patcher/patch_injector.h"
#include "common/binary_io.h"
#include "common/crypter.h"
#include "patcher/m68k_decoder.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

PatchStats applyElfPatchToBaseSet(LoadedBaseSet &base, const CodeCave &cave,
                                  const LoadedPatchElf &patchElf) {
  if (!isProgRangeBacked(base, cave.start, cave.end)) {
    throw std::runtime_error(
        "Code cave extends into unbacked Program ROM space");
  }
  const uint32_t encByteStart = base.keyFile.lowerLimit * 2u;
  const uint32_t encByteEnd = base.keyFile.upperLimit * 2u;

  std::vector<uint8_t> patchPlain(base.decryptedProg.size(), 0xff);
  std::vector<uint8_t> patchIsCode((base.decryptedProg.size() + 1) / 2, 0);

  struct ModifiedSpan {
    uint32_t start;
    uint32_t end;
  };
  std::vector<ModifiedSpan> modifiedSpans;
  PatchStats stats{};

  uint32_t caveCursor = cave.start;
  for (const auto &seg : patchElf.loadSegments) {
    if (seg.vaddr < cave.start || seg.vaddr + seg.bytes.size() > cave.end) {
      throw std::runtime_error(
          "ELF segment exceeds available code cave bounds");
    }
    std::memcpy(&patchPlain[seg.vaddr], seg.bytes.data(), seg.bytes.size());
    if (seg.isCode) {
      for (uint32_t a = seg.vaddr; a + 1 < seg.vaddr + seg.bytes.size();
           a += 2) {
        patchIsCode[a / 2] = 1;
      }
    }
    const uint32_t segLen = static_cast<uint32_t>(seg.bytes.size());
    stats.elfBytes += segLen;
    modifiedSpans.push_back({seg.vaddr, seg.vaddr + segLen});
    caveCursor = std::max<uint32_t>(
        caveCursor, static_cast<uint32_t>((seg.vaddr + segLen + 3u) & ~3u));
  }

  for (const auto &rp : patchElf.rawPatches) {
    if (rp.bytes.empty() || !rp.isCode) {
      continue;
    }
    const uint32_t start = rp.targetAddr;
    const uint32_t end = start + static_cast<uint32_t>(rp.bytes.size());
    if (end > base.decryptedProg.size()) {
      throw std::runtime_error("Raw code patch out of program ROM bounds");
    }
    std::memcpy(&patchPlain[start], rp.bytes.data(), rp.bytes.size());
    std::memcpy(&base.decryptedProg[start], rp.bytes.data(), rp.bytes.size());
    for (uint32_t a = (start & ~1u); a + 1 < ((end + 1u) & ~1u); a += 2) {
      if (a >= encByteStart && a < encByteEnd) {
        patchIsCode[a / 2] = 1;
      }
    }
    modifiedSpans.push_back({start, end});
    stats.trampolineBytes += static_cast<uint32_t>(rp.bytes.size());
  }

  constexpr uint32_t kFlagAfterOrig = 1u << 0;
  constexpr uint32_t kFlagPrivateStack = 1u << 1;
  constexpr uint32_t kFlagSaveAllRegs = 1u << 2;
  constexpr uint32_t kFlagSkipInit = 1u << 3;
  constexpr uint32_t kFlagPassRegs = 1u << 4;
  constexpr uint32_t kFlagSkipOrig = 1u << 5;

  struct PatchedSite {
    uint32_t start;
    uint32_t end;
  };
  std::vector<PatchedSite> patchedSites;
  patchedSites.reserve(patchElf.hooks.size());

  for (const auto &hook : patchElf.hooks) {
    if ((hook.targetAddr & 1u) != 0 ||
        hook.targetAddr + 6 > base.decryptedProg.size() ||
        !isProgRangeBacked(base, hook.targetAddr, hook.targetAddr + 6)) {
      throw std::runtime_error("Hook address out of Program ROM bounds");
    }

    const bool afterOrig = (hook.flags & kFlagAfterOrig) != 0;
    const bool privateStack = (hook.flags & kFlagPrivateStack) != 0;
    const bool skipInit = (hook.flags & kFlagSkipInit) != 0;
    const bool passRegs = (hook.flags & kFlagPassRegs) != 0;
    const bool saveAll = ((hook.flags & kFlagSaveAllRegs) != 0) || passRegs;
    const bool skipOrig = (hook.flags & kFlagSkipOrig) != 0;

    if (skipOrig && afterOrig) {
      throw std::runtime_error(
          "Hook cannot combine SkipOrig and AfterOrig flags");
    }

    uint32_t stolenLen = 0;
    while (stolenLen < 6) {
      const auto inst = inspectM68kInstruction(base.decryptedProg,
                                               hook.targetAddr + stolenLen);
      if (inst.byteLen == 0) {
        throw std::runtime_error(
            "Unsupported/invalid 68000 opcode at hook site");
      }
      if (!skipOrig && inst.isPcRelative) {
        throw std::runtime_error(
            "Cannot relocate PC-relative instruction at hook site; shift hook "
            "address to a non-PC-relative instruction");
      }
      if (!skipOrig && inst.endsBlock && stolenLen + inst.byteLen < 6) {
        throw std::runtime_error(
            "Hook site hits RTS/JMP/BRA before accumulating 6 bytes");
      }
      stolenLen += inst.byteLen;
    }

    const uint32_t siteStart = hook.targetAddr;
    const uint32_t siteEnd = hook.targetAddr + stolenLen;
    for (const auto &prev : patchedSites) {
      if (siteStart < prev.end && siteEnd > prev.start) {
        char msg[160];
        std::snprintf(
            msg, sizeof(msg),
            "Hook at 0x%06X..0x%06X overlaps previously patched hook at "
            "0x%06X..0x%06X",
            siteStart, siteEnd, prev.start, prev.end);
        throw std::runtime_error(msg);
      }
    }
    patchedSites.push_back({siteStart, siteEnd});

    const uint32_t trampAddr = caveCursor;
    std::vector<uint8_t> tramp;
    tramp.reserve(128);

    if (privateStack && patchElf.hookStackTopAddr == 0) {
      throw std::runtime_error(
          "Hook specifies PrivateStack, but _cps2_hook_stack_top symbol was "
          "not found in ELF");
    }

    size_t nextPcPatchOff = 0;
    auto emitHandlerCall = [&]() {
      if (privateStack) {
        appendBE16(tramp, 0x2f08); // MOVE.L A0, -(SP)
        appendBE16(tramp, 0x41ef); // LEA 4(SP), A0
        appendBE16(tramp, 0x0004);
        const uint32_t stackBaseAddr =
            (patchElf.hookStackBaseAddr != 0)
                ? patchElf.hookStackBaseAddr
                : (patchElf.hookStackTopAddr - 2048u);
        appendBE16(tramp, 0xb1fc); // CMPA.L #hookStackTopAddr, A0
        appendBE32(tramp, patchElf.hookStackTopAddr);
        appendBE16(tramp, passRegs ? 0x620e : 0x620c); // BHI.S -> switch
        appendBE16(tramp, 0xb1fc); // CMPA.L #stackBaseAddr, A0
        appendBE32(tramp, stackBaseAddr);
        appendBE16(tramp, passRegs ? 0x6306 : 0x6304); // BLS.S -> switch
        // Already on private stack:
        if (passRegs) {
          // Leave 2-byte headroom below orig_sp so copying [sr:2][pc:4] into
          // orig_sp-6..orig_sp-1 stays disjoint from saved_caller_SP at
          // orig_sp-10..orig_sp-7.
          appendBE16(tramp, 0x558f); // SUBQ.L #2, SP
        }
        appendBE16(tramp, 0x2f08); // MOVE.L A0, -(SP)
        appendBE16(tramp, 0x6008); // BRA.S +8  -> restore A0
        // Switch to private stack:
        appendBE16(tramp, 0x2e7c); // MOVEA.L #hookStackTopAddr, SP
        appendBE32(tramp, patchElf.hookStackTopAddr);
        appendBE16(tramp, 0x2f08); // MOVE.L A0, -(SP)
        // Restore original A0 from caller stack slot (-4(A0)) before MOVEM:
        appendBE16(tramp, 0x2068); // MOVEA.L -4(A0), A0
        appendBE16(tramp, 0xfffc);
      }
      if (passRegs) {
        appendBE16(tramp, 0x2f3c); // MOVE.L #defaultNextAddr, -(SP)
        nextPcPatchOff = tramp.size();
        appendBE32(tramp, hook.targetAddr + stolenLen);
      }
      appendBE16(tramp, 0x40e7); // MOVE.W SR, -(SP)
      appendBE16(tramp, 0x48e7); // MOVEM.L D0-D7/A0-A6, -(SP)
      appendBE16(tramp, saveAll ? 0xfffe : 0xc0c0);
      if (patchElf.needsInitOnce && !skipInit && patchElf.initOnceAddr != 0) {
        if (patchElf.initSentinelAddr != 0) {
          appendBE16(tramp, 0x0cb9); // CMPI.L #0x43505332, (initSentinelAddr).L
          appendBE32(tramp, 0x43505332u);
          appendBE32(tramp, patchElf.initSentinelAddr);
          appendBE16(tramp, 0x6706); // BEQ.S +6 (skip 6-byte JSR)
        }
        appendBE16(tramp, 0x4eb9); // JSR _cps2_patch_init_once
        appendBE32(tramp, patchElf.initOnceAddr);
      }
      if (passRegs) {
        appendBE16(tramp, 0x2f0f); // MOVE.L SP, -(SP) -> passes HookRegs*
      }
      appendBE16(tramp, 0x4eb9); // JSR handlerAddr
      appendBE32(tramp, hook.handlerAddr);
      if (passRegs) {
        appendBE16(tramp, 0x588f); // ADDQ.L #4, SP
      }
      if (passRegs && privateStack) {
        // Copy modified [sr:2][pc:4] to caller stack before restoring regs and SP:
        appendBE16(tramp, 0x206f); // MOVEA.L 66(SP), A0
        appendBE16(tramp, 0x0042);
        appendBE16(tramp, 0x212f); // MOVE.L 62(SP), -(A0)
        appendBE16(tramp, 0x003e);
        appendBE16(tramp, 0x312f); // MOVE.W 60(SP), -(A0)
        appendBE16(tramp, 0x003c);
        appendBE16(tramp, 0x2f48); // MOVE.L A0, 66(SP)
        appendBE16(tramp, 0x0042);
        appendBE16(tramp, 0x4cdf); // MOVEM.L (SP)+, D0-D7/A0-A6
        appendBE16(tramp, 0x7fff);
        appendBE16(tramp, 0x2e6f); // MOVEA.L 6(SP), SP
        appendBE16(tramp, 0x0006);
        appendBE16(tramp, 0x4e77); // RTR (pops CCR + jumps to regs->pc on caller SP)
      } else if (passRegs) {
        appendBE16(tramp, 0x4cdf); // MOVEM.L (SP)+, D0-D7/A0-A6
        appendBE16(tramp, 0x7fff);
        appendBE16(tramp, 0x4e77); // RTR (pops CCR + jumps to regs->pc)
      } else {
        appendBE16(tramp, 0x4cdf); // MOVEM.L (SP)+, D0-D7/A0-A6
        appendBE16(tramp, saveAll ? 0x7fff : 0x0303);
        appendBE16(tramp, 0x44df); // MOVE.W (SP)+, CCR
        if (privateStack) {
          appendBE16(tramp, 0x2e5f); // MOVEA.L (SP)+, SP
        }
      }
    };

    auto emitStolenBytes = [&]() {
      tramp.insert(tramp.end(), base.decryptedProg.begin() + hook.targetAddr,
                   base.decryptedProg.begin() + hook.targetAddr + stolenLen);
    };

    if (afterOrig) {
      emitStolenBytes();
      emitHandlerCall();
      if (!passRegs) {
        appendBE16(tramp, 0x4ef9);
        appendBE32(tramp, hook.targetAddr + stolenLen);
      }
    } else {
      emitHandlerCall();
      if (!skipOrig) {
        if (passRegs) {
          // Return from handler via RTR directly into the relocated stolen bytes
          writeBE32(tramp, nextPcPatchOff,
                    trampAddr + static_cast<uint32_t>(tramp.size()));
        }
        emitStolenBytes();
        appendBE16(tramp, 0x4ef9);
        appendBE32(tramp, hook.targetAddr + stolenLen);
      } else if (!passRegs) {
        appendBE16(tramp, 0x4ef9);
        appendBE32(tramp, hook.targetAddr + stolenLen);
      }
    }

    if (trampAddr + tramp.size() > cave.end) {
      throw std::runtime_error(
          "Out of code cave space while emitting trampolines");
    }

    std::memcpy(&patchPlain[trampAddr], tramp.data(), tramp.size());
    for (uint32_t a = trampAddr; a + 1 < trampAddr + tramp.size(); a += 2) {
      patchIsCode[a / 2] = 1;
    }
    modifiedSpans.push_back(
        {trampAddr, static_cast<uint32_t>(trampAddr + tramp.size())});
    stats.trampolines.push_back({hook.targetAddr, hook.handlerAddr, trampAddr,
                                 static_cast<uint32_t>(tramp.size())});
    caveCursor = static_cast<uint32_t>((trampAddr + tramp.size() + 3u) & ~3u);

    writeBE16(patchPlain, hook.targetAddr + 0, 0x4ef9);
    writeBE32(patchPlain, hook.targetAddr + 2, trampAddr);
    for (uint32_t p = 6; p < stolenLen; p += 2) {
      writeBE16(patchPlain, hook.targetAddr + p, 0x4e71);
    }
    for (uint32_t a = hook.targetAddr; a < hook.targetAddr + stolenLen;
         a += 2) {
      patchIsCode[a / 2] = 1;
    }
    modifiedSpans.push_back({hook.targetAddr, hook.targetAddr + stolenLen});
    stats.trampolineBytes += static_cast<uint32_t>(tramp.size()) + stolenLen;
  }

  std::vector<uint8_t> patchEncrypted;
  CPS2::CPS2Crypt::encrypt(patchPlain, patchEncrypted, base.keyFile,
                           patchIsCode);

  for (const auto &span : modifiedSpans) {
    std::memcpy(&base.encryptedProg[span.start], &patchEncrypted[span.start],
                span.end - span.start);
  }

  // Apply raw unencrypted data patches directly (data space reads on CPS2
  // bypass opcode decryption, e.g. splash strings, palettes, and tables).
  for (const auto &rp : patchElf.rawPatches) {
    if (rp.bytes.empty() || rp.isCode) {
      continue;
    }
    const uint32_t start = rp.targetAddr;
    const uint32_t end = start + static_cast<uint32_t>(rp.bytes.size());
    if (end > base.encryptedProg.size()) {
      throw std::runtime_error("Raw data patch out of program ROM bounds");
    }
    std::memcpy(&base.encryptedProg[start], rp.bytes.data(), rp.bytes.size());
    std::memcpy(&base.decryptedProg[start], rp.bytes.data(), rp.bytes.size());
    stats.trampolineBytes += static_cast<uint32_t>(rp.bytes.size());
  }

  return stats;
}

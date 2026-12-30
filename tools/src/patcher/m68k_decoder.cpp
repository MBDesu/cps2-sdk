#include "patcher/m68k_decoder.h"
#include "common/binary_io.h"

namespace {

int m68kEaExtensionBytes(uint8_t mode, uint8_t reg, uint8_t opSizeBytes,
                         bool &isPcRel) {
  switch (mode) {
  case 0:
  case 1:
  case 2:
  case 3:
  case 4:
    return 0;
  case 5:
  case 6:
    return 2;
  case 7:
    switch (reg) {
    case 0:
      return 2;
    case 1:
      return 4;
    case 2:
    case 3:
      isPcRel = true;
      return 2;
    case 4:
      return (opSizeBytes == 4) ? 4 : 2;
    default:
      return -1;
    }
  default:
    return -1;
  }
}

} // namespace

DecodedM68kInst inspectM68kInstruction(std::span<const uint8_t> rom,
                                       uint32_t addr) {
  if (addr + 2 > rom.size() || (addr & 1u) != 0) {
    return {};
  }

  const uint16_t op = readBE16(&rom[addr]);
  const uint8_t hi4 = (op >> 12) & 0x0f;
  const uint8_t dstReg = (op >> 9) & 0x07;
  const uint8_t opMode = (op >> 6) & 0x07;
  const uint8_t eaMode = (op >> 3) & 0x07;
  const uint8_t eaReg = op & 0x07;

  DecodedM68kInst res{};

  auto checkAbsWordAccess = [&](uint8_t mode, uint8_t reg, uint8_t sizeBytes,
                                uint32_t extOff) {
    if (sizeBytes < 2 || mode != 7) {
      return;
    }
    if (reg == 0 && addr + extOff + 2 <= rom.size()) {
      const int16_t abs16 = static_cast<int16_t>(readBE16(&rom[addr + extOff]));
      if ((abs16 & 1) != 0) {
        res.hasOddWordAccess = true;
        res.oddAccessAddr = static_cast<uint32_t>(static_cast<int32_t>(abs16));
      }
    } else if (reg == 1 && addr + extOff + 4 <= rom.size()) {
      const uint32_t abs32 = readBE32(&rom[addr + extOff]);
      if ((abs32 & 1u) != 0u) {
        res.hasOddWordAccess = true;
        res.oddAccessAddr = abs32;
      }
    }
  };

  auto finishEa = [&](uint8_t sizeBytes,
                      int extraFixed = 0) -> DecodedM68kInst {
    const int ext =
        m68kEaExtensionBytes(eaMode, eaReg, sizeBytes, res.isPcRelative);
    if (ext < 0)
      return {};
    checkAbsWordAccess(eaMode, eaReg, sizeBytes,
                       static_cast<uint32_t>(2 + extraFixed));
    res.byteLen = static_cast<uint8_t>(2 + extraFixed + ext);
    return res;
  };

  switch (hi4) {
  case 0x0: {
    if ((op & 0x0138) == 0x0108) {
      res.byteLen = 4;
      return res;
    }
    if ((op & 0x0100) != 0) {
      return finishEa(1);
    }
    const uint8_t sub = (op >> 9) & 0x07;
    if (sub == 4) {
      return finishEa(1, 2);
    }
    const uint8_t szBits = (op >> 6) & 0x03;
    if (szBits == 3)
      return {};
    const uint8_t szBytes = (szBits == 0) ? 1 : (szBits == 1) ? 2 : 4;
    const int immBytes = (szBytes == 4) ? 4 : 2;
    if (eaMode == 7 && eaReg == 4) {
      res.byteLen = 4;
      return res;
    }
    return finishEa(szBytes, immBytes);
  }

  case 0x1:
  case 0x2:
  case 0x3: {
    const uint8_t szBytes = (hi4 == 1) ? 1 : (hi4 == 3) ? 2 : 4;
    const int srcExt =
        m68kEaExtensionBytes(eaMode, eaReg, szBytes, res.isPcRelative);
    const int dstExt =
        m68kEaExtensionBytes(opMode, dstReg, szBytes, res.isPcRelative);
    if (srcExt < 0 || dstExt < 0)
      return {};
    checkAbsWordAccess(eaMode, eaReg, szBytes, 2u);
    checkAbsWordAccess(opMode, dstReg, szBytes,
                       static_cast<uint32_t>(2 + srcExt));
    res.byteLen = static_cast<uint8_t>(2 + srcExt + dstExt);
    return res;
  }

  case 0x4: {
    if (op == 0x4e71 || op == 0x4e70 || op == 0x4e72 || op == 0x4e76) {
      res.byteLen = (op == 0x4e72) ? 4 : 2;
      return res;
    }
    if (op == 0x4e73 || op == 0x4e75 || op == 0x4e77) {
      res.byteLen = 2;
      res.endsBlock = true;
      return res;
    }
    if ((op & 0xfff0) == 0x4e40) {
      res.byteLen = 2;
      res.endsBlock = true;
      return res;
    }
    if ((op & 0xfff8) == 0x4e50) {
      res.byteLen = 4;
      return res;
    }
    if ((op & 0xfff8) == 0x4e58 || (op & 0xfff8) == 0x4e60 ||
        (op & 0xfff8) == 0x4e68) {
      res.byteLen = 2;
      return res;
    }
    if ((op & 0xffc0) == 0x4e80)
      return finishEa(2);
    if ((op & 0xffc0) == 0x4ec0) {
      res.endsBlock = true;
      return finishEa(2);
    }
    if ((op & 0xfb80) == 0x4880 && eaMode >= 2)
      return finishEa(2, 2);
    if ((op & 0xf1c0) == 0x41c0)
      return finishEa(0);
    if ((op & 0xffc0) == 0x4840 && eaMode >= 2)
      return finishEa(0);
    if ((op & 0xf1c0) == 0x4180)
      return finishEa(2);
    if ((op & 0xffc0) == 0x4ac0)
      return finishEa(1); // TAS.B

    const uint8_t szBits = (op >> 6) & 0x03;
    const uint8_t szBytes =
        (szBits == 0) ? 1 : (szBits == 1 || szBits == 3) ? 2 : 4;
    return finishEa(szBytes);
  }

  case 0x5: {
    if ((op & 0x00f8) == 0x00c8) {
      res.byteLen = 4;
      res.isPcRelative = true;
      return res;
    }
    if ((op & 0x00c0) == 0x00c0)
      return finishEa(1);
    const uint8_t szBits = (op >> 6) & 0x03;
    const uint8_t szBytes = (szBits == 0) ? 1 : (szBits == 1) ? 2 : 4;
    return finishEa(szBytes);
  }

  case 0x6: {
    const uint8_t disp8 = op & 0xff;
    res.byteLen = (disp8 == 0x00) ? 4 : 2;
    res.isPcRelative = true;
    if (((op >> 8) & 0x0f) == 0x0)
      res.endsBlock = true;
    return res;
  }

  case 0x7:
    res.byteLen = 2;
    return res;

  case 0x8:
  case 0x9:
  case 0xb:
  case 0xc:
  case 0xd: {
    if ((hi4 == 0x9 || hi4 == 0xd) && (opMode == 3 || opMode == 7)) {
      return finishEa((opMode == 3) ? 2 : 4);
    }
    if (hi4 == 0xb && (opMode == 3 || opMode == 7)) {
      return finishEa((opMode == 3) ? 2 : 4);
    }
    if ((hi4 == 0x8 || hi4 == 0xc) && (opMode == 3 || opMode == 7)) {
      return finishEa(2);
    }
    if ((op & 0x0130) == 0x0100 && (eaMode == 0 || eaMode == 1)) {
      res.byteLen = 2;
      return res;
    }
    const uint8_t szBits = opMode & 0x03;
    const uint8_t szBytes = (szBits == 0) ? 1 : (szBits == 1) ? 2 : 4;
    return finishEa(szBytes);
  }

  case 0xe: {
    if (((op >> 6) & 0x03) == 3)
      return finishEa(2);
    res.byteLen = 2;
    return res;
  }

  default:
    return {};
  }
}

#include "patcher/m68k_decoder.h"
#include "test_harness.h"

#include <vector>

void runM68kDecoderTests() {
  std::vector<uint8_t> rom = {
      0x4e, 0x71,                         // 0x00: NOP (2 bytes)
      0x70, 0x2a,                         // 0x02: MOVEQ #42, D0 (2 bytes)
      0x4e, 0xf9, 0x00, 0x01, 0x23, 0x46, // 0x04: JMP $012346.L (6 bytes, endsBlock)
      0x41, 0xfa, 0x00, 0x10,             // 0x0A: LEA ($10,PC), A0 (4 bytes, isPcRelative)
      0x60, 0xfe,                         // 0x0E: BRA.S *-2 (2 bytes, endsBlock, isPcRelative)
      0x4e, 0x75,                         // 0x10: RTS (2 bytes, endsBlock)
      0x00, 0x79, 0x00, 0x01, 0x00, 0xff, 0x80, 0x00, // 0x12: ORI.W #$01, $FF8000 (8 bytes?) -> check normal MOVE.W
  };
  // Append MOVE.W #$1234, D0 (4 bytes)
  rom.insert(rom.end(), {0x30, 0x3c, 0x12, 0x34});

  const auto nopInst = inspectM68kInstruction(rom, 0x00);
  TEST_CHECK(nopInst.byteLen == 2);
  TEST_CHECK(!nopInst.isPcRelative);
  TEST_CHECK(!nopInst.endsBlock);

  const auto moveqInst = inspectM68kInstruction(rom, 0x02);
  TEST_CHECK(moveqInst.byteLen == 2);

  const auto jmpInst = inspectM68kInstruction(rom, 0x04);
  TEST_CHECK(jmpInst.byteLen == 6);
  TEST_CHECK(jmpInst.endsBlock);

  const auto leaPcInst = inspectM68kInstruction(rom, 0x0A);
  TEST_CHECK(leaPcInst.byteLen == 4);
  TEST_CHECK(leaPcInst.isPcRelative);

  const auto braInst = inspectM68kInstruction(rom, 0x0E);
  TEST_CHECK(braInst.byteLen == 2);
  TEST_CHECK(braInst.isPcRelative);
  TEST_CHECK(braInst.endsBlock);

  const auto rtsInst = inspectM68kInstruction(rom, 0x10);
  TEST_CHECK(rtsInst.byteLen == 2);
  TEST_CHECK(rtsInst.endsBlock);
}

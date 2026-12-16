#include "test_harness.h"

#include <cstdio>

void runAudioSeqTests();
void runCrypterTests();
void runGfxCodecTests();
void runHomebrewMraTests();
void runM68kDecoderTests();
void runPatchInjectorTests();
void runPerfAuditTests();

int main() {
  runAudioSeqTests();
  runCrypterTests();
  runGfxCodecTests();
  runHomebrewMraTests();
  runM68kDecoderTests();
  runPatchInjectorTests();
  runPerfAuditTests();

  if (cps2_test::failureCount() != 0) {
    std::fprintf(stderr, "%d test check(s) FAILED\n",
                 cps2_test::failureCount());
    return 1;
  }
  std::printf("All cps2_tools_tests passed!\n");
  return 0;
}

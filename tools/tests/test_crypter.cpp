#include "common/crypter.h"
#include "test_harness.h"

#include <vector>

void runCrypterTests() {
  const auto keyBytes = CPS2::CPS2Crypt::encodeKey(0xe0cd5881u, 0x71babb70u, 0x100000u);
  const auto key = CPS2::CPS2Crypt::parseKeyBytes(keyBytes);
  TEST_CHECK(key.masterKey[0] == 0xe0cd5881u);
  TEST_CHECK(key.masterKey[1] == 0x71babb70u);
  TEST_CHECK(key.lowerLimit == 0u);
  TEST_CHECK(key.upperLimit == 0x80000u); // upperByteLimit / 2 in 16-bit words

  std::vector<uint8_t> plain(0x400, 0xaa);
  // Put recognizable opcodes and data words inside and past the encrypted range.
  for (size_t i = 0; i < plain.size(); i += 2) {
    plain[i] = static_cast<uint8_t>((i >> 8) ^ 0x4e);
    plain[i + 1] = static_cast<uint8_t>(i & 0xff);
  }
  std::vector<uint8_t> isCode(plain.size() / 2, 0);
  isCode[0x100 / 2] = 1;
  isCode[0x102 / 2] = 1;
  isCode[0x200 / 2] = 1;

  std::vector<uint8_t> encrypted;
  CPS2::CPS2Crypt::encrypt(plain, encrypted, key, isCode);
  TEST_CHECK(encrypted.size() == plain.size());
  // Data words outside isCode remain plaintext.
  TEST_CHECK(encrypted[0x104] == plain[0x104]);
  TEST_CHECK(encrypted[0x105] == plain[0x105]);

  std::vector<uint8_t> decrypted;
  CPS2::CPS2Crypt::decrypt(encrypted, decrypted, key);
  TEST_CHECK(decrypted.size() == plain.size());
  TEST_CHECK(decrypted[0x100] == plain[0x100]);
  TEST_CHECK(decrypted[0x101] == plain[0x101]);
  TEST_CHECK(decrypted[0x102] == plain[0x102]);
  TEST_CHECK(decrypted[0x103] == plain[0x103]);
  TEST_CHECK(decrypted[0x200] == plain[0x200]);
  TEST_CHECK(decrypted[0x201] == plain[0x201]);
}

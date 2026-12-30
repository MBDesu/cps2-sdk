#include "common/assets_header.h"
#include "common/binary_io.h"
#include "packer/audio_packer.h"
#include "packer/seq_converter.h"
#include "test_harness.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

void writeLE16(std::vector<uint8_t> &buf, size_t off, uint16_t val) {
  buf[off + 0] = static_cast<uint8_t>(val & 0xffu);
  buf[off + 1] = static_cast<uint8_t>((val >> 8) & 0xffu);
}

void writeLE32(std::vector<uint8_t> &buf, size_t off, uint32_t val) {
  buf[off + 0] = static_cast<uint8_t>(val & 0xffu);
  buf[off + 1] = static_cast<uint8_t>((val >> 8) & 0xffu);
  buf[off + 2] = static_cast<uint8_t>((val >> 16) & 0xffu);
  buf[off + 3] = static_cast<uint8_t>((val >> 24) & 0xffu);
}

void writeTestWav16Stereo(const fs::path &path, uint32_t sampleRate,
                          double freqHz, double durationSec) {
  const size_t frames = static_cast<size_t>(std::llround(durationSec * sampleRate));
  const uint32_t dataBytes = static_cast<uint32_t>(frames * 4u);
  std::vector<uint8_t> wav(44u + dataBytes, 0u);
  std::memcpy(wav.data() + 0u, "RIFF", 4);
  writeLE32(wav, 4u, 36u + dataBytes);
  std::memcpy(wav.data() + 8u, "WAVE", 4);
  std::memcpy(wav.data() + 12u, "fmt ", 4);
  writeLE32(wav, 16u, 16u);
  writeLE16(wav, 20u, 1u); // PCM
  writeLE16(wav, 22u, 2u); // stereo
  writeLE32(wav, 24u, sampleRate);
  writeLE32(wav, 28u, sampleRate * 4u);
  writeLE16(wav, 32u, 4u);
  writeLE16(wav, 34u, 16u);
  std::memcpy(wav.data() + 36u, "data", 4);
  writeLE32(wav, 40u, dataBytes);

  constexpr double kTwoPi = 6.28318530717958647692;
  for (size_t i = 0; i < frames; ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(sampleRate);
    const int16_t s = static_cast<int16_t>(
        std::lround(0.7 * std::sin(kTwoPi * freqHz * t) * 32767.0));
    const size_t off = 44u + i * 4u;
    writeLE16(wav, off + 0u, static_cast<uint16_t>(s));
    writeLE16(wav, off + 2u, static_cast<uint16_t>(s));
  }
  std::ofstream ofs(path, std::ios::binary);
  ofs.write(reinterpret_cast<const char *>(wav.data()),
            static_cast<std::streamsize>(wav.size()));
}

void writeBE16(std::vector<uint8_t> &buf, size_t off, uint16_t val) {
  buf[off + 0] = static_cast<uint8_t>((val >> 8) & 0xffu);
  buf[off + 1] = static_cast<uint8_t>(val & 0xffu);
}

void writeModCell(std::vector<uint8_t> &buf, size_t off, uint8_t sample,
                  uint16_t period, uint8_t eff, uint8_t arg) {
  buf[off + 0] = static_cast<uint8_t>((sample & 0xf0u) | ((period >> 8) & 0x0fu));
  buf[off + 1] = static_cast<uint8_t>(period & 0xffu);
  buf[off + 2] = static_cast<uint8_t>(((sample & 0x0fu) << 4) | (eff & 0x0fu));
  buf[off + 3] = arg;
}

void testPitchHelpers() {
  // ProTracker PAL period 428 (C-2/C-4) -> ~1412
  const uint16_t p428 = modPeriodToQSoundPitch(428, 0);
  TEST_CHECK(p428 >= 1410u && p428 <= 1415u);

  const uint16_t pFtPlus = modPeriodToQSoundPitch(428, 4);
  const uint16_t pFtMinus = modPeriodToQSoundPitch(428, -4);
  TEST_CHECK(pFtPlus > p428);
  TEST_CHECK(pFtMinus < p428);

  TEST_CHECK(noteNameToQSoundPitch("C-4") == 0x1000u);
  TEST_CHECK(noteNameToQSoundPitch("C-5") == 0x2000u);
  TEST_CHECK(noteNameToQSoundPitch("C-3") == 0x0800u);
  const uint16_t a4 = noteNameToQSoundPitch("A-4");
  TEST_CHECK(a4 >= 6887u && a4 <= 6891u);
}

void testSyntheticModConversion() {
  const fs::path tmpMod = fs::temp_directory_path() / "cps2_test_seq.mod";

  // 20-byte title + 31 * 30-byte sample headers + 2 + 128 + 4 ("M.K.") = 1084 bytes
  // 1 pattern = 64 * 4 * 4 = 1024 bytes
  // Sample 1: 64 bytes (looped at offset 16, length 48)
  // Sample 2: 32 bytes (unlooped)
  constexpr size_t kModHeader = 1084u;
  constexpr size_t kPatSize = 64u * 4u * 4u;
  constexpr size_t kSmp1Len = 64u;
  constexpr size_t kSmp2Len = 32u;
  std::vector<uint8_t> mod(kModHeader + kPatSize + kSmp1Len + kSmp2Len, 0x00u);

  std::memcpy(mod.data(), "SYNTH_TEST", 10);

  // Sample 1 header at offset 20
  writeBE16(mod, 20u + 22u, static_cast<uint16_t>(kSmp1Len / 2u));
  mod[20u + 24u] = 0u;  // finetune
  mod[20u + 25u] = 64u; // max vol
  writeBE16(mod, 20u + 26u, 8u);  // repeat offset = 16 bytes
  writeBE16(mod, 20u + 28u, 24u); // repeat len = 48 bytes

  // Sample 2 header at offset 50
  writeBE16(mod, 50u + 22u, static_cast<uint16_t>(kSmp2Len / 2u));
  mod[50u + 24u] = 0u;
  mod[50u + 25u] = 48u;
  writeBE16(mod, 50u + 26u, 0u);
  writeBE16(mod, 50u + 28u, 1u); // unlooped (repLen = 2 bytes)

  mod[950] = 1u; // songLen = 1 order
  mod[951] = 0u; // restart = 0
  mod[952] = 0u; // pattern 0
  std::memcpy(mod.data() + 1080u, "M.K.", 4);

  // Row 0: Ch0 sample 1 period 428 + pan 0x20 (820), Ch1 sample 2 period 320 + vol 32 (C20)
  writeModCell(mod, kModHeader + 0u, 1u, 428u, 0x08u, 0x20u);
  writeModCell(mod, kModHeader + 4u, 2u, 320u, 0x0Cu, 32u);
  // Row 1: Ch0 note cut (EC0) + speed=4 (ch2 F04) + pattern break to row 0 (ch3 D00)
  writeModCell(mod, kModHeader + 16u + 0u, 0u, 0u, 0x0Eu, 0xC0u);
  writeModCell(mod, kModHeader + 16u + 8u, 0u, 0u, 0x0Fu, 4u);
  writeModCell(mod, kModHeader + 16u + 12u, 0u, 0u, 0x0Du, 0x00u);

  for (size_t i = 0; i < kSmp1Len; ++i) {
    mod[kModHeader + kPatSize + i] = static_cast<uint8_t>((i & 1u) ? 40 : -40);
  }
  for (size_t i = 0; i < kSmp2Len; ++i) {
    mod[kModHeader + kPatSize + kSmp1Len + i] = static_cast<uint8_t>(20);
  }

  {
    std::ofstream ofs(tmpMod, std::ios::binary);
    ofs.write(reinterpret_cast<const char *>(mod.data()),
              static_cast<std::streamsize>(mod.size()));
  }

  PackedAudioSet audioSet;
  const SeqProgram prog = convertModToSequence(tmpMod, "MOD_TEST", audioSet);
  fs::remove(tmpMod);

  TEST_CHECK(audioSet.sounds.size() == 2u);
  TEST_CHECK(audioSet.sounds[0].loopLen == 48u);
  TEST_CHECK(audioSet.sounds[1].loopLen == 1u);
  TEST_CHECK(prog.loop);
  TEST_CHECK(!prog.events.empty());

  bool sawNote0 = false;
  bool sawNote1 = false;
  bool sawOff0 = false;
  bool sawWait = false;
  for (const auto &ev : prog.events) {
    if (!ev.bytes.empty()) {
      if (ev.bytes[0] == 0x10u) sawNote0 = true;
      if (ev.bytes[0] == 0x11u) sawNote1 = true;
      if (ev.bytes[0] == 0x20u) sawOff0 = true;
      if (ev.bytes[0] == 0x02u) sawWait = true;
    }
  }
  TEST_CHECK(sawNote0 && sawNote1 && sawOff0 && sawWait);

  const auto layout = layoutSequencesInBanks({prog});
  TEST_CHECK(layout.sequences.size() == 1u);
  TEST_CHECK(layout.sequences[0].bank == 0u);
  TEST_CHECK(layout.sequences[0].addr == 0x8000u);
  const auto &b0 = layout.bankBytes[0];
  TEST_CHECK(b0.size() >= 3u);
  TEST_CHECK(b0[b0.size() - 3u] == 0x01u); // Jump loop
  TEST_CHECK(b0[b0.size() - 2u] == 0x00u);
  TEST_CHECK(b0[b0.size() - 1u] == 0x80u);
}

void testJsonSeqAndRomWrite() {
  const fs::path tmpDir =
      fs::temp_directory_path() / "cps2_test_seq_json_dir";
  fs::create_directories(tmpDir);
  const fs::path jsonPath = tmpDir / "tune.seq.json";

  {
    std::ofstream ofs(jsonPath);
    ofs << R"({
  "ticks_per_row": 15,
  "loop": true,
  "instruments": {
    "lead": { "sample": "CHIME", "vol": 100, "pan": 16 }
  },
  "steps": [
    { "notes": [
      { "ch": 0, "inst": "lead", "note": "C-4" },
      { "ch": 1, "inst": "lead", "note": "E-4" }
    ], "wait": 15 },
    { "ch": 0, "note": "OFF", "wait": 15 }
  ]
})";
  }

  PackedAudioSet audioSet;
  PackedSound chime;
  chime.isBgm = false;
  chime.symbol = "CHIME";
  chime.id = 1u;
  audioSet.sounds.push_back(chime);
  audioSet.qsoundBytes.resize(0x200u, 0u);

  const SeqProgram prog = convertJsonToSequence(jsonPath, "MELODY", audioSet);
  auto layout = layoutSequencesInBanks({prog});
  audioSet.sequences = std::move(layout.sequences);
  audioSet.seqBankBytes = std::move(layout.bankBytes);

  writeZ80AndQSoundRoms(audioSet, {}, tmpDir, "testrom");
  const auto rom01 = readFile(tmpDir / "testrom.01");
  fs::remove_all(tmpDir);

  TEST_CHECK(rom01.size() == 0x20000u);
  TEST_CHECK(rom01[0x1800u + 0u] == 0x00u); // bank 0
  TEST_CHECK(rom01[0x1800u + 1u] == 0x00u); // addrLo
  TEST_CHECK(rom01[0x1800u + 2u] == 0x80u); // addrHi
  TEST_CHECK(rom01[0x1800u + 3u] == 0x01u); // loop flag

  // Bytecode starts at 0x10000 inside .01
  TEST_CHECK(rom01[0x10000u] == 0x10u); // ch 0 note-on
  TEST_CHECK(rom01[0x10001u] == 0x01u); // CHIME id = 1
  TEST_CHECK(rom01[0x10002u] == 0x10u); // C-4 pitch hi
  TEST_CHECK(rom01[0x10003u] == 0x00u); // C-4 pitch lo
}

void testMultiBankOverflow() {
  SeqProgram big;
  big.symbol = "BIG";
  big.loop = true;
  big.loopEventIndex = 0u;
  // 3400 * 6 bytes = 20,400 bytes -> spans bank 0 (16 KB) into bank 1
  for (int i = 0; i < 3400; ++i) {
    big.events.push_back({{0x10u, 0x01u, 0x10u, 0x00u, 0x7fu, 0x10u}});
  }

  const auto layout = layoutSequencesInBanks({big});
  TEST_CHECK(layout.sequences.size() == 1u);
  TEST_CHECK(layout.sequences[0].bank == 0u);
  TEST_CHECK(!layout.bankBytes[0].empty());
  TEST_CHECK(!layout.bankBytes[1].empty());

  const auto &b0 = layout.bankBytes[0];
  TEST_CHECK(b0.size() <= 0x4000u);
  TEST_CHECK(b0.size() >= 4u);
  // Bank 0 must end with bank jump 0x04 -> bank 1 @ 0x8000
  TEST_CHECK(b0[b0.size() - 4u] == 0x04u);
  TEST_CHECK(b0[b0.size() - 3u] == 0x01u);
  TEST_CHECK(b0[b0.size() - 2u] == 0x00u);
  TEST_CHECK(b0[b0.size() - 1u] == 0x80u);

  const auto &b1 = layout.bankBytes[1];
  TEST_CHECK(b1.size() >= 4u);
  // Bank 1 must loop back to bank 0 @ 0x8000 via 0x04
  TEST_CHECK(b1[b1.size() - 4u] == 0x04u);
  TEST_CHECK(b1[b1.size() - 3u] == 0x00u);
  TEST_CHECK(b1[b1.size() - 2u] == 0x00u);
  TEST_CHECK(b1[b1.size() - 1u] == 0x80u);
}

void testWavResamplingAndBgmChunks() {
  const fs::path tmpDir = fs::temp_directory_path() / "cps2_test_wav_bgm_dir";
  fs::create_directories(tmpDir);
  const fs::path longWav = tmpDir / "long_48k.wav";
  const fs::path midWav = tmpDir / "mid_48k.wav";
  const fs::path shortWav = tmpDir / "short_44k.wav";

  writeTestWav16Stereo(longWav, 48000u, 1000.0, 3.0);
  writeTestWav16Stereo(midWav, 48000u, 1000.0, 2.0);
  writeTestWav16Stereo(shortWav, 44100u, 880.0, 0.5);

  const PackedAudioSet longSet =
      packQSoundAudio({WavSpec{true, "BGM_LONG", longWav, false, 0.0}}, {});
  TEST_CHECK(longSet.sounds.size() == 1u);
  const PackedSound &psLong = longSet.sounds[0];
  TEST_CHECK(psLong.chunkCount == 2u);
  TEST_CHECK(psLong.startAddr == 0x8000u);
  TEST_CHECK(psLong.endAddr == 0x7ee8u);
  TEST_CHECK(psLong.lastTicks == 74u);
  TEST_CHECK(psLong.lastEndAddr ==
             static_cast<uint16_t>((0x8000u + 7115u + 256u) & 0xffffu));
  TEST_CHECK(longSet.qsoundBytes.size() == 0x20000u);

  for (size_t i = 0; i < 256u; ++i) {
    TEST_CHECK(longSet.qsoundBytes[(0x8000u + 65000u + i) & 0xffffu] ==
               longSet.qsoundBytes[0x10000u + ((0x8000u + i) & 0xffffu)]);
  }

  int peak = 0;
  for (size_t i = 100u; i < 200u; ++i) {
    const int s = static_cast<int8_t>(longSet.qsoundBytes[0x8000u + i]);
    if (s < 0 ? -s > peak : s > peak) {
      peak = (s < 0) ? -s : s;
    }
  }
  TEST_CHECK(peak >= 70 && peak <= 105);

  const PackedAudioSet midSet =
      packQSoundAudio({WavSpec{true, "BGM_MID", midWav, false, 0.0}}, {});
  TEST_CHECK(midSet.sounds.size() == 1u);
  const PackedSound &psMid = midSet.sounds[0];
  TEST_CHECK(psMid.chunkCount == 1u);
  TEST_CHECK(psMid.startAddr == 0x8000u);
  TEST_CHECK(psMid.lastTicks == 500u);
  TEST_CHECK(psMid.endAddr ==
             static_cast<uint16_t>((0x8000u + 48077u + 256u) & 0xffffu));

  const PackedAudioSet shortSet =
      packQSoundAudio({WavSpec{true, "BGM_SHORT", shortWav, false, 0.0}}, {});
  fs::remove_all(tmpDir);

  TEST_CHECK(shortSet.sounds.size() == 1u);
  const PackedSound &psShort = shortSet.sounds[0];
  TEST_CHECK(psShort.chunkCount == 1u);
  TEST_CHECK(psShort.lastTicks == 0u);
  TEST_CHECK(psShort.endAddr == static_cast<uint16_t>(psShort.startAddr + 12019u));
  TEST_CHECK(psShort.loopLen == 12019u);
  for (size_t i = 0; i < 16u; ++i) {
    TEST_CHECK(shortSet.qsoundBytes[psShort.endAddr + i] ==
               shortSet.qsoundBytes[psShort.startAddr + i]);
  }
}

void testHighSampleIdsAndBounds() {
  const fs::path tmpDir =
      fs::temp_directory_path() / "cps2_test_high_sample_ids_dir";
  fs::create_directories(tmpDir);

  PackedAudioSet audioSet;
  audioSet.qsoundBytes.resize(0x200u, 0u);

  PackedSound bgm400;
  bgm400.isBgm = true;
  bgm400.symbol = "BGM_HIGH";
  bgm400.id = 400u; // 0x190 -> BGM cmd 0x390
  bgm400.bank = 0x8002u;
  bgm400.startAddr = 0x8000u;
  bgm400.endAddr = 0x7ee8u;
  bgm400.loopLen = 0x0001u;
  bgm400.pitch = 0x1000u;
  bgm400.chunkCount = 2u;
  bgm400.lastEndAddr = 0x9123u;
  bgm400.lastTicks = 0x0145u;
  bgm400.loopChunk = 1u;
  bgm400.hasCustomLoop = true;
  bgm400.loopStartAddr = 0x8456u;
  bgm400.loopFirstTicks = 0x0210u;

  PackedSound sfx511;
  sfx511.isBgm = false;
  sfx511.symbol = "SFX_MAX";
  sfx511.id = 511u; // 0x1FF
  sfx511.bank = 0x8001u;
  sfx511.startAddr = 0x1200u;
  sfx511.endAddr = 0x1a34u;
  sfx511.loopLen = 0x0001u;
  sfx511.pitch = 0x0800u;
  sfx511.chunkCount = 1u;
  sfx511.lastEndAddr = 0x1a34u;
  sfx511.lastTicks = 0u;

  audioSet.sounds.push_back(bgm400);
  audioSet.sounds.push_back(sfx511);

  writeZ80AndQSoundRoms(audioSet, {}, tmpDir, "highrom");
  const auto rom01 = readFile(tmpDir / "highrom.01");

  TEST_CHECK(rom01.size() == 0x20000u);
  const size_t off400 = 0x2000u + 400u * 16u;
  TEST_CHECK(rom01[off400 + 0u] == 0x80u);
  TEST_CHECK(rom01[off400 + 1u] == 0x00u);
  TEST_CHECK(rom01[off400 + 8u] == 0x80u);
  TEST_CHECK(rom01[off400 + 9u] == 0x02u);
  TEST_CHECK(rom01[off400 + 10u] == 2u);
  TEST_CHECK(rom01[off400 + 15u] == 1u);

  const size_t ext400 = 0x4000u + 400u * 4u;
  TEST_CHECK(rom01[ext400 + 0u] == 0x84u);
  TEST_CHECK(rom01[ext400 + 1u] == 0x56u);
  TEST_CHECK(rom01[ext400 + 2u] == 0x02u);
  TEST_CHECK(rom01[ext400 + 3u] == 0x10u);

  const size_t off511 = 0x2000u + 511u * 16u;
  TEST_CHECK(rom01[off511 + 0u] == 0x12u);
  TEST_CHECK(rom01[off511 + 1u] == 0x00u);
  TEST_CHECK(rom01[off511 + 2u] == 0x1au);
  TEST_CHECK(rom01[off511 + 3u] == 0x34u);
  TEST_CHECK(rom01[off511 + 6u] == 0x08u);
  TEST_CHECK(rom01[off511 + 7u] == 0x00u);
  TEST_CHECK(rom01[off511 + 8u] == 0x80u);
  TEST_CHECK(rom01[off511 + 9u] == 0x01u);

  const fs::path hdrPath = tmpDir / "assets.h";
  writeAssetsHeader(hdrPath, {}, audioSet.headerEntries());
  std::ifstream ifs(hdrPath);
  const std::string hdrText((std::istreambuf_iterator<char>(ifs)),
                            std::istreambuf_iterator<char>());
  TEST_CHECK(hdrText.find("#define BGM_HIGH_ID 0x390u") != std::string::npos);
  TEST_CHECK(hdrText.find("#define SFX_MAX_ID 0x1FFu") != std::string::npos);

  const fs::path halfWav = tmpDir / "voice_12k.wav";
  writeTestWav16Stereo(halfWav, 12019u, 440.0, 2.0);
  const PackedAudioSet halfSet =
      packQSoundAudio({WavSpec{false, "VO_HALF", halfWav, false, 0.0}}, {});
  TEST_CHECK(halfSet.sounds.size() == 1u);
  TEST_CHECK(halfSet.sounds[0].pitch == 0x0800u);
  TEST_CHECK(halfSet.sounds[0].endAddr > 20000u);

  std::vector<WavSpec> tooMany(512u);
  bool threw = false;
  try {
    (void)packQSoundAudio(tooMany, {});
  } catch (const std::runtime_error &) {
    threw = true;
  }
  TEST_CHECK(threw);

  fs::remove_all(tmpDir);
}

} // namespace

void runAudioSeqTests() {
  testPitchHelpers();
  testSyntheticModConversion();
  testJsonSeqAndRomWrite();
  testMultiBankOverflow();
  testWavResamplingAndBgmChunks();
  testHighSampleIdsAndBounds();
}

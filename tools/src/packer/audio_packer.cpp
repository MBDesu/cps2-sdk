#include "packer/audio_packer.h"
#include "common/binary_io.h"
#include "default_z80_driver.h"
#include "packer/seq_converter.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <stdexcept>

namespace {

constexpr double kQSoundRate = 312500.0 / 13.0;
constexpr size_t kMaxSingleChunkBgm = 32500u;
constexpr size_t kStreamChunkSamples = 65000u;
constexpr size_t kStreamLookahead = 256u;
constexpr size_t kMaxQSoundBanks = 128u;
constexpr size_t kMaxQSoundRomBytes = kMaxQSoundBanks * 0x10000u;
constexpr size_t kMaxQSoundSamples = 511u;
constexpr size_t kZ80SampleTableBase = 0x2000u;
constexpr size_t kZ80ExtLoopTableBase = 0x4000u;

inline uint16_t samplesToTicks250(size_t samples) {
  const size_t ticks = (samples * 13u + 625u) / 1250u;
  return static_cast<uint16_t>(std::max<size_t>(1u, ticks));
}

} // namespace

std::vector<SoundHeaderEntry> PackedAudioSet::headerEntries() const {
  std::vector<SoundHeaderEntry> out;
  out.reserve(sounds.size());
  for (const auto &s : sounds) {
    out.push_back({s.symbol, s.id, s.isBgm});
  }
  return out;
}

std::vector<SeqHeaderEntry> PackedAudioSet::seqHeaderEntries() const {
  std::vector<SeqHeaderEntry> out;
  out.reserve(sequences.size());
  for (const auto &sq : sequences) {
    out.push_back({sq.symbol, sq.id});
  }
  return out;
}

std::vector<uint8_t> decodeWavToQSoundPcm(const fs::path &wavPath, bool isBgm,
                                          uint16_t *outPitch) {
  const auto data = readFile(wavPath);
  if (data.size() < 44 || std::memcmp(data.data(), "RIFF", 4) != 0 ||
      std::memcmp(data.data() + 8, "WAVE", 4) != 0) {
    throw std::runtime_error("Invalid WAV file: " + wavPath.string());
  }

  auto readLE16 = [&](size_t off) -> uint16_t {
    return static_cast<uint16_t>(data[off]) |
           (static_cast<uint16_t>(data[off + 1]) << 8);
  };
  auto readLE32 = [&](size_t off) -> uint32_t {
    return static_cast<uint32_t>(data[off]) |
           (static_cast<uint32_t>(data[off + 1]) << 8) |
           (static_cast<uint32_t>(data[off + 2]) << 16) |
           (static_cast<uint32_t>(data[off + 3]) << 24);
  };

  uint16_t audioFormat = 0, numChannels = 0, bitsPerSample = 0;
  uint32_t sampleRate = 0;
  size_t pcmOffset = 0, pcmSize = 0;

  size_t pos = 12;
  while (pos + 8 <= data.size()) {
    const uint32_t chunkSize = readLE32(pos + 4);
    if (std::memcmp(data.data() + pos, "fmt ", 4) == 0 && chunkSize >= 16) {
      audioFormat = readLE16(pos + 8);
      numChannels = readLE16(pos + 10);
      sampleRate = readLE32(pos + 12);
      bitsPerSample = readLE16(pos + 22);
    } else if (std::memcmp(data.data() + pos, "data", 4) == 0) {
      pcmOffset = pos + 8;
      pcmSize = std::min<size_t>(chunkSize, data.size() - pcmOffset);
      break;
    }
    pos += 8 + chunkSize + (chunkSize & 1u);
  }

  if (audioFormat != 1 || (bitsPerSample != 8 && bitsPerSample != 16) ||
      numChannels == 0 || sampleRate == 0 || pcmOffset == 0 || pcmSize == 0) {
    throw std::runtime_error(
        "Unsupported WAV format (need uncompressed 8/16-bit PCM): " +
        wavPath.string());
  }

  const size_t bytesPerSample = bitsPerSample / 8;
  const size_t frameStride = bytesPerSample * numChannels;
  const size_t srcFrames = pcmSize / frameStride;

  std::vector<double> mono(srcFrames);
  for (size_t i = 0; i < srcFrames; ++i) {
    double sum = 0.0;
    for (uint16_t ch = 0; ch < numChannels; ++ch) {
      const size_t off = pcmOffset + i * frameStride + ch * bytesPerSample;
      if (bitsPerSample == 8) {
        sum += (static_cast<double>(data[off]) - 128.0) / 128.0;
      } else {
        sum += static_cast<double>(static_cast<int16_t>(readLE16(off))) / 32768.0;
      }
    }
    mono[i] = std::clamp(sum / static_cast<double>(numChannels), -1.0, 1.0);
  }

  const bool halfRate = (!isBgm && sampleRate == 12019u);
  const double targetRate = halfRate ? (kQSoundRate * 0.5) : kQSoundRate;
  if (outPitch) {
    *outPitch = halfRate ? 0x0800u : 0x1000u;
  }

  constexpr size_t kMaxSfxFrames = 0x7fe0u;
  constexpr size_t kMaxBgmFrames = kMaxQSoundBanks * kStreamChunkSamples;
  const size_t maxFrames = isBgm ? kMaxBgmFrames : kMaxSfxFrames;

  size_t dstFrames = static_cast<size_t>(std::llround(
      (static_cast<double>(srcFrames) * targetRate) /
      static_cast<double>(sampleRate)));
  dstFrames = std::max<size_t>(1, std::min<size_t>(dstFrames, maxFrames));

  std::vector<double> resampled(dstFrames);
  if (sampleRate == 24038u || halfRate) {
    for (size_t i = 0; i < dstFrames; ++i) {
      resampled[i] = mono[std::min(i, srcFrames - 1u)];
    }
  } else {
    constexpr double kPi = 3.14159265358979323846;
    const double ratio = static_cast<double>(sampleRate) / targetRate;
    const double cutoff = std::min(1.0, 1.0 / ratio) * 0.92;
    constexpr int kHalfTaps = 16;
    const double halfWidth = static_cast<double>(kHalfTaps) / cutoff;
    const int radius = static_cast<int>(std::ceil(halfWidth));

    for (size_t i = 0; i < dstFrames; ++i) {
      const double center = static_cast<double>(i) * ratio;
      const int base = static_cast<int>(std::floor(center));
      double sum = 0.0;
      double wsum = 0.0;
      for (int k = base - radius; k <= base + radius; ++k) {
        const double d = static_cast<double>(k) - center;
        if (std::fabs(d) >= halfWidth) {
          continue;
        }
        const size_t idx = static_cast<size_t>(
            std::clamp(k, 0, static_cast<int>(srcFrames - 1u)));
        const double x = d * cutoff;
        const double sinc =
            (std::fabs(x) < 1e-9) ? 1.0 : (std::sin(kPi * x) / (kPi * x));
        const double u = (d + halfWidth) / (2.0 * halfWidth);
        const double win = 0.42 - 0.5 * std::cos(2.0 * kPi * u) +
                           0.08 * std::cos(4.0 * kPi * u);
        const double w = sinc * win;
        sum += mono[idx] * w;
        wsum += w;
      }
      resampled[i] = (wsum > 1e-12) ? (sum / wsum) : 0.0;
    }
  }

  uint32_t rng = 0x6d2b79f5u;
  auto nextUniform = [&rng]() -> double {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return static_cast<double>(rng) / 4294967296.0;
  };
  double err = 0.0;
  std::vector<uint8_t> out(dstFrames);
  for (size_t i = 0; i < dstFrames; ++i) {
    const double target = std::clamp(resampled[i], -1.0, 1.0) * 127.0;
    const double shaped = target + 0.5 * err;
    const double dither = nextUniform() - nextUniform();
    const int q =
        std::clamp(static_cast<int>(std::lround(shaped + dither)), -127, 127);
    err = std::clamp(shaped - static_cast<double>(q), -2.0, 2.0);
    out[i] = static_cast<uint8_t>(static_cast<int8_t>(q));
  }
  return out;
}

PackedAudioSet packQSoundAudio(const std::vector<WavSpec> &wavSpecs,
                               const fs::path &baseQSoundPath,
                               const std::vector<SeqSpec> &seqSpecs) {
  PackedAudioSet result;
  if (!baseQSoundPath.empty()) {
    result.qsoundBytes = readFile(baseQSoundPath);
  }

  auto &qsBytes = result.qsoundBytes;

  // Each 64 KB QSound bank has two independent 32 KB signed-addressable halves:
  //   bottom half: 0x0000..0x7FFE (signed 0..+32766)
  //   top half:    0x8000..0xFFFE (signed -32768..-2)
  // Packing non-streaming samples into both halves via first-fit doubles usable
  // QSound sample ROM capacity from ~4 MB to ~8 MB with minimal fragmentation.
  struct HalfBankSlot {
    size_t bankBase = 0;
    size_t halfOff = 0;
    size_t used = 0;
  };
  std::vector<HalfBankSlot> halfBanks;

  for (size_t idx = 0; idx < wavSpecs.size(); ++idx) {
    if (idx >= kMaxQSoundSamples) {
      throw std::runtime_error("Maximum 511 WAV samples supported");
    }
    const auto &ws = wavSpecs[idx];
    uint16_t samplePitch = 0x1000u;
    const auto pcm = decodeWavToQSoundPcm(ws.wavPath, ws.isBgm, &samplePitch);

    if (ws.isBgm && pcm.size() > kMaxSingleChunkBgm) {
      if ((qsBytes.size() & 0xffffu) != 0) {
        const size_t nextBankOffset = (qsBytes.size() + 0x10000u) & ~0xffffu;
        qsBytes.resize(nextBankOffset, 0x00);
      }

      const size_t numChunks =
          (pcm.size() + kStreamChunkSamples - 1u) / kStreamChunkSamples;
      if (numChunks > kMaxQSoundBanks ||
          qsBytes.size() + numChunks * 0x10000u > kMaxQSoundRomBytes) {
        throw std::runtime_error("Streaming BGM exceeds 8 MB QSound ROM");
      }

      const size_t maxSample = pcm.empty() ? 0u : (pcm.size() - 1u);
      const size_t loopSample =
          (ws.hasLoopStart && ws.loopStartSec > 0.0)
              ? std::min<size_t>(
                    maxSample,
                    static_cast<size_t>(std::llround(ws.loopStartSec * kQSoundRate)))
              : 0u;
      const size_t loopSpan = std::max<size_t>(1u, pcm.size() - loopSample);

      const uint16_t firstBank =
          static_cast<uint16_t>(0x8000u | (qsBytes.size() >> 16));
      uint16_t lastEndAddr = 0;
      uint16_t lastTicks = 1;

      for (size_t c = 0; c < numChunks; ++c) {
        const size_t chunkStart = c * kStreamChunkSamples;
        const size_t chunkLen =
            std::min<size_t>(kStreamChunkSamples, pcm.size() - chunkStart);
        const size_t bankBase = qsBytes.size();
        qsBytes.resize(bankBase + 0x10000u, 0x00);

        for (size_t j = 0; j < chunkLen; ++j) {
          qsBytes[bankBase + ((0x8000u + j) & 0xffffu)] = pcm[chunkStart + j];
        }

        for (size_t pad = 0; pad < kStreamLookahead; ++pad) {
          const size_t rawIdx = chunkStart + chunkLen + pad;
          const size_t nextIdx =
              (rawIdx < pcm.size())
                  ? rawIdx
                  : (loopSample + ((rawIdx - pcm.size()) % loopSpan));
          qsBytes[bankBase + ((0x8000u + chunkLen + pad) & 0xffffu)] = pcm[nextIdx];
        }

        if (c + 1 == numChunks) {
          lastEndAddr = static_cast<uint16_t>(
              (0x8000u + std::min<size_t>(0xffffu, chunkLen + kStreamLookahead)) &
              0xffffu);
          lastTicks = samplesToTicks250(chunkLen);
        }
      }

      PackedSound ps;
      ps.isBgm = true;
      ps.symbol = ws.symbol;
      ps.id = static_cast<uint16_t>(idx + 1);
      ps.bank = firstBank;
      ps.startAddr = 0x8000u;
      ps.endAddr =
          (numChunks == 1u)
              ? lastEndAddr
              : static_cast<uint16_t>(
                    (0x8000u + kStreamChunkSamples + kStreamLookahead) & 0xffffu);
      ps.loopLen = 0x0001u;
      ps.pitch = 0x1000u;
      ps.chunkCount = static_cast<uint8_t>(numChunks);
      ps.lastEndAddr = lastEndAddr;
      ps.lastTicks = lastTicks;

      if (ws.hasLoopStart && ws.loopStartSec > 0.0) {
        const size_t lChunk = loopSample / kStreamChunkSamples;
        const size_t lOff = loopSample % kStreamChunkSamples;
        const size_t chunkEnd =
            (lChunk + 1 == numChunks)
                ? (pcm.size() - lChunk * kStreamChunkSamples)
                : kStreamChunkSamples;
        const size_t remSamples = (chunkEnd > lOff) ? (chunkEnd - lOff) : 1u;
        ps.loopChunk = static_cast<uint8_t>(lChunk);
        ps.hasCustomLoop = true;
        ps.loopStartAddr = static_cast<uint16_t>((0x8000u + lOff) & 0xffffu);
        ps.loopFirstTicks = samplesToTicks250(remSamples);
      }
      result.sounds.push_back(ps);
    } else {
      constexpr size_t kHalfBankCap = 0x7fffu;
      const size_t totalLen = pcm.size() + 16u;
      if (totalLen > kHalfBankCap) {
        throw std::runtime_error("Single-chunk sample exceeds 32 KB half-bank: " +
                                 ws.symbol);
      }

      HalfBankSlot *chosen = nullptr;
      size_t alignedUsed = 0;
      for (auto &slot : halfBanks) {
        const size_t cand = (slot.used + 0xffu) & ~0xffu;
        if (cand + totalLen <= kHalfBankCap) {
          chosen = &slot;
          alignedUsed = cand;
          break;
        }
      }
      if (!chosen) {
        const size_t bankBase = (qsBytes.size() + 0xffffu) & ~0xffffu;
        if (bankBase + 0x10000u > kMaxQSoundRomBytes) {
          throw std::runtime_error("QSound sample ROM (8 MB) exceeded");
        }
        halfBanks.push_back({bankBase, 0x0000u, 0u});
        halfBanks.push_back({bankBase, 0x8000u, 0u});
        chosen = &halfBanks[halfBanks.size() - 2u];
        alignedUsed = 0u;
      }

      const size_t writeStart = chosen->bankBase + chosen->halfOff + alignedUsed;
      const size_t writeEnd = writeStart + totalLen;
      if (qsBytes.size() < writeEnd) {
        qsBytes.resize(writeEnd, 0x00);
      }
      chosen->used = alignedUsed + totalLen;

      PackedSound ps;
      ps.isBgm = ws.isBgm;
      ps.symbol = ws.symbol;
      ps.id = static_cast<uint16_t>(idx + 1);
      ps.bank = static_cast<uint16_t>(0x8000u | (chosen->bankBase >> 16));
      ps.startAddr = static_cast<uint16_t>(chosen->halfOff + alignedUsed);
      std::copy(pcm.begin(), pcm.end(),
                qsBytes.begin() + static_cast<ptrdiff_t>(writeStart));
      ps.loopLen = 0x0001u;
      if (ws.isBgm) {
        const size_t maxSample = pcm.empty() ? 0u : (pcm.size() - 1u);
        const size_t loopOffset =
            (ws.hasLoopStart && ws.loopStartSec > 0.0)
                ? std::min<size_t>(
                      maxSample,
                      static_cast<size_t>(std::llround(ws.loopStartSec * kQSoundRate)))
                : 0u;
        const size_t loopSpan = std::max<size_t>(1u, pcm.size() - loopOffset);
        ps.endAddr = static_cast<uint16_t>(ps.startAddr + pcm.size());
        for (size_t pad = 0; pad < 16u; ++pad) {
          qsBytes[writeStart + pcm.size() + pad] =
              pcm[loopOffset + (pad % loopSpan)];
        }
        const uint16_t loopAddr =
            static_cast<uint16_t>(ps.startAddr + loopOffset);
        ps.loopLen = (ps.endAddr > loopAddr)
                         ? static_cast<uint16_t>(ps.endAddr - loopAddr)
                         : 0x0001u;
      } else {
        std::fill_n(qsBytes.begin() + static_cast<ptrdiff_t>(writeStart + pcm.size()),
                    16u, static_cast<uint8_t>(0x00));
        ps.endAddr = static_cast<uint16_t>(ps.startAddr + totalLen - 1u);
      }
      ps.pitch = samplePitch;
      ps.chunkCount = 1u;
      ps.lastEndAddr = ps.endAddr;
      ps.lastTicks = 0u;
      result.sounds.push_back(ps);
    }
  }

  if (!seqSpecs.empty()) {
    std::vector<SeqProgram> programs;
    programs.reserve(seqSpecs.size());
    for (const auto &spec : seqSpecs) {
      programs.push_back(convertSeqSpecToProgram(spec, result));
    }
    auto layout = layoutSequencesInBanks(programs);
    result.sequences = std::move(layout.sequences);
    result.seqBankBytes = std::move(layout.bankBytes);
  }

  return result;
}

void writeZ80AndQSoundRoms(const PackedAudioSet &audio,
                            const fs::path &customZ80Path,
                            const fs::path &outDir,
                            const std::string &romName,
                            HomebrewRomManifest *manifest) {
  if (!customZ80Path.empty() || !audio.sounds.empty() ||
      !audio.sequences.empty()) {
    constexpr size_t kZ80ChipBytes = 0x20000;
    std::vector<uint8_t> z80Bytes;
    if (!customZ80Path.empty()) {
      z80Bytes = readFile(customZ80Path);
    } else {
      z80Bytes.assign(std::begin(kDefaultZ80Driver),
                      std::end(kDefaultZ80Driver));
    }

    const size_t totalZ80 = (z80Bytes.size() > kZ80ChipBytes)
                                ? (kZ80ChipBytes * 2)
                                : kZ80ChipBytes;
    z80Bytes.resize(totalZ80, 0x00);

    for (const auto &ps : audio.sounds) {
      if (ps.id == 0u || static_cast<size_t>(ps.id) > kMaxQSoundSamples) {
        throw std::runtime_error("QSound sample ID out of range (1..511)");
      }
      const size_t off = kZ80SampleTableBase + static_cast<size_t>(ps.id) * 16u;
      z80Bytes[off + 0] = static_cast<uint8_t>((ps.startAddr >> 8) & 0xffu);
      z80Bytes[off + 1] = static_cast<uint8_t>(ps.startAddr & 0xffu);
      z80Bytes[off + 2] = static_cast<uint8_t>((ps.endAddr >> 8) & 0xffu);
      z80Bytes[off + 3] = static_cast<uint8_t>(ps.endAddr & 0xffu);
      z80Bytes[off + 4] = static_cast<uint8_t>((ps.loopLen >> 8) & 0xffu);
      z80Bytes[off + 5] = static_cast<uint8_t>(ps.loopLen & 0xffu);
      z80Bytes[off + 6] = static_cast<uint8_t>((ps.pitch >> 8) & 0xffu);
      z80Bytes[off + 7] = static_cast<uint8_t>(ps.pitch & 0xffu);
      z80Bytes[off + 8] = static_cast<uint8_t>((ps.bank >> 8) & 0xffu);
      z80Bytes[off + 9] = static_cast<uint8_t>(ps.bank & 0xffu);
      z80Bytes[off + 10] = ps.chunkCount;
      z80Bytes[off + 11] = static_cast<uint8_t>((ps.lastEndAddr >> 8) & 0xffu);
      z80Bytes[off + 12] = static_cast<uint8_t>(ps.lastEndAddr & 0xffu);
      z80Bytes[off + 13] = static_cast<uint8_t>((ps.lastTicks >> 8) & 0xffu);
      z80Bytes[off + 14] = static_cast<uint8_t>(ps.lastTicks & 0xffu);
      z80Bytes[off + 15] = ps.loopChunk;

      if (customZ80Path.empty() || ps.hasCustomLoop) {
        const size_t extOff =
            kZ80ExtLoopTableBase + static_cast<size_t>(ps.id) * 4u;
        z80Bytes[extOff + 0] =
            static_cast<uint8_t>((ps.loopStartAddr >> 8) & 0xffu);
        z80Bytes[extOff + 1] = static_cast<uint8_t>(ps.loopStartAddr & 0xffu);
        z80Bytes[extOff + 2] =
            static_cast<uint8_t>((ps.loopFirstTicks >> 8) & 0xffu);
        z80Bytes[extOff + 3] =
            static_cast<uint8_t>(ps.loopFirstTicks & 0xffu);
      }
    }

    for (const auto &sq : audio.sequences) {
      const size_t dirOff = 0x1800u + static_cast<size_t>(sq.id) * 4u;
      z80Bytes[dirOff + 0] = sq.bank;
      z80Bytes[dirOff + 1] = static_cast<uint8_t>(sq.addr & 0xffu);
      z80Bytes[dirOff + 2] = static_cast<uint8_t>((sq.addr >> 8) & 0xffu);
      z80Bytes[dirOff + 3] = sq.flags;
    }

    for (size_t b = 0; b < audio.seqBankBytes.size() && b < 4u; ++b) {
      const auto &bData = audio.seqBankBytes[b];
      if (!bData.empty()) {
        const size_t romOff = 0x10000u + b * 0x4000u;
        if (romOff + bData.size() > totalZ80) {
          throw std::runtime_error("Sequence banks exceed Z80 ROM capacity");
        }
        std::copy(bData.begin(), bData.end(),
                  z80Bytes.begin() + static_cast<ptrdiff_t>(romOff));
      }
    }

    auto emitAudioChip = [&](const std::string &suffix, size_t offset) {
      const std::string name = romName + suffix;
      const uint8_t *ptr = z80Bytes.data() + offset;
      writeFile(outDir / name, ptr, kZ80ChipBytes);
      if (manifest) {
        manifest->audioFiles.push_back(HomebrewRomPart{
            name,
            static_cast<uint32_t>(kZ80ChipBytes),
            computeCrc32(ptr, kZ80ChipBytes),
        });
      }
    };
    emitAudioChip(".01", 0u);
    if (totalZ80 > kZ80ChipBytes) {
      emitAudioChip(".02", kZ80ChipBytes);
    }
  }

  if (!audio.qsoundBytes.empty()) {
    constexpr size_t kQSoundMinChipBytes = 0x200000u;
    constexpr size_t kQSoundSlotBytes = 0x400000u;
    std::vector<uint8_t> qsBytes = audio.qsoundBytes;
    auto emitQSoundChip = [&](const std::string &suffix, size_t offset,
                              size_t chipSize) {
      const std::string name = romName + suffix;
      const uint8_t *ptr = qsBytes.data() + offset;
      writeFile(outDir / name, ptr, chipSize);
      if (manifest) {
        manifest->qsoundFiles.push_back(HomebrewRomPart{
            name,
            static_cast<uint32_t>(chipSize),
            computeCrc32(ptr, chipSize),
        });
      }
    };
    if (qsBytes.size() <= kQSoundMinChipBytes) {
      qsBytes.resize(kQSoundMinChipBytes, 0x00);
      emitQSoundChip(".11", 0u, kQSoundMinChipBytes);
    } else if (qsBytes.size() <= kQSoundSlotBytes) {
      qsBytes.resize(kQSoundSlotBytes, 0x00);
      emitQSoundChip(".11", 0u, kQSoundSlotBytes);
    } else {
      qsBytes.resize(kQSoundSlotBytes * 2u, 0x00);
      emitQSoundChip(".11", 0u, kQSoundSlotBytes);
      emitQSoundChip(".12", kQSoundSlotBytes, kQSoundSlotBytes);
    }
  }
}

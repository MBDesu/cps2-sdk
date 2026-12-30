#include "packer/seq_converter.h"
#include "common/binary_io.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>

namespace {

void appendWaitEvents(SeqProgram &prog, uint32_t ticks) {
  while (ticks > 0) {
    if (ticks <= 255u) {
      prog.events.push_back(
          {{0x02u, static_cast<uint8_t>(ticks)}});
      break;
    }
    const uint16_t chunk =
        static_cast<uint16_t>(std::min<uint32_t>(ticks, 65535u));
    prog.events.push_back(
        {{0x03u, static_cast<uint8_t>(chunk & 0xffu),
          static_cast<uint8_t>((chunk >> 8) & 0xffu)}});
    ticks -= chunk;
  }
}

uint8_t packQSoundSample(PackedAudioSet &audioSet, const std::string &symbol,
                         const std::vector<uint8_t> &pcm,
                         uint32_t loopStart = 0, uint32_t loopLen = 0) {
  if (audioSet.sounds.size() >= 255u) {
    throw std::runtime_error(
        "QSound sample slot limit (255) reached; cannot allocate sample for " +
        symbol);
  }
  auto &qsBytes = audioSet.qsoundBytes;
  while ((qsBytes.size() & 0xffu) != 0) {
    qsBytes.push_back(0x00u);
  }

  const size_t totalLen = pcm.size() + 16u;
  if (totalLen > 0x8000u) {
    throw std::runtime_error("Tracker/sequence sample exceeds 32 KB: " + symbol);
  }
  if ((qsBytes.size() & 0xffffu) + totalLen > 0x8000u) {
    const size_t nextBankOffset = (qsBytes.size() + 0x10000u) & ~0xffffu;
    qsBytes.resize(nextBankOffset, 0x00u);
  }
  if (qsBytes.size() + totalLen > 0x800000u) {
    throw std::runtime_error("QSound sample ROM (8 MB) exceeded");
  }

  PackedSound ps;
  ps.isBgm = false;
  ps.symbol = symbol;
  ps.id = static_cast<uint8_t>(audioSet.sounds.size() + 1u);
  ps.bank = static_cast<uint16_t>(0x8000u | (qsBytes.size() >> 16));
  ps.startAddr = static_cast<uint16_t>(qsBytes.size() & 0x7fffu);

  qsBytes.insert(qsBytes.end(), pcm.begin(), pcm.end());
  if (loopLen > 2u && loopStart + loopLen <= pcm.size()) {
    for (size_t pad = 0; pad < 16u; ++pad) {
      qsBytes.push_back(pcm[loopStart + (pad % loopLen)]);
    }
    ps.endAddr =
        static_cast<uint16_t>((ps.startAddr + loopStart + loopLen) & 0x7fffu);
    ps.loopLen = static_cast<uint16_t>(loopLen);
  } else {
    qsBytes.insert(qsBytes.end(), 16u, 0x00u);
    ps.endAddr = static_cast<uint16_t>((qsBytes.size() - 1u) & 0x7fffu);
    ps.loopLen = 0x0001u;
  }
  ps.pitch = 0x1000u;
  ps.chunkCount = 1u;
  ps.lastEndAddr = ps.endAddr;
  ps.lastTicks = 0u;
  audioSet.sounds.push_back(ps);
  return ps.id;
}

int parseNoteSemitone(const std::string &rawNote) {
  std::string s;
  for (char c : rawNote) {
    if (!std::isspace(static_cast<unsigned char>(c))) {
      s.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
  }
  if (s.size() < 2) {
    throw std::runtime_error("Invalid note name: " + rawNote);
  }

  int base = -1;
  switch (s[0]) {
  case 'C': base = 0; break;
  case 'D': base = 2; break;
  case 'E': base = 4; break;
  case 'F': base = 5; break;
  case 'G': base = 7; break;
  case 'A': base = 9; break;
  case 'B': base = 11; break;
  default:
    throw std::runtime_error("Invalid note letter in: " + rawNote);
  }

  size_t pos = 1;
  if (pos < s.size()) {
    if (s[pos] == '#') {
      base += 1;
      ++pos;
    } else if (s[pos] == 'B' && s.size() > 2) {
      base -= 1;
      ++pos;
    } else if (s[pos] == '-' || s[pos] == '_') {
      ++pos;
    }
  }
  if (pos < s.size() && (s[pos] == '-' || s[pos] == '_') &&
      pos + 1 < s.size() && std::isdigit(static_cast<unsigned char>(s[pos + 1]))) {
    ++pos;
  }
  if (pos >= s.size()) {
    throw std::runtime_error("Missing octave in note: " + rawNote);
  }

  int octave = 0;
  bool neg = false;
  if (s[pos] == '-') {
    neg = true;
    ++pos;
  }
  if (pos >= s.size() || !std::isdigit(static_cast<unsigned char>(s[pos]))) {
    throw std::runtime_error("Invalid octave in note: " + rawNote);
  }
  while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
    octave = octave * 10 + (s[pos] - '0');
    ++pos;
  }
  if (neg) {
    octave = -octave;
  }
  return octave * 12 + base;
}

// Minimal self-contained JSON parser so tools keep zero external JSON dependencies.
struct JsonVal {
  enum Kind { Null, Bool, Number, String, Array, Object };
  Kind kind = Null;
  bool boolVal = false;
  double numVal = 0.0;
  std::string strVal;
  std::vector<JsonVal> arrVal;
  std::map<std::string, JsonVal> objVal;

  const JsonVal *get(std::string_view key) const {
    if (kind != Object) {
      return nullptr;
    }
    auto it = objVal.find(std::string(key));
    return (it == objVal.end()) ? nullptr : &it->second;
  }

  std::optional<double> num(std::string_view key) const {
    if (const auto *v = get(key); v && v->kind == Number) {
      return v->numVal;
    }
    return std::nullopt;
  }

  std::optional<std::string> str(std::string_view key) const {
    if (const auto *v = get(key); v && v->kind == String) {
      return v->strVal;
    }
    return std::nullopt;
  }

  std::optional<bool> flag(std::string_view key) const {
    if (const auto *v = get(key); v && v->kind == Bool) {
      return v->boolVal;
    }
    return std::nullopt;
  }
};

class JsonParser {
public:
  explicit JsonParser(std::string_view src) : m_src(src) {}

  JsonVal parse() {
    skipWs();
    JsonVal v = parseValue();
    skipWs();
    if (m_pos != m_src.size()) {
      throw std::runtime_error("Unexpected trailing data in JSON");
    }
    return v;
  }

private:
  void skipWs() {
    while (m_pos < m_src.size()) {
      char c = m_src[m_pos];
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
        ++m_pos;
      } else {
        break;
      }
    }
  }

  char peek() const {
    if (m_pos >= m_src.size()) {
      throw std::runtime_error("Unexpected end of JSON");
    }
    return m_src[m_pos];
  }

  char take() {
    char c = peek();
    ++m_pos;
    return c;
  }

  std::string parseString() {
    if (take() != '"') {
      throw std::runtime_error("Expected JSON string");
    }
    std::string out;
    while (true) {
      char c = take();
      if (c == '"') {
        return out;
      }
      if (c == '\\') {
        char e = take();
        switch (e) {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case '/': out.push_back('/'); break;
        case 'b': out.push_back('\b'); break;
        case 'f': out.push_back('\f'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        default: out.push_back(e); break;
        }
      } else {
        out.push_back(c);
      }
    }
  }

  JsonVal parseNumber() {
    size_t start = m_pos;
    if (m_src[m_pos] == '-') {
      ++m_pos;
    }
    while (m_pos < m_src.size()) {
      char c = m_src[m_pos];
      if (std::isdigit(static_cast<unsigned char>(c)) || c == '.' || c == 'e' ||
          c == 'E' || c == '+' || c == '-') {
        if ((c == '+' || c == '-') && m_pos > start &&
            m_src[m_pos - 1] != 'e' && m_src[m_pos - 1] != 'E') {
          break;
        }
        ++m_pos;
      } else {
        break;
      }
    }
    std::string numStr(m_src.substr(start, m_pos - start));
    size_t parsed = 0;
    double val = std::stod(numStr, &parsed);
    if (parsed != numStr.size()) {
      throw std::runtime_error("Invalid JSON number: " + numStr);
    }
    JsonVal v;
    v.kind = JsonVal::Number;
    v.numVal = val;
    return v;
  }

  JsonVal parseValue() {
    skipWs();
    char c = peek();
    if (c == '"') {
      JsonVal v;
      v.kind = JsonVal::String;
      v.strVal = parseString();
      return v;
    }
    if (c == '{') {
      take();
      JsonVal v;
      v.kind = JsonVal::Object;
      skipWs();
      if (peek() == '}') {
        take();
        return v;
      }
      while (true) {
        skipWs();
        std::string key = parseString();
        skipWs();
        if (take() != ':') {
          throw std::runtime_error("Expected ':' in JSON object");
        }
        v.objVal.emplace(std::move(key), parseValue());
        skipWs();
        char sep = take();
        if (sep == '}') {
          return v;
        }
        if (sep != ',') {
          throw std::runtime_error("Expected ',' or '}' in JSON object");
        }
      }
    }
    if (c == '[') {
      take();
      JsonVal v;
      v.kind = JsonVal::Array;
      skipWs();
      if (peek() == ']') {
        take();
        return v;
      }
      while (true) {
        v.arrVal.push_back(parseValue());
        skipWs();
        char sep = take();
        if (sep == ']') {
          return v;
        }
        if (sep != ',') {
          throw std::runtime_error("Expected ',' or ']' in JSON array");
        }
      }
    }
    if (m_src.substr(m_pos, 4) == "true") {
      m_pos += 4;
      JsonVal v;
      v.kind = JsonVal::Bool;
      v.boolVal = true;
      return v;
    }
    if (m_src.substr(m_pos, 5) == "false") {
      m_pos += 5;
      JsonVal v;
      v.kind = JsonVal::Bool;
      v.boolVal = false;
      return v;
    }
    if (m_src.substr(m_pos, 4) == "null") {
      m_pos += 4;
      return JsonVal{};
    }
    return parseNumber();
  }

  std::string_view m_src;
  size_t m_pos = 0;
};

struct JsonInstrument {
  uint8_t sampleId = 0;
  uint8_t defaultVol = 0x7fu;
  uint8_t defaultPan = 0x10u;
  std::string baseNote = "C-4";
  uint16_t basePitch = 0x1000u;
};

uint8_t resolveSampleId(const JsonVal &obj, const PackedAudioSet &audioSet) {
  if (auto id = obj.num("sample_id")) {
    const int v = static_cast<int>(std::llround(*id));
    if (v <= 0 || v > 127) {
      throw std::runtime_error("Sequence sample_id out of range (1..127)");
    }
    return static_cast<uint8_t>(v);
  }
  if (auto sym = obj.str("sample")) {
    for (const auto &ps : audioSet.sounds) {
      if (ps.symbol == *sym) {
        return ps.id;
      }
    }
    throw std::runtime_error("Unknown sample symbol in sequence: " + *sym);
  }
  return 0;
}

} // namespace

uint16_t modPeriodToQSoundPitch(uint16_t period, int8_t finetune) {
  if (period == 0) {
    return 0;
  }
  constexpr double kAmigaPalClock = 3546894.6;
  constexpr double kQSoundRate = 24038.0;
  double hz = kAmigaPalClock / static_cast<double>(period);
  if (finetune != 0) {
    hz *= std::pow(2.0, static_cast<double>(finetune) / 96.0);
  }
  const double raw = (hz / kQSoundRate) * 4096.0;
  const long clamped =
      std::max<long>(1, std::min<long>(65535, std::lround(raw)));
  return static_cast<uint16_t>(clamped);
}

uint16_t noteNameToQSoundPitch(const std::string &note,
                               const std::string &baseNote,
                               uint16_t basePitch) {
  const int semi = parseNoteSemitone(note) - parseNoteSemitone(baseNote);
  const double raw = static_cast<double>(basePitch) *
                     std::pow(2.0, static_cast<double>(semi) / 12.0);
  const long clamped =
      std::max<long>(1, std::min<long>(65535, std::lround(raw)));
  return static_cast<uint16_t>(clamped);
}

SeqProgram convertModToSequence(const fs::path &modPath,
                                const std::string &symbol,
                                PackedAudioSet &audioSet) {
  const auto data = readFile(modPath);
  if (data.size() < 1084u) {
    throw std::runtime_error("Invalid MOD file (too small): " +
                             modPath.string());
  }

  const char *sig = reinterpret_cast<const char *>(data.data() + 1080u);
  int numChannels = 0;
  if (std::memcmp(sig, "M.K.", 4) == 0 || std::memcmp(sig, "M!K!", 4) == 0 ||
      std::memcmp(sig, "FLT4", 4) == 0 || std::memcmp(sig, "4CHN", 4) == 0) {
    numChannels = 4;
  } else if (std::memcmp(sig, "6CHN", 4) == 0) {
    numChannels = 6;
  } else if (std::memcmp(sig, "8CHN", 4) == 0 ||
             std::memcmp(sig, "OCTA", 4) == 0) {
    numChannels = 8;
  } else {
    throw std::runtime_error("Unsupported MOD signature in: " +
                             modPath.string());
  }

  struct ModSampleInfo {
    uint32_t lenBytes = 0;
    int8_t finetune = 0;
    uint8_t vol = 64;
    uint32_t repOff = 0;
    uint32_t repLen = 0;
    uint8_t qsoundId = 0;
  };

  std::vector<ModSampleInfo> samples(32);
  for (int i = 1; i <= 31; ++i) {
    const size_t off = 20u + static_cast<size_t>(i - 1) * 30u;
    auto &ms = samples[i];
    ms.lenBytes = static_cast<uint32_t>(readBE16(data.data() + off + 22u)) * 2u;
    const uint8_t ftRaw = data[off + 24u] & 0x0fu;
    ms.finetune = (ftRaw >= 8u) ? static_cast<int8_t>(ftRaw - 16)
                                : static_cast<int8_t>(ftRaw);
    ms.vol = std::min<uint8_t>(data[off + 25u], 64u);
    ms.repOff = static_cast<uint32_t>(readBE16(data.data() + off + 26u)) * 2u;
    ms.repLen = static_cast<uint32_t>(readBE16(data.data() + off + 28u)) * 2u;
  }

  const uint8_t songLen = std::min<uint8_t>(data[950], 128u);
  if (songLen == 0u) {
    throw std::runtime_error("MOD has zero song length: " + modPath.string());
  }
  const uint8_t restartOrder =
      (data[951] < songLen) ? data[951] : static_cast<uint8_t>(0);

  uint8_t maxPat = 0;
  for (size_t o = 0; o < 128u; ++o) {
    if (o < songLen || data[952u + o] <= 63u) {
      maxPat = std::max(maxPat, data[952u + o]);
    }
  }
  const size_t patBytes =
      (static_cast<size_t>(maxPat) + 1u) * 64u * static_cast<size_t>(numChannels) * 4u;
  const size_t patOffset = 1084u;
  if (patOffset + patBytes > data.size()) {
    throw std::runtime_error("Truncated MOD pattern data: " + modPath.string());
  }

  // Track which samples are referenced so unused sample slots aren't wasted.
  std::set<uint8_t> usedSamples;
  for (int ord = 0; ord < songLen; ++ord) {
    const uint8_t pat = data[952u + ord];
    const size_t pBase = patOffset + static_cast<size_t>(pat) * 64u *
                                         static_cast<size_t>(numChannels) * 4u;
    for (int row = 0; row < 64; ++row) {
      for (int ch = 0; ch < numChannels; ++ch) {
        const size_t cell = pBase + (static_cast<size_t>(row) *
                                         static_cast<size_t>(numChannels) +
                                     static_cast<size_t>(ch)) *
                                        4u;
        const uint8_t smp = static_cast<uint8_t>(
            (data[cell] & 0xf0u) | (data[cell + 2u] >> 4));
        if (smp >= 1u && smp <= 31u) {
          usedSamples.insert(smp);
        }
      }
    }
  }

  size_t smpDataPos = patOffset + patBytes;
  for (int i = 1; i <= 31; ++i) {
    auto &ms = samples[i];
    if (smpDataPos + ms.lenBytes > data.size()) {
      ms.lenBytes = static_cast<uint32_t>(
          std::min<size_t>(ms.lenBytes, data.size() - std::min(smpDataPos, data.size())));
    }
    if (ms.lenBytes > 2u && usedSamples.count(static_cast<uint8_t>(i)) > 0) {
      std::vector<uint8_t> pcm(data.begin() + static_cast<ptrdiff_t>(smpDataPos),
                               data.begin() +
                                   static_cast<ptrdiff_t>(smpDataPos + ms.lenBytes));
      uint32_t trimLen = ms.lenBytes;
      uint32_t lStart = 0;
      uint32_t lLen = 0;
      if (ms.repLen > 2u && ms.repOff < ms.lenBytes) {
        lStart = ms.repOff;
        lLen = std::min(ms.repLen, ms.lenBytes - ms.repOff);
        trimLen = std::min(ms.lenBytes, lStart + lLen);
      }
      if (trimLen > 0x7fe0u) {
        trimLen = 0x7fe0u;
        if (lStart + lLen > trimLen) {
          lStart = 0;
          lLen = 0;
        }
      }
      pcm.resize(trimLen);
      ms.qsoundId = packQSoundSample(
          audioSet, symbol + "_SMP" + std::to_string(i), pcm, lStart, lLen);
    }
    smpDataPos += ms.lenBytes;
  }

  struct ChState {
    uint8_t sample = 0;
    uint16_t period = 0;
    uint8_t vol = 64;
    uint8_t pan = 0x10;
  };
  std::vector<ChState> chState(static_cast<size_t>(numChannels));
  for (int c = 0; c < numChannels; ++c) {
    // Subtle Amiga LRRL pan spread on QSound 0x00..0x20.
    const bool left = ((c & 3) == 0 || (c & 3) == 3);
    chState[static_cast<size_t>(c)].pan = left ? 0x06u : 0x1Au;
  }

  SeqProgram prog;
  prog.symbol = symbol;
  prog.loop = true;

  int speed = 6;
  int bpm = 125;
  int ord = 0;
  int startRow = 0;
  std::vector<size_t> orderEventStart(songLen, 0u);
  std::set<int> visitedOrders;

  while (ord < songLen) {
    if (visitedOrders.count(ord) && startRow == 0) {
      prog.loopEventIndex = orderEventStart[static_cast<size_t>(ord)];
      break;
    }
    visitedOrders.insert(ord);
    if (startRow == 0) {
      orderEventStart[static_cast<size_t>(ord)] = prog.events.size();
    }

    const uint8_t pat = data[952u + ord];
    const size_t pBase = patOffset + static_cast<size_t>(pat) * 64u *
                                         static_cast<size_t>(numChannels) * 4u;

    int nextOrd = ord + 1;
    int nextStartRow = 0;
    bool jumped = false;

    for (int row = startRow; row < 64; ++row) {
      bool doBreak = false;
      int breakRow = 0;
      int jumpOrd = -1;

      for (int c = 0; c < numChannels; ++c) {
        const size_t cell = pBase + (static_cast<size_t>(row) *
                                         static_cast<size_t>(numChannels) +
                                     static_cast<size_t>(c)) *
                                        4u;
        const uint8_t smp = static_cast<uint8_t>(
            (data[cell] & 0xf0u) | (data[cell + 2u] >> 4));
        const uint16_t period =
            static_cast<uint16_t>(((data[cell] & 0x0fu) << 8) | data[cell + 1u]);
        const uint8_t eff = data[cell + 2u] & 0x0fu;
        const uint8_t arg = data[cell + 3u];

        auto &st = chState[static_cast<size_t>(c)];
        bool volChanged = false;
        bool panChanged = false;

        if (smp >= 1u && smp <= 31u) {
          st.sample = smp;
          st.vol = samples[smp].vol;
          volChanged = true;
        }

        if (eff == 0x0Cu) {
          st.vol = std::min<uint8_t>(arg, 64u);
          volChanged = true;
        } else if (eff == 0x08u) {
          st.pan = static_cast<uint8_t>((static_cast<uint32_t>(arg) * 32u + 127u) / 255u);
          panChanged = true;
        } else if (eff == 0x0Fu && arg != 0u) {
          if (arg < 32u) {
            speed = arg;
          } else {
            bpm = arg;
          }
        } else if (eff == 0x0Bu) {
          jumpOrd = arg;
          doBreak = true;
        } else if (eff == 0x0Du) {
          breakRow = ((arg >> 4) * 10) + (arg & 0x0f);
          if (breakRow >= 64) {
            breakRow = 0;
          }
          doBreak = true;
        }

        const uint8_t qVol =
            static_cast<uint8_t>((static_cast<uint32_t>(st.vol) * 127u + 32u) / 64u);
        const uint8_t qSample =
            (st.sample >= 1u && st.sample <= 31u) ? samples[st.sample].qsoundId : 0u;
        const int8_t ft =
            (st.sample >= 1u && st.sample <= 31u) ? samples[st.sample].finetune : 0;

        if (eff == 0x0Eu && (arg >> 4) == 0x0Cu && (arg & 0x0fu) == 0u) {
          prog.events.push_back({{static_cast<uint8_t>(0x20u | c)}});
        } else if (period != 0u && qSample != 0u) {
          st.period = period;
          const uint16_t pitch = modPeriodToQSoundPitch(period, ft);
          if (eff == 0x03u || eff == 0x05u) {
            // Tone portamento: update pitch/volume without retriggering sample
            prog.events.push_back(
                {{static_cast<uint8_t>(0x40u | c),
                  static_cast<uint8_t>((pitch >> 8) & 0xffu),
                  static_cast<uint8_t>(pitch & 0xffu)}});
            if (volChanged) {
              prog.events.push_back({{static_cast<uint8_t>(0x30u | c), qVol}});
            }
          } else {
            prog.events.push_back(
                {{static_cast<uint8_t>(0x10u | c), qSample,
                  static_cast<uint8_t>((pitch >> 8) & 0xffu),
                  static_cast<uint8_t>(pitch & 0xffu), qVol, st.pan}});
          }
        } else {
          if (volChanged) {
            prog.events.push_back({{static_cast<uint8_t>(0x30u | c), qVol}});
          }
          if (panChanged) {
            prog.events.push_back({{static_cast<uint8_t>(0x50u | c), st.pan}});
          }
        }
      }

      const double ticksD =
          static_cast<double>(speed) * (252.0 * 2.5) / static_cast<double>(bpm);
      const uint32_t waitTicks =
          static_cast<uint32_t>(std::max<long>(1, std::lround(ticksD)));
      appendWaitEvents(prog, waitTicks);

      if (doBreak) {
        if (jumpOrd >= 0 && jumpOrd < songLen) {
          nextOrd = jumpOrd;
        }
        nextStartRow = breakRow;
        jumped = true;
        break;
      }
    }

    if (jumped && nextOrd <= ord) {
      prog.loopEventIndex = orderEventStart[static_cast<size_t>(nextOrd)];
      break;
    }
    ord = nextOrd;
    startRow = nextStartRow;
    if (ord >= songLen) {
      prog.loopEventIndex =
          (restartOrder < songLen) ? orderEventStart[restartOrder] : 0u;
      break;
    }
  }

  return prog;
}

SeqProgram convertJsonToSequence(const fs::path &jsonPath,
                                 const std::string &symbol,
                                 PackedAudioSet &audioSet) {
  const auto bytes = readFile(jsonPath);
  const std::string src(bytes.begin(), bytes.end());
  const JsonVal root = JsonParser(src).parse();
  if (root.kind != JsonVal::Object) {
    throw std::runtime_error("Sequence JSON root must be an object: " +
                             jsonPath.string());
  }

  uint32_t defaultWait = 15u;
  if (auto tr = root.num("ticks_per_row")) {
    defaultWait = static_cast<uint32_t>(std::max<long>(1, std::lround(*tr)));
  } else if (auto bpm = root.num("bpm")) {
    const double spd = root.num("speed").value_or(6.0);
    defaultWait = static_cast<uint32_t>(
        std::max<long>(1, std::lround(spd * (252.0 * 2.5) / *bpm)));
  }

  SeqProgram prog;
  prog.symbol = symbol;
  prog.loop = root.flag("loop").value_or(true);
  const size_t loopStep = static_cast<size_t>(
      std::max<long>(0, std::lround(root.num("loop_step").value_or(0.0))));

  std::map<std::string, JsonInstrument> instruments;
  if (const auto *instObj = root.get("instruments");
      instObj && instObj->kind == JsonVal::Object) {
    for (const auto &[name, val] : instObj->objVal) {
      if (val.kind != JsonVal::Object) {
        throw std::runtime_error("Instrument '" + name +
                                 "' must be an object");
      }
      JsonInstrument inst;
      inst.sampleId = resolveSampleId(val, audioSet);
      if (inst.sampleId == 0) {
        if (auto wavRel = val.str("wav")) {
          const fs::path wavPath = jsonPath.parent_path() / *wavRel;
          const auto pcm = decodeWavToQSoundPcm(wavPath, false);
          inst.sampleId =
              packQSoundSample(audioSet, symbol + "_" + name, pcm);
        } else {
          throw std::runtime_error("Instrument '" + name +
                                   "' requires sample_id, sample, or wav");
        }
      }
      if (auto v = val.num("vol")) {
        inst.defaultVol = static_cast<uint8_t>(
            std::clamp<long>(std::lround(*v), 0, 127));
      }
      if (auto p = val.num("pan")) {
        inst.defaultPan = static_cast<uint8_t>(
            std::clamp<long>(std::lround(*p), 0, 32));
      }
      if (auto bn = val.str("base_note")) {
        inst.baseNote = *bn;
      }
      if (auto bp = val.num("base_pitch")) {
        inst.basePitch = static_cast<uint16_t>(
            std::clamp<long>(std::lround(*bp), 1, 65535));
      }
      instruments.emplace(name, std::move(inst));
    }
  }

  const JsonVal *steps = root.get("steps");
  if (!steps) {
    steps = root.get("events");
  }
  if (!steps || steps->kind != JsonVal::Array || steps->arrVal.empty()) {
    throw std::runtime_error(
        "Sequence JSON requires non-empty 'steps' or 'events' array: " +
        jsonPath.string());
  }

  std::vector<uint8_t> lastSample(8, 0);
  std::vector<uint8_t> lastVol(8, 0x7fu);
  std::vector<uint8_t> lastPan(8, 0x10u);

  auto emitAction = [&](const JsonVal &act) {
    if (act.kind != JsonVal::Object) {
      throw std::runtime_error("Sequence step/action must be an object");
    }
    const int ch = static_cast<int>(std::llround(act.num("ch").value_or(0.0)));
    if (ch < 0 || ch > 7) {
      throw std::runtime_error("Sequence channel out of range (0..7)");
    }
    const JsonInstrument *inst = nullptr;
    if (auto iname = act.str("inst")) {
      auto it = instruments.find(*iname);
      if (it == instruments.end()) {
        throw std::runtime_error("Unknown instrument: " + *iname);
      }
      inst = &it->second;
      lastSample[ch] = inst->sampleId;
      lastVol[ch] = inst->defaultVol;
      lastPan[ch] = inst->defaultPan;
    }

    if (uint8_t sid = resolveSampleId(act, audioSet); sid != 0u) {
      lastSample[ch] = sid;
    }
    const std::optional<double> optVol = act.num("vol");
    if (optVol) {
      lastVol[ch] = static_cast<uint8_t>(
          std::clamp<long>(std::lround(*optVol), 0, 127));
    }
    const std::optional<double> optPan = act.num("pan");
    if (optPan) {
      lastPan[ch] = static_cast<uint8_t>(
          std::clamp<long>(std::lround(*optPan), 0, 32));
    }

    const auto optNote = act.str("note");
    const auto optPitch = act.num("pitch");
    if (optNote) {
      std::string upper;
      for (char c : *optNote) {
        if (!std::isspace(static_cast<unsigned char>(c))) {
          upper.push_back(static_cast<char>(
              std::toupper(static_cast<unsigned char>(c))));
        }
      }
      if (upper == "OFF" || upper == "---" || upper == "===") {
        prog.events.push_back({{static_cast<uint8_t>(0x20u | ch)}});
        return;
      }
      const uint16_t pitch =
          optPitch ? static_cast<uint16_t>(
                         std::clamp<long>(std::lround(*optPitch), 1, 65535))
                   : (inst ? noteNameToQSoundPitch(*optNote, inst->baseNote,
                                                   inst->basePitch)
                           : noteNameToQSoundPitch(*optNote));
      const bool tie = act.flag("tie").value_or(false);
      const uint8_t smp = tie ? 0u : lastSample[ch];
      if (!tie && smp == 0u) {
        throw std::runtime_error(
            "Note on ch " + std::to_string(ch) +
            " has no sample_id/sample/inst bound");
      }
      prog.events.push_back(
          {{static_cast<uint8_t>(0x10u | ch), smp,
            static_cast<uint8_t>((pitch >> 8) & 0xffu),
            static_cast<uint8_t>(pitch & 0xffu), lastVol[ch], lastPan[ch]}});
      return;
    }

    if (optPitch) {
      const uint16_t pitch = static_cast<uint16_t>(
          std::clamp<long>(std::lround(*optPitch), 1, 65535));
      prog.events.push_back(
          {{static_cast<uint8_t>(0x40u | ch),
            static_cast<uint8_t>((pitch >> 8) & 0xffu),
            static_cast<uint8_t>(pitch & 0xffu)}});
    }
    if (optVol) {
      prog.events.push_back({{static_cast<uint8_t>(0x30u | ch), lastVol[ch]}});
    }
    if (optPan) {
      prog.events.push_back({{static_cast<uint8_t>(0x50u | ch), lastPan[ch]}});
    }
  };

  for (size_t sIdx = 0; sIdx < steps->arrVal.size(); ++sIdx) {
    if (sIdx == loopStep) {
      prog.loopEventIndex = prog.events.size();
    }
    const auto &step = steps->arrVal[sIdx];
    if (step.kind != JsonVal::Object) {
      throw std::runtime_error("Each entry in 'steps' must be an object");
    }
    if (const auto *notes = step.get("notes")) {
      if (notes->kind != JsonVal::Array) {
        throw std::runtime_error("'notes' must be an array");
      }
      for (const auto &act : notes->arrVal) {
        emitAction(act);
      }
    } else if (step.get("ch") || step.get("note") || step.get("inst") ||
               step.get("vol") || step.get("pan") || step.get("pitch")) {
      emitAction(step);
    }

    const uint32_t waitTicks =
        step.num("wait")
            ? static_cast<uint32_t>(
                  std::max<long>(0, std::lround(*step.num("wait"))))
            : defaultWait;
    appendWaitEvents(prog, waitTicks);
  }

  return prog;
}

SeqProgram convertSeqSpecToProgram(const SeqSpec &spec,
                                   PackedAudioSet &audioSet) {
  std::string ext = spec.path.extension().string();
  for (char &c : ext) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  if (ext == ".mod") {
    return convertModToSequence(spec.path, spec.symbol, audioSet);
  }
  if (ext == ".json") {
    return convertJsonToSequence(spec.path, spec.symbol, audioSet);
  }
  throw std::runtime_error("Unsupported sequence format (expected .mod or .seq.json): " +
                           spec.path.string());
}

SequenceBankLayout layoutSequencesInBanks(const std::vector<SeqProgram> &programs) {
  SequenceBankLayout layout;
  layout.bankBytes.resize(4); // Z80 ROM banks 0..3 -> 0x10000..0x1FFFF

  if (programs.size() > 64u) {
    throw std::runtime_error("Maximum 64 sequences supported");
  }

  uint8_t curBank = 0u;
  size_t curOff = 0u;

  for (size_t sIdx = 0; sIdx < programs.size(); ++sIdx) {
    const auto &prog = programs[sIdx];
    if (prog.events.empty()) {
      throw std::runtime_error("Sequence '" + prog.symbol + "' has no events");
    }

    // Reserve at least first event + 4 bytes of bank-jump headroom.
    if (curOff + prog.events[0].bytes.size() + 4u > 0x4000u) {
      ++curBank;
      curOff = 0u;
      if (curBank >= 4u) {
        throw std::runtime_error(
            "Z80 sequence bank capacity (64 KB) exceeded");
      }
    }

    PackedSequence ps;
    ps.symbol = prog.symbol;
    ps.id = static_cast<uint8_t>(sIdx);
    ps.bank = curBank;
    ps.addr = static_cast<uint16_t>(0x8000u + curOff);
    ps.flags = prog.loop ? 0x01u : 0x00u;

    struct EventPos {
      uint8_t bank = 0;
      uint16_t addr = 0;
    };
    std::vector<EventPos> positions(prog.events.size());

    for (size_t eIdx = 0; eIdx < prog.events.size(); ++eIdx) {
      const auto &ev = prog.events[eIdx].bytes;
      if (ev.size() + 4u > 0x4000u) {
        throw std::runtime_error("Single sequence event exceeds 16 KB bank");
      }
      if (curOff + ev.size() + 4u > 0x4000u) {
        const uint8_t nextBank = static_cast<uint8_t>(curBank + 1u);
        if (nextBank >= 4u) {
          throw std::runtime_error(
              "Z80 sequence bank capacity (64 KB) exceeded");
        }
        auto &bVec = layout.bankBytes[curBank];
        bVec.push_back(0x04u); // bank jump to nextBank:0x8000
        bVec.push_back(nextBank);
        bVec.push_back(0x00u);
        bVec.push_back(0x80u);
        curBank = nextBank;
        curOff = 0u;
      }

      positions[eIdx] = {curBank, static_cast<uint16_t>(0x8000u + curOff)};
      auto &bVec = layout.bankBytes[curBank];
      bVec.insert(bVec.end(), ev.begin(), ev.end());
      curOff += ev.size();
    }

    auto &endVec = layout.bankBytes[curBank];
    if (prog.loop) {
      const size_t targetIdx =
          (prog.loopEventIndex < positions.size()) ? prog.loopEventIndex : 0u;
      const auto &tgt = positions[targetIdx];
      if (tgt.bank == curBank) {
        endVec.push_back(0x01u);
        endVec.push_back(static_cast<uint8_t>(tgt.addr & 0xffu));
        endVec.push_back(static_cast<uint8_t>((tgt.addr >> 8) & 0xffu));
        curOff += 3u;
      } else {
        endVec.push_back(0x04u);
        endVec.push_back(tgt.bank);
        endVec.push_back(static_cast<uint8_t>(tgt.addr & 0xffu));
        endVec.push_back(static_cast<uint8_t>((tgt.addr >> 8) & 0xffu));
        curOff += 4u;
      }
    } else {
      endVec.push_back(0x00u);
      curOff += 1u;
    }

    layout.sequences.push_back(ps);
  }

  return layout;
}

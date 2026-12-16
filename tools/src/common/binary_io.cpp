#include "common/binary_io.h"

#include <fstream>
#include <stdexcept>

uint16_t readBE16(const uint8_t *p) {
  return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

uint32_t readBE32(const uint8_t *p) {
  return (static_cast<uint32_t>(p[0]) << 24) |
         (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

void writeBE16(std::vector<uint8_t> &buf, size_t off, uint16_t val) {
  buf[off + 0] = static_cast<uint8_t>((val >> 8) & 0xffu);
  buf[off + 1] = static_cast<uint8_t>(val & 0xffu);
}

void writeBE32(std::vector<uint8_t> &buf, size_t off, uint32_t val) {
  buf[off + 0] = static_cast<uint8_t>((val >> 24) & 0xffu);
  buf[off + 1] = static_cast<uint8_t>((val >> 16) & 0xffu);
  buf[off + 2] = static_cast<uint8_t>((val >> 8) & 0xffu);
  buf[off + 3] = static_cast<uint8_t>(val & 0xffu);
}

void appendBE16(std::vector<uint8_t> &buf, uint16_t val) {
  buf.push_back(static_cast<uint8_t>((val >> 8) & 0xffu));
  buf.push_back(static_cast<uint8_t>(val & 0xffu));
}

void appendBE32(std::vector<uint8_t> &buf, uint32_t val) {
  buf.push_back(static_cast<uint8_t>((val >> 24) & 0xffu));
  buf.push_back(static_cast<uint8_t>((val >> 16) & 0xffu));
  buf.push_back(static_cast<uint8_t>((val >> 8) & 0xffu));
  buf.push_back(static_cast<uint8_t>(val & 0xffu));
}

std::vector<uint8_t> readFile(const fs::path &path) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file.is_open()) {
    throw std::runtime_error("Failed to open input file: " + path.string());
  }
  const auto size = file.tellg();
  file.seekg(0, std::ios::beg);
  std::vector<uint8_t> buf(static_cast<size_t>(size));
  if (size > 0) {
    file.read(reinterpret_cast<char *>(buf.data()), size);
  }
  return buf;
}

void writeFile(const fs::path &path, const uint8_t *data, size_t size) {
  std::ofstream file(path, std::ios::binary);
  if (!file.is_open()) {
    throw std::runtime_error("Failed to open output file: " + path.string());
  }
  file.write(reinterpret_cast<const char *>(data),
             static_cast<std::streamsize>(size));
}

uint32_t computeCrc32(const uint8_t *data, size_t size) {
  uint32_t crc = 0xffffffffu;
  for (size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      const uint32_t mask = static_cast<uint32_t>(-(static_cast<int32_t>(crc & 1u)));
      crc = (crc >> 1) ^ (0xedb88320u & mask);
    }
  }
  return ~crc;
}

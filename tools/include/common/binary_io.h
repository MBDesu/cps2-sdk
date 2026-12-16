#pragma once
#ifndef MODULE_COMMON_BINARY_IO_H
#define MODULE_COMMON_BINARY_IO_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

uint16_t readBE16(const uint8_t *p);
uint32_t readBE32(const uint8_t *p);
void writeBE16(std::vector<uint8_t> &buf, size_t off, uint16_t val);
void writeBE32(std::vector<uint8_t> &buf, size_t off, uint32_t val);
void appendBE16(std::vector<uint8_t> &buf, uint16_t val);
void appendBE32(std::vector<uint8_t> &buf, uint32_t val);

std::vector<uint8_t> readFile(const fs::path &path);
void writeFile(const fs::path &path, const uint8_t *data, size_t size);
uint32_t computeCrc32(const uint8_t *data, size_t size);

#endif // MODULE_COMMON_BINARY_IO_H

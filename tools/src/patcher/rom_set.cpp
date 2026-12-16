#include "patcher/rom_set.h"
#include "common/binary_io.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include <miniz.h>

namespace {

const CPS2::Lut::GameDesc *
findGameDesc(std::string_view zipStem, std::string_view gameOverride,
             const std::vector<ZipEntryData> &entries) {
  auto bySetName = [](std::string_view name) -> const CPS2::Lut::GameDesc * {
    if (name.empty())
      return nullptr;
    for (const auto &g : CPS2::Lut::kGames) {
      if (g.setName == name)
        return &g;
    }
    return nullptr;
  };

  if (const auto *g = bySetName(gameOverride))
    return g;

  for (const auto &e : entries) {
    const fs::path p(e.filename);
    if (p.extension() == ".key") {
      if (const auto *g = bySetName(p.stem().string()))
        return g;
    }
  }

  for (const auto &e : entries) {
    const fs::path p(e.filename);
    if (const auto *g = bySetName(p.stem().string()))
      return g;
  }

  if (const auto *g = bySetName(zipStem))
    return g;

  for (const auto &g : CPS2::Lut::kGames) {
    for (uint16_t i = 0; i < g.romCount; ++i) {
      const auto &r = CPS2::Lut::kRoms[g.romStart + i];
      if (r.region != CPS2::Lut::Region::Program)
        continue;
      for (const auto &e : entries) {
        if (e.crc32 == r.crc32 && e.data.size() >= r.fileOffset + r.size) {
          return &g;
        }
      }
    }
  }
  return nullptr;
}

} // namespace

ZipEntryData *findZipRomEntry(std::vector<ZipEntryData> &entries,
                              const CPS2::Lut::RomDesc &r) {
  for (auto &e : entries) {
    if (e.filename == r.name) {
      return &e;
    }
  }
  const std::string targetExt = fs::path(r.name).extension().string();
  if (!targetExt.empty()) {
    for (auto &e : entries) {
      if (fs::path(e.filename).extension() == targetExt &&
          e.data.size() >= r.fileOffset + r.size) {
        return &e;
      }
    }
  }
  return nullptr;
}

const ZipEntryData *findZipRomEntry(const std::vector<ZipEntryData> &entries,
                                    const CPS2::Lut::RomDesc &r) {
  for (const auto &e : entries) {
    if (e.filename == r.name) {
      return &e;
    }
  }
  const std::string targetExt = fs::path(r.name).extension().string();
  if (!targetExt.empty()) {
    for (const auto &e : entries) {
      if (fs::path(e.filename).extension() == targetExt &&
          e.data.size() >= r.fileOffset + r.size) {
        return &e;
      }
    }
  }
  return nullptr;
}

LoadedBaseSet loadBaseZipSet(const fs::path &zipPath,
                             const fs::path &keyOverride,
                             std::string_view gameOverride) {
  mz_zip_archive zip{};
  if (!mz_zip_reader_init_file(&zip, zipPath.string().c_str(), 0)) {
    throw std::runtime_error("Failed to open ZIP archive: " + zipPath.string());
  }
  struct ZipGuard {
    mz_zip_archive *z;
    ~ZipGuard() { mz_zip_reader_end(z); }
  } guard{&zip};

  LoadedBaseSet result;
  const mz_uint numFiles = mz_zip_reader_get_num_files(&zip);
  result.allEntries.reserve(numFiles);

  for (mz_uint i = 0; i < numFiles; ++i) {
    mz_zip_archive_file_stat st{};
    if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory) {
      continue;
    }
    size_t uncompSize = 0;
    void *ptr = mz_zip_reader_extract_to_heap(&zip, i, &uncompSize, 0);
    if (!ptr) {
      throw std::runtime_error("Failed to extract ZIP entry: " +
                               std::string(st.m_filename));
    }
    ZipEntryData entry;
    entry.filename = fs::path(st.m_filename).filename().string();
    entry.crc32 = st.m_crc32;
    entry.data.assign(static_cast<uint8_t *>(ptr),
                      static_cast<uint8_t *>(ptr) + uncompSize);
    mz_free(ptr);
    result.allEntries.push_back(std::move(entry));
  }

  result.game =
      findGameDesc(zipPath.stem().string(), gameOverride, result.allEntries);
  if (!result.game) {
    throw std::runtime_error("Could not identify CPS2 game in MAME LUT for: " +
                             zipPath.string());
  }
  result.setPrefix = std::string(result.game->setName);

  if (!keyOverride.empty()) {
    const auto rawKey = readFile(keyOverride);
    if (rawKey.size() < 20) {
      throw std::runtime_error("Key file must be at least 20 bytes: " +
                               keyOverride.string());
    }
    std::memcpy(result.rawKeyBytes.data(), rawKey.data(), 20);
    result.keyFile = CPS2::CPS2Crypt::parseKeyBytes(rawKey);
  } else {
    const auto it =
        std::find_if(result.allEntries.begin(), result.allEntries.end(),
                     [](const ZipEntryData &e) {
                       return fs::path(e.filename).extension() == ".key";
                     });
    if (it == result.allEntries.end() || it->data.size() < 20) {
      throw std::runtime_error("No valid .key file found inside: " +
                               zipPath.string());
    }
    std::memcpy(result.rawKeyBytes.data(), it->data.data(), 20);
    result.keyFile = CPS2::CPS2Crypt::parseKeyBytes(result.rawKeyBytes);
  }

  const auto &g = *result.game;
  result.encryptedProg.assign(g.progSize, 0xff);

  bool loadedAnyProg = false;
  for (uint16_t i = 0; i < g.romCount; ++i) {
    const auto &r = CPS2::Lut::kRoms[g.romStart + i];
    if (r.region != CPS2::Lut::Region::Program) {
      continue;
    }
    const ZipEntryData *entry = findZipRomEntry(result.allEntries, r);
    if (!entry || entry->data.size() < r.fileOffset + r.size) {
      throw std::runtime_error("Missing or truncated program ROM '" +
                               std::string(r.name) + "' for set '" +
                               result.setPrefix + "'");
    }
    if (r.offset + r.size > result.encryptedProg.size()) {
      throw std::runtime_error("Program ROM '" + std::string(r.name) +
                               "' exceeds LUT progSize");
    }
    for (uint32_t b = 0; b + 1 < r.size; b += 2) {
      const uint8_t b0 = entry->data[r.fileOffset + b + 0];
      const uint8_t b1 = entry->data[r.fileOffset + b + 1];
      result.encryptedProg[r.offset + b + 0] = r.wordSwap ? b1 : b0;
      result.encryptedProg[r.offset + b + 1] = r.wordSwap ? b0 : b1;
    }
    loadedAnyProg = true;
  }

  if (!loadedAnyProg) {
    throw std::runtime_error("No Program ROM entries defined in LUT for: " +
                             result.setPrefix);
  }

  CPS2::CPS2Crypt::decrypt(result.encryptedProg, result.decryptedProg,
                           result.keyFile);
  return result;
}

void writePatchedZipSet(LoadedBaseSet &base, const fs::path &outZipPath) {
  const auto &g = *base.game;

  for (uint16_t i = 0; i < g.romCount; ++i) {
    const auto &r = CPS2::Lut::kRoms[g.romStart + i];
    if (r.region != CPS2::Lut::Region::Program) {
      continue;
    }
    ZipEntryData *entry = findZipRomEntry(base.allEntries, r);
    if (!entry || entry->data.size() < r.fileOffset + r.size) {
      throw std::runtime_error("Cannot write back missing program ROM: " +
                               std::string(r.name));
    }
    for (uint32_t b = 0; b + 1 < r.size; b += 2) {
      const uint8_t b0 = base.encryptedProg[r.offset + b + 0];
      const uint8_t b1 = base.encryptedProg[r.offset + b + 1];
      entry->data[r.fileOffset + b + 0] = r.wordSwap ? b1 : b0;
      entry->data[r.fileOffset + b + 1] = r.wordSwap ? b0 : b1;
    }
  }

  mz_zip_archive outZip{};
  if (!mz_zip_writer_init_file(&outZip, outZipPath.string().c_str(), 0)) {
    throw std::runtime_error("Failed to create output ZIP: " +
                             outZipPath.string());
  }
  struct ZipWriterGuard {
    mz_zip_archive *z;
    ~ZipWriterGuard() { mz_zip_writer_end(z); }
  } guard{&outZip};

  for (const auto &entry : base.allEntries) {
    if (!mz_zip_writer_add_mem(&outZip, entry.filename.c_str(),
                               entry.data.data(), entry.data.size(),
                               MZ_DEFAULT_COMPRESSION)) {
      throw std::runtime_error("Failed to add entry to output ZIP: " +
                               entry.filename);
    }
  }

  if (!mz_zip_writer_finalize_archive(&outZip)) {
    throw std::runtime_error("Failed to finalize patched ZIP archive");
  }
}

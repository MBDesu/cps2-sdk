#include "patcher/rom_set.h"
#include "common/binary_io.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <unordered_set>

#include <miniz.h>

namespace {

void readZipEntries(const fs::path &zipPath, std::vector<ZipEntryData> &out) {
  mz_zip_archive zip{};
  if (!mz_zip_reader_init_file(&zip, zipPath.string().c_str(), 0)) {
    throw std::runtime_error("Failed to open ZIP archive: " + zipPath.string());
  }
  struct ZipGuard {
    mz_zip_archive *z;
    ~ZipGuard() { mz_zip_reader_end(z); }
  } guard{&zip};

  const mz_uint numFiles = mz_zip_reader_get_num_files(&zip);
  out.reserve(out.size() + numFiles);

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
    entry.archivePath = st.m_filename;
    std::replace(entry.archivePath.begin(), entry.archivePath.end(), '\\', '/');
    entry.filename = fs::path(entry.archivePath).filename().string();
    entry.crc32 = st.m_crc32;
    entry.data.assign(static_cast<uint8_t *>(ptr),
                      static_cast<uint8_t *>(ptr) + uncompSize);
    mz_free(ptr);
    out.push_back(std::move(entry));
  }
}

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

  if (const auto *g = bySetName(zipStem))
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

template <typename EntryPtr, typename Vec>
EntryPtr findZipRomEntryImpl(Vec &entries, const CPS2::Lut::RomDesc &r,
                             std::string_view preferredSubdir) {
  auto hasSize = [&r](const auto &e) {
    return e.data.size() >= static_cast<size_t>(r.fileOffset) + r.size;
  };

  std::string preferredPath;
  if (!preferredSubdir.empty()) {
    preferredPath.reserve(preferredSubdir.size() + 1u + r.name.size());
    preferredPath.append(preferredSubdir);
    preferredPath.push_back('/');
    preferredPath.append(r.name);

    for (auto &e : entries) {
      if (hasSize(e) && e.archivePath == preferredPath && r.crc32 != 0u &&
          e.crc32 == r.crc32) {
        return &e;
      }
    }
  }

  for (auto &e : entries) {
    if (hasSize(e) && e.filename == r.name && r.crc32 != 0u &&
        e.crc32 == r.crc32) {
      return &e;
    }
  }

  if (!preferredPath.empty()) {
    for (auto &e : entries) {
      if (hasSize(e) && e.archivePath == preferredPath) {
        return &e;
      }
    }
  }

  for (auto &e : entries) {
    if (hasSize(e) && e.archivePath == r.name) {
      return &e;
    }
  }

  for (auto &e : entries) {
    if (hasSize(e) && e.filename == r.name) {
      return &e;
    }
  }

  if (r.crc32 != 0u) {
    for (auto &e : entries) {
      if (hasSize(e) && e.crc32 == r.crc32) {
        return &e;
      }
    }
  }

  if (r.region != CPS2::Lut::Region::Key) {
    const std::string targetExt = fs::path(r.name).extension().string();
    if (!targetExt.empty()) {
      for (auto &e : entries) {
        if (hasSize(e) && fs::path(e.filename).extension() == targetExt) {
          return &e;
        }
      }
    }
  }

  return nullptr;
}

const ZipEntryData *findEntryByFilename(const std::vector<ZipEntryData> &entries,
                                        std::string_view name, size_t minSize) {
  for (const auto &e : entries) {
    if (e.archivePath == name && e.data.size() >= minSize) {
      return &e;
    }
  }
  for (const auto &e : entries) {
    if (e.filename == name && e.data.size() >= minSize) {
      return &e;
    }
  }
  return nullptr;
}

} // namespace

ZipEntryData *findZipRomEntry(std::vector<ZipEntryData> &entries,
                              const CPS2::Lut::RomDesc &r,
                              std::string_view preferredSubdir) {
  return findZipRomEntryImpl<ZipEntryData *>(entries, r, preferredSubdir);
}

const ZipEntryData *findZipRomEntry(const std::vector<ZipEntryData> &entries,
                                    const CPS2::Lut::RomDesc &r,
                                    std::string_view preferredSubdir) {
  return findZipRomEntryImpl<const ZipEntryData *>(entries, r, preferredSubdir);
}

LoadedBaseSet loadBaseZipSet(const fs::path &zipPath,
                             const fs::path &keyOverride,
                             std::string_view gameOverride,
                             const fs::path &parentZipPath) {
  std::vector<ZipEntryData> rawEntries;
  readZipEntries(zipPath, rawEntries);
  if (!parentZipPath.empty()) {
    readZipEntries(parentZipPath, rawEntries);
  }

  LoadedBaseSet result;
  result.game =
      findGameDesc(zipPath.stem().string(), gameOverride, rawEntries);
  if (!result.game) {
    throw std::runtime_error("Could not identify CPS2 game in MAME LUT for: " +
                             zipPath.string());
  }
  result.setPrefix = std::string(result.game->setName);

  // Auto-discover sibling parent ZIP for split sets when needed.
  if (parentZipPath.empty() && !result.game->parentName.empty()) {
    bool missingAny = false;
    for (uint16_t i = 0; i < result.game->romCount; ++i) {
      const auto &r = CPS2::Lut::kRoms[result.game->romStart + i];
      if (!findZipRomEntry(rawEntries, r, result.setPrefix)) {
        missingAny = true;
        break;
      }
    }
    if (missingAny) {
      const fs::path siblingParent =
          zipPath.parent_path() /
          (std::string(result.game->parentName) + ".zip");
      if (siblingParent != zipPath && fs::exists(siblingParent)) {
        readZipEntries(siblingParent, rawEntries);
      }
    }
  }

  const auto &g = *result.game;
  std::string resolvedKeyName = result.setPrefix + ".key";

  if (!keyOverride.empty()) {
    const auto rawKey = readFile(keyOverride);
    if (rawKey.size() < 20) {
      throw std::runtime_error("Key file must be at least 20 bytes: " +
                               keyOverride.string());
    }
    std::memcpy(result.rawKeyBytes.data(), rawKey.data(), 20);
    result.keyFile = CPS2::CPS2Crypt::parseKeyBytes(rawKey);
  } else {
    const ZipEntryData *matchedKey = nullptr;
    for (uint16_t i = 0; i < g.romCount; ++i) {
      const auto &r = CPS2::Lut::kRoms[g.romStart + i];
      if (r.region != CPS2::Lut::Region::Key) {
        continue;
      }
      if (const ZipEntryData *cand =
              findZipRomEntry(rawEntries, r, result.setPrefix)) {
        matchedKey = cand;
        resolvedKeyName = std::string(r.name);
        break;
      }
    }
    if (!matchedKey) {
      matchedKey =
          findEntryByFilename(rawEntries, result.setPrefix + ".key", 20u);
    }
    if (!matchedKey && !g.parentName.empty()) {
      const std::string parentKey = std::string(g.parentName) + ".key";
      if (const ZipEntryData *pk =
              findEntryByFilename(rawEntries, parentKey, 20u)) {
        matchedKey = pk;
        resolvedKeyName = parentKey;
      }
    }
    if (!matchedKey) {
      const ZipEntryData *soleKey = nullptr;
      size_t keyCount = 0u;
      for (const auto &e : rawEntries) {
        if (fs::path(e.filename).extension() == ".key" && e.data.size() >= 20u) {
          soleKey = &e;
          ++keyCount;
        }
      }
      if (keyCount == 1u) {
        matchedKey = soleKey;
        resolvedKeyName = soleKey->filename;
      }
    }
    if (!matchedKey || matchedKey->data.size() < 20u) {
      throw std::runtime_error("No valid .key file matching '" +
                               result.setPrefix + ".key' found inside: " +
                               zipPath.string());
    }
    std::memcpy(result.rawKeyBytes.data(), matchedKey->data.data(), 20u);
    result.keyFile = CPS2::CPS2Crypt::parseKeyBytes(result.rawKeyBytes);
  }

  result.encryptedProg.assign(g.progSize, 0xff);
  std::unordered_set<std::string> addedNames;

  auto appendFlatEntry = [&](const CPS2::Lut::RomDesc &r,
                             const ZipEntryData &src) {
    const std::string flatName(r.name);
    if (!addedNames.insert(flatName).second) {
      return;
    }
    ZipEntryData copy;
    copy.filename = flatName;
    copy.archivePath = flatName;
    copy.crc32 = src.crc32;
    copy.data = src.data;
    result.allEntries.push_back(std::move(copy));
  };

  bool loadedAnyProg = false;
  for (uint16_t i = 0; i < g.romCount; ++i) {
    const auto &r = CPS2::Lut::kRoms[g.romStart + i];
    if (r.region == CPS2::Lut::Region::Program) {
      const ZipEntryData *entry =
          findZipRomEntry(rawEntries, r, result.setPrefix);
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
      appendFlatEntry(r, *entry);
      loadedAnyProg = true;
    } else if (r.region == CPS2::Lut::Region::Graphics ||
               r.region == CPS2::Lut::Region::AudioZ80 ||
               r.region == CPS2::Lut::Region::QSoundSample) {
      if (const ZipEntryData *entry =
              findZipRomEntry(rawEntries, r, result.setPrefix)) {
        appendFlatEntry(r, *entry);
      }
    }
  }

  if (!loadedAnyProg) {
    throw std::runtime_error("No Program ROM entries defined in LUT for: " +
                             result.setPrefix);
  }

  if (addedNames.insert(resolvedKeyName).second) {
    ZipEntryData keyEntry;
    keyEntry.filename = resolvedKeyName;
    keyEntry.archivePath = resolvedKeyName;
    keyEntry.data.assign(result.rawKeyBytes.begin(), result.rawKeyBytes.end());
    keyEntry.crc32 = static_cast<uint32_t>(
        mz_crc32(MZ_CRC32_INIT, keyEntry.data.data(), keyEntry.data.size()));
    result.allEntries.push_back(std::move(keyEntry));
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

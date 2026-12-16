#pragma once
#ifndef MODULE_PATCHER_MRA_WRITER_H
#define MODULE_PATCHER_MRA_WRITER_H

#include "common/mra_common.h"
#include "patcher/rom_set.h"

#include <cstdint>
#include <vector>

std::vector<uint8_t> buildMraGfxStream(const LoadedBaseSet &base);
void writePatchedMra(const LoadedBaseSet &base,
                     const std::vector<uint8_t> &origEncryptedProg,
                     const std::vector<uint8_t> &origGfxStream,
                     const std::vector<uint8_t> &patchedGfxStream,
                     const MraOptions &opts);

#endif // MODULE_PATCHER_MRA_WRITER_H

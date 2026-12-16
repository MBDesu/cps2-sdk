#pragma once
#ifndef MODULE_PACKER_HOMEBREW_MRA_H
#define MODULE_PACKER_HOMEBREW_MRA_H

#include "common/mra_common.h"
#include "packer/homebrew_rom.h"

void writeHomebrewMra(const HomebrewRomManifest &manifest,
                      const MraOptions &opts);

#endif // MODULE_PACKER_HOMEBREW_MRA_H

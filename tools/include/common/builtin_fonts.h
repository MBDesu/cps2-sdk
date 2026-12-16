#pragma once
#ifndef MODULE_COMMON_BUILTIN_FONTS_H
#define MODULE_COMMON_BUILTIN_FONTS_H

#include <cstdint>
#include <vector>

std::vector<uint8_t> buildBuiltinFontRegion();
std::vector<uint8_t> buildBuiltinSpriteFont16x16();

#endif // MODULE_COMMON_BUILTIN_FONTS_H

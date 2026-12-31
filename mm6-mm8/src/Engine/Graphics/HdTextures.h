#pragma once

#include <optional>
#include <string_view>

#include "Library/Image/Image.h"

/** The 3DS has no use for larger pictures. */
inline int spriteScale() { return 1; }
inline std::optional<RgbaImage> loadHdBitmap(std::string_view, int, int, bool, int * = nullptr) { return {}; }

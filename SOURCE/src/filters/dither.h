// Aseprite
// Copyright (C) 2001-2015  David Capello
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

#include "doc/color.h"
#include <vector>

namespace filters {

  enum class DitherMethod {
    None,
    FloydSteinberg,
    Bayer4x4,
    Bayer8x8
  };

  namespace dither {

    void applyFloydSteinberg(
        std::vector<doc::color_t>& colors,
        int blocksX, int blocksY,
        const std::vector<doc::color_t>& palette,
        float strength);

    void applyBayer(
        std::vector<doc::color_t>& colors,
        int blocksX, int blocksY,
        const std::vector<doc::color_t>& palette,
        float strength,
        int bayerSize);

  } // namespace dither

} // namespace filters

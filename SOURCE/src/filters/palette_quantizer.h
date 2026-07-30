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

  enum class PixelPalette {
    NES,
    GameBoy,
    PICO8,
    Commodore64,
    Grayscale4,
    Grayscale8,
    Adaptive
  };

  namespace palette_quantizer {

    std::vector<doc::color_t> getPalette(PixelPalette type);

    doc::color_t quantizeToPalette(int r, int g, int b, int a,
                                   const std::vector<doc::color_t>& palette);

    std::vector<doc::color_t> computeAdaptivePalette(
        const std::vector<doc::color_t>& colors, int k);

  } // namespace palette_quantizer

} // namespace filters

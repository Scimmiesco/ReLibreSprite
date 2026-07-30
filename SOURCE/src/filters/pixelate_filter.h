// Aseprite
// Copyright (C) 2001-2015  David Capello
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

#include "filters/filter.h"
#include "filters/dither.h"
#include "filters/palette_quantizer.h"

#include "doc/color.h"
#include <vector>

namespace doc {
  class Image;
  class Palette;
}

namespace filters {

  class PixelateFilter : public Filter {
  public:
    PixelateFilter();

    void setPixelSize(int size);
    void setPaletteType(PixelPalette type);
    void setAdaptiveColors(int n);
    void setDitherMethod(DitherMethod method);
    void setDitherStrength(float strength);

    int getPixelSize() const { return m_pixelSize; }
    PixelPalette getPaletteType() const { return m_paletteType; }
    int getAdaptiveColors() const { return m_adaptiveColors; }
    DitherMethod getDitherMethod() const { return m_ditherMethod; }
    float getDitherStrength() const { return m_ditherStrength; }

    const char* getName();
    void applyToRgba(FilterManager* filterMgr);
    void applyToGrayscale(FilterManager* filterMgr);
    void applyToIndexed(FilterManager* filterMgr);

  private:
    void ensureCache(const doc::Image* src, const doc::Palette* pal);
    doc::color_t getBlockColor(int bx, int by) const;

    int m_pixelSize;
    PixelPalette m_paletteType;
    int m_adaptiveColors;
    DitherMethod m_ditherMethod;
    float m_ditherStrength;

    bool m_cacheValid;
    int m_blocksX;
    int m_blocksY;
    std::vector<doc::color_t> m_blockColors;
  };

} // namespace filters

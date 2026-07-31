// Aseprite
// Copyright (C) 2001-2015  David Capello
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "filters/pixelate_filter.h"

#include "doc/image.h"
#include "doc/image_impl.h"
#include "doc/palette.h"
#include "doc/primitives_fast.h"
#include "doc/rgbmap.h"
#include "filters/dither.h"
#include "filters/filter_indexed_data.h"
#include "filters/filter_manager.h"
#include "filters/palette_quantizer.h"

#include <algorithm>

namespace filters {

using namespace doc;

PixelateFilter::PixelateFilter()
  : m_targetResolution(128)
  , m_paletteType(PixelPalette::NES)
  , m_adaptiveColors(16)
  , m_ditherMethod(DitherMethod::None)
  , m_ditherStrength(0.5f)
  , m_cacheValid(false)
  , m_downW(0)
  , m_downH(0)
  , m_srcW(0)
  , m_srcH(0)
{
}

void PixelateFilter::setTargetResolution(int size)
{
  m_targetResolution = std::max(1, std::min(size, 1024));
  m_cacheValid = false;
}

void PixelateFilter::setPaletteType(PixelPalette type)
{
  m_paletteType = type;
  m_cacheValid = false;
}

void PixelateFilter::setAdaptiveColors(int n)
{
  m_adaptiveColors = std::max(2, std::min(n, 256));
  m_cacheValid = false;
}

void PixelateFilter::setDitherMethod(DitherMethod method)
{
  m_ditherMethod = method;
  m_cacheValid = false;
}

void PixelateFilter::setDitherStrength(float strength)
{
  m_ditherStrength = std::max(0.0f, std::min(strength, 1.0f));
  m_cacheValid = false;
}

const char* PixelateFilter::getName()
{
  return "Pixelate";
}

void PixelateFilter::calculateTargetDims(int srcW, int srcH, int targetRes,
                                         int& outW, int& outH) {
  int maxDim = std::max(srcW, srcH);
  if (maxDim <= 0) {
    outW = outH = 1;
    return;
  }
  float aspect = (float)maxDim / (float)targetRes;
  outW = std::max(1, (int)(srcW / aspect + 0.5f));
  outH = std::max(1, (int)(srcH / aspect + 0.5f));
}

void PixelateFilter::ensureCache(const Image* src, const Palette* pal)
{
  if (m_cacheValid)
    return;
  m_cacheValid = true;

  m_srcW = src->width();
  m_srcH = src->height();
  calculateTargetDims(m_srcW, m_srcH, m_targetResolution, m_downW, m_downH);

  m_downPixels.resize(m_downW * m_downH);
  PixelFormat format = src->pixelFormat();

  for (int dy = 0; dy < m_downH; dy++) {
    int sy = dy * m_srcH / m_downH;
    for (int dx = 0; dx < m_downW; dx++) {
      int sx = dx * m_srcW / m_downW;

      color_t c;
      if (format == IMAGE_RGB) {
        c = get_pixel_fast<RgbTraits>(src, sx, sy);
      }
      else if (format == IMAGE_GRAYSCALE) {
        uint16_t g = get_pixel_fast<GrayscaleTraits>(src, sx, sy);
        int v = graya_getv(g);
        int a = graya_geta(g);
        c = rgba(v, v, v, a);
      }
      else if (format == IMAGE_INDEXED && pal) {
        uint8_t idx = get_pixel_fast<IndexedTraits>(src, sx, sy);
        c = pal->getEntry(idx);
      }
      else {
        c = rgba(0, 0, 0, 255);
      }

      m_downPixels[dy * m_downW + dx] = c;
    }
  }

  std::vector<color_t> palette = palette_quantizer::getPalette(m_paletteType);
  if (m_paletteType == PixelPalette::Adaptive) {
    palette = palette_quantizer::computeAdaptivePalette(m_downPixels,
                                                        m_adaptiveColors);
  }
  if (palette.empty())
    return;

  if (m_ditherMethod == DitherMethod::FloydSteinberg) {
    dither::applyFloydSteinberg(m_downPixels, m_downW, m_downH,
                                palette, m_ditherStrength);
  }
  else if (m_ditherMethod == DitherMethod::Bayer4x4) {
    dither::applyBayer(m_downPixels, m_downW, m_downH,
                       palette, m_ditherStrength, 4);
  }
  else if (m_ditherMethod == DitherMethod::Bayer8x8) {
    dither::applyBayer(m_downPixels, m_downW, m_downH,
                       palette, m_ditherStrength, 8);
  }
  else {
    for (auto& c : m_downPixels) {
      c = palette_quantizer::quantizeToPalette(
        rgba_getr(c), rgba_getg(c), rgba_getb(c), rgba_geta(c), palette);
    }
  }
}

void PixelateFilter::applyToRgba(FilterManager* filterMgr)
{
  const Image* src = filterMgr->getSourceImage();
  ensureCache(src, nullptr);
  if (m_downPixels.empty())
    return;

  uint32_t* dst = (uint32_t*)filterMgr->getDestinationAddress();
  int x = filterMgr->x();
  int x2 = x + filterMgr->getWidth();
  int y = filterMgr->y();

  for (; x < x2; ++x) {
    if (filterMgr->skipPixel()) {
      ++dst;
      continue;
    }
    int dx = x * m_downW / m_srcW;
    int dy = y * m_downH / m_srcH;
    *(dst++) = m_downPixels[dy * m_downW + dx];
  }
}

void PixelateFilter::applyToGrayscale(FilterManager* filterMgr)
{
  const Image* src = filterMgr->getSourceImage();
  ensureCache(src, nullptr);
  if (m_downPixels.empty())
    return;

  uint16_t* dst = (uint16_t*)filterMgr->getDestinationAddress();
  int x = filterMgr->x();
  int x2 = x + filterMgr->getWidth();
  int y = filterMgr->y();

  for (; x < x2; ++x) {
    if (filterMgr->skipPixel()) {
      ++dst;
      continue;
    }
    int dx = x * m_downW / m_srcW;
    int dy = y * m_downH / m_srcH;
    color_t c = m_downPixels[dy * m_downW + dx];
    int v = rgb_luma(rgba_getr(c), rgba_getg(c), rgba_getb(c));
    *(dst++) = graya(v, rgba_geta(c));
  }
}

void PixelateFilter::applyToIndexed(FilterManager* filterMgr)
{
  const Image* src = filterMgr->getSourceImage();
  const Palette* pal = filterMgr->getIndexedData()->getPalette();
  const RgbMap* rgbmap = filterMgr->getIndexedData()->getRgbMap();
  ensureCache(src, pal);
  if (m_downPixels.empty())
    return;

  uint8_t* dst = (uint8_t*)filterMgr->getDestinationAddress();
  int x = filterMgr->x();
  int x2 = x + filterMgr->getWidth();
  int y = filterMgr->y();

  for (; x < x2; ++x) {
    if (filterMgr->skipPixel()) {
      ++dst;
      continue;
    }
    int dx = x * m_downW / m_srcW;
    int dy = y * m_downH / m_srcH;
    color_t c = m_downPixels[dy * m_downW + dx];
    *(dst++) = rgbmap->mapColor(rgba_getr(c), rgba_getg(c),
                                rgba_getb(c), rgba_geta(c));
  }
}

} // namespace filters

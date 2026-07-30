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
  : m_pixelSize(8)
  , m_paletteType(PixelPalette::NES)
  , m_adaptiveColors(16)
  , m_ditherMethod(DitherMethod::None)
  , m_ditherStrength(0.5f)
  , m_cacheValid(false)
  , m_blocksX(0)
  , m_blocksY(0)
{
}

void PixelateFilter::setPixelSize(int size)
{
  m_pixelSize = std::max(1, std::min(size, 128));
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

void PixelateFilter::ensureCache(const Image* src, const Palette* pal)
{
  if (m_cacheValid)
    return;
  m_cacheValid = true;

  int imgW = src->width();
  int imgH = src->height();
  m_blocksX = (imgW + m_pixelSize - 1) / m_pixelSize;
  m_blocksY = (imgH + m_pixelSize - 1) / m_pixelSize;
  int totalBlocks = m_blocksX * m_blocksY;

  std::vector<color_t> exactColors(totalBlocks, rgba(0, 0, 0, 0));
  PixelFormat format = src->pixelFormat();

  for (int by = 0; by < m_blocksY; ++by) {
    for (int bx = 0; bx < m_blocksX; ++bx) {
      int x0 = bx * m_pixelSize;
      int y0 = by * m_pixelSize;
      int x1 = std::min(x0 + m_pixelSize, imgW);
      int y1 = std::min(y0 + m_pixelSize, imgH);
      int count = (x1 - x0) * (y1 - y0);
      if (count == 0)
        continue;

      int sumR = 0, sumG = 0, sumB = 0, sumA = 0;

      for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
          if (format == IMAGE_RGB) {
            color_t c = get_pixel_fast<RgbTraits>(src, x, y);
            sumR += rgba_getr(c);
            sumG += rgba_getg(c);
            sumB += rgba_getb(c);
            sumA += rgba_geta(c);
          }
          else if (format == IMAGE_GRAYSCALE) {
            uint16_t c = get_pixel_fast<GrayscaleTraits>(src, x, y);
            int v = graya_getv(c);
            sumR += v;
            sumG += v;
            sumB += v;
            sumA += graya_geta(c);
          }
          else if (format == IMAGE_INDEXED && pal) {
            uint8_t idx = get_pixel_fast<IndexedTraits>(src, x, y);
            color_t c = pal->getEntry(idx);
            sumR += rgba_getr(c);
            sumG += rgba_getg(c);
            sumB += rgba_getb(c);
            sumA += rgba_geta(c);
          }
        }
      }

      int idx = by * m_blocksX + bx;
      exactColors[idx] = rgba(sumR / count, sumG / count,
                              sumB / count, sumA / count);
    }
  }

  std::vector<color_t> palette = palette_quantizer::getPalette(m_paletteType);
  if (m_paletteType == PixelPalette::Adaptive) {
    palette = palette_quantizer::computeAdaptivePalette(exactColors,
                                                        m_adaptiveColors);
  }
  if (palette.empty())
    palette.push_back(rgba(0, 0, 0, 255));

  m_blockColors = exactColors;

  if (m_ditherMethod == DitherMethod::FloydSteinberg) {
    dither::applyFloydSteinberg(m_blockColors, m_blocksX, m_blocksY,
                                palette, m_ditherStrength);
  }
  else if (m_ditherMethod == DitherMethod::Bayer4x4) {
    dither::applyBayer(m_blockColors, m_blocksX, m_blocksY,
                       palette, m_ditherStrength, 4);
  }
  else if (m_ditherMethod == DitherMethod::Bayer8x8) {
    dither::applyBayer(m_blockColors, m_blocksX, m_blocksY,
                       palette, m_ditherStrength, 8);
  }
  else {
    for (auto& c : m_blockColors) {
      c = palette_quantizer::quantizeToPalette(
        rgba_getr(c), rgba_getg(c), rgba_getb(c), rgba_geta(c), palette);
    }
  }
}

void PixelateFilter::applyToRgba(FilterManager* filterMgr)
{
  const Image* src = filterMgr->getSourceImage();
  ensureCache(src, nullptr);

  uint32_t* dst_address = (uint32_t*)filterMgr->getDestinationAddress();
  int x = filterMgr->x();
  int x2 = x + filterMgr->getWidth();
  int y = filterMgr->y();

  for (; x < x2; ++x) {
    if (filterMgr->skipPixel()) {
      ++dst_address;
      continue;
    }
    int bx = std::min(x / m_pixelSize, m_blocksX - 1);
    int by = std::min(y / m_pixelSize, m_blocksY - 1);
    *(dst_address++) = m_blockColors[by * m_blocksX + bx];
  }
}

void PixelateFilter::applyToGrayscale(FilterManager* filterMgr)
{
  const Image* src = filterMgr->getSourceImage();
  ensureCache(src, nullptr);

  uint16_t* dst_address = (uint16_t*)filterMgr->getDestinationAddress();
  int x = filterMgr->x();
  int x2 = x + filterMgr->getWidth();
  int y = filterMgr->y();

  for (; x < x2; ++x) {
    if (filterMgr->skipPixel()) {
      ++dst_address;
      continue;
    }
    int bx = std::min(x / m_pixelSize, m_blocksX - 1);
    int by = std::min(y / m_pixelSize, m_blocksY - 1);
    color_t c = m_blockColors[by * m_blocksX + bx];
    int v = rgb_luma(rgba_getr(c), rgba_getg(c), rgba_getb(c));
    *(dst_address++) = graya(v, rgba_geta(c));
  }
}

void PixelateFilter::applyToIndexed(FilterManager* filterMgr)
{
  const Image* src = filterMgr->getSourceImage();
  const Palette* pal = filterMgr->getIndexedData()->getPalette();
  const RgbMap* rgbmap = filterMgr->getIndexedData()->getRgbMap();
  ensureCache(src, pal);

  uint8_t* dst_address = (uint8_t*)filterMgr->getDestinationAddress();
  int x = filterMgr->x();
  int x2 = x + filterMgr->getWidth();
  int y = filterMgr->y();

  for (; x < x2; ++x) {
    if (filterMgr->skipPixel()) {
      ++dst_address;
      continue;
    }
    int bx = std::min(x / m_pixelSize, m_blocksX - 1);
    int by = std::min(y / m_pixelSize, m_blocksY - 1);
    color_t c = m_blockColors[by * m_blocksX + bx];
    *(dst_address++) = rgbmap->mapColor(rgba_getr(c), rgba_getg(c),
                                         rgba_getb(c), rgba_geta(c));
  }
}

} // namespace filters

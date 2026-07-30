// Aseprite
// Copyright (C) 2001-2015  David Capello
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "filters/dither.h"
#include "filters/palette_quantizer.h"
#include "doc/color.h"
#include <algorithm>
#include <cmath>

namespace filters {
namespace dither {

using namespace doc;

namespace {

color_t quantize(int r, int g, int b, int a,
                 const std::vector<color_t>& palette) {
  return palette_quantizer::quantizeToPalette(r, g, b, a, palette);
}

// clang-format off
const int bayer4[4][4] = {
  {  0,  8,  2, 10 },
  { 12,  4, 14,  6 },
  {  3, 11,  1,  9 },
  { 15,  7, 13,  5 }
};

const int bayer8[8][8] = {
  {  0, 32,  8, 40,  2, 34, 10, 42 },
  { 48, 16, 56, 24, 50, 18, 58, 26 },
  { 12, 44,  4, 36, 14, 46,  6, 38 },
  { 60, 28, 52, 20, 62, 30, 54, 22 },
  {  3, 35, 11, 43,  1, 33,  9, 41 },
  { 51, 19, 59, 27, 49, 17, 57, 25 },
  { 15, 47,  7, 39, 13, 45,  5, 37 },
  { 63, 31, 55, 23, 61, 29, 53, 21 }
};
// clang-format on

} // anonymous namespace

void applyFloydSteinberg(
    std::vector<color_t>& colors,
    int blocksX, int blocksY,
    const std::vector<color_t>& palette,
    float strength) {
  if (palette.empty() || blocksX <= 0 || blocksY <= 0) return;

  std::vector<float> errorR(blocksX * blocksY, 0.0f);
  std::vector<float> errorG(blocksX * blocksY, 0.0f);
  std::vector<float> errorB(blocksX * blocksY, 0.0f);
  std::vector<float> errorA(blocksX * blocksY, 0.0f);

  for (int by = 0; by < blocksY; ++by) {
    for (int bx = 0; bx < blocksX; ++bx) {
      int idx = by * blocksX + bx;
      color_t exact = colors[idx];

      int r = rgba_getr(exact) + (int)(errorR[idx] * strength);
      int g = rgba_getg(exact) + (int)(errorG[idx] * strength);
      int b = rgba_getb(exact) + (int)(errorB[idx] * strength);
      int a = rgba_geta(exact) + (int)(errorA[idx] * strength);

      color_t quantized = quantize(r, g, b, a, palette);

      float er = (float)(rgba_getr(exact) - rgba_getr(quantized));
      float eg = (float)(rgba_getg(exact) - rgba_getg(quantized));
      float eb = (float)(rgba_getb(exact) - rgba_getb(quantized));
      float ea = (float)(rgba_geta(exact) - rgba_geta(quantized));

      if (bx + 1 < blocksX) {
        int n = by * blocksX + (bx + 1);
        errorR[n] += er * 7.0f / 16.0f;
        errorG[n] += eg * 7.0f / 16.0f;
        errorB[n] += eb * 7.0f / 16.0f;
        errorA[n] += ea * 7.0f / 16.0f;
      }
      if (by + 1 < blocksY) {
        if (bx - 1 >= 0) {
          int n = (by + 1) * blocksX + (bx - 1);
          errorR[n] += er * 3.0f / 16.0f;
          errorG[n] += eg * 3.0f / 16.0f;
          errorB[n] += eb * 3.0f / 16.0f;
          errorA[n] += ea * 3.0f / 16.0f;
        }
        {
          int n = (by + 1) * blocksX + bx;
          errorR[n] += er * 5.0f / 16.0f;
          errorG[n] += eg * 5.0f / 16.0f;
          errorB[n] += eb * 5.0f / 16.0f;
          errorA[n] += ea * 5.0f / 16.0f;
        }
        if (bx + 1 < blocksX) {
          int n = (by + 1) * blocksX + (bx + 1);
          errorR[n] += er * 1.0f / 16.0f;
          errorG[n] += eg * 1.0f / 16.0f;
          errorB[n] += eb * 1.0f / 16.0f;
          errorA[n] += ea * 1.0f / 16.0f;
        }
      }

      colors[idx] = quantized;
    }
  }
}

void applyBayer(
    std::vector<color_t>& colors,
    int blocksX, int blocksY,
    const std::vector<color_t>& palette,
    float strength,
    int bayerSize) {
  if (palette.empty() || blocksX <= 0 || blocksY <= 0) return;

  for (int by = 0; by < blocksY; ++by) {
    for (int bx = 0; bx < blocksX; ++bx) {
      int idx = by * blocksX + bx;
      color_t exact = colors[idx];

      int threshold;
      if (bayerSize == 4) {
        threshold = bayer4[by % 4][bx % 4] * 16 - 128;
      } else {
        threshold = bayer8[by % 8][bx % 8] * 4 - 128;
      }

      int r = rgba_getr(exact) + (int)(threshold * strength);
      int g = rgba_getg(exact) + (int)(threshold * strength);
      int b = rgba_getb(exact) + (int)(threshold * strength);

      colors[idx] = quantize(r, g, b, rgba_geta(exact), palette);
    }
  }
}

} // namespace dither
} // namespace filters

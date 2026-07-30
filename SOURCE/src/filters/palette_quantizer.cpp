// Aseprite
// Copyright (C) 2001-2015  David Capello
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "filters/palette_quantizer.h"

#include "doc/color.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <random>

namespace filters {
namespace palette_quantizer {

using namespace doc;

namespace {

color_t makeRgba(int r, int g, int b, int a = 255) {
  return rgba(std::max(0, std::min(255, r)),
              std::max(0, std::min(255, g)),
              std::max(0, std::min(255, b)),
              std::max(0, std::min(255, a)));
}

int colorDistSq(color_t a, color_t b) {
  int dr = (int)rgba_getr(a) - (int)rgba_getr(b);
  int dg = (int)rgba_getg(a) - (int)rgba_getg(b);
  int db = (int)rgba_getb(a) - (int)rgba_getb(b);
  int da = (int)rgba_geta(a) - (int)rgba_geta(b);
  return dr*dr + dg*dg + db*db + da*da;
}

// ── NES palette (simplified 16 colors) ──
std::vector<color_t> nesPalette() {
  return {
    makeRgba(0x00, 0x00, 0x00), // Black
    makeRgba(0x00, 0x00, 0xAA), // Dark Blue
    makeRgba(0xAA, 0x00, 0xAA), // Dark Purple
    makeRgba(0x00, 0xAA, 0x00), // Dark Green
    makeRgba(0xAA, 0x55, 0x00), // Brown
    makeRgba(0x55, 0x55, 0x55), // Dark Gray
    makeRgba(0xAA, 0xAA, 0xAA), // Light Gray
    makeRgba(0xFF, 0xFF, 0xFF), // White
    makeRgba(0xAA, 0x00, 0x00), // Red
    makeRgba(0xFF, 0x55, 0x00), // Orange
    makeRgba(0xFF, 0xAA, 0x00), // Yellow
    makeRgba(0x55, 0xFF, 0x00), // Lime
    makeRgba(0x00, 0xAA, 0x55), // Green
    makeRgba(0x00, 0xAA, 0xAA), // Cyan
    makeRgba(0x00, 0x55, 0xFF), // Blue
    makeRgba(0xAA, 0x00, 0xFF), // Purple
  };
}

// ── GameBoy (4 classic green shades) ──
std::vector<color_t> gameboyPalette() {
  return {
    makeRgba(0x0F, 0x38, 0x0F), // Darkest
    makeRgba(0x30, 0x62, 0x30), // Dark
    makeRgba(0x8B, 0xAC, 0x0F), // Light
    makeRgba(0x9B, 0xBC, 0x0F), // Lightest
  };
}

// ── PICO-8 16-color palette ──
std::vector<color_t> pico8Palette() {
  return {
    makeRgba(0x00, 0x00, 0x00), // Black
    makeRgba(0x1D, 0x2B, 0x53), // Dark Blue
    makeRgba(0x7E, 0x25, 0x53), // Dark Purple
    makeRgba(0x00, 0x87, 0x51), // Dark Green
    makeRgba(0xAB, 0x52, 0x36), // Brown
    makeRgba(0x5F, 0x57, 0x4F), // Dark Gray
    makeRgba(0xC2, 0xC3, 0xC7), // Light Gray
    makeRgba(0xFF, 0xF1, 0xE8), // White
    makeRgba(0xFF, 0x00, 0x4D), // Red
    makeRgba(0xFF, 0xA3, 0x00), // Orange
    makeRgba(0xFF, 0xEC, 0x27), // Yellow
    makeRgba(0x00, 0xE4, 0x36), // Green
    makeRgba(0x29, 0xAD, 0xFF), // Blue
    makeRgba(0x83, 0x76, 0x9C), // Lavender
    makeRgba(0xFF, 0x77, 0xA8), // Pink
    makeRgba(0xFF, 0xCC, 0xAA), // Peach
  };
}

// ── Commodore 64 16-color palette ──
std::vector<color_t> c64Palette() {
  return {
    makeRgba(0x00, 0x00, 0x00), // Black
    makeRgba(0xFF, 0xFF, 0xFF), // White
    makeRgba(0x88, 0x00, 0x00), // Red
    makeRgba(0xAA, 0xFF, 0xEE), // Cyan
    makeRgba(0xCC, 0x44, 0xCC), // Purple
    makeRgba(0x00, 0xCC, 0x55), // Green
    makeRgba(0x00, 0x00, 0xAA), // Blue
    makeRgba(0xEE, 0xEE, 0x77), // Yellow
    makeRgba(0xDD, 0x88, 0x55), // Orange
    makeRgba(0x66, 0x44, 0x00), // Brown
    makeRgba(0xFF, 0x77, 0x77), // Light Red
    makeRgba(0x33, 0x33, 0x33), // Dark Gray
    makeRgba(0x77, 0x77, 0x77), // Mid Gray
    makeRgba(0xAA, 0xFF, 0x66), // Light Green
    makeRgba(0x00, 0x88, 0xFF), // Light Blue
    makeRgba(0xBB, 0xBB, 0xBB), // Light Gray
  };
}

std::vector<color_t> grayscalePalette(int levels) {
  std::vector<color_t> pal;
  for (int i = 0; i < levels; ++i) {
    int v = (int)(255.0f * i / (levels - 1) + 0.5f);
    pal.push_back(makeRgba(v, v, v));
  }
  return pal;
}

} // anonymous namespace

std::vector<color_t> getPalette(PixelPalette type) {
  switch (type) {
    case PixelPalette::NES:          return nesPalette();
    case PixelPalette::GameBoy:      return gameboyPalette();
    case PixelPalette::PICO8:        return pico8Palette();
    case PixelPalette::Commodore64:  return c64Palette();
    case PixelPalette::Grayscale4:   return grayscalePalette(4);
    case PixelPalette::Grayscale8:   return grayscalePalette(8);
    case PixelPalette::Adaptive:     return {};
  }
  return {};
}

color_t quantizeToPalette(int r, int g, int b, int a,
                          const std::vector<color_t>& palette) {
  if (palette.empty()) return rgba(r, g, b, a);
  int bestDist = 0x7FFFFFFF;
  color_t bestColor = palette[0];
  color_t input = rgba(r, g, b, a);
  for (const auto& c : palette) {
    int d = colorDistSq(input, c);
    if (d < bestDist) {
      bestDist = d;
      bestColor = c;
    }
  }
  return bestColor;
}

std::vector<color_t> computeAdaptivePalette(
    const std::vector<color_t>& colors, int k) {
  if (colors.empty() || k <= 0)
    return { rgba(0, 0, 0, 255) };
  if ((int)colors.size() <= k) {
    auto pal = colors;
    pal.erase(std::unique(pal.begin(), pal.end()), pal.end());
    return pal;
  }

  int n = (int)colors.size();
  k = std::min(k, n);

  // K-means++ initialization
  std::vector<color_t> centroids;
  std::mt19937 rng(42);
  centroids.push_back(colors[0]);

  for (int ci = 1; ci < k; ++ci) {
    std::vector<int> dists(n, 0x7FFFFFFF);
    int totalDist = 0;
    for (int i = 0; i < n; ++i) {
      int minD = 0x7FFFFFFF;
      for (const auto& c : centroids) {
        int d = colorDistSq(colors[i], c);
        if (d < minD) minD = d;
      }
      dists[i] = minD;
      totalDist += minD;
    }
    if (totalDist == 0) {
      // All remaining points coincide with existing centroids
      break;
    }
    int r = rng() % (totalDist + 1);
    int accum = 0;
    int chosen = 0;
    for (int i = 0; i < n; ++i) {
      accum += dists[i];
      if (accum >= r) { chosen = i; break; }
    }
    centroids.push_back(colors[chosen]);
  }

  if ((int)centroids.size() < k) {
    // Pad with unique colors we haven't used
    for (const auto& c : colors) {
      if ((int)centroids.size() >= k) break;
      bool found = false;
      for (const auto& cent : centroids) {
        if (cent == c) { found = true; break; }
      }
      if (!found) centroids.push_back(c);
    }
  }

  // Lloyd's algorithm
  std::vector<int> assignments(n, 0);
  for (int iter = 0; iter < 20; ++iter) {
    bool changed = false;
    // Assign
    for (int i = 0; i < n; ++i) {
      int bestC = 0;
      int bestD = 0x7FFFFFFF;
      for (int ci = 0; ci < (int)centroids.size(); ++ci) {
        int d = colorDistSq(colors[i], centroids[ci]);
        if (d < bestD) { bestD = d; bestC = ci; }
      }
      if (assignments[i] != bestC) {
        assignments[i] = bestC;
        changed = true;
      }
    }
    if (!changed) break;

    // Update
    std::vector<int64_t> sumR(centroids.size(), 0);
    std::vector<int64_t> sumG(centroids.size(), 0);
    std::vector<int64_t> sumB(centroids.size(), 0);
    std::vector<int64_t> sumA(centroids.size(), 0);
    std::vector<int> counts(centroids.size(), 0);
    for (int i = 0; i < n; ++i) {
      int ci = assignments[i];
      color_t col = colors[i];
      sumR[ci] += rgba_getr(col);
      sumG[ci] += rgba_getg(col);
      sumB[ci] += rgba_getb(col);
      sumA[ci] += rgba_geta(col);
      counts[ci]++;
    }
    for (int ci = 0; ci < (int)centroids.size(); ++ci) {
      if (counts[ci] > 0) {
        centroids[ci] = makeRgba(
          (int)(sumR[ci] / counts[ci]),
          (int)(sumG[ci] / counts[ci]),
          (int)(sumB[ci] / counts[ci]),
          (int)(sumA[ci] / counts[ci]));
      }
    }
  }

  return centroids;
}

} // namespace palette_quantizer
} // namespace filters

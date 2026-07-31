// Aseprite
// Copyright (C) 2001-2015  David Capello
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/commands/command.h"
#include "app/commands/filters/filter_manager_impl.h"
#include "app/commands/filters/filter_window.h"
#include "app/commands/params.h"
#include "app/context.h"
#include "app/context_access.h"
#include "app/document.h"
#include "app/document_api.h"
#include "app/ini_file.h"
#include "app/modules/gui.h"
#include "app/transaction.h"
#include "doc/algorithm/resize_image.h"
#include "doc/cel.h"
#include "doc/cels_range.h"
#include "doc/image.h"
#include "doc/image_impl.h"
#include "doc/layer.h"
#include "doc/mask.h"
#include "doc/palette.h"
#include "doc/primitives_fast.h"
#include "doc/rgbmap.h"
#include "doc/sprite.h"
#include "filters/dither.h"
#include "filters/palette_quantizer.h"
#include "filters/pixelate_filter.h"
#include "ui/box.h"
#include "ui/button.h"
#include "ui/combobox.h"
#include "ui/grid.h"
#include "ui/label.h"
#include "ui/slider.h"
#include "ui/widget.h"

namespace app {

using namespace filters;
using namespace ui;

static const char* ConfigSection = "Pixelate";

static PixelPalette stringToPalette(const std::string& s) {
  if (s == "GameBoy")      return PixelPalette::GameBoy;
  if (s == "PICO8")        return PixelPalette::PICO8;
  if (s == "PICO-8")       return PixelPalette::PICO8;
  if (s == "C64")          return PixelPalette::Commodore64;
  if (s == "Commodore64")  return PixelPalette::Commodore64;
  if (s == "Grayscale4")   return PixelPalette::Grayscale4;
  if (s == "Grayscale8")   return PixelPalette::Grayscale8;
  if (s == "Adaptive")     return PixelPalette::Adaptive;
  return PixelPalette::NES;
}

static DitherMethod stringToDither(const std::string& s) {
  if (s == "FloydSteinberg") return DitherMethod::FloydSteinberg;
  if (s == "Bayer4x4")       return DitherMethod::Bayer4x4;
  if (s == "Bayer8x8")       return DitherMethod::Bayer8x8;
  return DitherMethod::None;
}

static void quantizeImagePixels(doc::Image* image,
                                const doc::Palette* pal,
                                const doc::RgbMap* rgbmap,
                                PixelPalette palType,
                                int adaptiveColors,
                                DitherMethod ditherMethod,
                                float ditherStrength)
{
  int w = image->width();
  int h = image->height();
  doc::PixelFormat format = image->pixelFormat();

  std::vector<doc::color_t> pixels(w * h);
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      doc::color_t c;
      if (format == doc::IMAGE_RGB) {
        c = doc::get_pixel_fast<doc::RgbTraits>(image, x, y);
      }
      else if (format == doc::IMAGE_GRAYSCALE) {
        uint16_t g = doc::get_pixel_fast<doc::GrayscaleTraits>(image, x, y);
        int v = doc::graya_getv(g);
        int a = doc::graya_geta(g);
        c = doc::rgba(v, v, v, a);
      }
      else if (format == doc::IMAGE_INDEXED && pal) {
        uint8_t idx = doc::get_pixel_fast<doc::IndexedTraits>(image, x, y);
        c = pal->getEntry(idx);
      }
      else {
        c = doc::rgba(0, 0, 0, 255);
      }
      pixels[y * w + x] = c;
    }
  }

  std::vector<doc::color_t> palette = palette_quantizer::getPalette(palType);
  if (palType == PixelPalette::Adaptive) {
    palette = palette_quantizer::computeAdaptivePalette(pixels, adaptiveColors);
  }
  if (palette.empty())
    return;

  if (ditherMethod == DitherMethod::FloydSteinberg) {
    dither::applyFloydSteinberg(pixels, w, h, palette, ditherStrength);
  }
  else if (ditherMethod == DitherMethod::Bayer4x4) {
    dither::applyBayer(pixels, w, h, palette, ditherStrength, 4);
  }
  else if (ditherMethod == DitherMethod::Bayer8x8) {
    dither::applyBayer(pixels, w, h, palette, ditherStrength, 8);
  }
  else {
    for (auto& c : pixels) {
      c = palette_quantizer::quantizeToPalette(
        doc::rgba_getr(c), doc::rgba_getg(c),
        doc::rgba_getb(c), doc::rgba_geta(c), palette);
    }
  }

  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      doc::color_t c = pixels[y * w + x];
      if (format == doc::IMAGE_RGB) {
        doc::put_pixel_fast<doc::RgbTraits>(image, x, y, c);
      }
      else if (format == doc::IMAGE_GRAYSCALE) {
        int v = doc::rgb_luma(doc::rgba_getr(c),
                              doc::rgba_getg(c),
                              doc::rgba_getb(c));
        doc::put_pixel_fast<doc::GrayscaleTraits>(image, x, y,
          doc::graya(v, doc::rgba_geta(c)));
      }
      else if (format == doc::IMAGE_INDEXED && rgbmap) {
        uint8_t idx = rgbmap->mapColor(
          doc::rgba_getr(c), doc::rgba_getg(c),
          doc::rgba_getb(c), doc::rgba_geta(c));
        doc::put_pixel_fast<doc::IndexedTraits>(image, x, y, idx);
      }
    }
  }
}

class PixelateWindow : public FilterWindow {
public:
  PixelateWindow(PixelateFilter& filter, FilterManagerImpl& filterMgr,
                 bool& resizeCanvas)
    : FilterWindow("Pixelate", ConfigSection, &filterMgr,
                   WithoutChannelsSelector,
                   WithoutTiledCheckBox)
    , m_filter(filter)
    , m_resizeCanvas(resizeCanvas)
    , m_grid(2, false)
    , m_targetResLabel("Target Resolution:")
    , m_targetResSlider(4, 1024, m_filter.getTargetResolution())
    , m_paletteLabel("Palette:")
    , m_ditherLabel("Dithering:")
    , m_ditherStrengthLabel("Dither Strength:")
    , m_ditherStrengthSlider(0, 100,
        (int)(m_filter.getDitherStrength() * 100))
    , m_resizeCanvasCheck("Resize Canvas")
  {
    m_paletteCombo.addItem("NES");
    m_paletteCombo.addItem("GameBoy");
    m_paletteCombo.addItem("PICO-8");
    m_paletteCombo.addItem("Commodore 64");
    m_paletteCombo.addItem("Grayscale 4");
    m_paletteCombo.addItem("Grayscale 8");
    m_paletteCombo.addItem("Adaptive");
    m_paletteCombo.setSelectedItemIndex((int)m_filter.getPaletteType());

    m_ditherCombo.addItem("None");
    m_ditherCombo.addItem("Floyd-Steinberg");
    m_ditherCombo.addItem("Bayer 4x4");
    m_ditherCombo.addItem("Bayer 8x8");
    m_ditherCombo.setSelectedItemIndex((int)m_filter.getDitherMethod());

    m_targetResSlider.Change.connect(&PixelateWindow::onTargetResChange, this);
    m_paletteCombo.Change.connect(&PixelateWindow::onPaletteChange, this);
    m_ditherCombo.Change.connect(&PixelateWindow::onDitherChange, this);
    m_ditherStrengthSlider.Change.connect(&PixelateWindow::onDitherStrengthChange, this);
    m_resizeCanvasCheck.Click.connect(&PixelateWindow::onResizeCanvasClick, this);

    m_grid.addChildInCell(&m_targetResLabel, 1, 1, 0);
    m_targetResSlider.setExpansive(true);
    m_grid.addChildInCell(&m_targetResSlider, 1, 1, ui::HORIZONTAL);

    m_grid.addChildInCell(&m_paletteLabel, 1, 1, 0);
    m_paletteCombo.setExpansive(true);
    m_grid.addChildInCell(&m_paletteCombo, 1, 1, ui::HORIZONTAL);

    m_grid.addChildInCell(&m_ditherLabel, 1, 1, 0);
    m_ditherCombo.setExpansive(true);
    m_grid.addChildInCell(&m_ditherCombo, 1, 1, ui::HORIZONTAL);

    m_grid.addChildInCell(&m_ditherStrengthLabel, 1, 1, 0);
    m_ditherStrengthSlider.setExpansive(true);
    m_grid.addChildInCell(&m_ditherStrengthSlider, 1, 1, ui::HORIZONTAL);

    m_grid.addChildInCell(&m_resizeCanvasCheck, 2, 1, 0);

    getContainer()->addChild(&m_grid);
    m_resizeCanvasCheck.setSelected(m_resizeCanvas);
  }

protected:
  void onTargetResChange()
  {
    m_filter.setTargetResolution(m_targetResSlider.getValue());
    restartPreview();
  }

  void onPaletteChange()
  {
    m_filter.setPaletteType(
      (PixelPalette)m_paletteCombo.getSelectedItemIndex());
    restartPreview();
  }

  void onDitherChange()
  {
    m_filter.setDitherMethod(
      (DitherMethod)m_ditherCombo.getSelectedItemIndex());
    restartPreview();
  }

  void onDitherStrengthChange()
  {
    m_filter.setDitherStrength(m_ditherStrengthSlider.getValue() / 100.0f);
    restartPreview();
  }

  void onResizeCanvasClick(Event&)
  {
    m_resizeCanvas = m_resizeCanvasCheck.isSelected();
  }

private:
  PixelateFilter& m_filter;
  bool& m_resizeCanvas;
  ui::Grid m_grid;
  ui::Label m_targetResLabel;
  ui::Slider m_targetResSlider;
  ui::Label m_paletteLabel;
  ui::ComboBox m_paletteCombo;
  ui::Label m_ditherLabel;
  ui::ComboBox m_ditherCombo;
  ui::Label m_ditherStrengthLabel;
  ui::Slider m_ditherStrengthSlider;
  ui::CheckBox m_resizeCanvasCheck;
};

class PixelateCommand : public Command {
public:
  PixelateCommand();
  Command* clone() const override { return new PixelateCommand(*this); }

protected:
  void onLoadParams(const Params& params) override;
  bool onEnabled(Context* context) override;
  void onExecute(Context* context) override;

private:
  void doResizeCanvas(Context* context);

  int m_targetResolution = 128;
  PixelPalette m_palette = PixelPalette::NES;
  DitherMethod m_dither = DitherMethod::None;
  float m_ditherStrength = 0.5f;
  bool m_useDialog = true;
  bool m_resizeCanvas = false;
  bool m_resizeCanvasSet = false;
  int m_adaptiveColors = 16;
};

PixelateCommand::PixelateCommand()
  : Command("Pixelate",
            "Pixelate",
            CmdRecordableFlag)
{
}

void PixelateCommand::onLoadParams(const Params& params)
{
  m_useDialog = true;
  m_resizeCanvas = false;
  m_resizeCanvasSet = false;

  if (params.empty())
    return;

  if (params.has_param("dialog")) {
    m_useDialog = (params.get_as<int>("dialog") != 0);
  }

  if (params.has_param("pixelSize"))
    m_targetResolution = params.get_as<int>("pixelSize");
  if (params.has_param("palette"))
    m_palette = stringToPalette(params.get("palette"));
  if (params.has_param("dither"))
    m_dither = stringToDither(params.get("dither"));
  if (params.has_param("ditherStrength"))
    m_ditherStrength = params.get_as<float>("ditherStrength");
  if (params.has_param("resizeCanvas")) {
    m_resizeCanvas = (params.get_as<int>("resizeCanvas") != 0);
    m_resizeCanvasSet = true;
  }
  if (params.has_param("adaptiveColors"))
    m_adaptiveColors = params.get_as<int>("adaptiveColors");

  if (params.has_param("pixelSize") || params.has_param("palette")
      || params.has_param("dither") || params.has_param("ditherStrength")
      || params.has_param("resizeCanvas")) {
    if (!params.has_param("dialog"))
      m_useDialog = false;
  }
}

bool PixelateCommand::onEnabled(Context* context)
{
  return context->checkFlags(ContextFlags::ActiveDocumentIsWritable |
                             ContextFlags::HasActiveSprite);
}

void PixelateCommand::onExecute(Context* context)
{
  PixelateFilter filter;
  filter.setTargetResolution(m_targetResolution);
  filter.setPaletteType(m_palette);
  filter.setDitherMethod(m_dither);
  filter.setDitherStrength(m_ditherStrength);

  if (m_useDialog) {
    filter.setTargetResolution(
      get_config_int(ConfigSection, "TargetResolution", m_targetResolution));
    filter.setPaletteType(
      (PixelPalette)get_config_int(ConfigSection, "Palette", (int)m_palette));
    filter.setDitherMethod(
      (DitherMethod)get_config_int(ConfigSection, "Dither", (int)m_dither));
    filter.setDitherStrength(
      get_config_int(ConfigSection, "DitherStrength", (int)(m_ditherStrength * 100)) / 100.0f);
    if (!m_resizeCanvasSet)
      m_resizeCanvas = get_config_int(ConfigSection, "ResizeCanvas", 0) != 0;

    FilterManagerImpl filterMgr(context, &filter);
    filterMgr.setTarget(TARGET_RED_CHANNEL |
                        TARGET_GREEN_CHANNEL |
                        TARGET_BLUE_CHANNEL |
                        TARGET_GRAY_CHANNEL |
                        TARGET_ALPHA_CHANNEL);

    PixelateWindow window(filter, filterMgr, m_resizeCanvas);
    if (window.doModal()) {
      set_config_int(ConfigSection, "TargetResolution",
                     filter.getTargetResolution());
      set_config_int(ConfigSection, "Palette", (int)filter.getPaletteType());
      set_config_int(ConfigSection, "Dither", (int)filter.getDitherMethod());
      set_config_int(ConfigSection, "DitherStrength",
                     (int)(filter.getDitherStrength() * 100));
      set_config_int(ConfigSection, "ResizeCanvas", m_resizeCanvas ? 1 : 0);

      m_targetResolution = filter.getTargetResolution();
      m_palette = filter.getPaletteType();
      m_dither = filter.getDitherMethod();
      m_ditherStrength = filter.getDitherStrength();

      if (m_resizeCanvas) {
        doResizeCanvas(context);
      }
    }
  }
  else {
    bool useResize = m_resizeCanvasSet ? m_resizeCanvas : (get_config_int(ConfigSection, "ResizeCanvas", 0) != 0);
    if (useResize) {
      doResizeCanvas(context);
    }
    else {
      FilterManagerImpl filterMgr(context, &filter);
      filterMgr.setTarget(TARGET_RED_CHANNEL |
                          TARGET_GREEN_CHANNEL |
                          TARGET_BLUE_CHANNEL |
                          TARGET_GRAY_CHANNEL |
                          TARGET_ALPHA_CHANNEL);
      filterMgr.applyToTarget();
      update_screen_for_document(filterMgr.document());
    }
  }
}

void PixelateCommand::doResizeCanvas(Context* context)
{
  ContextWriter writer(context);
  Document* document = writer.document();
  Sprite* sprite = writer.sprite();

  int targetW, targetH;
  PixelateFilter::calculateTargetDims(sprite->width(), sprite->height(),
                                       m_targetResolution, targetW, targetH);

  Transaction transaction(context, "Pixelate");
  DocumentApi api(document, transaction);

  auto scale_x = [&](int x) { return x * targetW / sprite->width(); };
  auto scale_y = [&](int y) { return y * targetH / sprite->height(); };

  for (auto cel : sprite->uniqueCels()) {
    api.setCelPosition(sprite, cel,
                       scale_x(cel->x()),
                       scale_y(cel->y()));

    doc::Image* image = cel->image();
    if (image && !cel->link()) {
      int celW = std::max(1, scale_x(image->width()));
      int celH = std::max(1, scale_y(image->height()));

      ImageRef new_image(
        doc::Image::create(image->pixelFormat(), celW, celH));
      new_image->setMaskColor(image->maskColor());

      doc::algorithm::fixup_image_transparent_colors(image);
      doc::algorithm::resize_image(
        image, new_image.get(),
        doc::algorithm::RESIZE_METHOD_NEAREST_NEIGHBOR,
        sprite->palette(cel->frame()),
        sprite->rgbMap(cel->frame()),
        -1);

      quantizeImagePixels(new_image.get(),
                          sprite->palette(cel->frame()),
                          sprite->rgbMap(cel->frame()),
                          m_palette,
                          m_adaptiveColors,
                          m_dither,
                          m_ditherStrength);

      api.replaceImage(sprite, cel->imageRef(), new_image);
    }
  }

  api.setSpriteSize(sprite, targetW, targetH);
  transaction.commit();
  update_screen_for_document(document);
}

Command* CommandFactory::createPixelateCommand()
{
  return new PixelateCommand;
}

} // namespace app

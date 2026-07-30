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
#include "app/ini_file.h"
#include "app/modules/gui.h"
#include "doc/mask.h"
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

static const char* ConfigSection = "Pixelate";

class PixelateWindow : public FilterWindow {
public:
  PixelateWindow(PixelateFilter& filter, FilterManagerImpl& filterMgr)
    : FilterWindow("Pixelate", ConfigSection, &filterMgr,
                   WithoutChannelsSelector,
                   WithoutTiledCheckBox)
    , m_filter(filter)
    , m_grid(2, false)
    , m_pixelSizeLabel("Pixel Size:")
    , m_pixelSizeSlider(1, 64, m_filter.getPixelSize())
    , m_paletteLabel("Palette:")
    , m_ditherLabel("Dithering:")
    , m_ditherStrengthLabel("Dither Strength:")
    , m_ditherStrengthSlider(0, 100,
        (int)(m_filter.getDitherStrength() * 100))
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

    m_pixelSizeSlider.Change.connect(&PixelateWindow::onPixelSizeChange, this);
    m_paletteCombo.Change.connect(&PixelateWindow::onPaletteChange, this);
    m_ditherCombo.Change.connect(&PixelateWindow::onDitherChange, this);
    m_ditherStrengthSlider.Change.connect(&PixelateWindow::onDitherStrengthChange, this);

    m_grid.addChildInCell(&m_pixelSizeLabel, 1, 1, 0);
    m_pixelSizeSlider.setExpansive(true);
    m_grid.addChildInCell(&m_pixelSizeSlider, 1, 1, ui::HORIZONTAL);

    m_grid.addChildInCell(&m_paletteLabel, 1, 1, 0);
    m_paletteCombo.setExpansive(true);
    m_grid.addChildInCell(&m_paletteCombo, 1, 1, ui::HORIZONTAL);

    m_grid.addChildInCell(&m_ditherLabel, 1, 1, 0);
    m_ditherCombo.setExpansive(true);
    m_grid.addChildInCell(&m_ditherCombo, 1, 1, ui::HORIZONTAL);

    m_grid.addChildInCell(&m_ditherStrengthLabel, 1, 1, 0);
    m_ditherStrengthSlider.setExpansive(true);
    m_grid.addChildInCell(&m_ditherStrengthSlider, 1, 1, ui::HORIZONTAL);

    getContainer()->addChild(&m_grid);
  }

protected:
  void onPixelSizeChange()
  {
    m_filter.setPixelSize(m_pixelSizeSlider.getValue());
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

private:
  PixelateFilter& m_filter;
  ui::Grid m_grid;
  ui::Label m_pixelSizeLabel;
  ui::Slider m_pixelSizeSlider;
  ui::Label m_paletteLabel;
  ui::ComboBox m_paletteCombo;
  ui::Label m_ditherLabel;
  ui::ComboBox m_ditherCombo;
  ui::Label m_ditherStrengthLabel;
  ui::Slider m_ditherStrengthSlider;
};

static PixelPalette stringToPalette(const std::string& s) {
  if (s == "GameBoy")   return PixelPalette::GameBoy;
  if (s == "PICO8")     return PixelPalette::PICO8;
  if (s == "PICO-8")    return PixelPalette::PICO8;
  if (s == "C64")       return PixelPalette::Commodore64;
  if (s == "Commodore64") return PixelPalette::Commodore64;
  if (s == "Grayscale4") return PixelPalette::Grayscale4;
  if (s == "Grayscale8") return PixelPalette::Grayscale8;
  if (s == "Adaptive")  return PixelPalette::Adaptive;
  return PixelPalette::NES;
}

static DitherMethod stringToDither(const std::string& s) {
  if (s == "FloydSteinberg") return DitherMethod::FloydSteinberg;
  if (s == "Bayer4x4")       return DitherMethod::Bayer4x4;
  if (s == "Bayer8x8")       return DitherMethod::Bayer8x8;
  return DitherMethod::None;
}

class PixelateCommand : public Command {
public:
  PixelateCommand();
  Command* clone() const override { return new PixelateCommand(*this); }

protected:
  void onLoadParams(const Params& params) override;
  bool onEnabled(Context* context) override;
  void onExecute(Context* context) override;

private:
  int m_pixelSize = 8;
  PixelPalette m_palette = PixelPalette::NES;
  DitherMethod m_dither = DitherMethod::None;
  float m_ditherStrength = 0.5f;
  bool m_useDialog = true;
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
  if (params.empty())
    return;

  if (params.has_param("dialog")) {
    m_useDialog = (params.get_as<int>("dialog") != 0);
  }

  if (params.has_param("pixelSize"))
    m_pixelSize = params.get_as<int>("pixelSize");
  if (params.has_param("palette"))
    m_palette = stringToPalette(params.get("palette"));
  if (params.has_param("dither"))
    m_dither = stringToDither(params.get("dither"));
  if (params.has_param("ditherStrength"))
    m_ditherStrength = params.get_as<float>("ditherStrength");

  if (params.has_param("pixelSize") || params.has_param("palette")
      || params.has_param("dither") || params.has_param("ditherStrength")) {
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

  if (m_useDialog) {
    filter.setPixelSize(get_config_int(ConfigSection, "PixelSize", 8));
    filter.setPaletteType(
      (PixelPalette)get_config_int(ConfigSection, "Palette", 0));
    filter.setDitherMethod(
      (DitherMethod)get_config_int(ConfigSection, "Dither", 0));
    filter.setDitherStrength(
      get_config_int(ConfigSection, "DitherStrength", 50) / 100.0f);

    FilterManagerImpl filterMgr(context, &filter);
    filterMgr.setTarget(TARGET_RED_CHANNEL |
                        TARGET_GREEN_CHANNEL |
                        TARGET_BLUE_CHANNEL |
                        TARGET_GRAY_CHANNEL |
                        TARGET_ALPHA_CHANNEL);

    PixelateWindow window(filter, filterMgr);
    if (window.doModal()) {
      set_config_int(ConfigSection, "PixelSize", filter.getPixelSize());
      set_config_int(ConfigSection, "Palette", (int)filter.getPaletteType());
      set_config_int(ConfigSection, "Dither", (int)filter.getDitherMethod());
      set_config_int(ConfigSection, "DitherStrength",
                     (int)(filter.getDitherStrength() * 100));
    }
  }
  else {
    filter.setPixelSize(m_pixelSize);
    filter.setPaletteType(m_palette);
    filter.setDitherMethod(m_dither);
    filter.setDitherStrength(m_ditherStrength);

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

Command* CommandFactory::createPixelateCommand()
{
  return new PixelateCommand;
}

} // namespace app

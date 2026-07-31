// LibreSprite
// Copyright (C) 2024  LibreSprite contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/commands/command.h"
#include "app/context.h"
#include "app/ini_file.h"

namespace app {

static const char* ConfigSection = "Pixelate";

class ToggleResizeCanvasCommand : public Command {
public:
  ToggleResizeCanvasCommand();
  Command* clone() const override { return new ToggleResizeCanvasCommand(*this); }

protected:
  bool onChecked(Context* context) override;
  void onExecute(Context* context) override;
};

ToggleResizeCanvasCommand::ToggleResizeCanvasCommand()
  : Command("ToggleResizeCanvas",
            "Resize Canvas",
            CommandFlags(CmdRecordableFlag | CmdStayOpenFlag))
{
}

bool ToggleResizeCanvasCommand::onChecked(Context* context)
{
  return get_config_int(ConfigSection, "ResizeCanvas", 0) != 0;
}

void ToggleResizeCanvasCommand::onExecute(Context* context)
{
  int old = get_config_int(ConfigSection, "ResizeCanvas", 0);
  set_config_int(ConfigSection, "ResizeCanvas", old ? 0 : 1);
}

Command* CommandFactory::createToggleResizeCanvasCommand()
{
  return new ToggleResizeCanvasCommand;
}

} // namespace app

// Markdown Author — small persistent settings file (theme, view, window size).
#pragma once

#include <string>

namespace ma {

struct Settings {
  bool dark = true;
  int mode = 1;
  int width = 1360;
  int height = 880;
  std::string lastFile;
  bool hideDefaultPrompt = false;  // user dismissed the "make me the default" banner
  bool hideDefaultDialog = false;  // user answered "Not now" in the startup dialog
  bool autoReload = true;           // clean external edits reload without asking
};

// Full path of the settings file inside the per-user configuration directory.
std::string settingsFilePath();

bool loadSettings(Settings& out);
bool saveSettings(const Settings& s);

}  // namespace ma

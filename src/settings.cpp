// Markdown Author — settings persistence.
#include "settings.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

#include "platform.h"

namespace ma {
namespace {

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' ||
                   s[b - 1] == '\n'))
    --b;
  return s.substr(a, b - a);
}

std::string joinPath(const std::string& dir, const char* name) {
  if (dir.empty()) return std::string(name);
  char last = dir[dir.size() - 1];
  if (last == '/' || last == '\\') return dir + name;
  return dir + "/" + name;
}

}  // namespace

std::string settingsFilePath() {
  return joinPath(plat::configDir(), "settings.ini");
}

bool loadSettings(Settings& out) {
  std::ifstream in(settingsFilePath(), std::ios::binary);
  if (!in) return false;
  std::stringstream ss;
  ss << in.rdbuf();
  std::string line;
  std::istringstream lines(ss.str());
  while (std::getline(lines, line)) {
    if (line.empty() || line[0] == '#' || line[0] == ';') continue;
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string key = trim(line.substr(0, eq));
    std::string value = trim(line.substr(eq + 1));
    if (key == "theme") {
      out.dark = value != "light";
    } else if (key == "mode") {
      int m = std::atoi(value.c_str());
      if (m >= 0 && m <= 2) out.mode = m;
    } else if (key == "width") {
      int w = std::atoi(value.c_str());
      if (w >= 640 && w <= 10000) out.width = w;
    } else if (key == "height") {
      int h = std::atoi(value.c_str());
      if (h >= 420 && h <= 10000) out.height = h;
    } else if (key == "last_file") {
      out.lastFile = value;
    } else if (key == "default_prompt") {
      out.hideDefaultPrompt = value == "hidden";
    } else if (key == "default_dialog") {
      out.hideDefaultDialog = value == "hidden";
    } else if (key == "reload") {
      out.autoReload = value != "ask";
    }
  }
  return true;
}

bool saveSettings(const Settings& s) {
  std::string path = settingsFilePath();
  if (path.empty()) return false;
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out << "# Markdown Author user settings\n";
  out << "theme=" << (s.dark ? "dark" : "light") << "\n";
  out << "mode=" << s.mode << "\n";
  out << "width=" << s.width << "\n";
  out << "height=" << s.height << "\n";
  if (!s.lastFile.empty()) out << "last_file=" << s.lastFile << "\n";
  out << "default_prompt=" << (s.hideDefaultPrompt ? "hidden" : "show") << "\n";
  out << "default_dialog=" << (s.hideDefaultDialog ? "hidden" : "show") << "\n";
  out << "reload=" << (s.autoReload ? "auto" : "ask") << "\n";
  out.flush();
  return bool(out);
}

}  // namespace ma

// Markdown Author — platform abstraction.
// One thin native backend per OS (Win32 / X11 / Cocoa); everything above this
// line is portable C++.
#pragma once

#include <string>

#include "core.h"

namespace plat {

enum class KeyCode : int {
  Unknown = 0,
  Left = 1,
  Right = 2,
  Up = 3,
  Down = 4,
  Home = 5,
  End = 6,
  PageUp = 7,
  PageDown = 8,
  Insert = 9,
  Delete = 10,
  Backspace = 11,
  Enter = 12,
  Tab = 13,
  Escape = 14,
  Space = 15,
  F1 = 16,
  F2,
  F3,
  F4,
  F5,
  F6,
  F7,
  F8,
  F9,
  F10,
  F11,
  F12,
  // Printable keys use their uppercase ASCII code.
  LetterA = 'A',
  LetterB,
  LetterC,
  LetterD,
  LetterE,
  LetterF,
  LetterG,
  LetterH,
  LetterI,
  LetterJ,
  LetterK,
  LetterL,
  LetterM,
  LetterN,
  LetterO,
  LetterP,
  LetterQ,
  LetterR,
  LetterS,
  LetterT,
  LetterU,
  LetterV,
  LetterW,
  LetterX,
  LetterY,
  LetterZ,
  Digit0 = '0',
  Digit1,
  Digit2,
  Digit3,
  Digit4,
  Digit5,
  Digit6,
  Digit7,
  Digit8,
  Digit9,
};

enum class EventType {
  NoEvent,
  Close,
  Resize,
  MouseMove,
  MouseDown,
  MouseUp,
  MouseWheel,
  KeyDown,
  KeyUp,
  Text,
  // A file was handed to the running application (Finder "Open With", drag and
  // drop); `text` holds its path.
  OpenFile,
  FocusGained,
  FocusLost,
  Quit,
};

struct Event {
  EventType type = EventType::NoEvent;
  int x = 0, y = 0;          // mouse position in window pixels
  int button = 0;            // 0 none, 1 left, 2 middle, 3 right
  float wheelX = 0, wheelY = 0;
  KeyCode key = KeyCode::Unknown;
  bool shift = false, ctrl = false, alt = false, meta = false;
  bool repeat = false;
  std::string text;          // UTF-8 for Text events
  int width = 0, height = 0; // for Resize
};

enum CursorKind { CursorArrow = 0, CursorIBeam = 1, CursorHand = 2 };

// Creates the native window. Returns false on failure (message in lastError()).
bool init(const char* title, int width, int height);
void shutdown();

// Blocks up to timeoutMs waiting for an event. Returns false on timeout.
bool nextEvent(Event& ev, int timeoutMs);

void present(const ma::Framebuffer& fb);
void setTitle(const std::string& title);
void setCursor(int kind);
void setDarkAppearance(bool dark);
double seconds();
double monitorScale();

std::string openFileDialog();
std::string saveFileDialog(const std::string& suggestedName);
// Flushes temp to disk and then atomically replaces target with it; both must
// sit in the same directory. Returns false, leaving target untouched, when the
// flush or the replacement fails.
bool commitFile(const std::string& temp, const std::string& target);

// Per-user configuration directory, created on demand ("" if unavailable).
std::string configDir();
// Absolute path of the running executable.
std::string executablePath();
// Registers this executable as the handler for Markdown file types, per user.
void registerFileTypes();
// Removes the handler, per user. On Windows, allUsers also cleans every loaded
// profile and, when running elevated, offline profiles.
void unregisterFileTypes(bool allUsers = false);
// Whether the operating system currently opens Markdown files with this
// executable. Unknown when the platform cannot tell (no tooling, no answer).
enum class HandlerStatus { Default, NotDefault, Unknown };
HandlerStatus handlerStatus();
// Sends the user somewhere they can choose Markdown Author as the default app.
void requestDefaultHandler();
std::string clipboardGet();
void clipboardSet(const std::string& text);
void openUrl(const std::string& url);
const std::string& lastError();

}  // namespace plat

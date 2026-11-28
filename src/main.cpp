// Markdown Author — entry point.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "app.h"
#include "png.h"
#include "platform.h"
#include "settings.h"

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

struct Options {
  std::string openPath;
  std::string screenshotPath;
  int width = 1360;
  int height = 880;
  int mode = -1;
  int theme = -1;  // 0 light, 1 dark
  int scroll = 0;
  int ribbon = -1;  // ribbon tab shown in snapshots
  float scale = 0;
  bool help = false;
  bool selfTest = false;
  bool widthSet = false, heightSet = false;
  bool registerTypes = false, unregisterTypes = false, unregisterAll = false;
  bool noRegister = false;
  bool status = false;  // report whether Markdown files open here, then exit
  bool banner = false;  // force the default-app banner in snapshots
};

std::vector<std::string> arguments(int argc, char** argv) {
  std::vector<std::string> out;
#if defined(_WIN32)
  int n = 0;
  LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &n);
  if (wargv) {
    for (int i = 0; i < n; ++i) {
      int len = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr,
                                    nullptr);
      std::string s(size_t(len > 0 ? len - 1 : 0), '\0');
      if (len > 1)
        WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, &s[0], len, nullptr, nullptr);
      out.push_back(s);
    }
    LocalFree(wargv);
  }
  if (out.empty()) out.push_back("Markdown-Author");
#else
  for (int i = 0; i < argc; ++i) out.push_back(argv[i] ? argv[i] : "");
  if (out.empty()) out.push_back("Markdown-Author");
#endif
  return out;
}

void printUsage() {
  std::printf(
      "Markdown Author — a self-contained Markdown editor and viewer\n\n"
      "Usage: Markdown-Author [file.md] [options]\n\n"
      "Options:\n"
      "  --width N        window / snapshot width in logical pixels\n"
      "  --height N       window / snapshot height\n"
      "  --mode N         0 = editor, 1 = split, 2 = preview\n"
      "  --dark            start with the dark theme\n"
      "  --light           start with the light theme\n"
      "  --screenshot F   render the interface to F.png and exit\n"
      "  --scale N        UI scale for snapshots (default 1)\n"
      "  --self-test      exercise editing and rendering paths, then exit\n"
      "  --register       register this executable for Markdown file types\n"
      "  --unregister     remove that file type registration\n"
      "  --unregister-all remove it for all Windows accounts (elevated)\n"
      "  --no-register    leave file type registration untouched\n"
      "  --status         report whether Markdown files open in this app, then exit\n"
      "  --banner         show the default-app banner in snapshots (preview aid)\n"
      "  --ribbon N       ribbon tab in snapshots: 0 Home, 1 Insert, 2 Layout, 3 View\n"
      "  --help           show this message\n");
}

bool parseOptions(const std::vector<std::string>& args, Options& o) {
  for (size_t i = 1; i < args.size(); ++i) {
    const std::string& a = args[i];
    auto next = [&](int& out) {
      if (i + 1 < args.size()) {
        out = std::atoi(args[i + 1].c_str());
        ++i;
      }
    };
    if (a == "--help" || a == "-h") {
      o.help = true;
    } else if (a == "--width") {
      next(o.width);
      o.widthSet = true;
    } else if (a == "--height") {
      next(o.height);
      o.heightSet = true;
    } else if (a == "--register") {
      o.registerTypes = true;
    } else if (a == "--unregister") {
      o.unregisterTypes = true;
    } else if (a == "--unregister-all") {
      o.unregisterTypes = true;
      o.unregisterAll = true;
    } else if (a == "--no-register") {
      o.noRegister = true;
    } else if (a == "--status") {
      o.status = true;
    } else if (a == "--banner") {
      o.banner = true;
    } else if (a == "--mode") {
      next(o.mode);
    } else if (a == "--dark") {
      o.theme = 1;
    } else if (a == "--light") {
      o.theme = 0;
    } else if (a == "--scroll") {
      next(o.scroll);
    } else if (a == "--ribbon") {
      next(o.ribbon);
    } else if (a == "--self-test") {
      o.selfTest = true;
    } else if (a == "--screenshot") {
      if (i + 1 < args.size()) o.screenshotPath = args[++i];
    } else if (a == "--scale") {
      if (i + 1 < args.size()) {
        o.scale = float(std::atof(args[i + 1].c_str()));
        ++i;
      }
    } else if (!a.empty() && a[0] != '-') {
      o.openPath = a;
    }
  }
  if (o.width < 400) o.width = 400;
  if (o.height < 300) o.height = 300;
  return true;
}

int runHeadless(const Options& o) {
  ma::gUiScale = o.scale > 0 ? o.scale : 1.0f;
  ma::Settings saved;
  ma::loadSettings(saved);
  int mode = (o.mode >= 0 && o.mode <= 2) ? o.mode : saved.mode;
  bool dark = o.theme >= 0 ? (o.theme == 1) : saved.dark;
  int width = o.widthSet ? o.width : saved.width;
  int height = o.heightSet ? o.height : saved.height;

  ma::App app;
  app.init(o.openPath);
  app.debugConfigure(mode, dark);
  app.setDefaultPromptHidden(saved.hideDefaultPrompt);
  app.setAutoReload(saved.autoReload);
  if (o.banner) app.debugSetHandlerStatus(plat::HandlerStatus::NotDefault);
  if (o.ribbon >= 0) app.debugSetRibbonTab(o.ribbon);
  if (o.scroll != 0) app.debugScroll(float(o.scroll), float(o.scroll));
  int w = int(float(width) * ma::gUiScale);
  int h = int(float(height) * ma::gUiScale);
  app.setWindowSize(w, h);
  ma::Framebuffer fb;
  fb.resize(w, h);
  app.render(fb);
  if (!ma::writePng(o.screenshotPath, fb.px.data(), fb.w, fb.h)) {
    std::fprintf(stderr, "Could not write %s\n", o.screenshotPath.c_str());
    return 2;
  }
  std::printf("wrote %s (%dx%d)\n", o.screenshotPath.c_str(), fb.w, fb.h);
  return 0;
}

// Exercises editing, parsing, layout and painting without a window.
int runSelfTest() {
  int failures = 0;
  int checks = 0;
  auto expect = [&](bool cond, const char* what) {
    ++checks;
    if (!cond) {
      ++failures;
      std::printf("FAIL: %s\n", what);
    }
  };

  ma::gUiScale = 1.0f;
  ma::App app;
  app.init("samples/demo.md");
  ma::Framebuffer fb;

  auto renderAt = [&](int w, int h, int mode, bool dark) {
    app.debugConfigure(mode, dark);
    app.setWindowSize(w, h);
    fb.resize(w, h);
    app.render(fb);
    app.takeDirty();
  };
  auto key = [&](plat::KeyCode k, bool ctrl = false, bool shift = false) {
    plat::Event e;
    e.type = plat::EventType::KeyDown;
    e.key = k;
    e.ctrl = ctrl;
    e.shift = shift;
    app.handle(e);
  };
  auto type = [&](const std::string& s) {
    for (char c : s) {
      plat::Event e;
      e.type = plat::EventType::Text;
      e.text = std::string(1, c);
      app.handle(e);
    }
  };

  renderAt(1280, 840, 1, true);
  expect(app.debugText().size() > 500, "sample file loads from disk");

  // Select everything and replace it.
  key(plat::KeyCode::LetterA, true);
  type("# Title\n\nBody with **bold**.\n\n- one\n- two\n");
  renderAt(1280, 840, 1, true);
  expect(app.debugText().rfind("# Title", 0) == 0, "typing replaces the selection");

  // Return continues a list item (caret starts on the empty trailing line).
  key(plat::KeyCode::Up);
  key(plat::KeyCode::End);
  key(plat::KeyCode::Enter);
  type("three");
  expect(app.debugText().find("- three") != std::string::npos,
         "Enter continues a bullet list");

  // Undo/redo round trip.
  size_t before = app.debugText().size();
  key(plat::KeyCode::LetterZ, true);
  expect(app.debugText().size() < before, "undo removes the last edit");
  key(plat::KeyCode::LetterY, true);
  expect(app.debugText().find("- three") != std::string::npos, "redo restores it");

  // Bold wrapping and undo of the wrap.
  key(plat::KeyCode::Home, true, false);
  key(plat::KeyCode::End, false, true);
  key(plat::KeyCode::LetterB, true);
  expect(app.debugText().rfind("**# Title", 0) == 0, "Ctrl+B wraps a selection");
  key(plat::KeyCode::LetterZ, true);
  expect(app.debugText().rfind("**# Title", 0) != 0,
         "undo removes the wrapped markers");

  // Ribbon commands.
  key(plat::KeyCode::LetterA, true);
  type("Title\n\nBody\n");
  renderAt(1280, 840, 1, true);
  key(plat::KeyCode::Home, true);
  app.debugRunCommand(ma::BtnH2);
  expect(app.debugText().rfind("## Title", 0) == 0,
         "ribbon heading applies a level");
  app.debugRunCommand(ma::BtnBullets);
  expect(app.debugText().rfind("- ## Title", 0) == 0,
         "ribbon list applies a bullet");
  app.debugRunCommand(ma::BtnTask);
  expect(app.debugText().find("- [ ] ") != std::string::npos,
         "ribbon task adds a checkbox");
  app.debugRunCommand(ma::BtnIndent);
  expect(app.debugText().rfind("  ", 0) == 0, "ribbon indent shifts the line");
  app.debugRunCommand(ma::BtnTable);
  expect(app.debugText().find("| Column |") != std::string::npos,
         "ribbon inserts a table");
  app.debugRunCommand(ma::BtnUndo);
  expect(app.debugText().find("| Column |") == std::string::npos,
         "ribbon undo reverts the insert");

  // A real click on the painted ribbon must reach the command.
  renderAt(1280, 840, 1, true);
  key(plat::KeyCode::Home, true);
  key(plat::KeyCode::End, false, true);
  ma::Rect bold = app.debugButtonRect(ma::BtnBold);
  expect(bold.w > 0, "ribbon buttons are laid out for hit testing");
  expect(app.debugButtonRect(ma::BtnReload).w > 0,
         "reload command is present in the ribbon");
  plat::Event click;
  click.type = plat::EventType::MouseDown;
  click.x = int(bold.cx());
  click.y = int(bold.cy());
  click.button = 1;
  app.handle(click);
  expect(app.debugText().find("**") != std::string::npos,
         "clicking a ribbon button runs its command");
  key(plat::KeyCode::LetterZ, true);
  expect(app.debugText().find("**") == std::string::npos,
         "undo reverts the clicked command");

  app.debugRunCommand(ma::BtnTabInsert);
  renderAt(1280, 840, 1, true);
  expect(app.debugRibbonTab() == 1, "ribbon tabs switch");
  app.debugRunCommand(ma::BtnTabHome);
  renderAt(1280, 840, 1, true);

  // The external-change preference is visible and clickable in the View tab.
  app.debugSetRibbonTab(3);
  renderAt(1280, 840, 1, true);
  expect(app.debugButtonRect(ma::BtnReloadAsk).w > 0,
         "reload preference is exposed in the View tab");
  app.debugRunCommand(ma::BtnReloadAsk);
  expect(!app.autoReload(), "View command selects always ask");
  app.debugRunCommand(ma::BtnReloadAuto);
  expect(app.autoReload(), "View command selects automatic reload");
  app.debugSetRibbonTab(0);
  renderAt(1280, 840, 1, true);

  // Every view mode and theme must paint without tripping over layout.
  renderAt(800, 520, 0, false);
  renderAt(1600, 1000, 2, true);
  renderAt(720, 480, 1, false);
  renderAt(1024, 700, 1, true);
  expect(!fb.px.empty(), "rendering produces pixels");

  // External file monitoring: clean documents reload, local edits are protected.
  std::error_code watchEc;
  std::filesystem::path watchPath =
      std::filesystem::temp_directory_path(watchEc) / "Markdown-Author-watch-test.md";
  if (watchEc) watchPath = std::filesystem::path("build") / "Markdown-Author-watch-test.md";
  auto writeWatch = [&](const std::string& text) {
    std::ofstream out(watchPath, std::ios::binary | std::ios::trunc);
    out << text;
  };
  auto touchWatch = [&]() {
    std::error_code ec;
    const auto stamp = std::filesystem::last_write_time(watchPath, ec);
    if (!ec)
      std::filesystem::last_write_time(watchPath, stamp + std::chrono::seconds(5), ec);
  };
  writeWatch("# Disk one\n");
  {
    ma::App watchApp;
    watchApp.init(watchPath.string());
    expect(watchApp.debugText() == "# Disk one\n",
           "external watcher loads the open file");
    writeWatch("# Disk two\n");
    touchWatch();
    watchApp.debugCheckExternalChanges();
    expect(watchApp.debugText() == "# Disk two\n",
           "external edit reloads a clean document");
    plat::Event text;
    text.type = plat::EventType::Text;
    text.text = "local ";
    watchApp.handle(text);
    writeWatch("# Disk three\n");
    touchWatch();
    watchApp.debugCheckExternalChanges();
    expect(watchApp.debugModalOpen(),
           "external edit prompts when local edits exist");
    expect(watchApp.debugText().find("local ") != std::string::npos,
           "local edits survive the external-change prompt");
  }
  {
    // Always-ask mode must prompt even when the open document is clean.
    ma::App askApp;
    askApp.setAutoReload(false);
    askApp.init(watchPath.string());
    writeWatch("# Disk four\n");
    touchWatch();
    askApp.debugCheckExternalChanges();
    expect(askApp.debugModalOpen(), "always-ask mode prompts for a clean file");
    expect(askApp.debugText() == "# Disk three\n",
           "always-ask mode keeps the document until reload is chosen");
    plat::Event enter;
    enter.type = plat::EventType::KeyDown;
    enter.key = plat::KeyCode::Enter;
    askApp.handle(enter);
    expect(askApp.debugText() == "# Disk four\n",
           "always-ask mode reloads when chosen");
    askApp.setAutoReload(true);
    writeWatch("# Disk five, automatic mode\n");
    touchWatch();
    askApp.debugCheckExternalChanges();
    expect(askApp.debugText() == "# Disk five, automatic mode\n",
           "automatic mode reloads without prompting");
  }
  {
    // Manual reload: the ribbon command reads the file, while Ctrl+R protects edits.
    ma::App reloadApp;
    reloadApp.init(watchPath.string());
    writeWatch("# Manual reload\n");
    touchWatch();
    reloadApp.debugRunCommand(ma::BtnReload);
    expect(reloadApp.debugText() == "# Manual reload\n",
           "ribbon reload reads the file from disk");
    plat::Event text;
    text.type = plat::EventType::Text;
    text.text = "local ";
    reloadApp.handle(text);
    writeWatch("# Manual reload two\n");
    touchWatch();
    plat::Event shortcut;
    shortcut.type = plat::EventType::KeyDown;
    shortcut.key = plat::KeyCode::LetterR;
    shortcut.ctrl = true;
    reloadApp.handle(shortcut);
    expect(reloadApp.debugModalOpen(),
           "manual reload prompts before discarding edits");
    expect(reloadApp.debugText().find("local ") != std::string::npos,
           "manual reload keeps edits until confirmed");
  }
  std::filesystem::remove(watchPath, watchEc);

  // Referenced images are watched and refreshed independently of the document.
  std::error_code imageEc;
  std::filesystem::path imageDir =
      std::filesystem::temp_directory_path(imageEc) / "Markdown-Author-image-watch-test";
  if (imageEc)
    imageDir = std::filesystem::path("build") / "Markdown-Author-image-watch-test";
  std::filesystem::create_directories(imageDir, imageEc);
  const std::filesystem::path imagePath = imageDir / "logo.png";
  std::filesystem::copy_file("samples/logo.png", imagePath,
                             std::filesystem::copy_options::overwrite_existing, imageEc);
  const std::filesystem::path imageDocPath = imageDir / "document.md";
  {
    std::ofstream out(imageDocPath, std::ios::binary | std::ios::trunc);
    out << "![logo](logo.png)\n";
  }
  {
    ma::App imageApp;
    imageApp.init(imageDocPath.string());
    imageApp.setWindowSize(900, 620);
    ma::Framebuffer imageFb;
    imageFb.resize(900, 620);
    imageApp.render(imageFb);
    expect(imageApp.debugImageCount() == 1, "preview caches a referenced image");
    std::error_code touchEc;
    const auto stamp = std::filesystem::last_write_time(imagePath, touchEc);
    if (!touchEc)
      std::filesystem::last_write_time(imagePath, stamp + std::chrono::seconds(5),
                                      touchEc);
    imageApp.debugCheckExternalImages();
    expect(imageApp.debugImageCount() == 0,
           "external image change invalidates its cache");
    imageApp.render(imageFb);
    expect(imageApp.debugImageCount() == 1,
           "changed image is reloaded on the next render");
  }
  std::filesystem::remove_all(imageDir, imageEc);

  // Ctrl+W closes the document and leaves the application running.
  auto pressCtrlW = [](ma::App& a) {
    plat::Event e;
    e.type = plat::EventType::KeyDown;
    e.key = plat::KeyCode::LetterW;
    e.ctrl = true;
    a.handle(e);
  };
  auto pressCtrlShiftT = [](ma::App& a) {
    plat::Event e;
    e.type = plat::EventType::KeyDown;
    e.key = plat::KeyCode::LetterT;
    e.ctrl = true;
    e.shift = true;
    a.handle(e);
  };
  {
    ma::App closeApp;
    closeApp.init("samples/demo.md");
    closeApp.setWindowSize(1000, 700);
    ma::Framebuffer closeFb;
    closeFb.resize(1000, 700);
    closeApp.render(closeFb);

    pressCtrlW(closeApp);
    expect(closeApp.debugText().empty(),
           "Ctrl+W closes a clean document to a blank one");
    expect(closeApp.currentPath().empty(), "a closed document forgets its path");
    expect(!closeApp.debugModalOpen(), "closing a clean document asks nothing");
    expect(!closeApp.quit(), "Ctrl+W does not quit the application");

    pressCtrlW(closeApp);
    expect(closeApp.debugText().empty() && !closeApp.quit(),
           "closing an already blank document is harmless");
  }
  {
    ma::App closeApp;
    closeApp.init("samples/demo.md");
    closeApp.setWindowSize(1000, 700);
    ma::Framebuffer closeFb;
    closeFb.resize(1000, 700);
    closeApp.render(closeFb);
    plat::Event text;
    text.type = plat::EventType::Text;
    text.text = "unsaved ";
    closeApp.handle(text);

    pressCtrlW(closeApp);
    expect(closeApp.debugModalOpen(), "Ctrl+W prompts before discarding edits");
    expect(closeApp.debugText().find("unsaved ") != std::string::npos,
           "the document survives while the close prompt is open");
    expect(!closeApp.quit(), "Ctrl+W does not quit while the prompt is open");

    plat::Event escape;
    escape.type = plat::EventType::KeyDown;
    escape.key = plat::KeyCode::Escape;
    closeApp.handle(escape);
    expect(!closeApp.debugModalOpen(), "Escape dismisses the close prompt");
    expect(closeApp.debugText().find("unsaved ") != std::string::npos,
           "cancelling keeps the modified document open");

    pressCtrlW(closeApp);
    expect(closeApp.debugModalOpen(), "Ctrl+W asks again after a cancelled close");
    closeApp.render(closeFb);
    ma::Rect discard = closeApp.debugButtonRect(ma::BtnModalFirst + 1);
    expect(discard.w > 0, "the close prompt paints a Discard button");
    if (discard.w > 0) {
      plat::Event click;
      click.type = plat::EventType::MouseDown;
      click.x = int(discard.cx());
      click.y = int(discard.cy());
      click.button = 1;
      closeApp.handle(click);
    }
    expect(closeApp.debugText().empty(), "Discard blanks the document");
    expect(closeApp.currentPath().empty(), "Discard forgets the closed path");
    expect(!closeApp.debugModalOpen(), "Discard dismisses the prompt");
    expect(!closeApp.quit(), "discarding does not quit the application");
  }

  {
    ma::App reopenApp;
    reopenApp.init("samples/demo.md");
    reopenApp.setWindowSize(1000, 700);
    ma::Framebuffer reopenFb;
    reopenFb.resize(1000, 700);
    reopenApp.render(reopenFb);
    plat::Event docEnd;
    docEnd.type = plat::EventType::KeyDown;
    docEnd.key = plat::KeyCode::End;
    docEnd.ctrl = true;
    reopenApp.handle(docEnd);
    const std::string original = reopenApp.debugText();
    const size_t caret = reopenApp.debugCaret();
    reopenApp.debugScroll(120.0f, 240.0f);

    pressCtrlW(reopenApp);
    expect(reopenApp.debugText().empty(), "Ctrl+W closes before the reopen test");
    pressCtrlShiftT(reopenApp);
    expect(reopenApp.debugText() == original, "Ctrl+Shift+T restores the text");
    expect(reopenApp.currentPath() == "samples/demo.md",
           "Ctrl+Shift+T restores the path");
    expect(reopenApp.debugCaret() == caret, "Ctrl+Shift+T restores the caret");
    expect(reopenApp.debugEditorScroll() == 120.0f,
           "Ctrl+Shift+T restores the editor scroll");
    expect(reopenApp.debugPreviewScroll() == 240.0f,
           "Ctrl+Shift+T restores the preview scroll");
    expect(!reopenApp.debugModalOpen(),
           "reopening an unchanged document asks nothing");

    pressCtrlShiftT(reopenApp);
    expect(reopenApp.debugText() == original && !reopenApp.debugModalOpen(),
           "reopening again leaves the document in place");

    // Edits discarded at the close prompt come back with the document.
    plat::Event scratch;
    scratch.type = plat::EventType::Text;
    scratch.text = "scratch ";
    reopenApp.handle(scratch);
    pressCtrlW(reopenApp);
    expect(reopenApp.debugModalOpen(), "closing edited text asks first");
    reopenApp.render(reopenFb);
    ma::Rect discard = reopenApp.debugButtonRect(ma::BtnModalFirst + 1);
    if (discard.w > 0) {
      plat::Event click;
      click.type = plat::EventType::MouseDown;
      click.x = int(discard.cx());
      click.y = int(discard.cy());
      click.button = 1;
      reopenApp.handle(click);
    }
    expect(reopenApp.debugText().empty(), "Discard clears the edited text");
    pressCtrlShiftT(reopenApp);
    expect(reopenApp.debugText().find("scratch ") != std::string::npos,
           "reopening restores discarded edits");
  }
  {
    // Reopening must not silently discard unsaved edits in the current document.
    ma::App guardApp;
    guardApp.init("samples/demo.md");
    guardApp.setWindowSize(1000, 700);
    ma::Framebuffer guardFb;
    guardFb.resize(1000, 700);
    guardApp.render(guardFb);
    pressCtrlW(guardApp);
    plat::Event draft;
    draft.type = plat::EventType::Text;
    draft.text = "draft";
    guardApp.handle(draft);
    pressCtrlShiftT(guardApp);
    expect(guardApp.debugModalOpen(),
           "reopening asks before discarding current edits");
    expect(guardApp.debugText() == "draft",
           "the current document survives the reopen prompt");
  }

  {
    // A file changed by another program while the document was closed warns on
    // reopen instead of silently restoring the older snapshot.
    std::error_code outsideEc;
    std::filesystem::path outsideDir = std::filesystem::temp_directory_path(outsideEc) /
                                       "Markdown-Author-reopen-test";
    if (outsideEc)
      outsideDir = std::filesystem::path("build") / "Markdown-Author-reopen-test";
    const std::string outsidePath = (outsideDir / "outside.md").string();
    std::filesystem::remove_all(outsideDir, outsideEc);
    std::filesystem::create_directories(outsideDir, outsideEc);
    {
      std::ofstream out(outsidePath, std::ios::binary | std::ios::trunc);
      out << "# Before\n";
    }
    ma::App outsideApp;
    outsideApp.init(outsidePath);
    outsideApp.setWindowSize(1000, 700);
    ma::Framebuffer outsideFb;
    outsideFb.resize(1000, 700);
    outsideApp.render(outsideFb);
    pressCtrlW(outsideApp);
    {
      std::ofstream out(outsidePath, std::ios::binary | std::ios::trunc);
      out << "# After\n";
    }
    pressCtrlShiftT(outsideApp);
    expect(outsideApp.debugModalOpen(),
           "reopening warns when the file changed while closed");
    expect(outsideApp.debugText() == "# Before\n",
           "the reopened snapshot stays until reload is chosen");
    plat::Event enter;
    enter.type = plat::EventType::KeyDown;
    enter.key = plat::KeyCode::Enter;
    outsideApp.handle(enter);
    expect(outsideApp.debugText() == "# After\n",
           "reloading the reopened document reads the disk copy");
    std::filesystem::remove_all(outsideDir, outsideEc);
  }

  // Saves go through a sibling temp file, so a failure cannot truncate the target.
  {
    std::error_code saveEc;
    std::filesystem::path saveDir =
        std::filesystem::temp_directory_path(saveEc) / "Markdown-Author-save-test";
    if (saveEc) saveDir = std::filesystem::path("build") / "Markdown-Author-save-test";
    const std::string savePath = (saveDir / "document.md").string();
    const std::string tempPath = savePath + ".tmp";
    std::filesystem::remove_all(saveDir, saveEc);
    std::filesystem::create_directories(saveDir, saveEc);
    {
      std::ofstream out(savePath, std::ios::binary | std::ios::trunc);
      out << "# Old\n";
    }

    // Reads are scoped inside the lambda, so no handle outlives the call: an
    // open handle blocks the Windows replacement, as it would for another app.
    auto readText = [](const std::string& file) {
      std::ifstream in(file, std::ios::binary);
      std::stringstream text;
      text << in.rdbuf();
      return text.str();
    };

    ma::App saveApp;
    saveApp.init(savePath);
    plat::Event typed;
    typed.type = plat::EventType::Text;
    typed.text = "# New\n";
    saveApp.handle(typed);
    expect(saveApp.debugSaveToPath(savePath), "saving through a temp file succeeds");
    expect(readText(savePath) == saveApp.debugText(),
           "the saved file matches the document");
    expect(!std::filesystem::exists(tempPath, saveEc),
           "a successful save leaves no temp file behind");

    // Block the temp path with a directory: the write must fail without
    // touching the file that is already on disk.
    std::filesystem::create_directory(tempPath, saveEc);
    expect(!saveApp.debugSaveToPath(savePath), "a blocked temp path fails the save");
    expect(readText(savePath) == saveApp.debugText(),
           "a failed save leaves the original file intact");

    std::filesystem::remove(tempPath, saveEc);
#if defined(_WIN32)
    // Windows has no mode bits; the replacement must keep the target metadata.
    const std::wstring widePath = std::filesystem::path(savePath).wstring();
    SetFileAttributesW(widePath.c_str(), FILE_ATTRIBUTE_HIDDEN);
    expect(saveApp.debugSaveToPath(savePath),
           "saving over an attributed file succeeds");
    const DWORD attrs = GetFileAttributesW(widePath.c_str());
    expect(attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_HIDDEN) != 0,
           "a save keeps the file's attributes");
#else
    // A save must not widen 0600 into group- or other-readable permissions.
    std::filesystem::permissions(
        savePath,
        std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
        std::filesystem::perm_options::replace, saveEc);
    expect(saveApp.debugSaveToPath(savePath), "saving a restrictive file succeeds");
    const auto mode = std::filesystem::status(savePath, saveEc).permissions();
    expect(mode == (std::filesystem::perms::owner_read |
                    std::filesystem::perms::owner_write),
           "a save keeps the file's mode");
#endif
    std::filesystem::remove_all(saveDir, saveEc);
  }

  // The startup prompt blocks while Markdown files open elsewhere; "Not now"
  // retires only the dialog, leaving the banner for later launches.
  {
    ma::App defaultApp;
    defaultApp.init("");
    defaultApp.setWindowSize(1000, 700);
    ma::Framebuffer defaultFb;
    defaultFb.resize(1000, 700);
    defaultApp.debugSetHandlerStatus(plat::HandlerStatus::NotDefault);
    defaultApp.promptForDefaultHandler();
    expect(defaultApp.debugModalOpen(), "the startup prompt opens while not default");
    defaultApp.render(defaultFb);
    ma::Rect notNow = defaultApp.debugButtonRect(ma::BtnModalFirst + 1);
    expect(notNow.w > 0, "the startup prompt paints a Not now button");
    if (notNow.w > 0) {
      plat::Event click;
      click.type = plat::EventType::MouseDown;
      click.x = int(notNow.cx());
      click.y = int(notNow.cy());
      click.button = 1;
      defaultApp.handle(click);
    }
    expect(!defaultApp.debugModalOpen(), "Not now closes the startup prompt");
    expect(defaultApp.defaultDialogHidden(), "Not now remembers the dialog choice");
    expect(!defaultApp.defaultPromptHidden(),
           "Not now keeps the banner for later launches");
    defaultApp.promptForDefaultHandler();
    expect(!defaultApp.debugModalOpen(), "the startup prompt does not return");
  }
  {
    ma::App knownDefault;
    knownDefault.init("");
    knownDefault.debugSetHandlerStatus(plat::HandlerStatus::Default);
    knownDefault.promptForDefaultHandler();
    expect(!knownDefault.debugModalOpen(),
           "the startup prompt stays away when already default");
    knownDefault.setDefaultPromptHidden(true);
    knownDefault.debugSetHandlerStatus(plat::HandlerStatus::NotDefault);
    knownDefault.promptForDefaultHandler();
    expect(!knownDefault.debugModalOpen(),
           "dismissing the banner suppresses the dialog too");
  }

  // A new window is blank: neither pane shows sample text until a file opens.
  {
    ma::App blankApp;
    blankApp.init("");
    blankApp.setWindowSize(1000, 700);
    ma::Framebuffer blankFb;
    blankFb.resize(1000, 700);
    blankApp.render(blankFb);
    expect(blankApp.debugText().empty(), "a new window starts with an empty editor");
    expect(blankApp.currentPath().empty(), "a new window has no document path");
  }
  {
    ma::App missingApp;
    std::error_code missingEc;
    std::filesystem::path missing =
        std::filesystem::temp_directory_path(missingEc) / "Markdown-Author-missing.md";
    std::filesystem::remove(missing, missingEc);
    missingApp.init(missing.string());
    expect(missingApp.debugText().empty(),
           "an unreadable startup file leaves the panes empty");
  }

  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> args = arguments(argc, argv);
  Options o;
  parseOptions(args, o);
  if (o.help) {
    printUsage();
    return 0;
  }
  if (o.status) {
    plat::HandlerStatus s = plat::handlerStatus();
    std::printf("default-handler: %s\n", s == plat::HandlerStatus::Default
                                            ? "yes"
                                            : (s == plat::HandlerStatus::NotDefault
                                                   ? "no"
                                                   : "unknown"));
    return 0;
  }
  if (o.selfTest) return runSelfTest();
  if (!o.screenshotPath.empty()) return runHeadless(o);

  if (o.unregisterTypes) {
    plat::unregisterFileTypes(o.unregisterAll);
    return 0;
  }
  if (o.registerTypes && o.openPath.empty()) {
    plat::registerFileTypes();
    return 0;
  }
  if (!o.noRegister) plat::registerFileTypes();

  ma::gUiScale = float(plat::monitorScale());
  if (ma::gUiScale < 1.0f) ma::gUiScale = 1.0f;
  ma::Settings settings;
  ma::loadSettings(settings);
  int startW = o.widthSet ? o.width : settings.width;
  int startH = o.heightSet ? o.height : settings.height;
  int startMode = (o.mode >= 0 && o.mode <= 2) ? o.mode : settings.mode;
  bool startDark = o.theme >= 0 ? (o.theme == 1) : settings.dark;

  if (!plat::init("Markdown Author", startW, startH)) {
#if defined(_WIN32)
    MessageBoxW(nullptr, L"Could not create the application window.", L"Markdown Author",
                MB_ICONERROR | MB_OK);
#else
    std::fprintf(stderr, "Markdown-Author: %s\n", plat::lastError().c_str());
#endif
    return 1;
  }

  ma::App app;
  std::string openPath = o.openPath;
  if (openPath.empty() && !settings.lastFile.empty()) {
    FILE* probe = std::fopen(settings.lastFile.c_str(), "rb");
    if (probe) {
      std::fclose(probe);
      openPath = settings.lastFile;
    }
  }
  app.init(openPath);
  app.applyPreferences(startMode, startDark);
  app.setDefaultPromptHidden(settings.hideDefaultPrompt);
  app.setDefaultDialogHidden(settings.hideDefaultDialog);
  app.setAutoReload(settings.autoReload);
  app.refreshHandlerStatus();
  app.promptForDefaultHandler();

  ma::Framebuffer fb;
  int winW = int(float(startW) * ma::gUiScale);
  int winH = int(float(startH) * ma::gUiScale);
  bool lastCaret = false;
  bool running = true;
  ma::Settings saved = settings;  // what the settings file currently holds
  saved.lastFile = app.currentPath();
  double nextSave = plat::seconds() + 0.5;
  while (running) {
    int timeout = app.animating() ? 16 : 90;
    plat::Event ev;
    bool got = plat::nextEvent(ev, timeout);
    if (got) {
      if (ev.type == plat::EventType::Resize) {
        winW = ev.width;
        winH = ev.height;
      }
      app.handle(ev);
      if (app.quit()) break;
    }
    app.tick();
    bool phase = app.caretVisible();
    if (got || app.takeDirty() || phase != lastCaret) {
      if (winW > 0 && winH > 0) {
        fb.resize(winW, winH);
        app.render(fb);
        plat::present(fb);
      }
      lastCaret = phase;
    }

    // Persist theme, view mode, window size and the open file as they change.
    double now = plat::seconds();
    if (now >= nextSave) {
      ma::Settings cur;
      cur.dark = app.darkMode();
      cur.mode = app.viewMode();
      cur.width = std::max(640, int(winW / ma::gUiScale + 0.5f));
      cur.height = std::max(420, int(winH / ma::gUiScale + 0.5f));
      cur.lastFile = app.currentPath();
      cur.hideDefaultPrompt = app.defaultPromptHidden();
      cur.hideDefaultDialog = app.defaultDialogHidden();
      cur.autoReload = app.autoReload();
      if (cur.dark != saved.dark || cur.mode != saved.mode ||
          cur.width != saved.width || cur.height != saved.height ||
          cur.lastFile != saved.lastFile ||
          cur.hideDefaultPrompt != saved.hideDefaultPrompt ||
          cur.hideDefaultDialog != saved.hideDefaultDialog ||
          cur.autoReload != saved.autoReload) {
        ma::saveSettings(cur);
        saved = cur;
        nextSave = now + 0.4;
      }
    }
  }

  ma::Settings final;
  final.dark = app.darkMode();
  final.mode = app.viewMode();
  final.width = std::max(640, int(winW / ma::gUiScale + 0.5f));
  final.height = std::max(420, int(winH / ma::gUiScale + 0.5f));
  final.lastFile = app.currentPath();
  final.hideDefaultPrompt = app.defaultPromptHidden();
  final.hideDefaultDialog = app.defaultDialogHidden();
  final.autoReload = app.autoReload();
  ma::saveSettings(final);
  plat::shutdown();
  return 0;
}

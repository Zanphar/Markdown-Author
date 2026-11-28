#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <utility>

namespace ma {

namespace {

bool readTextFile(const std::string& path, std::string& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::ostringstream ss;
  ss << in.rdbuf();
  if (in.bad()) return false;
  out = ss.str();
  return true;
}

}  // namespace

float gUiScale = 1.0f;

Theme makeTheme(bool dark) {
  Theme t;
  t.dark = dark;
  if (dark) {
    t.bg = Color::hex(0x0D0F14);
    t.panel = Color::hex(0x14171E);
    t.panelHeader = Color::hex(0x171B23);
    t.border = Color(255, 255, 255, 20);
    t.borderSoft = Color(255, 255, 255, 12);
    t.text = Color::hex(0xE8EBF2);
    t.textDim = Color::hex(0x99A2B2);
    t.textFaint = Color::hex(0x6B7484);
    t.accent = Color::hex(0x7E9CFF);
    t.accentAlt = Color::hex(0xA78BFA);
    t.accentText = Color::hex(0xAFC2FF);
    t.hover = Color(255, 255, 255, 16);
    t.active = Color(255, 255, 255, 28);
    // The canvas scales a fill's alpha by that same alpha, so a translucent
    // band would wash out to nothing. Composite the tint against the pane.
    t.selection = t.panel.mix(Color::hex(0x7E9CFF), 0.30f);
    t.codeBg = Color::hex(0x0F1218);
    t.codeBorder = Color(255, 255, 255, 16);
    t.shadow = Color(0, 0, 0, 140);
    t.danger = Color::hex(0xFF7A7A);
    t.markBg = Color::hex(0x7E9CFF, 34);
  } else {
    t.bg = Color::hex(0xF1F2F5);
    t.panel = Color::hex(0xFFFFFF);
    t.panelHeader = Color::hex(0xFBFBFC);
    t.border = Color::hex(0xDDE1E8);
    t.borderSoft = Color::hex(0xEAEDF2);
    t.text = Color::hex(0x181B22);
    t.textDim = Color::hex(0x5C6573);
    t.textFaint = Color::hex(0x8B94A3);
    t.accent = Color::hex(0x3B5FE0);
    t.accentAlt = Color::hex(0x7C5CFF);
    t.accentText = Color::hex(0x2F51CB);
    t.hover = Color(16, 20, 32, 12);
    t.active = Color(16, 20, 32, 22);
    t.selection = t.panel.mix(Color::hex(0x3B5FE0), 0.20f);
    t.codeBg = Color::hex(0xF5F6F9);
    t.codeBorder = Color::hex(0xE3E7EE);
    t.shadow = Color(18, 24, 40, 46);
    t.danger = Color::hex(0xC23B3B);
    t.markBg = Color::hex(0x3B5FE0, 26);
  }
  return t;
}

App::App() { th_ = makeTheme(dark_); }

void App::init(const std::string& pathToOpen) {
  fontsOk_ = fonts_.load();
  if (!fontsOk_) fontError_ = "Could not load a system font.";
  startTime_ = plat::seconds();
  // A new window starts blank: both the editor and the preview stay empty
  // until a document is opened, and a file that cannot be read is left as an
  // empty document rather than replaced by sample text.
  if (!pathToOpen.empty()) loadFile(pathToOpen);
  if (filePath_.empty()) setDocument(std::string(), std::string());
  caret_ = anchor_ = 0;
  updateTitle();
}

void App::applyPreferences(int mode, bool dark) {
  if (mode >= 0 && mode <= 2) mode_ = mode;
  dark_ = dark;
  th_ = makeTheme(dark_);
  layoutDirty_ = true;
  dirty_ = true;
}

bool App::bannerVisible() const {
  return handler_ == plat::HandlerStatus::NotDefault && !hideDefaultPrompt_;
}

void App::refreshHandlerStatus() {
  plat::HandlerStatus s = plat::handlerStatus();
  if (s == handler_) return;
  handler_ = s;
  layoutDirty_ = true;
  dirty_ = true;
}

void App::promptForDefaultHandler() {
  if (handler_ != plat::HandlerStatus::NotDefault) return;
  // Dismissing the banner opts out of the whole prompt; "Not now" only retires
  // the dialog, so the banner can still appear on later launches.
  if (hideDefaultDialog_ || hideDefaultPrompt_) return;
  openModal(
      "Make Markdown Author your default?",
      "Markdown Author is not your default app for Markdown files. Make it the "
      "default so double-clicking a Markdown file opens it here?",
      {"Set as default", "Not now"}, [this](int choice) {
        if (choice == 0) {
          plat::requestDefaultHandler();
          refreshHandlerStatus();  // Linux and macOS apply it immediately
          return;
        }
        hideDefaultDialog_ = true;
      });
}

std::string App::documentDir() const {
  size_t slash = filePath_.find_last_of("/\\");
  if (slash == std::string::npos) return std::string();
  return filePath_.substr(0, slash);
}

const Bitmap* App::imageFor(const std::string& path) {
  for (const ImgEntry& e : images_)
    if (e.path == path) return e.bmp.empty() ? nullptr : &e.bmp;
  ImgEntry entry;
  entry.path = path;
  entry.monitor.watch(path);
  entry.bmp = loadImageFile(path);
  images_.push_back(std::move(entry));
  const Bitmap& stored = images_.back().bmp;
  return stored.empty() ? nullptr : &stored;
}

std::string App::displayName() const {
  if (filePath_.empty()) return "Untitled.md";
  size_t slash = filePath_.find_last_of("/\\");
  return slash == std::string::npos ? filePath_ : filePath_.substr(slash + 1);
}

void App::updateTitle() {
  std::string name = displayName();
  if (modified_) name = "\xE2\x80\xA2 " + name;
  plat::setTitle(name + "  \xE2\x80\x94  Markdown Author");
}

void App::setDocument(std::string text, const std::string& path) {
  buf_.setText(std::move(text));
  filePath_ = path;
  fileMonitor_.watch(filePath_);
  modified_ = false;
  docStale_ = true;
  undo_.clear();
  redo_.clear();
  images_.clear();
  caret_ = anchor_ = 0;
  scrollEditor_ = 0;
  scrollPreview_ = 0;
  caretGoalActive_ = false;
  layoutDirty_ = true;
  reparse();
  updateTitle();
  dirty_ = true;
}

void App::loadFile(const std::string& path) {
  std::string text;
  if (!readTextFile(path, text)) {
    openModal("Could not open file", "The file \"" + path + "\" could not be read.",
              {"OK"}, [](int) {});
    return;
  }
  setDocument(std::move(text), path);
}

void App::newDocument() {
  setDocument("", "");
  mode_ = 1;
  layoutDirty_ = true;
}

void App::closeDocument() {
  if (buf_.text().empty() && filePath_.empty()) return;  // nothing open
  promptUnsavedChanges([this]() {
    // Snapshot after any save, so a reopened document carries the state the
    // user was looking at when it closed.
    closed_.valid = true;
    closed_.text = buf_.text();
    closed_.path = filePath_;
    closed_.caret = caret_;
    closed_.anchor = anchor_;
    closed_.scrollEditor = scrollEditor_;
    closed_.scrollPreview = scrollPreview_;
    closed_.modified = modified_;
    newDocument();
    showNotice("Document closed", 1.6);
  });
}

void App::reopenClosedDocument() {
  if (!closed_.valid) {
    showNotice("No closed document to reopen", 2.2);
    return;
  }
  if (modified_) {
    openModal("Reopen closed document",
              "\"" + displayName() +
                  "\" has unsaved changes. Reopening will discard them.",
              {"Keep editing", "Reopen"}, [this](int i) {
                if (i == 1) restoreClosedDocument();
              });
    return;
  }
  restoreClosedDocument();
}

void App::restoreClosedDocument() {
  const ClosedDoc doc = closed_;
  closed_.valid = false;
  setDocument(doc.text, doc.path);
  caret_ = std::min(doc.caret, buf_.size());
  anchor_ = std::min(doc.anchor, buf_.size());
  scrollEditor_ = doc.scrollEditor;
  scrollPreview_ = doc.scrollPreview;
  caretGoalActive_ = false;
  layoutDirty_ = true;
  dirty_ = true;
  if (doc.modified) markModified();
  showNotice("Reopened closed document", 1.8);

  if (doc.path.empty()) return;
  // The snapshot can be older than the file. Warn instead of silently showing
  // stale content, and let the user take the version on disk.
  std::string disk;
  if (!readTextFile(doc.path, disk)) {
    showNotice("File was moved or deleted on disk", 3.4);
    return;
  }
  TextBuffer diskText;
  diskText.setText(std::move(disk));
  if (diskText.text() == doc.text) return;
  if (doc.modified) {
    openModal("File changed on disk",
              "\"" + displayName() +
                  "\" has unsaved changes and was changed by another program while "
                  "it was closed. Reloading will discard your edits.",
              {"Keep editing", "Reload"}, [this](int i) {
                if (i == 1) reloadFromDisk();
              });
    return;
  }
  openModal("File changed on disk",
            "\"" + displayName() +
                "\" was changed by another program while it was closed. Reload the "
                "version on disk?",
            {"Reload", "Keep current"}, [this](int i) {
              if (i == 0) reloadFromDisk();
            });
}

void App::promptUnsavedChanges(const std::function<void()>& proceed) {
  if (!modified_) {
    proceed();
    return;
  }
  openModal("Unsaved changes",
            "\"" + displayName() +
                "\" has unsaved changes. Save before closing?",
            {"Save", "Discard", "Cancel"}, [this, proceed](int i) {
              if (i == 0) {
                saveDocument(false);
                if (!modified_) proceed();
              } else if (i == 1) {
                proceed();
              }
            });
}

void App::openDialog() {
  std::string path = plat::openFileDialog();
  if (!path.empty()) loadFile(path);
}

bool App::saveToPath(const std::string& path) {
  if (path.empty()) return false;
  // Write a sibling file, flush it and rename it over the target: a failure at
  // any point leaves the original document untouched.
  const std::string temp = path + ".tmp";
  auto fail = [this, &temp](const std::string& message) {
    std::remove(temp.c_str());
    openModal("Could not save", message, {"OK"}, [](int) {});
    return false;
  };
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) {
      openModal("Could not save", "Writing to \"" + path + "\" failed.",
                {"OK"}, [](int) {});
      return false;
    }
    out.write(buf_.text().data(), std::streamsize(buf_.text().size()));
    out.close();
    if (!out) return fail("The file could not be written completely.");
  }
  if (!plat::commitFile(temp, path))
    return fail("The file could not be saved; the original was left unchanged.");
  filePath_ = path;
  modified_ = false;
  updateTitle();
  fileMonitor_.watch(filePath_);
  dirty_ = true;
  showNotice("Saved", 1.6);
  return true;
}

void App::saveDocument(bool forceDialog) {
  if (filePath_.empty() || forceDialog) {
    std::string suggested = filePath_.empty() ? "document.md" : displayName();
    std::string path = plat::saveFileDialog(suggested);
    if (path.empty()) return;
    saveToPath(path);
  } else {
    saveToPath(filePath_);
  }
}

void App::showNotice(const std::string& text, double seconds) {
  toast_ = text;
  toastUntil_ = plat::seconds() + seconds;
  dirty_ = true;
}

void App::reloadFromDisk(bool notifyIfUnchanged) {
  std::string text;
  if (!readTextFile(filePath_, text)) {
    showNotice("Could not reload the file from disk", 3.2);
    return;
  }
  if (text == buf_.text()) {
    if (notifyIfUnchanged) showNotice("No changes on disk", 2.2);
    return;
  }

  const size_t oldCaret = std::min(caret_, text.size());
  const size_t oldAnchor = std::min(anchor_, text.size());
  const float oldEditorScroll = scrollEditor_;
  const float oldPreviewScroll = scrollPreview_;

  setDocument(std::move(text), filePath_);
  caret_ = std::min(oldCaret, buf_.size());
  anchor_ = std::min(oldAnchor, buf_.size());
  scrollEditor_ = oldEditorScroll;
  scrollPreview_ = oldPreviewScroll;
  caretGoalActive_ = false;
  showNotice("Reloaded changes from disk", 2.8);
}

void App::reloadFromDiskManual() {
  if (filePath_.empty()) {
    showNotice("No file to reload from disk", 2.4);
    return;
  }
  if (modified_) {
    openModal("Reload from disk",
              "\"" + displayName() +
                  "\" has unsaved changes. Reloading will discard them.",
              {"Keep editing", "Reload"}, [this](int choice) {
                if (choice == 1) reloadFromDisk(true);
              });
    return;
  }
  reloadFromDisk(true);
}

void App::checkExternalImages(bool force) {
  if (images_.empty()) return;

  const double now = plat::seconds();
  bool changed = false;
  for (auto it = images_.begin(); it != images_.end();) {
    if (it->monitor.poll(now, force) != FileMonitor::Change::None) {
      it = images_.erase(it);
      changed = true;
    } else {
      ++it;
    }
  }
  if (changed) showNotice("Image changed on disk", 2.4);
}

void App::checkExternalFile(bool force) {
  if (filePath_.empty() || modal_) return;

  const FileMonitor::Change change = fileMonitor_.poll(plat::seconds(), force);
  if (change == FileMonitor::Change::None) return;

  if (change == FileMonitor::Change::Removed) {
    showNotice("File was moved or deleted on disk", 3.4);
    return;
  }

  const bool hasLocalEdits = modified_;
  if (!hasLocalEdits && autoReload_) {
    reloadFromDisk();
    return;
  }

  std::string message = "\"" + displayName() + "\" was changed by another program.";
  if (hasLocalEdits) {
    message += " Reloading will discard your unsaved edits.";
    openModal("File changed on disk", message, {"Keep editing", "Reload"},
              [this](int choice) {
                if (choice == 1)
                  reloadFromDisk();
                else if (choice == 0)
                  showNotice("Kept local edits", 2.0);
              });
    return;
  }

  message += " Reload the version on disk?";
  openModal("File changed on disk", message, {"Reload", "Keep current"},
            [this](int choice) {
              if (choice == 0)
                reloadFromDisk();
              else if (choice == 1)
                showNotice("Kept current document", 2.0);
            });
}

void App::markModified() {
  if (!modified_) {
    modified_ = true;
    updateTitle();
  }
  docStale_ = true;
  layoutDirty_ = true;
  dirty_ = true;
}

void App::reparse() {
  doc_ = MarkdownDoc::parse(buf_.text());
  docStale_ = false;
}

// ------------------------------------------------------------------ editing --

void App::pushUndo(bool coalesce) {
  double now = plat::seconds();
  bool merge = coalesce && !undo_.empty() && lastEditWasTyping_ &&
               (now - lastEditTime_ < 0.7) && lastEditPos_ == caret_ &&
               !hasSelection();
  if (!merge) undo_.push_back(Snap{buf_.text(), caret_, anchor_});
  if (undo_.size() > 400) undo_.erase(undo_.begin());
  redo_.clear();
  lastEditTime_ = now;
  lastEditWasTyping_ = coalesce;
}

void App::insertText(const std::string& s, bool coalesce) {
  pushUndo(coalesce);
  if (hasSelection()) {
    buf_.erase(selStart(), selEnd() - selStart());
    caret_ = anchor_ = selStart();
  }
  buf_.insert(caret_, s);
  caret_ += s.size();
  anchor_ = caret_;
  lastEditPos_ = caret_;
  markModified();
  ensureCaretVisible();
}

void App::deleteSelection() {
  if (!hasSelection()) return;
  size_t a = selStart(), b = selEnd();
  buf_.erase(a, b - a);
  caret_ = anchor_ = a;
  lastEditPos_ = caret_;
  markModified();
}

void App::deleteBackward() {
  if (hasSelection()) {
    pushUndo(false);
    deleteSelection();
    return;
  }
  if (caret_ == 0) return;
  size_t prev = utf8Prev(buf_.text(), caret_);
  // delete whole line when only whitespace before the caret
  size_t ls = buf_.lineStart(caret_);
  bool onlySpace = true;
  for (size_t i = ls; i < caret_; ++i)
    if (buf_.text()[i] != ' ' && buf_.text()[i] != '\t') {
      onlySpace = false;
      break;
    }
  if (onlySpace && caret_ > 0) prev = ls - 1;  // swallow the newline
  pushUndo(true);
  if (onlySpace && caret_ > 0) {
    buf_.erase(prev, caret_ - prev);
    caret_ = anchor_ = prev;
  } else {
    buf_.erase(prev, caret_ - prev);
    caret_ = anchor_ = prev;
  }
  lastEditPos_ = caret_;
  markModified();
  ensureCaretVisible();
}

void App::deleteForward() {
  if (hasSelection()) {
    pushUndo(false);
    deleteSelection();
    return;
  }
  if (caret_ >= buf_.size()) return;
  size_t next = utf8Next(buf_.text(), caret_);
  pushUndo(true);
  buf_.erase(caret_, next - caret_);
  lastEditPos_ = caret_;
  markModified();
}

// Returns indentation/marker info for the caret's line (list continuation).
namespace {
struct LinePrefix {
  std::string indent;
  std::string marker;   // "- " or "1. "
  std::string task;     // "[ ] " if present
  std::string quote;    // "> "
  bool contentEmpty = true;
};
}  // namespace

void App::insertNewline() {
  size_t ls = buf_.lineStart(caret_);
  std::string line = buf_.substr(ls, caret_ - ls);
  LinePrefix pre;
  size_t p = 0;
  while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) {
    pre.indent.push_back(line[p]);
    ++p;
  }
  if (p < line.size() && line[p] == '>') {
    pre.quote = "> ";
    ++p;
    if (p < line.size() && line[p] == ' ') ++p;
    while (p < line.size() && line[p] == ' ') ++p;
  }
  size_t markStart = p;
  if (p < line.size() && (line[p] == '-' || line[p] == '*' || line[p] == '+') &&
      p + 1 < line.size() && line[p + 1] == ' ') {
    pre.marker = std::string(line, p, 2);
    p += 2;
  } else if (p < line.size() && std::isdigit((unsigned char)line[p])) {
    size_t q = p;
    while (q < line.size() && std::isdigit((unsigned char)line[q])) ++q;
    if (q < line.size() && (line[q] == '.' || line[q] == ')') && q + 1 < line.size() &&
        line[q + 1] == ' ') {
      int num = std::atoi(line.substr(p, q - p).c_str());
      char buf[32];
      std::snprintf(buf, sizeof(buf), "%d%c ", num + 1, line[q]);
      pre.marker = buf;
      p = q + 2;
    }
  }
  if (!pre.marker.empty() && p + 3 < line.size() + 1 && p + 2 < line.size() &&
      line[p] == '[' && line[p + 2] == ']' &&
      (line[p + 1] == ' ' || line[p + 1] == 'x' || line[p + 1] == 'X')) {
    pre.task = "[ ] ";
    p += 3;
    if (p < line.size() && line[p] == ' ') ++p;
  }
  pre.contentEmpty = (p >= line.size());
  (void)markStart;

  // Empty list item: exit the list instead of continuing it.
  if (pre.contentEmpty && (!pre.marker.empty() || !pre.quote.empty())) {
    size_t eraseFrom = ls;
    pushUndo(false);
    buf_.erase(eraseFrom, caret_ - eraseFrom);
    caret_ = anchor_ = eraseFrom;
    markModified();
    ensureCaretVisible();
    return;
  }

  std::string ins = "\n";
  ins += pre.indent;
  ins += pre.quote;
  ins += pre.marker;
  ins += pre.task;
  pushUndo(false);
  buf_.insert(caret_, ins);
  caret_ += ins.size();
  anchor_ = caret_;
  markModified();
  ensureCaretVisible();
}

void App::wrapSelection(const char* before, const char* after) {
  pushUndo(false);
  if (hasSelection()) {
    std::string inner = buf_.substr(selStart(), selEnd() - selStart());
    buf_.erase(selStart(), selEnd() - selStart());
    std::string ins = std::string(before) + inner + after;
    buf_.insert(selStart(), ins);
    caret_ = selStart() + ins.size();
    anchor_ = caret_;
  } else {
    std::string ins = std::string(before) + after;
    buf_.insert(caret_, ins);
    caret_ += std::strlen(before);
    anchor_ = caret_;
  }
  markModified();
  ensureCaretVisible();
}

// --------------------------------------------------------- ribbon commands --

namespace {

struct MdLine {
  std::string indent;
  bool quote = false;
  int list = 0;  // 0 none, 1 bullet, 2 ordered
  int number = 1;
  bool task = false;
  std::string body;
};

std::vector<std::string> splitBlock(const std::string& block) {
  std::vector<std::string> out;
  size_t start = 0;
  for (;;) {
    size_t nl = block.find('\n', start);
    if (nl == std::string::npos) {
      out.push_back(block.substr(start));
      break;
    }
    out.push_back(block.substr(start, nl - start));
    start = nl + 1;
  }
  return out;
}

std::string joinBlock(const std::vector<std::string>& lines) {
  std::string out;
  for (size_t i = 0; i < lines.size(); ++i) {
    if (i) out.push_back('\n');
    out += lines[i];
  }
  return out;
}

MdLine parseMdLine(const std::string& line) {
  MdLine out;
  size_t i = 0;
  while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
    out.indent.push_back(line[i]);
    ++i;
  }
  size_t p = i;
  if (p < line.size() && line[p] == '>') {
    out.quote = true;
    ++p;
    if (p < line.size() && line[p] == ' ') ++p;
  }
  if (p + 1 < line.size() && (line[p] == '-' || line[p] == '*' || line[p] == '+') &&
      line[p + 1] == ' ') {
    out.list = 1;
    p += 2;
  } else if (p < line.size() && std::isdigit((unsigned char)line[p])) {
    size_t q = p;
    while (q < line.size() && std::isdigit((unsigned char)line[q])) ++q;
    if (q + 1 < line.size() && (line[q] == '.' || line[q] == ')') &&
        line[q + 1] == ' ') {
      out.list = 2;
      out.number = std::atoi(line.substr(p, q - p).c_str());
      p = q + 2;
    }
  }
  if (out.list && p + 2 < line.size() && line[p] == '[' && line[p + 2] == ']' &&
      (line[p + 1] == ' ' || line[p + 1] == 'x' || line[p + 1] == 'X')) {
    out.task = true;
    p += 3;
    if (p < line.size() && line[p] == ' ') ++p;
  }
  out.body = line.substr(p);
  return out;
}

std::string buildMdLine(const MdLine& l, int number) {
  std::string s = l.indent;
  if (l.quote) s += "> ";
  if (l.list == 1) {
    s += "- ";
  } else if (l.list == 2) {
    s += std::to_string(number) + ". ";
  }
  if (l.task) s += "[ ] ";
  s += l.body;
  return s;
}

int headingLevelOf(const std::string& body, std::string& rest) {
  size_t i = 0;
  while (i < body.size() && body[i] == '#') ++i;
  if (i > 0 && (i == body.size() || body[i] == ' ')) {
    rest = i < body.size() ? body.substr(i + 1) : std::string();
    return int(i);
  }
  rest = body;
  return 0;
}

}  // namespace

void App::selectedLineSpan(size_t& first, size_t& last, size_t& end) const {
  size_t a = selStart(), b = selEnd();
  first = buf_.lineStart(a);
  if (b > a) {
    size_t back = (b > 0 && buf_.text()[b - 1] == '\n') ? b - 1 : b;
    last = buf_.lineStart(back);
  } else {
    last = first;
  }
  if (last < first) last = first;
  end = buf_.lineEnd(last);
}

void App::applyLineEdit(
    const std::function<std::string(const std::string&, int)>& fn) {
  size_t first = 0, last = 0, end = 0;
  selectedLineSpan(first, last, end);
  std::vector<std::string> lines =
      splitBlock(buf_.substr(first, end - first));
  int caretLine = std::max(0, buf_.lineOf(caret_) - buf_.lineOf(first));
  int caretCol = int(caret_ - buf_.lineStart(caret_));
  for (size_t i = 0; i < lines.size(); ++i) lines[i] = fn(lines[i], int(i));
  std::string out = joinBlock(lines);
  pushUndo(false);
  buf_.erase(first, end - first);
  buf_.insert(first, out);
  int idx = std::min(caretLine, int(lines.size()) - 1);
  size_t pos = first;
  for (int i = 0; i < idx; ++i) pos += lines[size_t(i)].size() + 1;
  pos += size_t(std::min(caretCol, int(lines[size_t(idx)].size())));
  caret_ = anchor_ = std::min(pos, buf_.size());
  markModified();
  ensureCaretVisible();
}

void App::setHeadingLevel(int level) {
  applyLineEdit([level](const std::string& line, int) {
    MdLine l = parseMdLine(line);
    std::string rest;
    headingLevelOf(l.body, rest);
    l.body = level > 0 ? std::string(size_t(level), '#') + " " + rest : rest;
    return buildMdLine(l, l.number);
  });
}

void App::changeHeadingLevel(int delta) {
  applyLineEdit([delta](const std::string& line, int) {
    MdLine l = parseMdLine(line);
    std::string rest;
    int level = headingLevelOf(l.body, rest);
    level += delta;
    if (delta > 0 && level < 1) level = 1;
    level = std::max(0, std::min(6, level));
    l.body = level > 0 ? std::string(size_t(level), '#') + " " + rest : rest;
    return buildMdLine(l, l.number);
  });
}

void App::toggleInline(const std::string& open, const std::string& close) {
  if (!hasSelection()) {
    pushUndo(false);
    buf_.insert(caret_, open + close);
    caret_ += open.size();
    anchor_ = caret_;
    markModified();
    ensureCaretVisible();
    return;
  }
  std::string sel = selectedText();
  size_t a = selStart(), b = selEnd();
  if (sel.size() >= open.size() + close.size() &&
      sel.compare(0, open.size(), open) == 0 &&
      sel.compare(sel.size() - close.size(), close.size(), close) == 0) {
    std::string inner =
        sel.substr(open.size(), sel.size() - open.size() - close.size());
    pushUndo(false);
    buf_.erase(a, sel.size());
    buf_.insert(a, inner);
    caret_ = a;
    anchor_ = a + inner.size();
    markModified();
    ensureCaretVisible();
    return;
  }
  if (a >= open.size() && b + close.size() <= buf_.size() &&
      buf_.substr(a - open.size(), open.size()) == open &&
      buf_.substr(b, close.size()) == close) {
    pushUndo(false);
    buf_.erase(b, close.size());
    buf_.erase(a - open.size(), open.size());
    caret_ = a - open.size();
    anchor_ = caret_ + sel.size();
    markModified();
    ensureCaretVisible();
    return;
  }
  wrapSelection(open.c_str(), close.c_str());
}

void App::toggleList(int kind) {
  size_t first = 0, last = 0, end = 0;
  selectedLineSpan(first, last, end);
  std::vector<std::string> lines =
      splitBlock(buf_.substr(first, end - first));
  bool all = !lines.empty();
  for (const std::string& line : lines) {
    MdLine l = parseMdLine(line);
    if (kind == 0) all = all && l.list == 1;
    else if (kind == 1) all = all && l.list == 2;
    else all = all && l.task;
  }
  int next = 1;
  if (kind == 1 && !lines.empty()) {
    MdLine l = parseMdLine(lines[0]);
    next = l.list == 2 ? l.number : 1;
  }
  applyLineEdit([&](const std::string& line, int) {
    MdLine l = parseMdLine(line);
    if (all) {
      if (kind == 2) l.task = false;
      else l.list = 0;
    } else {
      l.task = false;
      if (kind == 0) {
        l.list = 1;
      } else if (kind == 1) {
        l.list = 2;
      } else {
        l.list = 1;
        l.task = true;
      }
    }
    int number = l.number;
    if (kind == 1 && !all) number = next++;
    return buildMdLine(l, number);
  });
}

void App::toggleQuote() {
  size_t first = 0, last = 0, end = 0;
  selectedLineSpan(first, last, end);
  std::vector<std::string> lines =
      splitBlock(buf_.substr(first, end - first));
  bool all = !lines.empty();
  for (const std::string& line : lines)
    all = all && parseMdLine(line).quote;
  applyLineEdit([all](const std::string& line, int) {
    MdLine l = parseMdLine(line);
    l.quote = !all;
    return buildMdLine(l, l.number);
  });
}

void App::changeIndent(int dir) {
  applyLineEdit([dir](const std::string& line, int) {
    if (dir > 0) return "  " + line;
    if (!line.empty() && line[0] == '\t') return line.substr(1);
    size_t n = 0;
    while (n < 2 && n < line.size() && line[n] == ' ') ++n;
    return line.substr(n);
  });
}

void App::moveLines(int dir) {
  size_t first = 0, last = 0, end = 0;
  selectedLineSpan(first, last, end);
  if (first == end) return;
  size_t caretOff = caret_ >= first ? caret_ - first : 0;
  size_t anchorOff = anchor_ >= first ? anchor_ - first : 0;
  std::string block = buf_.substr(first, end - first);
  if (dir < 0) {
    if (first == 0) return;
    size_t prevStart = buf_.prevLineStart(first);
    std::string prev = buf_.substr(prevStart, first - prevStart - 1);
    pushUndo(false);
    buf_.erase(prevStart, end - prevStart);
    buf_.insert(prevStart, block + "\n" + prev);
    caret_ = std::min(buf_.size(), prevStart + caretOff);
    anchor_ = std::min(buf_.size(), prevStart + anchorOff);
  } else {
    if (end >= buf_.size()) return;
    size_t nextStart = end + 1;
    size_t nextEnd = buf_.lineEnd(nextStart);
    std::string next = buf_.substr(nextStart, nextEnd - nextStart);
    pushUndo(false);
    buf_.erase(first, nextEnd - first);
    buf_.insert(first, next + "\n" + block);
    size_t off = next.size() + 1;
    caret_ = std::min(buf_.size(), first + off + caretOff);
    anchor_ = std::min(buf_.size(), first + off + anchorOff);
  }
  markModified();
  ensureCaretVisible();
}

void App::insertBlock(const std::string& block, int caretOffset) {
  pushUndo(false);
  if (hasSelection()) {
    buf_.erase(selStart(), selEnd() - selStart());
    caret_ = anchor_ = selStart();
  }
  size_t pos = caret_;
  const std::string& t = buf_.text();
  size_t prefix = (pos > 0 && t[pos - 1] != '\n') ? 2 : 0;
  std::string ins(prefix, '\n');
  ins += block;
  ins += (pos < t.size() && t[pos] != '\n') ? "\n\n" : "\n";
  buf_.insert(pos, ins);
  size_t start = pos + prefix;
  size_t inside = start + size_t(std::max(0, caretOffset));
  caret_ = anchor_ =
      std::min(buf_.size(), std::min(inside, start + block.size()));
  markModified();
  ensureCaretVisible();
}

void App::insertLink() {
  std::string sel = selectedText();
  pushUndo(false);
  if (hasSelection()) {
    buf_.erase(selStart(), selEnd() - selStart());
    caret_ = anchor_ = selStart();
  }
  std::string ins = "[" + sel + "](url)";
  buf_.insert(caret_, ins);
  size_t url = caret_ + ins.size() - 4;
  caret_ = url;
  anchor_ = url + 3;
  markModified();
  ensureCaretVisible();
}

void App::insertImage() {
  std::string alt = selectedText();
  pushUndo(false);
  if (hasSelection()) {
    buf_.erase(selStart(), selEnd() - selStart());
    caret_ = anchor_ = selStart();
  }
  std::string ins = "![" + alt + "](image.png)";
  buf_.insert(caret_, ins);
  size_t path = caret_ + ins.size() - 10;
  caret_ = path;
  anchor_ = path + 9;
  markModified();
  ensureCaretVisible();
}

void App::undo() {
  if (undo_.empty()) return;
  Snap s = undo_.back();
  undo_.pop_back();
  redo_.push_back(Snap{buf_.text(), caret_, anchor_});
  buf_.setText(s.text);
  caret_ = std::min(s.caret, buf_.size());
  anchor_ = std::min(s.anchor, buf_.size());
  lastEditWasTyping_ = false;
  markModified();
  ensureCaretVisible();
}

void App::redo() {
  if (redo_.empty()) return;
  Snap s = redo_.back();
  redo_.pop_back();
  undo_.push_back(Snap{buf_.text(), caret_, anchor_});
  buf_.setText(s.text);
  caret_ = std::min(s.caret, buf_.size());
  anchor_ = std::min(s.anchor, buf_.size());
  lastEditWasTyping_ = false;
  markModified();
  ensureCaretVisible();
}

void App::setCaret(size_t pos, bool extend) {
  caret_ = std::min(pos, buf_.size());
  if (!extend) anchor_ = caret_;
  caretGoalActive_ = false;
  ensureCaretVisible();
  dirty_ = true;
}

void App::moveHorizontal(int dir, bool extend, bool byWord) {
  size_t pos = caret_;
  if (!extend && hasSelection()) {
    pos = dir < 0 ? selStart() : selEnd();
    setCaret(pos, false);
    return;
  }
  const std::string& t = buf_.text();
  if (byWord) {
    if (dir < 0) {
      size_t p = pos;
      while (p > 0 && std::isspace((unsigned char)t[p - 1])) p = utf8Prev(t, p);
      while (p > 0 && !std::isspace((unsigned char)t[p - 1])) p = utf8Prev(t, p);
      pos = p;
    } else {
      size_t p = pos;
      while (p < t.size() && std::isspace((unsigned char)t[p])) p = utf8Next(t, p);
      while (p < t.size() && !std::isspace((unsigned char)t[p])) p = utf8Next(t, p);
      pos = p;
    }
  } else {
    pos = dir < 0 ? utf8Prev(t, pos) : utf8Next(t, pos);
  }
  setCaret(pos, extend);
}

void App::moveVertical(int lines, bool extend) {
  if (vis_.empty()) return;
  int idx = visIndexForPos(caret_);
  float x = caretGoalActive_ ? caretGoalX_ : (caretX(caret_) - editorTextX_);
  int target = idx + lines;
  if (target < 0) target = 0;
  if (target >= int(vis_.size())) target = int(vis_.size()) - 1;
  size_t pos = posForVisXY(target, editorTextX_ + x);
  caret_ = std::min(pos, buf_.size());
  if (!extend) anchor_ = caret_;
  caretGoalActive_ = true;
  caretGoalX_ = x;
  ensureCaretVisible();
  dirty_ = true;
}

void App::moveLineEdge(bool endOfLine, bool extend, bool docEdge) {
  if (docEdge) {
    setCaret(endOfLine ? buf_.size() : 0, extend);
    return;
  }
  if (endOfLine) {
    setCaret(buf_.lineEnd(caret_), extend);
    return;
  }
  size_t ls = buf_.lineStart(caret_);
  // Home toggles between first non-space and column 0.
  size_t firstNonSpace = ls;
  while (firstNonSpace < buf_.size() &&
         (buf_.text()[firstNonSpace] == ' ' || buf_.text()[firstNonSpace] == '\t'))
    ++firstNonSpace;
  if (caret_ == firstNonSpace) setCaret(ls, extend);
  else setCaret(firstNonSpace, extend);
}

void App::moveByName(int what, bool extend) {
  if (what == 0) setCaret(0, extend);
  else setCaret(buf_.size(), extend);
  caretGoalActive_ = false;
}

void App::selectAll() {
  anchor_ = 0;
  caret_ = buf_.size();
  caretGoalActive_ = false;
  dirty_ = true;
}

void App::pageScroll(int dir, bool extend) {
  float viewH = std::max(lineH_, rEditorView_.h);
  int lines = std::max(1, int(viewH / lineH_) - 2);
  scrollEditor_ += dir * (lines * lineH_);
  moveVertical(dir * lines, extend);
}

// ------------------------------------------------------------------ layout ---

float App::editorContentHeight() const {
  return float(vis_.size()) * lineH_;
}

Rect App::editorScrollTrack() const {
  float s = gUiScale;
  return Rect{rEditorPane_.right() - 9 * s, rEditorView_.y + 4 * s, 6 * s,
              std::max(0.0f, rEditorView_.h - 8 * s)};
}

Rect App::previewScrollTrack() const {
  float s = gUiScale;
  return Rect{rPreviewPane_.right() - 9 * s, rPreviewView_.y + 4 * s, 6 * s,
              std::max(0.0f, rPreviewView_.h - 8 * s)};
}

void App::layout() {
  const float S = gUiScale;
  th_ = makeTheme(dark_);
  if (appliedDark_ != (dark_ ? 1 : 0)) {
    appliedDark_ = dark_ ? 1 : 0;
    plat::setDarkAppearance(dark_);
  }
  sourceFontPx_ = 13.6f * S;
  stSource_ = fonts_.mono.resolve(false, false, sourceFontPx_);
  stSourceBold_ = fonts_.mono.resolve(true, false, sourceFontPx_);
  stBody_ = fonts_.sans.resolve(false, false, 15.0f * S);
  stUi_ = fonts_.sans.resolve(false, false, 13.0f * S);
  stUiBold_ = fonts_.sans.resolve(true, false, 13.0f * S);
  stSmall_ = fonts_.sans.resolve(false, false, 12.0f * S);
  stTiny_ = fonts_.sans.resolve(false, false, 10.5f * S);
  stMono_ = fonts_.mono.resolve(false, false, 12.6f * S);

  lineH_ = std::round(22.0f * S);
  // The caret spans exactly the glyph box of the source font, so it lines up
  // with the text at every DPI and font size instead of a fixed 17px.
  float sourceAsc =
      stSource_.face ? stSource_.face->ascentPx(sourceFontPx_) : 10 * S;
  float sourceDesc =
      stSource_.face ? stSource_.face->descentPx(sourceFontPx_) : 3 * S;
  caretH_ = std::round(sourceAsc + sourceDesc);

  float tabH = std::round(32 * S);
  float ribbonH = std::round(78 * S);
  float toolbarH = tabH + ribbonH;
  float statusH = std::round(30 * S);
  float bannerH = bannerVisible() ? std::round(40 * S) : 0.0f;
  rToolbar_ = Rect{0, 0, float(winW_), toolbarH};
  rRibbonTabs_ = Rect{0, 0, float(winW_), tabH};
  rRibbonBody_ = Rect{0, tabH, float(winW_), ribbonH};
  rBanner_ = bannerH > 0 ? Rect{0, toolbarH, float(winW_), bannerH} : Rect{};
  rStatus_ = Rect{0, float(winH_) - statusH, float(winW_), statusH};
  rContent_ = Rect{0, toolbarH + bannerH, float(winW_),
                   std::max(0.0f, rStatus_.y - toolbarH - bannerH)};

  float pad = std::round(16 * S);
  float gap = std::round(14 * S);
  Rect inner = rContent_.inset(pad, pad * 0.85f);
  rEditorPane_ = Rect{};
  rPreviewPane_ = Rect{};
  if (mode_ == 0) {
    rEditorPane_ = inner;
  } else if (mode_ == 2) {
    rPreviewPane_ = inner;
  } else {
    float ew = std::floor((inner.w - gap) * 0.5f);
    rEditorPane_ = Rect{inner.x, inner.y, ew, inner.h};
    rPreviewPane_ = Rect{inner.x + ew + gap, inner.y, inner.w - ew - gap, inner.h};
  }

  float headerH = std::round(34 * S);
  auto setupPane = [&](const Rect& pane, Rect& header, Rect& view) {
    if (pane.w <= 0) {
      header = Rect{};
      view = Rect{};
      return;
    }
    header = Rect{pane.x, pane.y, pane.w, headerH};
    view = Rect{pane.x, pane.y + headerH, pane.w, std::max(0.0f, pane.h - headerH)};
  };
  setupPane(rEditorPane_, rEditorHeader_, rEditorView_);
  setupPane(rPreviewPane_, rPreviewHeader_, rPreviewView_);

  // Source text area
  float padX = std::round(20 * S);
  float padY = std::round(10 * S);
  Rect editorText = rEditorView_.inset(padX, padY);
  editorText.w = std::max(40.0f, editorText.w - std::round(6 * S));
  editorTextX_ = editorText.x;
  editorTextY_ = editorText.y;

  charW_ = stSource_.face ? stSource_.face->advanceOf('M', sourceFontPx_) : 8.0f;
  if (charW_ < 1) charW_ = 8.0f;
  maxCols_ = std::max(20, int(std::floor(editorText.w / charW_)));

  // Preview content area
  if (rPreviewView_.w > 0) {
    float bodyPad = std::round(34 * S);
    float maxWidth = 760 * S;
    float w = std::min(rPreviewView_.w - bodyPad * 2, maxWidth);
    if (w < 120) w = std::max(80.0f, rPreviewView_.w - bodyPad);
    rPreviewView_.x += std::floor((rPreviewView_.w - w) * 0.5f);
    rPreviewView_.w = w;
  }

  buildSourceLayout();
  layoutDone_ = true;
  layoutDirty_ = false;
}

void App::buildSourceLayout() {
  vis_.clear();
  const std::string& t = buf_.text();
  const int maxCols = std::max(16, maxCols_);
  float y = 0;
  size_t pos = 0;
  bool inFence = false;
  char fenceCh = 0;
  int fenceLen = 0;

  for (;;) {
    size_t end = buf_.lineEnd(pos);
    // Detect fence state for the whole logical line.
    int lead = 0;
    while (pos + size_t(lead) < end && t[pos + size_t(lead)] == ' ') ++lead;
    bool isFence = false;
    int role = 0;
    if (lead <= 3 && pos + size_t(lead) < end) {
      char c = t[pos + size_t(lead)];
      if (c == '`' || c == '~') {
        int n = 0;
        while (pos + size_t(lead + n) < end && t[pos + size_t(lead + n)] == c) ++n;
        if (n >= 3) {
          isFence = true;
          if (!inFence) {
            inFence = true;
            fenceCh = c;
            fenceLen = n;
          } else if (c == fenceCh && n >= fenceLen) {
            inFence = false;
          }
          role = 4;
        }
      }
    }
    if (!isFence) {
      if (inFence) {
        role = 5;
      } else if (pos + size_t(lead) < end && t[pos + size_t(lead)] == '#') {
        int h = 0;
        while (pos + size_t(lead + h) < end && t[pos + size_t(lead + h)] == '#') ++h;
        if (h <= 6 && (pos + size_t(lead + h) >= end ||
                       t[pos + size_t(lead + h)] == ' '))
          role = 1;
      }
      if (role == 0 && pos + size_t(lead) < end && t[pos + size_t(lead)] == '>')
        role = 2;
      if (role == 0 && pos + size_t(lead) < end) {
        char c = t[pos + size_t(lead)];
        if ((c == '-' || c == '*' || c == '+') &&
            pos + size_t(lead) + 1 < end && t[pos + size_t(lead) + 1] == ' ')
          role = 3;
        else if (std::isdigit((unsigned char)c)) {
          size_t q = pos + size_t(lead);
          while (q < end && std::isdigit((unsigned char)t[q])) ++q;
          if (q + 1 < end && (t[q] == '.' || t[q] == ')') && t[q + 1] == ' ') role = 3;
        }
      }
    }

    // Wrap the logical line into visual rows.
    size_t segStart = pos;
    int segCol = 0;
    bool wrapped = false;
    size_t p = pos;
    size_t lastSpaceByte = std::string::npos;
    int lastSpaceCol = 0;
    int col = 0;
    while (true) {
      if (p >= end) {
        VisLine vl;
        vl.start = segStart;
        vl.end = end;
        vl.segCol = segCol;
        vl.y = y;
        vl.wrapped = wrapped;
        vl.role = role;
        vis_.push_back(vl);
        y += lineH_;
        break;
      }
      char c = t[p];
      bool isTab = c == '\t';
      int adv = isTab ? (4 - (col % 4)) : 1;
      if (c == ' ' || isTab) {
        bool freshSpace = (p == segStart) || (lastSpaceByte == std::string::npos);
        if (freshSpace && p > segStart) {
          lastSpaceByte = p;
          lastSpaceCol = col;
        } else if (c == ' ') {
          lastSpaceByte = p;
          lastSpaceCol = col;
        }
      }
      int relCol = col - segCol;
      if (relCol + adv > maxCols && p > segStart) {
        if (lastSpaceByte != std::string::npos && lastSpaceByte >= segStart) {
          VisLine vl;
          vl.start = segStart;
          vl.end = lastSpaceByte;
          vl.segCol = segCol;
          vl.y = y;
          vl.wrapped = wrapped;
          vl.role = role;
          vis_.push_back(vl);
          y += lineH_;
          segStart = lastSpaceByte + 1;
          segCol = lastSpaceCol + 1;
          wrapped = true;
          p = segStart;
          col = segCol;
          lastSpaceByte = std::string::npos;
          continue;
        }
        VisLine vl;
        vl.start = segStart;
        vl.end = p;
        vl.segCol = segCol;
        vl.y = y;
        vl.wrapped = wrapped;
        vl.role = role;
        vis_.push_back(vl);
        y += lineH_;
        segStart = p;
        segCol = col;
        wrapped = true;
        lastSpaceByte = std::string::npos;
        continue;
      }
      col += adv;
      p = utf8Next(t, p);
    }

    if (end >= t.size()) break;
    pos = end + 1;
  }
  if (vis_.empty()) {
    VisLine vl;
    vl.start = 0;
    vl.end = 0;
    vl.y = 0;
    vl.role = 0;
    vis_.push_back(vl);
  }
}

int App::visIndexForPos(size_t pos) const {
  if (vis_.empty()) return 0;
  int lo = 0, hi = int(vis_.size()) - 1, best = 0;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (vis_[size_t(mid)].start <= pos) {
      best = mid;
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  // Prefer the row where the position is inside [start, end].
  if (best + 1 < int(vis_.size()) && vis_[size_t(best)].end < pos &&
      vis_[size_t(best) + 1].start <= pos)
    return best + 1;
  return best;
}

float App::caretX(size_t pos) const {
  if (!stSource_.face || vis_.empty()) return 0;
  int idx = visIndexForPos(pos);
  const VisLine& vl = vis_[size_t(idx)];
  if (pos < vl.start) pos = vl.start;
  if (pos > vl.end) pos = vl.end;
  std::string s = buf_.text().substr(vl.start, pos - vl.start);
  return editorTextX_ + stSource_.face->measure(s, sourceFontPx_);
}

float App::lineY(size_t pos) const {
  if (vis_.empty()) return 0;
  int idx = visIndexForPos(pos);
  // Rows are painted from the text origin, which sits below the view's top
  // padding; measuring from the view edge drew the caret a padding too high.
  return editorTextY_ + vis_[size_t(idx)].y - scrollEditor_;
}

size_t App::posForVisXY(int visIndex, float x) const {
  if (vis_.empty()) return 0;
  visIndex = std::max(0, std::min(visIndex, int(vis_.size()) - 1));
  const VisLine& vl = vis_[size_t(visIndex)];
  const std::string& t = buf_.text();
  float rel = x - editorTextX_;
  if (rel <= 0) return vl.start;
  float w = 0;
  size_t p = vl.start;
  while (p < vl.end) {
    size_t n = utf8Next(t, p);
    std::string ch = t.substr(p, n - p);
    float adv = stSource_.face ? stSource_.face->measure(ch, sourceFontPx_)
                               : charW_;
    if (w + adv * 0.5f > rel) return p;
    w += adv;
    p = n;
  }
  return vl.end;
}

size_t App::posAtPoint(float px, float py, bool clampToText) const {
  (void)clampToText;
  if (vis_.empty()) return 0;
  float contentY = py - rEditorView_.y + scrollEditor_;
  int idx = int(std::floor(contentY / lineH_));
  if (idx < 0) idx = 0;
  if (idx >= int(vis_.size())) idx = int(vis_.size()) - 1;
  return posForVisXY(idx, px);
}

void App::scrollEditorBy(float delta) {
  float viewH = rEditorView_.h;
  float maxScroll = std::max(0.0f, editorContentHeight() - viewH + 10 * gUiScale);
  scrollEditor_ = std::max(0.0f, std::min(maxScroll, scrollEditor_ + delta));
  dirty_ = true;
}

void App::scrollPreviewBy(float delta) {
  float maxScroll = std::max(0.0f, previewContentH_ - rPreviewView_.h + 24 * gUiScale);
  scrollPreview_ = std::max(0.0f, std::min(maxScroll, scrollPreview_ + delta));
  dirty_ = true;
}

void App::ensureCaretVisible() {
  if (dragMode_ == 2) return;
  float viewH = rEditorView_.h;
  if (viewH <= 0) return;
  int idx = visIndexForPos(caret_);
  float y = float(idx) * lineH_;
  float margin = lineH_ * 2;
  if (y < scrollEditor_ + margin) scrollEditor_ = std::max(0.0f, y - margin);
  if (y + lineH_ > scrollEditor_ + viewH - margin)
    scrollEditor_ = y + lineH_ - viewH + margin;
  scrollEditorBy(0);
}

std::string App::selectedText() const {
  if (!hasSelection()) return {};
  return buf_.substr(selStart(), selEnd() - selStart());
}

// ------------------------------------------------------------------- input ---

int App::hitTest(float x, float y) const {
  for (const auto& b : buttonRects_)
    if (b.second.contains(x, y)) return b.first;
  return BtnNone;
}

void App::setHover(int id) {
  if (hover_ == id) return;
  hover_ = id;
  dirty_ = true;
}

void App::activateButton(int id) {
  switch (id) {
    case BtnNew: newDocument(); break;
    case BtnOpen: openDialog(); break;
    case BtnSave: saveDocument(false); break;
    case BtnReload: reloadFromDiskManual(); break;
    case BtnModeEditor:
    case BtnModeSplit:
    case BtnModePreview: {
      int m = id == BtnModeEditor ? 0 : (id == BtnModeSplit ? 1 : 2);
      if (m != mode_) {
        mode_ = m;
        layoutDirty_ = true;
        dirty_ = true;
      }
      break;
    }
    case BtnTheme:
      dark_ = !dark_;
      th_ = makeTheme(dark_);
      layoutDirty_ = true;
      dirty_ = true;
      break;
    case BtnReloadAuto:
      setAutoReload(true);
      showNotice("External edits: auto reload", 2.2);
      break;
    case BtnReloadAsk:
      setAutoReload(false);
      showNotice("External edits: always ask", 2.2);
      break;
    case BtnDefaultApp:
      plat::requestDefaultHandler();
      // Linux and macOS apply the change directly, so the banner should clear
      // without waiting for the window to lose and regain focus.
      refreshHandlerStatus();
      dirty_ = true;
      break;
    case BtnDismissBanner:
      hideDefaultPrompt_ = true;
      layoutDirty_ = true;
      dirty_ = true;
      break;
    case BtnTabHome:
    case BtnTabInsert:
    case BtnTabLayout:
    case BtnTabView:
      ribbonTab_ = id - BtnTabHome;
      dirty_ = true;
      break;
    case BtnUndo: undo(); break;
    case BtnRedo: redo(); break;
    case BtnSelectAll: selectAll(); break;
    case BtnBody: setHeadingLevel(0); break;
    case BtnH1: setHeadingLevel(1); break;
    case BtnH2: setHeadingLevel(2); break;
    case BtnH3: setHeadingLevel(3); break;
    case BtnBold: toggleInline("**", "**"); break;
    case BtnItalic: toggleInline("*", "*"); break;
    case BtnStrike: toggleInline("~~", "~~"); break;
    case BtnCode: toggleInline("`", "`"); break;
    case BtnBullets: toggleList(0); break;
    case BtnNumbers: toggleList(1); break;
    case BtnTask: toggleList(2); break;
    case BtnQuote: toggleQuote(); break;
    case BtnIndent: changeIndent(1); break;
    case BtnOutdent: changeIndent(-1); break;
    case BtnLink: insertLink(); break;
    case BtnImage: insertImage(); break;
    case BtnTable:
      insertBlock("| Column | Column |\n| ------ | ------ |\n| Text   | Text   |",
                  2);
      break;
    case BtnCodeBlock: insertBlock("```\n\n```", 4); break;
    case BtnRule: insertBlock("---", 3); break;
    case BtnMoveUp: moveLines(-1); break;
    case BtnMoveDown: moveLines(1); break;
    case BtnPromote: changeHeadingLevel(-1); break;
    case BtnDemote: changeHeadingLevel(1); break;
    default: break;
  }
}

void App::openModal(const std::string& title, const std::string& msg,
                    std::vector<std::string> buttons,
                    std::function<void(int)> onPick) {
  modal_ = true;
  modalTitle_ = title;
  modalMsg_ = msg;
  modalButtons_ = std::move(buttons);
  modalCallback_ = std::move(onPick);
  modalHover_ = -1;
  dirty_ = true;
}

void App::closeModal() {
  modal_ = false;
  modalCallback_ = nullptr;
  modalButtons_.clear();
  dirty_ = true;
}

bool App::animating() const {
  for (size_t i = 0; i < btnAnim_.size(); ++i)
    if (std::fabs(btnAnim_[i] - btnTarget_[i]) > 0.005f) return true;
  return false;
}

bool App::caretVisible() const {
  if (!focused_ || modal_) return false;
  double t = plat::seconds() - startTime_;
  return std::fmod(t, 1.06) < 0.58;
}

void App::tick() {
  for (size_t i = 0; i < btnAnim_.size(); ++i) {
    float target = btnTarget_[i];
    float cur = btnAnim_[i];
    float d = target - cur;
    if (std::fabs(d) > 0.005f) {
      btnAnim_[i] = cur + d * 0.28f;
      dirty_ = true;
    } else if (cur != target) {
      btnAnim_[i] = target;
      dirty_ = true;
    }
  }
  if (!toast_.empty() && plat::seconds() > toastUntil_) {
    toast_.clear();
    dirty_ = true;
  }
  checkExternalFile(false);
  checkExternalImages(false);
}

void App::handle(const plat::Event& e) {
  if (layoutDirty_ || !layoutDone_) layout();

  switch (e.type) {
    case plat::EventType::NoEvent:
      return;
    case plat::EventType::OpenFile: {
      // A file handed to the running application (Finder's Open With, a drop on
      // the window): same flow as Open, including the unsaved-changes prompt.
      if (e.text.empty() || modal_) return;
      const std::string path = e.text;
      promptUnsavedChanges([this, path]() { loadFile(path); });
      return;
    }
    case plat::EventType::Close:
      promptUnsavedChanges([this]() { quit_ = true; });
      return;
    case plat::EventType::Quit:
      quit_ = true;
      return;
    case plat::EventType::Resize:
      winW_ = std::max(320, e.width);
      winH_ = std::max(240, e.height);
      layoutDirty_ = true;
      dirty_ = true;
      layout();
      return;
    case plat::EventType::FocusGained:
      focused_ = true;
      refreshHandlerStatus();  // the user may have just changed it in system settings
      checkExternalFile(true);
      checkExternalImages(true);
      dirty_ = true;
      return;
    case plat::EventType::FocusLost:
      focused_ = false;
      dirty_ = true;
      return;
    case plat::EventType::MouseMove: {
      mx_ = float(e.x);
      my_ = float(e.y);
      if (true) {
        int id = hitTest(mx_, my_);
        setHover(id);
        std::string link;
        if (!modal_ && mode_ != 0) {
          for (const auto& l : linkHits_) {
            if (l.r.contains(mx_, my_) && !l.href.empty()) {
              link = l.href;
              break;
            }
          }
        }
        if (link != hoverLink_) {
          hoverLink_ = link;
          dirty_ = true;
        }
        if (!modal_) {
          if (!link.empty()) plat::setCursor(plat::CursorHand);
          else if (rEditorView_.contains(mx_, my_)) plat::setCursor(plat::CursorIBeam);
          else if (id != BtnNone) plat::setCursor(plat::CursorHand);
          else plat::setCursor(plat::CursorArrow);
        } else if (id != BtnNone) {
          plat::setCursor(plat::CursorHand);
        }
      }
      if (dragMode_ == 1) {
        size_t pos = posAtPoint(mx_, my_);
        if (pos != caret_) {
          caret_ = pos;
          caretGoalActive_ = false;
          ensureCaretVisible();
          dirty_ = true;
        }
      } else if (dragMode_ == 2) {
        float trackH = rEditorView_.h;
        float maxScroll = std::max(1.0f, editorContentHeight() - trackH + 10 * gUiScale);
        float ratio = (my_ - dragGrab_) / std::max(1.0f, trackH);
        scrollEditor_ = std::max(0.0f, std::min(maxScroll, ratio * maxScroll));
        dirty_ = true;
      } else if (dragMode_ == 3) {
        scrollPreview_ = std::max(0.0f, dragStartScroll_ + (dragStartY_ - my_));
        dirty_ = true;
      } else if (dragMode_ == 4) {
        float trackH = rPreviewView_.h;
        float maxScroll = std::max(1.0f, previewContentH_ - trackH + 24 * gUiScale);
        float ratio = (my_ - dragGrab_) / std::max(1.0f, trackH);
        scrollPreview_ = std::max(0.0f, std::min(maxScroll, ratio * maxScroll));
        dirty_ = true;
      }
      return;
    }
    case plat::EventType::MouseDown: {
      mx_ = float(e.x);
      my_ = float(e.y);
      if (e.button != 1) return;
      if (modal_) {
        int id = hitTest(mx_, my_);
        if (id >= BtnModalFirst) {
          auto cb = modalCallback_;
          int idx = id - BtnModalFirst;
          closeModal();
          if (cb) cb(idx);
        }
        dirty_ = true;
        return;
      }
      int id = hitTest(mx_, my_);
      if (id != BtnNone) {
        activateButton(id);
        return;
      }
      Rect et = editorScrollTrack();
      if (mode_ != 2 && et.contains(mx_, my_) && editorContentHeight() > rEditorView_.h) {
        dragMode_ = 2;
        float trackH = rEditorView_.h;
        float thumbH = std::max(24.0f * gUiScale, trackH * (trackH / editorContentHeight()));
        float ratio = scrollEditor_ /
                      std::max(1.0f, editorContentHeight() - trackH + 10 * gUiScale);
        dragGrab_ = my_ - (rEditorView_.y + ratio * (trackH - thumbH));
        return;
      }
      Rect pt = previewScrollTrack();
      if (mode_ != 0 && pt.contains(mx_, my_) && previewContentH_ > rPreviewView_.h) {
        dragMode_ = 4;
        float trackH = rPreviewView_.h;
        float thumbH = std::max(24.0f * gUiScale, trackH * (trackH / previewContentH_));
        float maxScroll = std::max(1.0f, previewContentH_ - trackH + 24 * gUiScale);
        float ratio = scrollPreview_ / maxScroll;
        dragGrab_ = my_ - (rPreviewView_.y + ratio * (trackH - thumbH));
        return;
      }
      if (mode_ != 2 && rEditorView_.contains(mx_, my_)) {
        size_t pos = posAtPoint(mx_, my_);
        bool extend = e.shift;
        caret_ = pos;
        if (!extend) anchor_ = pos;
        caretGoalActive_ = false;
        dragMode_ = 1;
        ensureCaretVisible();
        dirty_ = true;
        return;
      }
      if (mode_ != 0 && rPreviewPane_.contains(mx_, my_)) {
        for (const auto& l : linkHits_) {
          if (l.r.contains(mx_, my_) && !l.href.empty()) {
            plat::openUrl(l.href);
            return;
          }
        }
        dragMode_ = 3;
        dragStartY_ = my_;
        dragStartScroll_ = scrollPreview_;
        return;
      }
      return;
    }
    case plat::EventType::MouseUp:
      dragMode_ = 0;
      dirty_ = true;
      return;
    case plat::EventType::MouseWheel: {
      if (modal_) return;
      float step = lineH_ * 3.0f;
      if (mode_ != 2 && rEditorPane_.contains(mx_, my_)) {
        scrollEditorBy(-e.wheelY * step);
      } else if (mode_ != 0 && rPreviewPane_.contains(mx_, my_)) {
        scrollPreviewBy(-e.wheelY * step);
      } else if (mode_ == 2) {
        scrollPreviewBy(-e.wheelY * step);
      } else {
        scrollEditorBy(-e.wheelY * step);
      }
      return;
    }
    case plat::EventType::KeyDown: {
      if (modal_) {
        if (e.key == plat::KeyCode::Escape) {
          auto cb = modalCallback_;
          closeModal();
          if (cb) cb(-1);
        } else if (e.key == plat::KeyCode::Enter) {
          auto cb = modalCallback_;
          closeModal();
          if (cb) cb(0);
        }
        return;
      }
      bool ctrl = e.ctrl || e.meta;
      switch (e.key) {
        case plat::KeyCode::Left:
          moveHorizontal(-1, e.shift, ctrl);
          return;
        case plat::KeyCode::Right:
          moveHorizontal(1, e.shift, ctrl);
          return;
        case plat::KeyCode::Up:
          moveVertical(-1, e.shift);
          return;
        case plat::KeyCode::Down:
          moveVertical(1, e.shift);
          return;
        case plat::KeyCode::Home:
          moveLineEdge(false, e.shift, ctrl);
          return;
        case plat::KeyCode::End:
          moveLineEdge(true, e.shift, ctrl);
          return;
        case plat::KeyCode::PageUp:
          pageScroll(-1, e.shift);
          return;
        case plat::KeyCode::PageDown:
          pageScroll(1, e.shift);
          return;
        case plat::KeyCode::Backspace:
          deleteBackward();
          return;
        case plat::KeyCode::Delete:
          deleteForward();
          return;
        case plat::KeyCode::Enter:
          insertNewline();
          return;
        case plat::KeyCode::Tab: {
          if (hasSelection()) {
            // indent each selected line
            pushUndo(false);
            size_t a = buf_.lineStart(selStart());
            size_t b = selEnd();
            std::string block = buf_.substr(a, b - a);
            std::string out;
            size_t i = 0;
            while (i <= block.size()) {
              out += "  ";
              size_t nl = block.find('\n', i);
              if (nl == std::string::npos) {
                out += block.substr(i);
                break;
              }
              out += block.substr(i, nl - i + 1);
              i = nl + 1;
            }
            buf_.erase(a, b - a);
            buf_.insert(a, out);
            caret_ = anchor_ = a + out.size();
            markModified();
            ensureCaretVisible();
          } else {
            insertText("  ");
          }
          return;
        }
        case plat::KeyCode::Escape:
          if (hasSelection()) setCaret(caret_, false);
          return;
        default:
          break;
      }
      if (ctrl) {
        switch (e.key) {
          case plat::KeyCode::LetterA:
            selectAll();
            return;
          case plat::KeyCode::LetterC:
            plat::clipboardSet(selectedText());
            return;
          case plat::KeyCode::LetterX: {
            std::string sel = selectedText();
            if (!sel.empty()) {
              plat::clipboardSet(sel);
              pushUndo(false);
              deleteSelection();
            }
            return;
          }
          case plat::KeyCode::LetterV: {
            std::string clip = plat::clipboardGet();
            if (!clip.empty()) {
              // normalize line endings
              std::string norm;
              for (size_t i = 0; i < clip.size(); ++i) {
                if (clip[i] == '\r') {
                  if (i + 1 < clip.size() && clip[i + 1] == '\n') continue;
                  norm.push_back('\n');
                } else {
                  norm.push_back(clip[i]);
                }
              }
              insertText(norm, false);
            }
            return;
          }
          case plat::KeyCode::LetterZ:
            if (e.shift) redo();
            else undo();
            return;
          case plat::KeyCode::LetterY:
            redo();
            return;
          case plat::KeyCode::LetterS:
            saveDocument(e.shift);
            return;
          case plat::KeyCode::LetterO:
            openDialog();
            return;
          case plat::KeyCode::LetterN:
            newDocument();
            return;
          case plat::KeyCode::LetterW:
            closeDocument();
            return;
          case plat::KeyCode::LetterT:
            if (e.shift) reopenClosedDocument();
            return;
          case plat::KeyCode::LetterR:
            reloadFromDiskManual();
            return;
          case plat::KeyCode::LetterB:
            toggleInline("**", "**");
            return;
          case plat::KeyCode::LetterI:
            toggleInline("*", "*");
            return;
          case plat::KeyCode::LetterK:
            insertLink();
            return;
          case plat::KeyCode::Digit1:
            mode_ = 0;
            layoutDirty_ = true;
            dirty_ = true;
            return;
          case plat::KeyCode::Digit2:
            mode_ = 1;
            layoutDirty_ = true;
            dirty_ = true;
            return;
          case plat::KeyCode::Digit3:
            mode_ = 2;
            layoutDirty_ = true;
            dirty_ = true;
            return;
          default:
            break;
        }
      }
      return;
    }
    case plat::EventType::Text: {
      if (modal_) return;
      if (!e.text.empty()) {
        insertText(e.text, e.text.size() <= 2);
      }
      return;
    }
  }
}

}  // namespace ma

// Markdown Author — application shell: state, layout, input, painting.
#pragma once

#include <array>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "buffer.h"
#include "core.h"
#include "file_watch.h"
#include "font.h"
#include "image.h"
#include "markdown.h"
#include "platform.h"

namespace ma {

struct Theme {
  bool dark = true;
  Color bg;
  Color panel;
  Color panelHeader;
  Color border;
  Color borderSoft;
  Color text;
  Color textDim;
  Color textFaint;
  Color accent;
  Color accentAlt;
  Color accentText;
  Color hover;
  Color active;
  Color selection;
  Color codeBg;
  Color codeBorder;
  Color shadow;
  Color danger;
  Color markBg;
};

Theme makeTheme(bool dark);

extern float gUiScale;

enum BtnId {
  BtnNone = 0,
  BtnNew = 1,
  BtnOpen = 2,
  BtnSave = 3,
  BtnModeEditor = 4,
  BtnModeSplit = 5,
  BtnModePreview = 6,
  BtnTheme = 7,
  BtnDefaultApp = 8,
  BtnDismissBanner = 9,
  BtnReload = 10,

  // Ribbon tabs
  BtnTabHome = 20,
  BtnTabInsert,
  BtnTabLayout,
  BtnTabView,

  // Ribbon commands
  BtnUndo = 30,
  BtnRedo,
  BtnBody,
  BtnH1,
  BtnH2,
  BtnH3,
  BtnBold,
  BtnItalic,
  BtnStrike,
  BtnCode,
  BtnBullets,
  BtnNumbers,
  BtnTask,
  BtnQuote,
  BtnIndent,
  BtnOutdent,
  BtnLink,
  BtnImage,
  BtnTable,
  BtnCodeBlock,
  BtnRule,
  BtnMoveUp,
  BtnMoveDown,
  BtnPromote,
  BtnDemote,
  BtnReloadAuto,
  BtnReloadAsk,
  BtnSelectAll,
  BtnCmdLast,

  BtnModalFirst = 200,
};

struct VisLine {
  size_t start = 0, end = 0;  // byte range within the visual line
  int segCol = 0;             // absolute column where this visual row starts
  float y = 0;                // top offset in content coordinates
  bool wrapped = false;       // continuation of a wrapped logical line
  int role = 0;               // 0 text, 1 heading, 2 quote, 3 list, 4 fence, 5 code
};

struct LinkHit {
  Rect r;
  std::string href;
};

struct PreviewParams {
  Canvas* cv = nullptr;
  const Fonts* fonts = nullptr;
  const Theme* th = nullptr;
  const MarkdownDoc* doc = nullptr;
  float x = 0, x1 = 0;      // content column
  float y = 0;              // current pen (already scrolled)
  float top = 0, bottom = 0;
  float scale = 1.0f;
  std::vector<LinkHit>* links = nullptr;
  std::string hoverLink;
  std::string baseDir;  // directory of the document, for relative image paths
  std::function<const Bitmap*(const std::string&)> image;  // decoded image cache
};

// Lays out and paints the document, returning the bottom of the content.
float renderMarkdown(const PreviewParams& p);

class App {
 public:
  App();

  void init(const std::string& pathToOpen);
  void handle(const plat::Event& e);
  void render(Framebuffer& fb);
  void applyPreferences(int mode, bool dark);
  void debugConfigure(int mode, bool dark) { applyPreferences(mode, dark); }
  // Asks the OS whether Markdown files open here; updates the banner if it does not.
  void refreshHandlerStatus();
  // Opens the blocking startup prompt when Markdown files open somewhere else.
  void promptForDefaultHandler();
  void setDefaultPromptHidden(bool hidden) { hideDefaultPrompt_ = hidden; }
  bool defaultPromptHidden() const { return hideDefaultPrompt_; }
  void setDefaultDialogHidden(bool hidden) { hideDefaultDialog_ = hidden; }
  bool defaultDialogHidden() const { return hideDefaultDialog_; }
  void setAutoReload(bool on) {
    if (autoReload_ == on) return;
    autoReload_ = on;
    dirty_ = true;
  }
  bool autoReload() const { return autoReload_; }
  // Test aid: show a ribbon tab in snapshots.
  void debugSetRibbonTab(int tab) {
    if (tab >= 0 && tab <= 3) {
      ribbonTab_ = tab;
      dirty_ = true;
    }
  }
  // Test aid: force a banner state without touching the system registration.
  void debugSetHandlerStatus(plat::HandlerStatus s) {
    handler_ = s;
    layoutDirty_ = true;
    dirty_ = true;
  }
  bool darkMode() const { return dark_; }
  int viewMode() const { return mode_; }
  const std::string& currentPath() const { return filePath_; }
  const std::string& debugText() const { return buf_.text(); }
  size_t debugCaret() const { return caret_; }
  float debugEditorScroll() const { return scrollEditor_; }
  float debugPreviewScroll() const { return scrollPreview_; }
  void debugScroll(float editorY, float previewY) {
    scrollEditor_ = editorY;
    scrollPreview_ = previewY;
    dirty_ = true;
  }
  // Test aid: run a ribbon command as if its button had been clicked.
  void debugRunCommand(int id) { activateButton(id); }
  // Test aid: force the external-file check used by the event loop.
  void debugCheckExternalChanges() { checkExternalFile(true); }
  void debugCheckExternalImages() { checkExternalImages(true); }
  // Test aid: save through the normal temporary-file-and-rename path.
  bool debugSaveToPath(const std::string& path) { return saveToPath(path); }
  size_t debugImageCount() const { return images_.size(); }
  bool debugModalOpen() const { return modal_; }
  int debugRibbonTab() const { return ribbonTab_; }
  Rect debugButtonRect(int id) const {
    for (const auto& b : buttonRects_)
      if (b.first == id) return b.second;
    return Rect{};
  }
  void setWindowSize(int w, int h) {
    winW_ = w;
    winH_ = h;
    layoutDirty_ = true;
  }
  bool quit() const { return quit_; }
  bool takeDirty() {
    bool d = dirty_;
    dirty_ = false;
    return d;
  }
  bool animating() const;
  bool caretVisible() const;
  void tick();  // called ~30x/s from the main loop

 private:
  // ---- document & file
  void loadFile(const std::string& path);
  void openDialog();
  void saveDocument(bool forceDialog);
  bool saveToPath(const std::string& path);
  void reloadFromDisk(bool notifyIfUnchanged = false);
  void reloadFromDiskManual();
  void checkExternalFile(bool force = false);
  void checkExternalImages(bool force = false);
  void showNotice(const std::string& text, double seconds);
  void newDocument();
  void closeDocument();
  void reopenClosedDocument();
  void restoreClosedDocument();
  // Runs proceed() outright when the document is clean, otherwise asks whether
  // to save, discard or cancel first. An incomplete action keeps the document.
  void promptUnsavedChanges(const std::function<void()>& proceed);
  void setDocument(std::string text, const std::string& path);
  void markModified();
  void reparse();

  // ---- editing
  void pushUndo(bool coalesce);
  void undo();
  void redo();
  void insertText(const std::string& s, bool coalesce = true);
  void deleteSelection();
  void deleteBackward();
  void deleteForward();
  size_t selStart() const { return std::min(caret_, anchor_); }
  size_t selEnd() const { return std::max(caret_, anchor_); }
  bool hasSelection() const { return caret_ != anchor_; }
  void setCaret(size_t pos, bool extend);
  void moveHorizontal(int dir, bool extend, bool byWord);
  void moveVertical(int lines, bool extend);
  void moveLineEdge(bool endOfLine, bool extend, bool docEdge);
  void moveByName(int what, bool extend);  // 0 docStart 1 docEnd
  void selectAll();
  void pageScroll(int dir, bool extend);
  void wrapSelection(const char* before, const char* after);
  void insertNewline();
  void ensureCaretVisible();

  // ---- ribbon commands
  void setHeadingLevel(int level);
  void changeHeadingLevel(int delta);
  void toggleInline(const std::string& open, const std::string& close);
  void toggleList(int kind);  // 0 bullet, 1 ordered, 2 task
  void toggleQuote();
  void changeIndent(int dir);
  void moveLines(int dir);
  void insertBlock(const std::string& block, int caretOffset);
  void insertLink();
  void insertImage();
  void selectedLineSpan(size_t& first, size_t& last, size_t& end) const;
  void applyLineEdit(
      const std::function<std::string(const std::string&, int)>& fn);

  // ---- layout
  void layout();
  void buildSourceLayout();
  int visIndexForPos(size_t pos) const;
  size_t posForVisXY(int visIndex, float x) const;
  size_t posAtPoint(float px, float py, bool clampToText = true) const;
  float caretX(size_t pos) const;
  float lineY(size_t pos) const;
  void scrollEditorBy(float delta);
  void scrollPreviewBy(float delta);

  // ---- painting (ui_render.cpp)
  void paintChrome(Canvas& cv);
  void paintRibbonTabs(Canvas& cv);
  void paintRibbonBody(Canvas& cv);
  void paintBanner(Canvas& cv);
  void paintEditor(Canvas& cv);
  void paintStatusBar(Canvas& cv);
  void paintModal(Canvas& cv);
  void paintEditorText(Canvas& cv);

  // ---- markdown preview (preview_render.cpp)
  void paintPreview(Canvas& cv);

  // ---- helpers
  void setHover(int id);
  int hitTest(float x, float y) const;
  void activateButton(int id);
  void openModal(const std::string& title, const std::string& msg,
                 std::vector<std::string> buttons, std::function<void(int)> onPick);
  void closeModal();
  bool modalOpen() const { return modal_; }
  std::string displayName() const;
  std::string documentDir() const;
  bool bannerVisible() const;
  const Bitmap* imageFor(const std::string& path);
  void updateTitle();
  void requestDirty() { dirty_ = true; }
  Rect editorScrollTrack() const;
  Rect previewScrollTrack() const;
  float editorContentHeight() const;
  std::string selectedText() const;

  // ---- state
  Fonts fonts_;
  bool fontsOk_ = false;
  std::string fontError_;

  TextBuffer buf_;
  MarkdownDoc doc_;
  std::string filePath_;
  FileMonitor fileMonitor_;
  // Last document closed with Ctrl/⌘ W, kept so Ctrl/⌘ Shift T can restore it.
  struct ClosedDoc {
    bool valid = false;
    std::string text;
    std::string path;
    size_t caret = 0, anchor = 0;
    float scrollEditor = 0, scrollPreview = 0;
    bool modified = false;
  };
  ClosedDoc closed_;
  bool modified_ = false;
  bool docStale_ = true;

  struct ImgEntry {
    std::string path;
    Bitmap bmp;
    FileMonitor monitor;
  };
  std::deque<ImgEntry> images_;

  int winW_ = 1280, winH_ = 840;
  int mode_ = 1;  // 0 = editor, 1 = split, 2 = preview
  bool dark_ = true;
  Theme th_;
  plat::HandlerStatus handler_ = plat::HandlerStatus::Unknown;
  bool hideDefaultPrompt_ = false;
  bool hideDefaultDialog_ = false;
  bool autoReload_ = true;  // reload clean external edits without asking

  size_t caret_ = 0, anchor_ = 0;
  bool focused_ = true;
  double startTime_ = 0;
  bool dirty_ = true;
  bool quit_ = false;

  float scrollEditor_ = 0;
  float scrollPreview_ = 0;
  float previewContentH_ = 0;

  // mouse
  float mx_ = -1, my_ = -1;
  int dragMode_ = 0;  // 0 none, 1 editor select, 2 editor scroll, 3 preview pan, 4 preview scroll
  float dragStartY_ = 0;
  float dragStartScroll_ = 0;
  float dragGrab_ = 0;
  int hover_ = 0;
  std::vector<float> btnAnim_ = std::vector<float>(256, 0.0f);
  std::vector<float> btnTarget_ = std::vector<float>(256, 0.0f);
  std::string hoverLink_;
  bool caretGoalActive_ = false;
  float caretGoalX_ = 0;

  // undo history
  struct Snap {
    std::string text;
    size_t caret = 0, anchor = 0;
  };
  std::vector<Snap> undo_, redo_;
  double lastEditTime_ = -100;
  size_t lastEditPos_ = 0;
  bool lastEditWasTyping_ = false;

  // ---- layout results
  Rect rToolbar_, rStatus_, rContent_, rEditorPane_, rPreviewPane_;
  Rect rEditorView_, rPreviewView_, rEditorHeader_, rPreviewHeader_;
  Rect rEditorBar_, rPreviewBar_, rBanner_;
  Rect rRibbonTabs_, rRibbonBody_;
  int ribbonTab_ = 0;  // 0 Home, 1 Insert, 2 Layout, 3 View
  std::vector<VisLine> vis_;
  float lineH_ = 20.0f;
  float caretH_ = 0;
  int maxCols_ = 80;
  float charW_ = 7.0f;
  float editorTextX_ = 0, editorTextY_ = 0;
  bool layoutDirty_ = true;
  bool layoutDone_ = false;
  float sourceFontPx_ = 13.5f;

  std::vector<std::pair<int, Rect>> buttonRects_;
  std::vector<LinkHit> linkHits_;
  float statusWordsX_ = 0;

  // fonts resolved for current theme/size
  TextStyle stSource_;
  TextStyle stSourceBold_;
  TextStyle stBody_;
  TextStyle stUi_;
  TextStyle stUiBold_;
  TextStyle stSmall_;
  TextStyle stTiny_;
  TextStyle stMono_;

  // modal
  int appliedDark_ = -1;
  bool modal_ = false;
  std::string modalTitle_, modalMsg_;
  std::vector<std::string> modalButtons_;
  std::function<void(int)> modalCallback_;
  int modalHover_ = -1;
  bool modalOverlayHover_ = false;

  // menu-ish info
  std::string toast_;
  double toastUntil_ = 0;
};

}  // namespace ma

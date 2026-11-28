// Markdown Author — window chrome, source editor and status bar painting.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "app.h"

namespace ma {

namespace {

std::string withCommas(long long v) {
  std::string s = std::to_string(v);
  std::string out;
  int count = 0;
  for (int i = int(s.size()) - 1; i >= 0; --i) {
    out.push_back(s[size_t(i)]);
    if (++count % 3 == 0 && i > 0) out.push_back(',');
  }
  std::reverse(out.begin(), out.end());
  return out;
}

float textW(const TextStyle& st, const std::string& s) { return measureText(st, s); }

void drawCentered(Canvas& cv, const TextStyle& st, const Rect& box, float baselineY,
                  const std::string& s, Color c) {
  float w = textW(st, s);
  drawText(cv, st, box.cx() - w * 0.5f, baselineY, s, c);
}

void drawRight(Canvas& cv, const TextStyle& st, float rightX, float baselineY,
               const std::string& s, Color c) {
  float w = textW(st, s);
  drawText(cv, st, rightX - w, baselineY, s, c);
}

// ---------------------------------------------------------------- icons ------

void textIcon(Canvas& cv, const Fonts& fonts, const Rect& b, const char* s,
              Color c, bool bold, bool italic, float factor) {
  TextStyle st = fonts.sans.resolve(bold, italic, b.h * factor);
  if (!st.face) return;
  float w = measureText(st, s);
  float base = b.cy() + st.face->capHeightPx(st.size) * 0.5f;
  drawText(cv, st, b.cx() - w * 0.5f, base, s, c);
}

void monoIcon(Canvas& cv, const Fonts& fonts, const Rect& b, const char* s,
              Color c, float factor) {
  TextStyle st = fonts.mono.resolve(false, false, b.h * factor);
  if (!st.face) return;
  float w = measureText(st, s);
  float base = b.cy() + st.face->capHeightPx(st.size) * 0.5f;
  drawText(cv, st, b.cx() - w * 0.5f, base, s, c);
}

// Icons are drawn on a 20-unit grid that scales with the icon box, so the same
// artwork works for the large and the small ribbon buttons.
void drawCmdIcon(Canvas& cv, const Fonts& fonts, int id, const Rect& b, Color c,
                 float S, bool dark) {
  (void)S;
  const float u = b.w / 20.0f;
  const float cx = b.cx(), cy = b.cy();
  const float th = 1.35f * u;
  switch (id) {
    case BtnNew: {
      Rect page{cx - 5 * u, cy - 7 * u, 10 * u, 14 * u};
      cv.strokeRound(page, 2.2f * u, th, c);
      cv.line(cx - 2.4f * u, cy + 1 * u, cx + 2.4f * u, cy + 1 * u, th, c);
      cv.line(cx, cy - 1.4f * u, cx, cy + 3.4f * u, th, c);
      break;
    }
    case BtnOpen: {
      Rect body{cx - 7 * u, cy - 3 * u, 14 * u, 9 * u};
      cv.strokeRound(body, 2 * u, th, c);
      cv.line(cx - 7 * u, cy - 3 * u, cx - 7 * u, cy - 6 * u, th, c, false);
      cv.line(cx - 7 * u, cy - 6 * u, cx - 2.6f * u, cy - 6 * u, th, c, false);
      cv.line(cx - 2.6f * u, cy - 6 * u, cx - 1.4f * u, cy - 3 * u, th, c,
              false);
      break;
    }
    case BtnSave: {
      cv.line(cx, cy - 6.5f * u, cx, cy + 1.4f * u, th, c);
      cv.line(cx - 3 * u, cy - 1.6f * u, cx, cy + 1.9f * u, th, c);
      cv.line(cx + 3 * u, cy - 1.6f * u, cx, cy + 1.9f * u, th, c);
      cv.line(cx - 5.5f * u, cy + 3.4f * u, cx - 5.5f * u, cy + 6 * u, th, c);
      cv.line(cx - 5.5f * u, cy + 6 * u, cx + 5.5f * u, cy + 6 * u, th, c);
      cv.line(cx + 5.5f * u, cy + 6 * u, cx + 5.5f * u, cy + 3.4f * u, th, c);
      break;
    }
    case BtnReload: {
      const float r = 6.2f * u;
      for (int i = 0; i < 12; ++i) {
        const float a0 = -2.35f + float(i) * 0.44f;
        const float a1 = a0 + 0.44f;
        cv.line(cx + std::cos(a0) * r, cy + std::sin(a0) * r,
                cx + std::cos(a1) * r, cy + std::sin(a1) * r, 1.4f * u, c);
      }
      const float ax = cx + std::cos(-2.35f) * r;
      const float ay = cy + std::sin(-2.35f) * r;
      cv.line(ax - 2.2f * u, ay - 1.5f * u, ax + 1.2f * u, ay - 2.2f * u,
              1.4f * u, c);
      cv.line(ax + 1.2f * u, ay - 2.2f * u, ax + 0.4f * u, ay + 0.8f * u,
              1.4f * u, c);
      break;
    }
    case BtnUndo:
    case BtnRedo: {
      float d = id == BtnRedo ? -1.0f : 1.0f;
      cv.line(cx + 6 * u * d, cy + 5 * u, cx + 6 * u * d, cy + 1 * u, th, c);
      cv.line(cx + 6 * u * d, cy + 1 * u, cx - 3 * u * d, cy + 1 * u, th, c);
      cv.line(cx - 3 * u * d, cy + 1 * u, cx, cy - 3 * u, th, c);
      cv.line(cx - 3 * u * d, cy + 1 * u, cx, cy + 5 * u, th, c);
      break;
    }
    case BtnSelectAll: {
      // A dashed marquee around two text lines: the whole document selected.
      Rect box{cx - 7 * u, cy - 6 * u, 14 * u, 12 * u};
      const float dash = 2.2f * u;
      for (float d = 0; d < box.w; d += dash * 2) {
        float a0 = box.x + d, a1 = std::min(box.right(), a0 + dash);
        cv.line(a0, box.y, a1, box.y, 1.1f * u, c);
        cv.line(a0, box.bottom(), a1, box.bottom(), 1.1f * u, c);
      }
      for (float d = 0; d < box.h; d += dash * 2) {
        float a0 = box.y + d, a1 = std::min(box.bottom(), a0 + dash);
        cv.line(box.x, a0, box.x, a1, 1.1f * u, c);
        cv.line(box.right(), a0, box.right(), a1, 1.1f * u, c);
      }
      cv.line(cx - 3.5f * u, cy - 2.4f * u, cx + 3.5f * u, cy - 2.4f * u, 1.1f * u,
              c, false);
      cv.line(cx - 3.5f * u, cy + 1.0f * u, cx + 1.0f * u, cy + 1.0f * u, 1.1f * u,
              c, false);
      break;
    }
    case BtnBody:
      cv.line(cx - 7 * u, cy - 5 * u, cx + 7 * u, cy - 5 * u, th, c);
      cv.line(cx - 7 * u, cy, cx + 4 * u, cy, th, c);
      cv.line(cx - 7 * u, cy + 5 * u, cx + 6 * u, cy + 5 * u, th, c);
      break;
    case BtnH1: textIcon(cv, fonts, b, "H1", c, true, false, 0.62f); break;
    case BtnH2: textIcon(cv, fonts, b, "H2", c, true, false, 0.62f); break;
    case BtnH3: textIcon(cv, fonts, b, "H3", c, true, false, 0.62f); break;
    case BtnBold: textIcon(cv, fonts, b, "B", c, true, false, 0.82f); break;
    case BtnItalic: textIcon(cv, fonts, b, "I", c, false, true, 0.84f); break;
    case BtnStrike:
      textIcon(cv, fonts, b, "S", c, false, false, 0.78f);
      cv.line(cx - 4.6f * u, cy, cx + 4.6f * u, cy, th, c);
      break;
    case BtnCode: monoIcon(cv, fonts, b, "</>", c, 0.52f); break;
    case BtnCodeBlock: {
      Rect box{cx - 8 * u, cy - 6 * u, 16 * u, 12 * u};
      cv.strokeRound(box, 2 * u, 1.2f * u, c);
      monoIcon(cv, fonts, box, "</>", c, 0.34f);
      break;
    }
    case BtnBullets:
      for (int i = -1; i <= 1; ++i) {
        float y = cy + float(i) * 4.5f * u;
        cv.fillCircle(cx - 6.5f * u, y, 1.25f * u, c);
        cv.line(cx - 3.2f * u, y, cx + 7.5f * u, y, th, c);
      }
      break;
    case BtnNumbers: textIcon(cv, fonts, b, "1.", c, true, false, 0.70f); break;
    case BtnTask: {
      Rect box{cx - 8.5f * u, cy - 3.5f * u, 7.5f * u, 7.5f * u};
      cv.strokeRound(box, 1.6f * u, 1.2f * u, c);
      cv.line(box.x + 1.7f * u, box.cy(), box.cx() + 0.3f * u,
              box.bottom() - 2.1f * u, 1.3f * u, c);
      cv.line(box.cx() + 0.3f * u, box.bottom() - 2.1f * u, box.right() - 1.1f * u,
              box.y + 2.0f * u, 1.3f * u, c);
      cv.line(cx + 1.5f * u, cy - 3 * u, cx + 8.5f * u, cy - 3 * u, th, c);
      cv.line(cx + 1.5f * u, cy + 3 * u, cx + 6.5f * u, cy + 3 * u, th, c);
      break;
    }
    case BtnQuote:
      cv.line(cx - 6 * u, cy - 6 * u, cx - 6 * u, cy + 6 * u, 2.2f * u, c);
      cv.line(cx - 3 * u, cy - 4 * u, cx + 7.5f * u, cy - 4 * u, th, c);
      cv.line(cx - 3 * u, cy, cx + 5.5f * u, cy, th, c);
      cv.line(cx - 3 * u, cy + 4 * u, cx + 7.0f * u, cy + 4 * u, th, c);
      break;
    case BtnIndent:
    case BtnOutdent: {
      float d = id == BtnIndent ? 1.0f : -1.0f;
      cv.line(cx - 8 * u, cy - 5 * u, cx + 2 * u, cy - 5 * u, th, c);
      cv.line(cx - 8 * u, cy + 5 * u, cx + 2 * u, cy + 5 * u, th, c);
      cv.line(cx - 8 * u, cy, cx + 2 * u, cy, th, c);
      cv.line(cx + 2 * u * d, cy, cx + 8 * u * d, cy, th, c);
      cv.line(cx + 4 * u * d, cy - 2.4f * u, cx + 8 * u * d, cy, th, c);
      cv.line(cx + 4 * u * d, cy + 2.4f * u, cx + 8 * u * d, cy, th, c);
      break;
    }
    case BtnLink: {
      Rect a{cx - 9 * u, cy - 3 * u, 11 * u, 6 * u};
      Rect bb{cx - 2 * u, cy - 3 * u, 11 * u, 6 * u};
      cv.strokeRound(a, 3 * u, 1.3f * u, c);
      cv.strokeRound(bb, 3 * u, 1.3f * u, c);
      break;
    }
    case BtnImage: {
      Rect box{cx - 8 * u, cy - 6.5f * u, 16 * u, 13 * u};
      cv.strokeRound(box, 2 * u, 1.2f * u, c);
      cv.fillCircle(box.x + 4.2f * u, box.y + 4.2f * u, 1.5f * u, c);
      cv.line(box.x + 1.5f * u, box.bottom() - 2.5f * u, box.x + 6 * u,
              box.y + 7.5f * u, 1.3f * u, c);
      cv.line(box.x + 6 * u, box.y + 7.5f * u, box.x + 9.5f * u,
              box.bottom() - 4.5f * u, 1.3f * u, c);
      cv.line(box.x + 9.5f * u, box.bottom() - 4.5f * u, box.right() - 1.5f * u,
              box.y + 6.5f * u, 1.3f * u, c);
      break;
    }
    case BtnTable: {
      Rect box{cx - 8 * u, cy - 6 * u, 16 * u, 12 * u};
      cv.strokeRound(box, 1.6f * u, 1.2f * u, c);
      cv.line(box.x + 5.3f * u, box.y, box.x + 5.3f * u, box.bottom(), 1.1f * u, c,
              false);
      cv.line(box.x + 10.6f * u, box.y, box.x + 10.6f * u, box.bottom(),
              1.1f * u, c, false);
      cv.line(box.x, box.y + 4 * u, box.right(), box.y + 4 * u, 1.1f * u, c,
              false);
      cv.line(box.x, box.y + 8 * u, box.right(), box.y + 8 * u, 1.1f * u, c,
              false);
      break;
    }
    case BtnRule:
      cv.line(cx - 8 * u, cy - 4 * u, cx + 2 * u, cy - 4 * u, 1.2f * u, c);
      cv.line(cx - 8 * u, cy + 1 * u, cx + 8 * u, cy + 1 * u, 1.6f * u, c);
      cv.line(cx - 2 * u, cy + 6 * u, cx + 8 * u, cy + 6 * u, 1.2f * u, c);
      break;
    case BtnMoveUp:
    case BtnMoveDown: {
      float d = id == BtnMoveUp ? -1.0f : 1.0f;  // -1 points up
      float tip = cy + 6 * u * d;
      cv.line(cx, cy - 6 * u * d, cx, tip, th, c);
      cv.line(cx - 3.5f * u, cy + 3 * u * d, cx, tip, th, c);
      cv.line(cx + 3.5f * u, cy + 3 * u * d, cx, tip, th, c);
      cv.line(cx - 6 * u, cy + 8 * u * d, cx + 6 * u, cy + 8 * u * d, th, c);
      break;
    }
    case BtnPromote:
    case BtnDemote: {
      TextStyle st = fonts.sans.resolve(true, false, b.h * 0.62f);
      if (st.face) {
        float w = measureText(st, "H");
        float base = cy + st.face->capHeightPx(st.size) * 0.5f;
        drawText(cv, st, cx - 5.5f * u - w * 0.5f, base, "H", c);
      }
      float ax = cx + 5.5f * u;
      if (id == BtnPromote) {
        cv.line(ax - 2.5f * u, cy + 0.5f * u, ax, cy - 2.5f * u, th, c);
        cv.line(ax, cy - 2.5f * u, ax + 2.5f * u, cy + 0.5f * u, th, c);
      } else {
        cv.line(ax - 2.5f * u, cy - 2.5f * u, ax, cy + 0.5f * u, th, c);
        cv.line(ax, cy + 0.5f * u, ax + 2.5f * u, cy - 2.5f * u, th, c);
      }
      break;
    }
    case BtnTheme: {
      if (dark) {
        cv.strokeCircle(cx, cy, 3.4f * u, 1.4f * u, c);
        for (int i = 0; i < 8; ++i) {
          float a = float(i) * 3.14159265f / 4.0f;
          float c1 = std::cos(a), s1 = std::sin(a);
          cv.line(cx + c1 * 5.6f * u, cy + s1 * 5.6f * u, cx + c1 * 7.6f * u,
                  cy + s1 * 7.6f * u, 1.3f * u, c);
        }
      } else {
        Rect bounds{cx - 8 * u, cy - 8 * u, 16 * u, 16 * u};
        cv.fillSDF(bounds, c, [&](float x, float y) {
          float dx1 = x - (cx - 0.8f * u), dy1 = y - cy;
          float d1 = std::sqrt(dx1 * dx1 + dy1 * dy1) - 6.2f * u;
          float dx2 = x - (cx + 2.6f * u), dy2 = y - (cy - 2.2f * u);
          float d2 = 5.2f * u - std::sqrt(dx2 * dx2 + dy2 * dy2);
          return std::max(d1, d2);
        });
      }
      break;
    }
    default: break;
  }
}

// ------------------------------------------------------------- wrapping ------

std::vector<std::string> wrapText(const TextStyle& st, const std::string& text,
                                  float maxW) {
  std::vector<std::string> lines;
  std::string cur;
  size_t i = 0;
  std::string word;
  auto flushWord = [&]() {
    if (word.empty()) return;
    std::string trial = cur.empty() ? word : cur + " " + word;
    if (textW(st, trial) > maxW && !cur.empty()) {
      lines.push_back(cur);
      cur = word;
    } else {
      cur = trial;
    }
    word.clear();
  };
  while (i < text.size()) {
    char c = text[i];
    if (c == '\n') {
      flushWord();
      lines.push_back(cur);
      cur.clear();
      ++i;
      continue;
    }
    if (c == ' ') {
      flushWord();
      ++i;
      continue;
    }
    word.push_back(c);
    ++i;
  }
  flushWord();
  if (!cur.empty() || lines.empty()) lines.push_back(cur);
  return lines;
}

}  // namespace

// ------------------------------------------------------------------ render ---

void App::render(Framebuffer& fb) {
  if (layoutDirty_ || !layoutDone_) layout();
  Canvas cv;
  cv.attach(fb);
  buttonRects_.clear();
  linkHits_.clear();

  paintChrome(cv);
  paintBanner(cv);
  paintEditor(cv);
  paintPreview(cv);
  paintStatusBar(cv);
  if (modal_) paintModal(cv);

  for (size_t i = 0; i < btnTarget_.size(); ++i)
    btnTarget_[i] = (hover_ == int(i)) ? 1.0f : 0.0f;
  dirty_ = false;
}

void App::paintChrome(Canvas& cv) {
  const float S = gUiScale;
  cv.clear(th_.bg);
  cv.fillRectVGradient(Rect{0, 0, float(winW_), 150 * S},
                       th_.accent.withAlpha(th_.dark ? 0.055f : 0.03f),
                       th_.accent.withAlpha(0.0f));

  paintRibbonTabs(cv);
  paintRibbonBody(cv);

  // ---- pannel frames
  float rad = 12 * S;
  auto paneFrame = [&](const Rect& pane, const Rect& header, const char* label,
                       const std::string& meta, Color dot) {
    if (pane.w <= 0 || pane.h <= 0) return;
    cv.shadow(pane, rad, 16 * S, th_.shadow);
    cv.fillRound(pane, rad, th_.panel);
    cv.fillRound(header, rad, th_.panelHeader);
    // square off the header's bottom corners
    cv.fillRect(Rect{header.x, header.y + header.h - rad, header.w, rad},
                th_.panelHeader);
    cv.fillRect(Rect{pane.x, header.bottom() - 1, pane.w, 1}, th_.borderSoft);
    cv.strokeRound(pane.inset(0.5f * S), rad, 1 * S, th_.border);

    float midY = header.cy();
    cv.fillRound(Rect{header.x + 16 * S, midY - 3.5f * S, 7 * S, 7 * S}, 2.5f * S,
                 dot);
    TextStyle st = fonts_.sans.resolve(true, false, 10.2f * S);
    st.letterSpacing = 1.15f * S;
    float capBase = midY + st.face->capHeightPx(st.size) * 0.5f;
    drawText(cv, st, header.x + 29 * S, capBase, label, th_.textFaint);
    if (!meta.empty()) {
      TextStyle m = fonts_.sans.resolve(false, false, 11.2f * S);
      drawRight(cv, m, header.right() - 18 * S,
                midY + m.face->capHeightPx(m.size) * 0.5f, meta, th_.textFaint);
    }
  };

  if (mode_ != 2 && rEditorPane_.w > 0) {
    int words = 0, chars = 0, lines = 0;
    buf_.stats(words, chars, lines);
    paneFrame(rEditorPane_, rEditorHeader_, "MARKDOWN", displayName(), th_.accent);
  }
  if (mode_ != 0 && rPreviewPane_.w > 0) {
    int words = 0, chars = 0, lines = 0;
    buf_.stats(words, chars, lines);
    int minutes = std::max(1, int((words + 199) / 200));
    std::string meta = std::to_string(minutes) + " min read";
    paneFrame(rPreviewPane_, rPreviewHeader_, "PREVIEW", meta, th_.accentAlt);
  }
}

// ------------------------------------------------------------------ ribbon ---

namespace {

struct RibbonItemDef {
  int id;
  std::string label;
};

struct RibbonGroupDef {
  const char* label;
  int kind;  // 0 large row, 1 small columns, 2 segmented control
  std::vector<RibbonItemDef> items;
};

std::vector<RibbonGroupDef> ribbonGroups(int tab, bool dark) {
  std::vector<RibbonGroupDef> g;
  if (tab == 0) {
    g.push_back({"File", 0,
                 {{BtnNew, "New"},
                  {BtnOpen, "Open"},
                  {BtnSave, "Save"},
                  {BtnReload, "Reload"}}});
    g.push_back({"Inline", 1,
                 {{BtnBold, "Bold"},
                  {BtnItalic, "Italic"},
                  {BtnStrike, "Strikethrough"},
                  {BtnCode, "Inline code"}}});
    g.push_back({"Lists", 1,
                 {{BtnBullets, "Bulleted list"},
                  {BtnNumbers, "Numbered list"},
                  {BtnTask, "Task list"},
                  {BtnQuote, "Quote"}}});
    g.push_back({"History", 1, {{BtnUndo, "Undo"}, {BtnRedo, "Redo"}}});
    g.push_back({"Styles", 1,
                 {{BtnBody, "Body text"},
                  {BtnH1, "Heading 1"},
                  {BtnH2, "Heading 2"},
                  {BtnH3, "Heading 3"}}});
    g.push_back({"Selection", 1, {{BtnSelectAll, "Select all"}}});
  } else if (tab == 1) {
    g.push_back({"Insert", 0,
                 {{BtnLink, "Link"}, {BtnImage, "Image"}, {BtnTable, "Table"}}});
    g.push_back(
        {"Blocks", 0, {{BtnCodeBlock, "Code block"}, {BtnRule, "Rule"}}});
    g.push_back({"Lists", 1,
                 {{BtnBullets, "Bulleted list"},
                  {BtnNumbers, "Numbered list"},
                  {BtnTask, "Task list"},
                  {BtnQuote, "Quote"}}});
  } else if (tab == 2) {
    g.push_back({"Arrange", 0,
                 {{BtnMoveUp, "Move up"}, {BtnMoveDown, "Move down"}}});
    g.push_back({"Indent", 1,
                 {{BtnIndent, "Increase indent"},
                  {BtnOutdent, "Decrease indent"}}});
    g.push_back({"Heading level", 1,
                 {{BtnPromote, "Promote"}, {BtnDemote, "Demote"}}});
    g.push_back({"Blocks", 1,
                 {{BtnTask, "Task list"},
                  {BtnRule, "Horizontal rule"},
                  {BtnCodeBlock, "Code block"}}});
  } else {
    g.push_back({"View", 2,
                 {{BtnModeEditor, "Editor"},
                  {BtnModeSplit, "Split"},
                  {BtnModePreview, "Preview"}}});
    g.push_back({"Theme", 0,
                 {{BtnTheme, dark ? "Light theme" : "Dark theme"}}});
    g.push_back({"Outside edits", 2,
                 {{BtnReloadAuto, "Auto reload"},
                  {BtnReloadAsk, "Always ask"}}});
    g.push_back({"Document", 1,
                 {{BtnNew, "New"},
                  {BtnOpen, "Open"},
                  {BtnSave, "Save"},
                  {BtnReload, "Reload"},
                  {BtnUndo, "Undo"},
                  {BtnRedo, "Redo"},
                  {BtnSelectAll, "Select all"}}});
  }
  return g;
}

}  // namespace

void App::paintRibbonTabs(Canvas& cv) {
  const float S = gUiScale;
  Rect strip = rRibbonTabs_;
  cv.fillRect(strip, th_.panelHeader);
  cv.fillRect(Rect{0, strip.bottom() - 1, float(winW_), 1}, th_.border);

  float logoSize = 21 * S;
  Rect logo{14 * S, strip.cy() - logoSize * 0.5f, logoSize, logoSize};
  cv.fillRound(logo, 6 * S, th_.accent);
  cv.fillSDF(logo, th_.accentAlt.withAlpha(0.85f), [&](float x, float y) {
    float t = (x - logo.x) / std::max(1.0f, logo.w);
    float u = (y - logo.y) / std::max(1.0f, logo.h);
    return -((u - t) * logo.w * 0.5f);
  });
  cv.fillRound(logo, 6 * S, th_.accent);
  TextStyle mark = fonts_.sans.resolve(true, false, 12 * S);
  if (mark.face) {
    float w = measureText(mark, "M");
    float base = logo.cy() + mark.face->capHeightPx(mark.size) * 0.5f;
    drawText(cv, mark, logo.cx() - w * 0.5f, base, "M", Color(255, 255, 255));
  }

  TextStyle brand = fonts_.sans.resolve(true, false, 12.4f * S);
  float brandBase = strip.cy() + brand.face->capHeightPx(brand.size) * 0.5f;
  drawText(cv, brand, logo.right() + 8 * S, brandBase, "Markdown Author",
           th_.text);

  static const char* labels[4] = {"Home", "Insert", "Layout", "View"};
  const int ids[4] = {BtnTabHome, BtnTabInsert, BtnTabLayout, BtnTabView};
  TextStyle tabSt = fonts_.sans.resolve(false, false, 12.2f * S);
  float x = logo.right() + 20 * S + textW(brand, "Markdown Author");
  for (int i = 0; i < 4; ++i) {
    float w = textW(tabSt, labels[i]) + 24 * S;
    Rect r{x, strip.y, w, strip.h};
    bool sel = ribbonTab_ == i;
    float hv = btnAnim_[size_t(ids[i])];
    Rect pill{x + 4 * S, strip.y + 5 * S, w - 8 * S, strip.h - 7 * S};
    if (sel) {
      cv.fillRound(pill, 6 * S, th_.accent.withAlpha(th_.dark ? 0.12f : 0.08f));
      cv.fillRound(Rect{x + 9 * S, strip.bottom() - 3 * S, w - 18 * S, 2 * S},
                   1 * S, th_.accent);
    } else if (hv > 0.01f) {
      cv.fillRound(pill, 6 * S, th_.hover.withAlpha(hv));
    }
    Color txt = sel ? (th_.dark ? th_.text : th_.accentText) : th_.textDim;
    drawCentered(cv, tabSt, r,
                 strip.cy() + tabSt.face->capHeightPx(tabSt.size) * 0.5f,
                 labels[i], txt);
    buttonRects_.push_back({ids[i], r});
    x += w;
  }

  // open document name at the far right of the tab strip
  float right = winW_ - 16 * S;
  float avail = right - x - 16 * S;
  if (avail > 70 * S) {
    TextStyle docSt = fonts_.sans.resolve(false, false, 11.4f * S);
    std::string name = displayName();
    float dot = modified_ ? 10 * S : 0.0f;
    while (name.size() > 4 && textW(docSt, name) + dot > avail)
      name = name.substr(0, name.size() - 4) + "\xE2\x80\xA6";
    float w = textW(docSt, name);
    float bx = right - w;
    float base = strip.cy() + docSt.face->capHeightPx(docSt.size) * 0.5f;
    if (modified_) cv.fillCircle(bx - 6 * S, strip.cy(), 2.3f * S, th_.accent);
    drawText(cv, docSt, bx, base, name,
             modified_ ? th_.textDim : th_.textFaint);
  }
}

void App::paintRibbonBody(Canvas& cv) {
  const float S = gUiScale;
  Rect body = rRibbonBody_;
  cv.fillRect(body, th_.dark ? th_.panel : th_.panelHeader);
  cv.fillRect(Rect{0, body.bottom() - 1, float(winW_), 1}, th_.border);

  std::vector<RibbonGroupDef> groups = ribbonGroups(ribbonTab_, dark_);
  TextStyle itemSt = fonts_.sans.resolve(false, false, 11.2f * S);
  TextStyle segSt = fonts_.sans.resolve(true, false, 11.6f * S);
  TextStyle groupSt = fonts_.sans.resolve(true, false, 9.2f * S);
  groupSt.letterSpacing = 0.4f * S;
  TextStyle bigSt = fonts_.sans.resolve(false, false, 10.6f * S);

  auto smallW = [&](const RibbonItemDef& it) {
    return 18 * S + textW(itemSt, it.label) + 10 * S;
  };
  auto colW = [&](const RibbonGroupDef& g, size_t c) {
    float w = 0;
    for (size_t r = 0; r < 3; ++r) {
      size_t i = c * 3 + r;
      if (i < g.items.size()) w = std::max(w, smallW(g.items[i]));
    }
    return w;
  };
  auto widthOf = [&](const RibbonGroupDef& g) {
    if (g.kind == 0) return 12 * S + float(g.items.size()) * 66 * S;
    if (g.kind == 2) {
      float w = 20 * S;
      for (const auto& it : g.items) w += textW(segSt, it.label) + 24 * S;
      return w;
    }
    size_t cols = (g.items.size() + 2) / 3;
    float w = 20 * S;
    for (size_t c = 0; c < cols; ++c) {
      w += colW(g, c);
      if (c + 1 < cols) w += 8 * S;
    }
    return w;
  };
  auto active = [&](int id) {
    if (id >= BtnModeEditor && id <= BtnModePreview)
      return mode_ == id - BtnModeEditor;
    if (id == BtnReloadAuto) return autoReload_;
    if (id == BtnReloadAsk) return !autoReload_;
    if (id == BtnSelectAll)
      return hasSelection() && selStart() == 0 && selEnd() == buf_.size();
    return false;
  };

  float x = 10 * S;
  float limit = winW_ - 8 * S;
  bool first = true;
  for (const auto& g : groups) {
    float gap = first ? 0.0f : 6 * S;
    float w = widthOf(g);
    if (x + gap + w > limit) break;
    x += gap;
    if (!first)
      cv.fillRect(Rect{x - 3 * S, body.y + 8 * S, 1, body.h - 28 * S},
                  th_.borderSoft);
    first = false;

    drawCentered(cv, groupSt, Rect{x, body.y, w, body.h}, body.bottom() - 7 * S,
                 g.label, th_.textFaint);

    if (g.kind == 0) {
      float gx = x + 6 * S;
      for (size_t i = 0; i < g.items.size(); ++i) {
        const RibbonItemDef& it = g.items[i];
        Rect r{gx + float(i) * 66 * S, body.y + 3 * S, 62 * S,
               body.h - 28 * S};
        bool on = active(it.id);
        float hv = btnAnim_[size_t(it.id)];
        if (on)
          cv.fillRound(r.inset(1 * S), 6 * S,
                       th_.accent.withAlpha(th_.dark ? 0.16f : 0.10f));
        else if (hv > 0.01f)
          cv.fillRound(r.inset(1 * S), 6 * S, th_.hover.withAlpha(hv));
        Rect icon{r.cx() - 12 * S, body.y + 13 * S, 24 * S, 24 * S};
        Color col = on ? (th_.dark ? th_.text : th_.accentText)
                       : th_.textDim.mix(th_.text, hv);
        drawCmdIcon(cv, fonts_, it.id, icon, col, S, dark_);
        drawCentered(cv, bigSt, r, body.bottom() - 23 * S, it.label,
                     on ? (th_.dark ? th_.text : th_.accentText)
                        : th_.textDim);
        buttonRects_.push_back({it.id, r});
      }
    } else if (g.kind == 1) {
      size_t cols = (g.items.size() + 2) / 3;
      float rowH = 19 * S;
      float cx = x + 8 * S;
      for (size_t c = 0; c < cols; ++c) {
        float cw = colW(g, c);
        for (size_t r = 0; r < 3; ++r) {
          size_t i = c * 3 + r;
          if (i >= g.items.size()) break;
          const RibbonItemDef& it = g.items[i];
          Rect rr{cx, body.y + 6 * S + float(r) * rowH, cw, rowH};
          bool on = active(it.id);
          float hv = btnAnim_[size_t(it.id)];
          if (on)
            cv.fillRound(rr.inset(0.5f * S), 5 * S,
                         th_.accent.withAlpha(th_.dark ? 0.16f : 0.10f));
          else if (hv > 0.01f)
            cv.fillRound(rr.inset(0.5f * S), 5 * S, th_.hover.withAlpha(hv));
          Rect icon{cx + 4 * S, rr.cy() - 7 * S, 14 * S, 14 * S};
          Color col = on ? (th_.dark ? th_.text : th_.accentText)
                         : th_.textDim.mix(th_.text, hv);
          drawCmdIcon(cv, fonts_, it.id, icon, col, S, dark_);
          float base = rr.cy() + itemSt.face->capHeightPx(itemSt.size) * 0.5f;
          drawText(cv, itemSt, cx + 22 * S, base, it.label,
                   on ? (th_.dark ? th_.text : th_.accentText)
                      : th_.textDim);
          buttonRects_.push_back({it.id, rr});
        }
        cx += cw + 8 * S;
      }
    } else {
      float total = 0;
      for (const auto& it : g.items)
        total += textW(segSt, it.label) + 24 * S;
      float sx = x + 10 * S;
      Rect back{sx - 2 * S, body.y + 14 * S, total + 4 * S, 32 * S};
      cv.fillRound(back, 8 * S,
                   th_.dark ? Color(255, 255, 255, 9) : Color(16, 20, 32, 6));
      cv.strokeRound(back.inset(0.5f * S), 8 * S, 1 * S, th_.borderSoft);
      for (const auto& it : g.items) {
        float bw = textW(segSt, it.label) + 24 * S;
        Rect rr{sx, back.y + 2 * S, bw, back.h - 4 * S};
        bool on = active(it.id);
        float hv = btnAnim_[size_t(it.id)];
        if (on)
          cv.fillRound(rr.inset(1 * S), 6 * S,
                       th_.accent.withAlpha(th_.dark ? 0.22f : 0.14f));
        else if (hv > 0.01f)
          cv.fillRound(rr.inset(1 * S), 6 * S, th_.hover.withAlpha(hv));
        drawCentered(cv, segSt, rr,
                     rr.cy() + segSt.face->capHeightPx(segSt.size) * 0.5f,
                     it.label,
                     on ? (th_.dark ? th_.text : th_.accentText)
                        : th_.textDim);
        buttonRects_.push_back({it.id, rr});
        sx += bw;
      }
    }
    x += w;
  }
}

// ------------------------------------------------------------ source view ---

namespace {

struct LineStyle {
  std::vector<Color> col;
  std::vector<uint8_t> bold, italic, code, strike;
};

bool findRunClose(const std::string& t, size_t from, size_t end, char ch, int need,
                  size_t& pos) {
  size_t i = from;
  while (i < end) {
    if (t[i] == ch) {
      int n = 0;
      while (i + size_t(n) < end && t[i + size_t(n)] == ch) ++n;
      if (n >= need && i > from && t[i - 1] != ' ') {
        pos = i;
        return true;
      }
      i += size_t(n);
      continue;
    }
    ++i;
  }
  return false;
}

void styleSegment(const std::string& t, size_t s, size_t e, int role,
                  const Theme& th, LineStyle& ls) {
  size_t n = e - s;
  ls.col.assign(n, th.text);
  ls.bold.assign(n, 0);
  ls.italic.assign(n, 0);
  ls.code.assign(n, 0);
  ls.strike.assign(n, 0);
  if (n == 0) return;

  auto fill = [&](size_t a, size_t b, Color c) {
    for (size_t i = a; i < b && i < e; ++i) ls.col[i - s] = c;
  };

  if (role == 5) {  // code content
    fill(s, e, th.textDim.mix(th.text, 0.42f));
    return;
  }
  if (role == 4) {  // fence
    fill(s, e, th.accent.withAlpha(0.85f));
    return;
  }
  if (role == 1) {  // heading
    size_t p = s;
    while (p < e && t[p] == ' ') ++p;
    while (p < e && t[p] == '#') {
      ls.col[p - s] = th.accent;
      ++p;
    }
    for (size_t i = p; i < e; ++i) ls.bold[i - s] = 1;
    return;
  }
  if (role == 2) {  // quote
    size_t p = s;
    while (p < e && t[p] == ' ') ++p;
    if (p < e && t[p] == '>') {
      ls.col[p - s] = th.accent;
      ++p;
    }
    for (size_t i = p; i < e; ++i) {
      ls.col[i - s] = th.textDim;
      ls.italic[i - s] = 1;
    }
    return;
  }
  if (role == 3) {  // list marker
    size_t p = s;
    while (p < e && t[p] == ' ') ++p;
    while (p < e && (t[p] == '-' || t[p] == '*' || t[p] == '+' ||
                     std::isdigit((unsigned char)t[p]) || t[p] == '.' ||
                     t[p] == ')')) {
      ls.col[p - s] = th.accent;
      ++p;
    }
  }

  // Inline constructs.
  size_t p = s;
  while (p < e) {
    char c = t[p];
    if (c == '\\' && p + 1 < e) {
      ls.col[p - s] = th.textFaint;
      p += 2;
      continue;
    }
    if (c == '`') {
      size_t close = t.find('`', p + 1);
      if (close != std::string::npos && close < e) {
        ls.col[p - s] = th.textFaint;
        for (size_t i = p + 1; i < close; ++i) {
          ls.col[i - s] = th.accentText;
          ls.code[i - s] = 1;
        }
        ls.col[close - s] = th.textFaint;
        p = close + 1;
        continue;
      }
    }
    if (c == '*' || c == '_' || c == '~') {
      size_t run = 1;
      while (p + run < e && t[p + run] == c) ++run;
      int need = int(std::min<size_t>(run, 2));
      if (c == '~' && run < 2) {
        ++p;
        continue;
      }
      size_t close;
      if (findRunClose(t, p + run, e, c, need, close)) {
        size_t cRun = 1;
        while (close + cRun < e && t[close + cRun] == c) ++cRun;
        size_t use = std::min<size_t>(size_t(need), cRun);
        for (size_t i = p; i < p + use; ++i) ls.col[i - s] = th.textFaint;
        for (size_t i = close; i < close + use; ++i) ls.col[i - s] = th.textFaint;
        for (size_t i = p + use; i < close; ++i) {
          if (c == '~') ls.strike[i - s] = 1;
          else if (use >= 2) ls.bold[i - s] = 1;
          else ls.italic[i - s] = 1;
        }
        p = close + use;
        continue;
      }
      p += run;
      continue;
    }
    if (c == '[') {
      size_t close = t.find(']', p + 1);
      if (close != std::string::npos && close < e) {
        bool isImage = p > s && t[p - 1] == '!';
        ls.col[p - s] = th.textFaint;
        if (isImage) ls.col[(p - 1) - s] = th.textFaint;
        for (size_t i = p + 1; i < close; ++i) ls.col[i - s] = th.accentText;
        ls.col[close - s] = th.textFaint;
        size_t q = close + 1;
        if (q < e && t[q] == '(') {
          size_t rp = t.find(')', q);
          if (rp != std::string::npos && rp < e) {
            for (size_t i = q; i <= rp; ++i) ls.col[i - s] = th.textFaint;
            p = rp + 1;
            continue;
          }
        }
        p = close + 1;
        continue;
      }
    }
    if (c == '<') {
      size_t close = t.find('>', p + 1);
      if (close != std::string::npos && close < e) {
        std::string inner = t.substr(p + 1, close - p - 1);
        if (inner.find("://") != std::string::npos ||
            inner.find('@') != std::string::npos) {
          for (size_t i = p + 1; i < close; ++i) ls.col[i - s] = th.accentText;
        }
        p = close + 1;
        continue;
      }
    }
    ++p;
  }
}

}  // namespace

void App::paintEditor(Canvas& cv) {
  if (mode_ == 2 || rEditorPane_.w <= 0) return;
  paintEditorText(cv);

  // scrollbar
  float contentH = editorContentHeight();
  float viewH = rEditorView_.h;
  if (contentH > viewH + 1) {
    const float S = gUiScale;
    Rect track = editorScrollTrack();
    cv.fillRound(track, track.w * 0.5f, th_.dark ? Color(255, 255, 255, 10)
                                                 : Color(16, 20, 32, 8));
    float maxScroll = std::max(1.0f, contentH - viewH + 10 * S);
    float thumbH = std::max(26 * S, track.h * (viewH / contentH));
    float travel = track.h - thumbH;
    float t = std::max(0.0f, std::min(1.0f, scrollEditor_ / maxScroll));
    Rect thumb{track.x, track.y + t * travel, track.w, thumbH};
    cv.fillRound(thumb, track.w * 0.5f,
                 th_.textFaint.withAlpha(dragMode_ == 2 ? 0.75f : 0.4f));
  }
}

void App::paintEditorText(Canvas& cv) {
  const float S = gUiScale;
  const std::string& t = buf_.text();
  Rect view = rEditorView_;
  cv.pushClip(view);

  float top = editorTextY_ - scrollEditor_;
  float asc = stSource_.face ? stSource_.face->ascentPx(sourceFontPx_) : 10 * S;
  float desc = stSource_.face ? stSource_.face->descentPx(sourceFontPx_) : 3 * S;
  float baselineOff = (lineH_ - (asc + desc)) * 0.5f + asc;

  int first = std::max(0, int(std::floor((scrollEditor_ - lineH_) / lineH_)));
  int last = std::min(int(vis_.size()) - 1,
                      int(std::ceil((scrollEditor_ + view.h) / lineH_)) + 1);

  // selection highlight
  if (hasSelection()) {
    size_t a = selStart(), b = selEnd();
    for (int i = first; i <= last; ++i) {
      const VisLine& vl = vis_[size_t(i)];
      size_t s0 = std::max(a, vl.start), s1 = std::min(b, vl.end);
      if (s0 > s1) continue;
      if (s0 == s1 && !(a == b)) {
        if (vl.start < a || (vl.end == vl.start && a == vl.start)) continue;
      }
      float x0 = caretX(s0);
      float x1 = s1 > s0 ? caretX(s1) : x0 + charW_ * 0.6f;
      Rect r{x0, top + vl.y + (lineH_ - caretH_) * 0.5f, std::max(2 * S, x1 - x0),
             caretH_};
      cv.fillRound(r, 2 * S, th_.selection);
    }
  }

  // inline code backgrounds
  LineStyle ls;
  for (int i = first; i <= last; ++i) {
    const VisLine& vl = vis_[size_t(i)];
    if (vl.role == 5 || vl.role == 4) continue;
    styleSegment(t, vl.start, vl.end, vl.role, th_, ls);
    float lineTop = top + vl.y;
    for (size_t k = 0; k < ls.code.size();) {
      if (!ls.code[k]) {
        ++k;
        continue;
      }
      size_t a = k;
      while (k < ls.code.size() && ls.code[k]) ++k;
      size_t b = k;
      float x0 = editorTextX_ + stSource_.face->measure(
                                   t.substr(vl.start, a), sourceFontPx_);
      float x1 = editorTextX_ + stSource_.face->measure(
                                   t.substr(vl.start, b), sourceFontPx_);
      cv.fillRound(Rect{x0 - 2.5f * S, lineTop + 3.0f * S, (x1 - x0) + 5.0f * S,
                        lineH_ - 6.0f * S},
                   3.5f * S, th_.codeBg);
      cv.fillRound(Rect{x0 - 2.5f * S, lineTop + 3.0f * S, (x1 - x0) + 5.0f * S,
                        lineH_ - 6.0f * S},
                   3.5f * S, th_.codeBorder.withAlpha(0.5f));
    }
  }

  // text
  for (int i = first; i <= last; ++i) {
    const VisLine& vl = vis_[size_t(i)];
    if (vl.end <= vl.start) continue;
    styleSegment(t, vl.start, vl.end, vl.role, th_, ls);
    float lineTop = top + vl.y;
    float baseline = lineTop + baselineOff;
    size_t k = 0;
    while (k < ls.col.size()) {
      Color c = ls.col[k];
      bool b = ls.bold[k] != 0, it = ls.italic[k] != 0;
      size_t j = k + 1;
      while (j < ls.col.size() && ls.col[j].r == c.r && ls.col[j].g == c.g &&
             ls.col[j].b == c.b && (ls.bold[j] != 0) == b &&
             (ls.italic[j] != 0) == it)
        ++j;
      float x = editorTextX_ + stSource_.face->measure(t.substr(vl.start, k),
                                                       sourceFontPx_);
      TextStyle st = fonts_.mono.resolve(b, it, sourceFontPx_);
      drawText(cv, st, x, baseline, t.substr(vl.start + k, j - k), c);
      if (ls.strike[k]) {
        float x1 = editorTextX_ + stSource_.face->measure(t.substr(vl.start, j),
                                                          sourceFontPx_);
        cv.fillRect(Rect{x, baseline - asc * 0.30f, x1 - x, std::max(1.0f, S)},
                    c.withAlpha(0.75f));
      }
      k = j;
    }
  }

  // caret
  if (caretVisible()) {
    float x = caretX(caret_);
    float y = lineY(caret_) + (lineH_ - caretH_) * 0.5f;
    cv.fillRound(Rect{x - 1.0f * S, y, 2.0f * S, caretH_}, 1.0f * S, th_.accent);
  }
  cv.popClip();
}

// --------------------------------------------------------- default banner ---

void App::paintBanner(Canvas& cv) {
  if (rBanner_.h <= 0) return;
  const float S = gUiScale;
  cv.fillRect(rBanner_, th_.accent.withAlpha(th_.dark ? 0.16f : 0.07f));
  cv.fillRect(Rect{0, rBanner_.bottom() - 1, float(winW_), 1}, th_.border);

  TextStyle st = fonts_.sans.resolve(false, false, 12.4f * S);
  float base = rBanner_.cy() + st.face->capHeightPx(st.size) * 0.5f;

  // dismiss (\xC3\x97) at the far right
  float dSize = 26 * S;
  Rect dismiss{winW_ - 14 * S - dSize, rBanner_.cy() - dSize * 0.5f, dSize, dSize};
  float dh = btnAnim_[size_t(BtnDismissBanner)];
  if (dh > 0.01f) cv.fillRound(dismiss, 7 * S, th_.hover.withAlpha(dh));
  TextStyle xst = fonts_.sans.resolve(false, false, 14 * S);
  drawCentered(cv, xst, dismiss, dismiss.cy() + xst.face->capHeightPx(xst.size) * 0.5f,
               "\xC3\x97", th_.textDim);
  buttonRects_.push_back({BtnDismissBanner, dismiss});
  btnTarget_[size_t(BtnDismissBanner)] = (hover_ == BtnDismissBanner) ? 1.0f : 0.0f;

  TextStyle bst = fonts_.sans.resolve(true, false, 12.0f * S);
  const std::string label = "Set as default";
  float bw = textW(bst, label) + 24 * S;
  Rect act{dismiss.x - 14 * S - bw, rBanner_.cy() - 13 * S, bw, 26 * S};
  float ah = btnAnim_[size_t(BtnDefaultApp)];
  cv.fillRound(act, 7 * S, th_.accent.mix(th_.accentAlt, ah * 0.35f));
  drawCentered(cv, bst, act, act.cy() + bst.face->capHeightPx(bst.size) * 0.5f, label,
               Color(255, 255, 255));
  buttonRects_.push_back({BtnDefaultApp, act});
  btnTarget_[size_t(BtnDefaultApp)] = (hover_ == BtnDefaultApp) ? 1.0f : 0.0f;

  std::string msg = winW_ < 660
                        ? "Not the default Markdown app"
                        : "Markdown Author is not your default app for Markdown files";
  float maxW = act.x - 20 * S - 14 * S;
  while (msg.size() > 8 && textW(st, msg) > maxW)
    msg = msg.substr(0, msg.size() - 4) + "\xE2\x80\xA6";
  drawText(cv, st, 20 * S, base, msg, th_.text);
}

// ------------------------------------------------------------- status bar ---

void App::paintStatusBar(Canvas& cv) {
  const float S = gUiScale;
  cv.fillRect(Rect{0, rStatus_.y, float(winW_), 1}, th_.border);
  float midY = rStatus_.cy();
  TextStyle st = fonts_.sans.resolve(false, false, 11.5f * S);
  float base = midY + st.face->capHeightPx(st.size) * 0.5f;

  const bool notice = !toast_.empty() && plat::seconds() <= toastUntil_;
  std::string left = notice ? toast_
                            : (filePath_.empty()
                                   ? std::string("Untitled \xE2\x80\x94 not saved yet")
                                   : filePath_);
  float maxLeft = winW_ * 0.42f;
  while (left.size() > 8 && textW(st, left) > maxLeft)
    left = left.substr(0, left.size() - 4) + "\xE2\x80\xA6";
  drawText(cv, st, 20 * S, base, left, notice ? th_.accent : th_.textFaint);

  // right cluster
  int words = 0, chars = 0, lines = 0;
  buf_.stats(words, chars, lines);
  int line = buf_.lineOf(caret_) + 1;
  int col = buf_.columnOf(caret_);
  char pos[64];
  std::snprintf(pos, sizeof(pos), "Ln %d, Col %d", line, col);

  struct Item {
    std::string text;
    bool strong;
  };
  std::vector<Item> items;
  items.push_back({withCommas(words) + (words == 1 ? " word" : " words"), true});
  items.push_back({withCommas(chars) + " characters", false});
  items.push_back({pos, true});
  items.push_back({mode_ == 0 ? "Editor" : (mode_ == 1 ? "Split" : "Preview"), false});

  float x = winW_ - 20 * S;
  float sepGap = 12 * S;
  for (int i = int(items.size()) - 1; i >= 0; --i) {
    float w = textW(st, items[size_t(i)].text);
    drawText(cv, st, x - w, base, items[size_t(i)].text,
             items[size_t(i)].strong ? th_.textDim : th_.textFaint);
    x -= w;
    if (i > 0) {
      x -= sepGap;
      cv.fillCircle(x + sepGap * 0.5f, midY, 1.4f * S, th_.textFaint.withAlpha(0.5f));
      x -= sepGap;
    }
  }
}

// ------------------------------------------------------------------ modal ---

void App::paintModal(Canvas& cv) {
  const float S = gUiScale;
  cv.fillRect(Rect{0, 0, float(winW_), float(winH_)},
              Color(8, 10, 16, th_.dark ? 165 : 90));

  TextStyle title = fonts_.sans.resolve(true, false, 15.5f * S);
  TextStyle body = fonts_.sans.resolve(false, false, 13.0f * S);
  float cardW = std::min(470 * S, winW_ - 60 * S);
  float textPad = 24 * S;
  std::vector<std::string> lines = wrapText(body, modalMsg_, cardW - textPad * 2);
  float bodyLH = 20 * S;
  float btnH = 32 * S;
  float cardH = 26 * S + 22 * S + float(lines.size()) * bodyLH + 20 * S + btnH + 22 * S;
  Rect card{std::floor((winW_ - cardW) * 0.5f), std::floor((winH_ - cardH) * 0.45f),
            cardW, cardH};
  cv.shadow(card, 14 * S, 26 * S, th_.shadow);
  cv.fillRound(card, 14 * S, th_.panel);
  cv.strokeRound(card.inset(0.5f * S), 14 * S, 1 * S, th_.border);

  float y = card.y + 26 * S;
  drawText(cv, title, card.x + textPad, y + title.face->capHeightPx(title.size),
           modalTitle_, th_.text);
  y += 22 * S;
  for (const std::string& l : lines) {
    drawText(cv, body, card.x + textPad, y + body.face->capHeightPx(body.size), l,
             th_.textDim);
    y += bodyLH;
  }

  // buttons, right aligned
  float bx = card.right() - textPad;
  float by = card.bottom() - 22 * S - btnH;
  for (int i = int(modalButtons_.size()) - 1; i >= 0; --i) {
    TextStyle st = fonts_.sans.resolve(true, false, 12.6f * S);
    float w = textW(st, modalButtons_[size_t(i)]) + 26 * S;
    Rect r{bx - w, by, w, btnH};
    int id = BtnModalFirst + i;
    float hv = btnAnim_[size_t(id)];
    bool primary = i == 0;
    if (primary) {
      cv.fillRound(r, 8 * S, th_.accent.mix(th_.accentAlt, hv * 0.25f));
      drawCentered(cv, st, r, r.cy() + st.face->capHeightPx(st.size) * 0.5f,
                   modalButtons_[size_t(i)], Color(255, 255, 255));
    } else {
      if (hv > 0.01f) cv.fillRound(r, 8 * S, th_.hover.withAlpha(hv));
      cv.strokeRound(r.inset(0.5f * S), 8 * S, 1 * S, th_.border);
      drawCentered(cv, st, r, r.cy() + st.face->capHeightPx(st.size) * 0.5f,
                   modalButtons_[size_t(i)], th_.text);
    }
    buttonRects_.push_back({id, r});
    btnTarget_[size_t(id)] = (hover_ == id) ? 1.0f : 0.0f;
    bx = r.x - 10 * S;
  }
}

}  // namespace ma

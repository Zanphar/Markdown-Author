// Markdown Author — document (preview) renderer.
// Flows inline content into measured lines and paints block-level typography.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#include "app.h"
#include "image.h"

namespace ma {
namespace {

struct Tok {
  std::string text;
  TextStyle st;
  Color color;
  bool strike = false;
  bool code = false;
  bool underline = false;
  bool image = false;
  int kind = 0;  // 0 word, 1 space, 2 break
  std::string href;
};

struct Renderer;

struct StyleCtx {
  bool bold = false;
  bool italic = false;
  float size = 15.0f;
  Color color;
  bool strike = false;
  bool underline = false;
};

void collectTokens(const Fonts& fonts, const std::vector<Inline>& inl,
                   const StyleCtx& base, const std::string& href,
                   Color linkColor, std::vector<Tok>& out) {
  for (const Inline& i : inl) {
    switch (i.kind) {
      case InlineKind::Text: {
        std::string word;
        auto flush = [&]() {
          if (word.empty()) return;
          Tok t;
          t.text = word;
          t.st = fonts.sans.resolve(base.bold, base.italic, base.size);
          t.color = base.color;
          t.strike = base.strike;
          t.underline = base.underline;
          t.href = href;
          out.push_back(std::move(t));
          word.clear();
        };
        for (char c : i.text) {
          if (c == ' ') {
            flush();
            Tok s;
            s.kind = 1;
            s.st = fonts.sans.resolve(base.bold, base.italic, base.size);
            s.color = base.color;
            out.push_back(std::move(s));
          } else if (c == '\n') {
            flush();
            Tok b;
            b.kind = 2;
            b.st = fonts.sans.resolve(base.bold, base.italic, base.size);
            out.push_back(std::move(b));
          } else if (c != '\r') {
            word.push_back(c);
          }
        }
        flush();
        break;
      }
      case InlineKind::Code: {
        Tok t;
        t.text = i.text;
        t.st = fonts.mono.resolve(false, false, base.size * 0.90f);
        t.color = base.color;
        t.code = true;
        t.href = href;
        out.push_back(std::move(t));
        break;
      }
      case InlineKind::Em: {
        StyleCtx s = base;
        s.italic = true;
        collectTokens(fonts, i.kids, s, href, linkColor, out);
        break;
      }
      case InlineKind::Strong: {
        StyleCtx s = base;
        s.bold = true;
        collectTokens(fonts, i.kids, s, href, linkColor, out);
        break;
      }
      case InlineKind::Strike: {
        StyleCtx s = base;
        s.strike = true;
        collectTokens(fonts, i.kids, s, href, linkColor, out);
        break;
      }
      case InlineKind::Link: {
        StyleCtx s = base;
        s.color = linkColor;
        s.underline = true;
        collectTokens(fonts, i.kids, s, i.href, linkColor, out);
        break;
      }
      case InlineKind::Image: {
        Tok t;
        t.text = "\xE2\x96\xA3 " + i.text;
        t.st = fonts.sans.resolve(false, true, base.size * 0.94f);
        t.color = base.color;
        t.image = true;
        out.push_back(std::move(t));
        break;
      }
      case InlineKind::SoftBreak: {
        Tok s;
        s.kind = 1;
        s.st = fonts.sans.resolve(base.bold, base.italic, base.size);
        out.push_back(std::move(s));
        break;
      }
      case InlineKind::HardBreak: {
        Tok b;
        b.kind = 2;
        b.st = fonts.sans.resolve(base.bold, base.italic, base.size);
        out.push_back(std::move(b));
        break;
      }
    }
  }
}

float tokenWidth(const Tok& t) { return measureText(t.st, t.text); }

// Draws inline content into a box of width w starting at x0/by, allowing wraps.
// Returns the y after the last line.
float flowInline(const PreviewParams& p, const std::vector<Tok>& toks,
                 float x0, float x1, float y0, float lineH) {
  Canvas& cv = *p.cv;
  const float S = p.scale;
  float asc = 0, desc = 0;
  for (const Tok& t : toks) {
    if (t.st.face && t.kind == 0) {
      asc = std::max(asc, t.st.face->ascentPx(t.st.size));
      desc = std::max(desc, t.st.face->descentPx(t.st.size));
    }
  }
  if (asc <= 0) {
    asc = lineH * 0.72f;
    desc = lineH - asc;
  }
  float baselineOff = (lineH - (asc + desc)) * 0.5f + asc;

  float pen = x0;
  float lineTop = y0;
  bool any = false;
  float spaceW = 0;
  for (const Tok& t : toks) {
    if (t.kind == 2) {
      pen = x0;
      lineTop += lineH;
      any = false;
      continue;
    }
    if (t.kind == 1) {
      if (!spaceW) {
        TextStyle st = t.st;
        spaceW = st.face ? st.face->advanceOf(' ', st.size) : st.size * 0.28f;
      }
      if (any) pen += spaceW;
      continue;
    }
    float w = tokenWidth(t);
    if (pen + w > x1 && any) {
      pen = x0;
      lineTop += lineH;
      any = false;
    }
    float baseline = lineTop + baselineOff;
    if (t.code) {
      Rect bg{pen - 3.0f * S, lineTop + (lineH - lineH * 0.62f) * 0.5f, w + 6.0f * S,
              lineH * 0.62f};
      cv.fillRound(bg, 3.5f * S, p.th->codeBg);
      cv.fillRound(bg, 3.5f * S, p.th->codeBorder.withAlpha(0.6f));
    }
    if (t.image) {
      Rect bg{pen - 3.0f * S, lineTop + 2.0f * S, w + 6.0f * S, lineH - 4.0f * S};
      cv.fillRound(bg, 4.0f * S, p.th->codeBg);
      cv.strokeRound(bg, 4.0f * S, 1.0f * S, p.th->border);
    }
    Color col = t.color;
    if (t.underline && !t.href.empty() && t.href == p.hoverLink) col = p.th->accentAlt;
    drawText(cv, t.st, pen, baseline, t.text, col);
    if (t.underline) {
      float uy = baseline + desc * 0.42f;
      cv.fillRect(Rect{pen, uy, w, std::max(1.0f, S)},
                  col.withAlpha(t.href == p.hoverLink ? 0.95f : 0.45f));
    }
    if (t.strike) {
      float sy = baseline - asc * 0.30f;
      cv.fillRect(Rect{pen, sy, w, std::max(1.0f, S)}, col.withAlpha(0.8f));
    }
    if (!t.href.empty() && p.links) {
      LinkHit hit;
      hit.r = Rect{pen, lineTop, w, lineH};
      hit.href = t.href;
      p.links->push_back(std::move(hit));
    }
    pen += w;
    any = true;
  }
  return lineTop + lineH;
}

float drawInlineFlat(const PreviewParams& p, const std::vector<Inline>& inl,
                     float x, float baseline, float lineH, float size, bool bold,
                     Color color) {
  std::vector<Tok> toks;
  StyleCtx ctx;
  ctx.size = size;
  ctx.bold = bold;
  ctx.color = color;
  collectTokens(*p.fonts, inl, ctx, "", p.th->accent, toks);
  if (toks.empty()) return x;
  float pen = x;
  float spaceW = 0;
  for (const Tok& t : toks) {
    if (t.kind != 0) {
      if (spaceW <= 0) {
        TextStyle st = t.st;
        spaceW = st.face ? st.face->advanceOf(' ', st.size) : st.size * 0.28f;
      }
      pen += spaceW;
      continue;
    }
    if (t.code) {
      float w = tokenWidth(t);
      Rect bg{pen - 3.0f * p.scale, baseline - lineH * 0.60f, w + 6.0f * p.scale,
              lineH * 0.86f};
      p.cv->fillRound(bg, 3.0f * p.scale, p.th->codeBg);
    }
    drawText(*p.cv, t.st, pen, baseline, t.text, t.color);
    pen += tokenWidth(t);
  }
  return pen;
}

float measureInlineFlat(const PreviewParams& p, const std::vector<Inline>& inl,
                        float size, bool bold) {
  std::vector<Tok> toks;
  StyleCtx ctx;
  ctx.size = size;
  ctx.bold = bold;
  ctx.color = Color(255, 255, 255);
  collectTokens(*p.fonts, inl, ctx, "", p.th->accent, toks);
  float w = 0;
  float spaceW = -1;
  for (const Tok& t : toks) {
    if (t.kind != 0) {
      if (spaceW < 0) {
        TextStyle st = t.st;
        spaceW = st.face ? st.face->advanceOf(' ', st.size) : st.size * 0.28f;
      }
      w += spaceW;
      continue;
    }
    if (t.code) w += 6.0f * p.scale;
    w += tokenWidth(t);
  }
  return w;
}

int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::string percentDecode(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '%' && i + 2 < in.size()) {
      int hi = hexDigit(in[i + 1]), lo = hexDigit(in[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(char((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    out.push_back(in[i]);
  }
  return out;
}

// Resolves a Markdown image destination against the document directory.
// Returns "" for remote or data URIs, which this viewer does not fetch.
std::string resolveImagePath(const std::string& base, const std::string& href) {
  if (href.empty()) return std::string();
  if (href.rfind("http://", 0) == 0 || href.rfind("https://", 0) == 0 ||
      href.rfind("data:", 0) == 0)
    return std::string();
  std::string path = href;
  if (path.rfind("file://", 0) == 0) path = path.substr(7);
  path = percentDecode(path);
  for (char& c : path)
    if (c == '\\') c = '/';
  bool absolute = false;
  if (path.size() >= 2 && std::isalpha((unsigned char)path[0]) && path[1] == ':')
    absolute = true;
  else if (!path.empty() && path[0] == '/')
    absolute = true;
  if (absolute) return path;
  std::string dir = base;
  for (char& c : dir)
    if (c == '\\') c = '/';
  if (!dir.empty() && dir.back() != '/') dir.push_back('/');
  return dir + path;
}

std::string elide(const TextStyle& st, const std::string& s, float maxW) {
  if (maxW <= 0) return std::string();
  if (measureText(st, s) <= maxW) return s;
  const std::string ell = "\xE2\x80\xA6";
  std::string out;
  size_t i = 0;
  while (i < s.size()) {
    size_t next = i;
    utf8Decode(s, next);
    std::string candidate = out + s.substr(i, next - i);
    if (measureText(st, candidate + ell) > maxW) break;
    out.swap(candidate);
    i = next;
  }
  return out + ell;
}

// Bilinear, anti-aliased blit of a decoded image into a rounded rectangle.
void drawBitmap(Canvas& cv, const Bitmap& bmp, const Rect& dst, float radius) {
  if (bmp.empty() || dst.w <= 0 || dst.h <= 0) return;
  Rect area = dst.intersect(
      Rect{float(cv.cx0), float(cv.cy0), float(cv.cx1 - cv.cx0), float(cv.cy1 - cv.cy0)});
  if (area.empty()) return;
  int x0 = int(std::floor(area.x)), x1 = int(std::ceil(area.right()));
  int y0 = int(std::floor(area.y)), y1 = int(std::ceil(area.bottom()));
  float sx = float(bmp.w) / dst.w, sy = float(bmp.h) / dst.h;
  auto at = [&](int px, int py) -> uint32_t {
    px = std::min(bmp.w - 1, std::max(0, px));
    py = std::min(bmp.h - 1, std::max(0, py));
    return bmp.px[size_t(py) * size_t(bmp.w) + size_t(px)];
  };
  for (int y = y0; y < y1; ++y) {
    for (int x = x0; x < x1; ++x) {
      float cov = 1.0f;
      if (radius > 0.5f) {
        float d = sdRoundRect(x + 0.5f, y + 0.5f, dst, radius);
        cov = clampf(0.5f - d, 0.0f, 1.0f);
        if (cov <= 0.0f) continue;
      }
      float u = (x + 0.5f - dst.x) * sx - 0.5f;
      float v = (y + 0.5f - dst.y) * sy - 0.5f;
      int iu = int(std::floor(u)), iv = int(std::floor(v));
      float fu = u - iu, fv = v - iv;
      uint32_t c00 = at(iu, iv), c10 = at(iu + 1, iv);
      uint32_t c01 = at(iu, iv + 1), c11 = at(iu + 1, iv + 1);
      auto mixChannel = [&](int shift) -> uint8_t {
        float a = float((c00 >> shift) & 0xFF) * (1 - fu) * (1 - fv);
        float b = float((c10 >> shift) & 0xFF) * fu * (1 - fv);
        float c = float((c01 >> shift) & 0xFF) * (1 - fu) * fv;
        float d2 = float((c11 >> shift) & 0xFF) * fu * fv;
        return uint8_t(std::min(255.0f, a + b + c + d2 + 0.5f));
      };
      Color col(mixChannel(16), mixChannel(8), mixChannel(0), mixChannel(24));
      cv.blend(x, y, col, cov);
    }
  }
}

// A paragraph that is nothing but one image renders as a picture, not a chip.
const Inline* soleImage(const std::vector<Inline>& inl) {
  const Inline* found = nullptr;
  for (const Inline& i : inl) {
    if (i.kind == InlineKind::Image) {
      if (found) return nullptr;
      found = &i;
    } else if (i.kind == InlineKind::Text) {
      for (char c : i.text)
        if (!std::isspace((unsigned char)c)) return nullptr;
    } else if (i.kind != InlineKind::SoftBreak && i.kind != InlineKind::HardBreak) {
      return nullptr;
    }
  }
  return found;
}

struct Renderer {
  PreviewParams p;
  float S = 1.0f;
  float x0 = 0, x1 = 0;
  float y = 0;

  const Theme& th() const { return *p.th; }
  const Fonts& fonts() const { return *p.fonts; }

  float bodySize() const { return 15.0f * S; }
  float bodyLH() const { return std::round(bodySize() * 1.72f); }

  void flow(const std::vector<Inline>& inl, float size, Color color, float lineH,
            bool bold = false) {
    std::vector<Tok> toks;
    StyleCtx ctx;
    ctx.size = size;
    ctx.bold = bold;
    ctx.color = color;
    collectTokens(fonts(), inl, ctx, "", th().accent, toks);
    y = flowInline(p, toks, x0, x1, y, lineH);
  }

  void renderBlocks(const std::vector<Block>& blocks, bool first);

  void heading(const Block& b) {
    float size = bodySize();
    switch (b.level) {
      case 1: size = 30.0f * S; break;
      case 2: size = 23.0f * S; break;
      case 3: size = 18.5f * S; break;
      case 4: size = 16.5f * S; break;
      case 5: size = 15.0f * S; break;
      default: size = 13.6f * S; break;
    }
    float lineH = std::round(size * 1.32f);
    flow(b.inlines, size, b.level >= 5 ? th().textDim : th().text, lineH, true);
    if (b.level == 6) {
      y += 2 * S;
    }
  }

  void codeBlock(const Block& b) {
    float fs = 12.7f * S;
    TextStyle st = fonts().mono.resolve(false, false, fs);
    float lh = std::round(20.0f * S);
    float padX = 17.0f * S, padY = 15.0f * S;
    float avail = (x1 - x0) - padX * 2;
    std::vector<std::string> rows;
    std::string cur;
    for (char c : b.literal) {
      if (c == '\n') {
        rows.push_back(cur);
        cur.clear();
      } else if (c != '\r') {
        cur.push_back(c);
      }
    }
    if (!cur.empty()) rows.push_back(cur);
    if (rows.empty()) rows.push_back("");
    // wrap long rows by character
    std::vector<std::string> wrapped;
    for (const std::string& r : rows) {
      std::string rest = r.empty() ? std::string(" ") : r;
      while (true) {
        size_t take = rest.size();
        while (take > 0 && measureText(st, rest.substr(0, take)) > avail) --take;
        if (take == 0) take = 1;
        wrapped.push_back(rest.substr(0, take));
        if (take >= rest.size()) break;
        rest = rest.substr(take);
      }
    }
    float h = float(wrapped.size()) * lh + padY * 2;
    Rect box{x0, y, x1 - x0, h};
    p.cv->fillRound(box, 9.0f * S, th().codeBg);
    p.cv->strokeRound(box.inset(0.5f * S), 9.0f * S, 1.0f * S, th().codeBorder);
    if (!b.lang.empty()) {
      TextStyle lb = fonts().sans.resolve(true, false, 9.6f * S);
      lb.letterSpacing = 1.1f * S;
      std::string up;
      for (char c : b.lang) up.push_back(char(std::toupper((unsigned char)c)));
      p.cv->pushClip(box);
      drawText(*p.cv, lb, box.right() - 14 * S - measureText(lb, up),
               box.y + 18 * S, up, th().textFaint);
      p.cv->popClip();
    }
    float ty = y + padY;
    float baseline = ty + st.face->ascentPx(fs) + 1 * S;
    for (const std::string& row : wrapped) {
      drawText(*p.cv, st, x0 + padX, baseline, row,
               th().textDim.mix(th().text, 0.55f));
      baseline += lh;
    }
    y += h + 18 * S;
  }

  void quote(const Block& b) {
    float startY = y;
    float savedX0 = x0;
    x0 += 18 * S;
    renderBlocks(b.children, true);
    x0 = savedX0;
    float h = y - startY - 6 * S;
    if (h < 4 * S) h = 4 * S;
    p.cv->fillRound(Rect{x0 + 2 * S, startY + 2 * S, 3.0f * S, h}, 1.5f * S,
                    th().textDim.withAlpha(0.45f));
    y += 14 * S;
  }

  void list(const Block& b) {
    int idx = 0;
    for (const Block& item : b.children) {
      float markX = x0;
      float contentX = x0 + 26 * S;
      std::string label;
      bool ordered = b.ordered;
      if (ordered) label = std::to_string(b.listStart + idx) + ".";
      TextStyle numStyle = fonts().sans.resolve(ordered, false, bodySize() * 0.94f);
      float rowTop = y;
      if (item.taskState >= 0) {
        float boxSz = 15.0f * S;
        Rect cb{x0 + 2 * S, y + (bodyLH() - boxSz) * 0.5f - 1 * S, boxSz, boxSz};
        if (item.taskState == 1) {
          p.cv->fillRound(cb, 4.0f * S, th().accent);
          float cx = cb.cx(), cy = cb.cy();
          p.cv->line(cx - 3.6f * S, cy + 0.2f * S, cx - 1.0f * S, cy + 3.0f * S,
                     1.7f * S, Color(255, 255, 255));
          p.cv->line(cx - 1.0f * S, cy + 3.0f * S, cx + 4.0f * S, cy - 3.2f * S,
                     1.7f * S, Color(255, 255, 255));
        } else {
          p.cv->strokeRound(cb, 4.0f * S, 1.4f * S, th().textDim.withAlpha(0.8f));
        }
      } else if (!ordered) {
        p.cv->fillCircle(x0 + 8.0f * S, y + bodyLH() * 0.5f - 1 * S, 2.6f * S,
                         th().textDim.withAlpha(0.85f));
      } else {
        float w = measureText(numStyle, label);
        TextStyle body = fonts().sans.resolve(false, false, bodySize());
        float asc = body.face->ascentPx(body.size);
        float desc = body.face->descentPx(body.size);
        drawText(*p.cv, numStyle, contentX - 8 * S - w,
                 y + (bodyLH() - (asc + desc)) * 0.5f + asc, label, th().textDim);
      }
      (void)markX;
      float savedX0 = x0;
      x0 = contentX;
      bool firstChild = true;
      for (const Block& child : item.children) {
        if (firstChild) {
          // keep the first line aligned with the marker
          renderBlocks({child}, true);
          firstChild = false;
        } else {
          y += b.tight ? 3 * S : 8 * S;
          renderBlocks({child}, false);
        }
        if (item.taskState == 1 && child.kind == BlockKind::Paragraph)
          (void)0;
      }
      if (item.children.empty()) y += bodyLH();
      x0 = savedX0;
      y -= 6 * S;  // item spacing
      idx++;
      (void)rowTop;
    }
    y += (b.tight ? 8 * S : 14 * S);
  }

  void table(const Block& b) {
    if (b.rows.empty()) return;
    size_t cols = b.rows[0].size();
    if (cols == 0) return;
    float padX = 13 * S, padY = 9 * S;
    float fs = 13.4f * S;
    std::vector<float> want(cols, 0);
    for (size_t r = 0; r < b.rows.size(); ++r) {
      for (size_t c = 0; c < cols && c < b.rows[r].size(); ++c) {
        float w = measureInlineFlat(p, b.rows[r][c].inlines, fs, r == 0) +
                  padX * 2;
        want[c] = std::max(want[c], w);
      }
    }
    float avail = x1 - x0;
    float total = 0;
    for (float w : want) total += w;
    float minW = 62 * S;
    std::vector<float> width(cols, 0);
    if (total > avail && total > 0) {
      float k = avail / total;
      float used = 0;
      for (size_t c = 0; c < cols; ++c) {
        width[c] = std::max(minW, want[c] * k);
        used += width[c];
      }
      if (used > avail) {
        float k2 = avail / used;
        for (size_t c = 0; c < cols; ++c) width[c] *= k2;
      }
    } else if (total > 0) {
      float extra = (avail - total) / float(cols);
      for (size_t c = 0; c < cols; ++c) width[c] = want[c] + std::max(0.0f, extra);
    }
    float rowH = std::round(fs * 1.55f) + padY * 2;
    float top = y;
    float totalH = rowH * float(b.rows.size());
    Rect box{x0, top, avail, totalH};
    p.cv->fillRound(box, 8.0f * S, th().codeBg.withAlpha(th().dark ? 0.55f : 0.7f));
    p.cv->strokeRound(box.inset(0.5f * S), 8.0f * S, 1.0f * S, th().border);

    float ry = top;
    for (size_t r = 0; r < b.rows.size(); ++r) {
      if (r == 0) {
        p.cv->fillRound(Rect{x0, top, avail, rowH}, 8.0f * S,
                        th().dark ? Color(255, 255, 255, 13) : Color(16, 20, 32, 6));
      }
      float cx = x0;
      for (size_t c = 0; c < cols; ++c) {
        float cw = c < width.size() ? width[c] : 0;
        const TableCell* cell = c < b.rows[r].size() ? &b.rows[r][c] : nullptr;
        if (cell) {
          p.cv->pushClip(Rect{cx, ry, cw, rowH});
          float tw = measureInlineFlat(p, cell->inlines, fs, r == 0);
          float tx = cx + padX;
          if (cell->align == 1) tx = cx + (cw - tw) * 0.5f;
          else if (cell->align == 2) tx = cx + cw - padX - tw;
          float baseline = ry + rowH * 0.5f +
                           (fonts().sans.resolve(r == 0, false, fs)
                                .face->capHeightPx(fs)) *
                               0.5f;
          drawInlineFlat(p, cell->inlines, tx, baseline, rowH, fs, r == 0,
                         r == 0 ? th().text : th().textDim.mix(th().text, 0.5f));
          p.cv->popClip();
        }
        cx += cw;
      }
      if (r > 0) {
        p.cv->fillRect(Rect{x0 + 1, ry, avail - 2, 1}, th().border);
      }
      ry += rowH;
    }
    y = top + totalH + 18 * S;
  }

  void rule() {
    y += 12 * S;
    p.cv->fillRect(Rect{x0, y, x1 - x0, std::max(1.0f, S)},
                   th().textFaint.withAlpha(0.30f));
    y += 20 * S;
  }

  void htmlBlock(const Block& b) {
    TextStyle st = fonts().mono.resolve(false, false, 12.2f * S);
    float lh = 18 * S;
    std::string line;
    float baseline = y + st.face->ascentPx(st.size);
    for (char c : b.literal) {
      if (c == '\n') {
        drawText(*p.cv, st, x0, baseline, line, th().textFaint);
        baseline += lh;
        line.clear();
      } else {
        line.push_back(c);
      }
    }
    if (!line.empty()) {
      drawText(*p.cv, st, x0, baseline, line, th().textFaint);
      baseline += lh;
    }
    y = baseline + 6 * S;
  }

  void imageBlock(const Inline& im) {
    std::string path = resolveImagePath(p.baseDir, im.href);
    const Bitmap* bmp = (p.image && !path.empty()) ? p.image(path) : nullptr;
    float avail = x1 - x0;
    if (!bmp || bmp->empty()) {
      imagePlaceholder(im, path, avail);
      return;
    }
    float dw = float(bmp->w), dh = float(bmp->h);
    float k = std::min(1.0f, std::min(avail / dw, (520.0f * S) / dh));
    float w = std::max(16.0f, dw * k), h = std::max(16.0f, dh * k);
    Rect dst{x0, y, w, h};
    float rad = 8.0f * S;
    p.cv->shadow(dst, rad, 16.0f * S, th().shadow);
    drawBitmap(*p.cv, *bmp, dst, rad);
    p.cv->strokeRound(dst.inset(0.5f * S), rad, 1.0f * S, th().border);
    y += h + 18.0f * S;
  }

  void imagePlaceholder(const Inline& im, const std::string& path, float avail) {
    float h = 104.0f * S;
    Rect box{x0, y, avail, h};
    p.cv->fillRound(box, 10.0f * S, th().codeBg);
    p.cv->strokeRound(box.inset(0.5f * S), 10.0f * S, 1.0f * S,
                      th().border.withAlpha(0.9f));
    Rect frame{box.x + 20 * S, box.y + h * 0.5f - 13 * S, 34 * S, 26 * S};
    p.cv->strokeRound(frame, 5.0f * S, 1.4f * S, th().textFaint);
    p.cv->fillCircle(frame.x + 9 * S, frame.y + 8 * S, 2.6f * S, th().textFaint);
    p.cv->line(frame.x + 4 * S, frame.bottom() - 5 * S, frame.x + 14 * S,
               frame.y + 11 * S, 1.4f * S, th().textFaint);
    p.cv->line(frame.x + 14 * S, frame.y + 11 * S, frame.right() - 4 * S,
               frame.bottom() - 5 * S, 1.4f * S, th().textFaint);

    TextStyle title = fonts().sans.resolve(true, false, 13.0f * S);
    TextStyle small = fonts().sans.resolve(false, false, 11.4f * S);
    std::string alt = im.text.empty() ? std::string("Image") : im.text;
    const std::string& why = lastImageError();
    std::string detail = why.empty() ? path : why;
    if (detail.empty()) detail = im.href;
    float tx = frame.right() + 16 * S;
    float maxW = box.right() - 18 * S - tx;
    p.cv->pushClip(Rect{tx, box.y, maxW, h});
    drawText(*p.cv, title, tx, box.y + h * 0.5f - 2 * S, elide(title, alt, maxW),
             th().text);
    drawText(*p.cv, small, tx, box.y + h * 0.5f + 16 * S,
             elide(small, detail, maxW), th().textFaint);
    p.cv->popClip();
    y += h + 18.0f * S;
  }
};

void Renderer::renderBlocks(const std::vector<Block>& blocks, bool first) {
  bool isFirst = first;
  for (const Block& b : blocks) {
    switch (b.kind) {
      case BlockKind::Paragraph: {
        const Inline* only = soleImage(b.inlines);
        if (only) {
          imageBlock(*only);
          break;
        }
        flow(b.inlines, bodySize(), th().text, bodyLH());
        y += 13 * S;
        break;
      }
      case BlockKind::Heading: {
        if (!isFirst) {
          float extra = 0;
          switch (b.level) {
            case 1: extra = 22 * S; break;
            case 2: extra = 18 * S; break;
            case 3: extra = 16 * S; break;
            default: extra = 12 * S; break;
          }
          y += extra;
        }
        heading(b);
        y += (b.level <= 2 ? 10.0f : 6.0f) * S;
        break;
      }
      case BlockKind::Code:
        codeBlock(b);
        break;
      case BlockKind::Quote:
        quote(b);
        break;
      case BlockKind::List:
        list(b);
        break;
      case BlockKind::Table:
        table(b);
        break;
      case BlockKind::Rule:
        rule();
        break;
      case BlockKind::HtmlBlock:
        htmlBlock(b);
        break;
    }
    isFirst = false;
  }
}

}  // namespace

float renderMarkdown(const PreviewParams& p) {
  Renderer r;
  r.p = p;
  r.S = p.scale;
  r.x0 = p.x;
  r.x1 = p.x1;
  r.y = p.y;
  if (p.doc) r.renderBlocks(p.doc->blocks, true);
  return r.y;
}

// ---------------------------------------------------------------- in-app ----

void App::paintPreview(Canvas& cv) {
  if (mode_ == 0 || rPreviewView_.w <= 0) return;
  const float S = gUiScale;
  if (docStale_) reparse();

  Rect view = rPreviewView_;
  cv.pushClip(Rect{view.x - 12 * S, view.y, view.w + 24 * S, view.h});

  PreviewParams p;
  p.cv = &cv;
  p.fonts = &fonts_;
  p.th = &th_;
  p.doc = &doc_;
  p.x = view.x;
  p.x1 = view.right() - 2 * S;
  p.y = view.y + 20 * S - scrollPreview_;
  p.top = view.y;
  p.bottom = view.bottom();
  p.scale = S;
  p.links = &linkHits_;
  p.hoverLink = hoverLink_;
  p.baseDir = documentDir();
  p.image = [this](const std::string& path) { return imageFor(path); };

  float endY = renderMarkdown(p);
  previewContentH_ = endY - view.y + scrollPreview_ + 26 * S;
  cv.popClip();

  float maxScroll = std::max(0.0f, previewContentH_ - view.h + 24 * S);
  if (scrollPreview_ > maxScroll) {
    scrollPreview_ = maxScroll;
    dirty_ = true;
  }

  if (previewContentH_ > view.h + 1) {
    Rect track = previewScrollTrack();
    cv.fillRound(track, track.w * 0.5f,
                 th_.dark ? Color(255, 255, 255, 10) : Color(16, 20, 32, 8));
    float thumbH = std::max(26 * S, track.h * (view.h / previewContentH_));
    float travel = track.h - thumbH;
    float t = maxScroll > 0 ? std::max(0.0f, std::min(1.0f, scrollPreview_ / maxScroll))
                            : 0.0f;
    Rect thumb{track.x, track.y + t * travel, track.w, thumbH};
    cv.fillRound(thumb, track.w * 0.5f,
                 th_.textFaint.withAlpha(dragMode_ == 4 ? 0.75f : 0.4f));
  }
}

}  // namespace ma

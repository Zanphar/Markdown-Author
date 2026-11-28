// Markdown Author — core graphics primitives.
// A small, dependency-free software rasterizer: 32-bit framebuffer, anti-aliased
// rounded rectangles, signed-distance based icons, alpha blitting.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace ma {

// ---------------------------------------------------------------- geometry ---

struct Point {
  float x = 0, y = 0;
};

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;

  float right() const { return x + w; }
  float bottom() const { return y + h; }
  float cx() const { return x + w * 0.5f; }
  float cy() const { return y + h * 0.5f; }

  bool contains(float px, float py) const {
    return px >= x && px < x + w && py >= y && py < y + h;
  }
  Rect inset(float d) const { return Rect{x + d, y + d, w - 2 * d, h - 2 * d}; }
  Rect inset(float dx, float dy) const {
    return Rect{x + dx, y + dy, w - 2 * dx, h - 2 * dy};
  }
  Rect offset(float dx, float dy) const { return Rect{x + dx, y + dy, w, h}; }
  Rect intersect(const Rect& o) const {
    float x0 = std::max(x, o.x), y0 = std::max(y, o.y);
    float x1 = std::min(right(), o.right()), y1 = std::min(bottom(), o.bottom());
    return Rect{x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
  }
  bool empty() const { return w <= 0 || h <= 0; }
};

inline Rect rectFromTo(float x0, float y0, float x1, float y1) {
  return Rect{std::min(x0, x1), std::min(y0, y1), std::fabs(x1 - x0),
              std::fabs(y1 - y0)};
}

// ------------------------------------------------------------------ color ----

struct Color {
  uint8_t r = 0, g = 0, b = 0, a = 255;

  constexpr Color() = default;
  constexpr Color(uint8_t rr, uint8_t gg, uint8_t bb, uint8_t aa = 255)
      : r(rr), g(gg), b(bb), a(aa) {}

  static Color hex(uint32_t v, uint8_t alpha = 255) {
    return Color(uint8_t((v >> 16) & 0xFF), uint8_t((v >> 8) & 0xFF),
                 uint8_t(v & 0xFF), alpha);
  }
  Color withAlpha(float alpha) const {
    float a2 = (a / 255.0f) * alpha;
    if (a2 < 0) a2 = 0;
    if (a2 > 1) a2 = 1;
    return Color(r, g, b, uint8_t(a2 * 255.0f + 0.5f));
  }
  Color mix(const Color& o, float t) const {
    auto lerp = [t](int x, int y) {
      return int(std::lround(x + (y - x) * t));
    };
    return Color(uint8_t(lerp(r, o.r)), uint8_t(lerp(g, o.g)),
                 uint8_t(lerp(b, o.b)), uint8_t(lerp(a, o.a)));
  }
  uint32_t argb() const {
    return (uint32_t(a) << 24) | (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
  }
};

// -------------------------------------------------------------- framebuffer --

struct Framebuffer {
  int w = 0, h = 0;
  std::vector<uint32_t> px;  // 0xAARRGGBB, premultiplied? no: straight alpha

  void resize(int nw, int nh) {
    if (nw == w && nh == h && !px.empty()) return;
    w = nw;
    h = nh;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    px.assign(size_t(w) * size_t(h), 0xFF000000u);
  }
  void clear(Color c) {
    uint32_t v = c.argb();
    std::fill(px.begin(), px.end(), v);
  }
};

// ----------------------------------------------------------------- canvas ----

inline float sdRoundRect(float px, float py, const Rect& r, float rad) {
  float hw = r.w * 0.5f, hh = r.h * 0.5f;
  if (rad > hw) rad = hw;
  if (rad > hh) rad = hh;
  if (rad < 0) rad = 0;
  float dx = std::fabs(px - (r.x + hw)) - (hw - rad);
  float dy = std::fabs(py - (r.y + hh)) - (hh - rad);
  float ax = std::max(dx, 0.0f), ay = std::max(dy, 0.0f);
  return std::sqrt(ax * ax + ay * ay) + std::min(std::max(dx, dy), 0.0f) - rad;
}

struct Canvas {
  struct ClipSave {
    int a, b, c, d;
  };

  uint32_t* px = nullptr;
  int w = 1, h = 1;
  int cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;  // clip rect [cx0,cx1) x [cy0,cy1)
  std::vector<ClipSave> clipStack_;

  void attach(Framebuffer& fb) {
    px = fb.px.data();
    w = fb.w;
    h = fb.h;
    resetClip();
  }
  void resetClip() {
    clipStack_.clear();
    cx0 = 0;
    cy0 = 0;
    cx1 = w;
    cy1 = h;
  }
  void setClip(const Rect& r) {
    cx0 = std::max(0, int(std::floor(r.x)));
    cy0 = std::max(0, int(std::floor(r.y)));
    cx1 = std::min(w, int(std::ceil(r.right())));
    cy1 = std::min(h, int(std::ceil(r.bottom())));
  }
  void pushClip(const Rect& r) {
    clipStack_.push_back(ClipSave{cx0, cy0, cx1, cy1});
    cx0 = std::max(cx0, int(std::floor(r.x)));
    cy0 = std::max(cy0, int(std::floor(r.y)));
    cx1 = std::min(cx1, int(std::ceil(r.right())));
    cy1 = std::min(cy1, int(std::ceil(r.bottom())));
  }
  void popClip() {
    if (!clipStack_.empty()) {
      ClipSave s = clipStack_.back();
      clipStack_.pop_back();
      cx0 = s.a;
      cy0 = s.b;
      cx1 = s.c;
      cy1 = s.d;
    }
  }

  inline void blend(int x, int y, const Color& c, float a) {
    if (a <= 0.0f) return;
    uint8_t ca = uint8_t(std::min(255.0f, c.a * a + 0.5f));
    if (ca == 0) return;
    uint32_t* p = &px[size_t(y) * size_t(w) + size_t(x)];
    uint32_t dst = *p;
    float sa = ca / 255.0f;
    float ia = 1.0f - sa;
    uint32_t dr = (dst >> 16) & 0xFF, dg = (dst >> 8) & 0xFF, db = dst & 0xFF;
    uint32_t r = uint32_t(c.r * sa + dr * ia + 0.5f);
    uint32_t g = uint32_t(c.g * sa + dg * ia + 0.5f);
    uint32_t b = uint32_t(c.b * sa + db * ia + 0.5f);
    *p = 0xFF000000u | (r << 16) | (g << 8) | b;
  }

  // Pixel point-in-clip helper.
  inline bool inClip(int x, int y) const {
    return x >= cx0 && x < cx1 && y >= cy0 && y < cy1;
  }

  void clear(const Color& c) {
    const Color k = c;
    fillRect(Rect{float(cx0), float(cy0), float(cx1 - cx0), float(cy1 - cy0)}, k);
  }

  void fillRect(const Rect& r0, const Color& c) {
    Rect r = r0.intersect(Rect{float(cx0), float(cy0), float(cx1 - cx0),
                               float(cy1 - cy0)});
    if (r.empty()) return;
    int x0 = int(std::floor(r.x)), x1 = int(std::ceil(r.right()));
    int y0 = int(std::floor(r.y)), y1 = int(std::ceil(r.bottom()));
    x0 = std::max(x0, cx0);
    x1 = std::min(x1, cx1);
    y0 = std::max(y0, cy0);
    y1 = std::min(y1, cy1);
    if (x0 >= x1 || y0 >= y1) return;
    if (c.a >= 250) {
      uint32_t v = c.argb();
      for (int y = y0; y < y1; ++y) {
        uint32_t* row = px + size_t(y) * size_t(w);
        std::fill(row + x0, row + x1, v);
      }
      return;
    }
    float a = c.a / 255.0f;
    for (int y = y0; y < y1; ++y)
      for (int x = x0; x < x1; ++x) blend(x, y, c, a);
  }

  // Vertical gradient fill (c0 at top, c1 at bottom).
  void fillRectVGradient(const Rect& r0, const Color& c0, const Color& c1) {
    Rect r = r0.intersect(Rect{float(cx0), float(cy0), float(cx1 - cx0),
                               float(cy1 - cy0)});
    if (r.empty()) return;
    int x0 = std::max(int(std::floor(r.x)), cx0);
    int x1 = std::min(int(std::ceil(r.right())), cx1);
    int y0 = std::max(int(std::floor(r.y)), cy0);
    int y1 = std::min(int(std::ceil(r.bottom())), cy1);
    for (int y = y0; y < y1; ++y) {
      float t = r.h > 1 ? (y - r.y) / (r.h - 1) : 0.0f;
      t = std::min(1.0f, std::max(0.0f, t));
      Color c = c0.mix(c1, t);
      for (int x = x0; x < x1; ++x) blend(x, y, c, 1.0f);
    }
  }

  // Generic signed-distance field fill: coverage from smoothstep of distance.
  template <class Fn>
  void fillSDF(const Rect& bounds, const Color& c, Fn distFn,
               float softness = 1.0f) {
    Rect b = bounds.intersect(Rect{float(cx0), float(cy0), float(cx1 - cx0),
                                   float(cy1 - cy0)});
    if (b.empty()) return;
    int x0 = std::max(int(std::floor(b.x)) - 1, cx0);
    int x1 = std::min(int(std::ceil(b.right())) + 1, cx1);
    int y0 = std::max(int(std::floor(b.y)) - 1, cy0);
    int y1 = std::min(int(std::ceil(b.bottom())) + 1, cy1);
    float base = c.a / 255.0f;
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) {
        float d = distFn(x + 0.5f, y + 0.5f);
        float cov = 0.5f - d / softness;
        if (cov <= 0.0f) continue;
        if (cov > 1.0f) cov = 1.0f;
        blend(x, y, c, base * cov);
      }
    }
  }

  void fillRound(const Rect& r, float rad, const Color& c) {
    if (r.empty()) return;
    if (rad <= 0.01f) {
      fillRect(r, c);
      return;
    }
    fillSDF(r, c, [&](float x, float y) { return sdRoundRect(x, y, r, rad); });
  }

  void strokeRound(const Rect& r, float rad, float thickness, const Color& c) {
    if (r.empty() || thickness <= 0) return;
    float t = thickness;
    fillSDF(r.inset(-t), c, [&](float x, float y) {
      return std::fabs(sdRoundRect(x, y, r.inset(t * 0.5f), rad)) - t * 0.5f;
    });
  }

  // Soft drop shadow drawn only in the ring around the rect.
  void shadow(const Rect& r, float rad, float spread, const Color& c) {
    if (spread <= 0.5f) return;
    Rect b = r.inset(-spread - 1).intersect(
        Rect{float(cx0), float(cy0), float(cx1 - cx0), float(cy1 - cy0)});
    if (b.empty()) return;
    int x0 = std::max(int(std::floor(b.x)), cx0);
    int x1 = std::min(int(std::ceil(b.right())), cx1);
    int y0 = std::max(int(std::floor(b.y)), cy0);
    int y1 = std::min(int(std::ceil(b.bottom())), cy1);
    float base = c.a / 255.0f;
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) {
        float d = sdRoundRect(x + 0.5f, y + 0.5f, r, rad);
        if (d <= 0.0f) continue;
        float t = 1.0f - d / spread;
        if (t <= 0.0f) continue;
        blend(x, y, c, base * t * t);
      }
    }
  }

  void fillCircle(float cx, float cy, float radius, const Color& c) {
    Rect b{cx - radius - 1, cy - radius - 1, radius * 2 + 2, radius * 2 + 2};
    fillSDF(b, c, [&](float x, float y) {
      float dx = x - cx, dy = y - cy;
      return std::sqrt(dx * dx + dy * dy) - radius;
    });
  }

  void strokeCircle(float cx, float cy, float radius, float thickness,
                    const Color& c) {
    Rect b{cx - radius - thickness, cy - radius - thickness,
           radius * 2 + thickness * 2, radius * 2 + thickness * 2};
    fillSDF(b, c, [&](float x, float y) {
      float dx = x - cx, dy = y - cy;
      return std::fabs(std::sqrt(dx * dx + dy * dy) - radius) - thickness * 0.5f;
    });
  }

  // Anti-aliased segment of given thickness, optional round caps.
  void line(float x0, float y0, float x1, float y1, float thickness,
            const Color& c, bool roundCaps = true) {
    float hw = thickness * 0.5f;
    Rect b = rectFromTo(x0, y0, x1, y1).inset(-hw - 1);
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    if (len2 < 1e-6f) {
      fillCircle(x0, y0, hw, c);
      return;
    }
    fillSDF(b, c, [&](float px, float py) {
      float t = ((px - x0) * dx + (py - y0) * dy) / len2;
      if (roundCaps) t = std::min(1.0f, std::max(0.0f, t));
      else t = std::min(1.0f - hw / std::sqrt(len2),
                        std::max(hw / std::sqrt(len2), t));
      float qx = x0 + t * dx, qy = y0 + t * dy;
      float ddx = px - qx, ddy = py - qy;
      return std::sqrt(ddx * ddx + ddy * ddy) - hw;
    });
  }

  // Blit an 8-bit coverage mask with a solid colour.
  void blitMask(int dx, int dy, int mw, int mh, const uint8_t* mask, int stride,
                const Color& c) {
    if (!mask) return;
    int x0 = std::max(dx, cx0), x1 = std::min(dx + mw, cx1);
    int y0 = std::max(dy, cy0), y1 = std::min(dy + mh, cy1);
    float base = c.a / 255.0f;
    for (int y = y0; y < y1; ++y) {
      const uint8_t* mrow = mask + size_t(y - dy) * size_t(stride);
      for (int x = x0; x < x1; ++x) {
        uint8_t m = mrow[x - dx];
        if (m) blend(x, y, c, base * (m / 255.0f));
      }
    }
  }
};

// -------------------------------------------------------------------- utf8 ---

inline char32_t utf8Decode(const char* s, size_t n, size_t& i) {
  unsigned char c = (unsigned char)s[i];
  if (c < 0x80) {
    ++i;
    return c;
  }
  int extra = 0;
  char32_t cp = 0;
  if ((c & 0xE0) == 0xC0) {
    extra = 1;
    cp = c & 0x1F;
  } else if ((c & 0xF0) == 0xE0) {
    extra = 2;
    cp = c & 0x0F;
  } else if ((c & 0xF8) == 0xF0) {
    extra = 3;
    cp = c & 0x07;
  } else {
    ++i;
    return 0xFFFD;
  }
  for (int k = 1; k <= extra; ++k) {
    if (i + k >= n) {
      i = n;
      return 0xFFFD;
    }
    unsigned char cc = (unsigned char)s[i + k];
    if ((cc & 0xC0) != 0x80) {
      ++i;
      return 0xFFFD;
    }
    cp = (cp << 6) | (cc & 0x3F);
  }
  i += extra + 1;
  return cp;
}

inline char32_t utf8Decode(const std::string& s, size_t& i) {
  return utf8Decode(s.c_str(), s.size(), i);
}

inline void utf8Encode(char32_t cp, std::string& out) {
  if (cp < 0x80) {
    out.push_back(char(cp));
  } else if (cp < 0x800) {
    out.push_back(char(0xC0 | (cp >> 6)));
    out.push_back(char(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(char(0xE0 | (cp >> 12)));
    out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(char(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(char(0xF0 | (cp >> 18)));
    out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(char(0x80 | (cp & 0x3F)));
  }
}

// Byte offset of the previous codepoint start (inclusive boundaries safe).
inline size_t utf8Prev(const std::string& s, size_t i) {
  if (i == 0) return 0;
  size_t j = i - 1;
  while (j > 0 && ((unsigned char)s[j] & 0xC0) == 0x80) --j;
  return j;
}

// Byte offset of the next codepoint start, clamped to size.
inline size_t utf8Next(const std::string& s, size_t i) {
  if (i >= s.size()) return s.size();
  size_t j = i + 1;
  while (j < s.size() && ((unsigned char)s[j] & 0xC0) == 0x80) ++j;
  return j;
}

inline size_t utf8Length(const std::string& s) {
  size_t n = 0, i = 0;
  while (i < s.size()) {
    utf8Decode(s, i);
    ++n;
  }
  return n;
}

// Replace invalid sequences with U+FFFD so the renderer never sees garbage.
inline std::string utf8Sanitize(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  size_t i = 0;
  while (i < in.size()) {
    char32_t cp = utf8Decode(in, i);
    utf8Encode(cp, out);
  }
  return out;
}

inline std::string utf8FromCodepoint(char32_t cp) {
  std::string s;
  utf8Encode(cp, s);
  return s;
}

// ---------------------------------------------------------------- easing -----

inline float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstepf(float t) {
  t = clampf(t, 0, 1);
  return t * t * (3 - 2 * t);
}

}  // namespace ma

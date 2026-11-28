#include "font.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ma {
namespace {

inline uint16_t rd16(const uint8_t* p) {
  return uint16_t((uint16_t(p[0]) << 8) | p[1]);
}
inline uint32_t rd32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8) | p[3];
}

struct Reader {
  const uint8_t* d = nullptr;
  size_t n = 0;
  uint8_t u8(size_t o) const { return o < n ? d[o] : 0; }
  uint16_t u16(size_t o) const { return o + 1 < n ? rd16(d + o) : 0; }
  int16_t i16(size_t o) const { return int16_t(u16(o)); }
  uint32_t u32(size_t o) const { return o + 3 < n ? rd32(d + o) : 0; }
};

#if !defined(_WIN32)
// Asks fontconfig which file backs a pattern; empty when it is unavailable.
std::string fontconfigFile(const char* pattern) {
  std::string cmd = "fc-match -f '%{file}\\n' '";
  cmd += pattern;
  cmd += "' 2>/dev/null";
  FILE* p = popen(cmd.c_str(), "r");
  if (!p) return std::string();
  char buf[4096] = {0};
  const char* got = std::fgets(buf, sizeof(buf), p);
  pclose(p);
  if (!got) return std::string();
  std::string out(buf);
  const size_t nl = out.find_first_of("\r\n");
  if (nl != std::string::npos) out.resize(nl);
  return out;
}
#endif

bool readWholeFile(const std::string& path, std::vector<uint8_t>& out) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::fseek(f, 0, SEEK_END);
  long sz = std::ftell(f);
  if (sz <= 0) {
    std::fclose(f);
    return false;
  }
  std::fseek(f, 0, SEEK_SET);
  out.resize(size_t(sz));
  size_t got = std::fread(out.data(), 1, size_t(sz), f);
  std::fclose(f);
  return got == size_t(sz);
}

std::string utf8FromUtf16BE(const uint8_t* p, size_t bytes) {
  std::string out;
  for (size_t i = 0; i + 1 < bytes; i += 2) {
    char32_t cp = char32_t((p[i] << 8) | p[i + 1]);
    if (cp == 0) break;
    utf8Encode(cp, out);
  }
  return out;
}

std::string lowerAscii(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return s;
}

void flattenQuad(std::vector<Point>& out, Point p0, Point c, Point p1,
                 float tol, int depth = 0) {
  Point mid{(p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f};
  Point on{(p0.x + 2 * c.x + p1.x) * 0.25f, (p0.y + 2 * c.y + p1.y) * 0.25f};
  float dx = mid.x - on.x, dy = mid.y - on.y;
  if (dx * dx + dy * dy <= tol * tol || depth >= 12) {
    out.push_back(p1);
    return;
  }
  Point a{(p0.x + c.x) * 0.5f, (p0.y + c.y) * 0.5f};
  Point b{(c.x + p1.x) * 0.5f, (c.y + p1.y) * 0.5f};
  Point m{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
  flattenQuad(out, p0, a, m, tol, depth + 1);
  flattenQuad(out, m, b, p1, tol, depth + 1);
}

struct Edge {
  float x0, y0, x1, y1;
};

struct Affine {
  float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
  Point apply(const Point& p) const {
    return Point{a * p.x + c * p.y + e, b * p.x + d * p.y + f};
  }
  Affine then(const Affine& m) const {
    Affine r;
    r.a = m.a * a + m.c * b;
    r.b = m.b * a + m.d * b;
    r.c = m.a * c + m.c * d;
    r.d = m.b * c + m.d * d;
    r.e = m.a * e + m.c * f + m.e;
    r.f = m.b * e + m.d * f + m.f;
    return r;
  }
};

// Rasterizes closed contours (pixel space, y down) into an 8-bit coverage map.
void rasterize(const std::vector<std::vector<Point>>& contours, int w, int h,
               float originX, float originY, std::vector<uint8_t>& cov) {
  cov.assign(size_t(w) * size_t(h), 0);
  if (w <= 0 || h <= 0) return;

  std::vector<Edge> edges;
  for (const auto& ct : contours) {
    size_t n = ct.size();
    if (n < 2) continue;
    for (size_t i = 0; i < n; ++i) {
      const Point& a = ct[i];
      const Point& b = ct[(i + 1) % n];
      if (a.y == b.y) continue;
      edges.push_back(Edge{a.x, a.y, b.x, b.y});
    }
  }
  if (edges.empty()) return;

  const int SS = 4;
  int gw = w * SS, gh = h * SS;
  std::vector<uint8_t> grid(size_t(gw) * size_t(gh), 0);
  std::vector<std::pair<float, int>> cross;
  cross.reserve(edges.size());

  for (int sy = 0; sy < gh; ++sy) {
    float y = originY + (sy + 0.5f) / SS;
    cross.clear();
    for (const Edge& e : edges) {
      bool a = e.y0 <= y, b = e.y1 <= y;
      if (a == b) continue;
      float t = (y - e.y0) / (e.y1 - e.y0);
      cross.emplace_back(e.x0 + t * (e.x1 - e.x0), e.y1 > e.y0 ? 1 : -1);
    }
    if (cross.size() < 2) continue;
    std::sort(cross.begin(), cross.end(),
              [](const std::pair<float, int>& a, const std::pair<float, int>& b) {
                return a.first < b.first;
              });
    int wind = 0;
    float spanStart = 0;
    uint8_t* row = grid.data() + size_t(sy) * size_t(gw);
    for (size_t i = 0; i < cross.size(); ++i) {
      float x = cross[i].first;
      if (wind != 0) {
        int a = int(std::lround((spanStart - originX) * SS));
        int b = int(std::lround((x - originX) * SS));
        if (a < 0) a = 0;
        if (b > gw) b = gw;
        if (b > a) std::memset(row + a, 1, size_t(b - a));
      }
      wind += cross[i].second;
      spanStart = x;
    }
  }

  const int inv = 255 / (SS * SS);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      int sum = 0;
      for (int yy = 0; yy < SS; ++yy) {
        const uint8_t* row = grid.data() + size_t(y * SS + yy) * size_t(gw);
        int base = x * SS;
        for (int xx = 0; xx < SS; ++xx) sum += row[base + xx];
      }
      cov[size_t(y) * size_t(w) + size_t(x)] = uint8_t(sum * inv);
    }
  }
}

bool loadStyled(Face& out, const std::vector<std::string>& list, FaceStyle want) {
  for (const std::string& p : list) {
    if (p.empty()) continue;
    Face f;
    if (!f.loadFile(p, want) || !f.valid()) continue;
    if (f.bold() != want.bold || f.italic() != want.italic) continue;
    out = std::move(f);
    return true;
  }
  return false;
}

const char* envOr(const char* name) {
  const char* v = std::getenv(name);
  return (v && *v) ? v : nullptr;
}

std::string winFontDir() {
  const char* windir = std::getenv("WINDIR");
  std::string root = windir && *windir ? std::string(windir) : std::string("C:\\Windows");
  return root + "\\Fonts\\";
}

}  // namespace

// ---------------------------------------------------------------- loading ----

bool Face::parse(size_t base) {
  const Reader r{data_.data(), data_.size()};
  if (base + 12 > data_.size()) return false;
  uint32_t numTables = r.u16(base + 4);
  if (numTables == 0 || numTables > 512) return false;
  size_t dir = base + 12;

  gOff = lOff = hOff = mOff = xOff = cOff = nOff = oOff = hhOff = 0;
  for (uint32_t i = 0; i < numTables; ++i) {
    size_t rec = dir + size_t(i) * 16;
    if (rec + 16 > data_.size()) return false;
    uint32_t tag = r.u32(rec);
    uint32_t offset = r.u32(rec + 8);
    if (offset >= data_.size()) continue;
    switch (tag) {
      case 0x676C7966: gOff = offset; break;   // glyf
      case 0x6C6F6361: lOff = offset; break;   // loca
      case 0x68656164: hOff = offset; break;   // head
      case 0x6D617870: mOff = offset; break;   // maxp
      case 0x686D7478: xOff = offset; break;   // hmtx
      case 0x636D6170: cOff = offset; break;   // cmap
      case 0x6E616D65: nOff = offset; break;   // name
      case 0x4F532F32: oOff = offset; break;   // OS/2
      case 0x68686561: hhOff = offset; break;  // hhea
      default: break;
    }
  }
  if (!gOff || !lOff || !hOff || !mOff || !xOff || !cOff || !hhOff) return false;

  unitsPerEm_ = r.u16(hOff + 18);
  if (unitsPerEm_ < 16 || unitsPerEm_ > 16384) unitsPerEm_ = 1000;
  locFormat_ = r.i16(hOff + 50);
  numGlyphs_ = r.u16(mOff + 4);
  if (numGlyphs_ <= 0) return false;

  hheaAsc_ = float(r.i16(hhOff + 4)) / float(unitsPerEm_);
  hheaDesc_ = float(r.i16(hhOff + 6)) / float(unitsPerEm_);
  hheaGap_ = float(r.i16(hhOff + 8)) / float(unitsPerEm_);
  numHMetrics_ = r.u16(hhOff + 34);
  if (numHMetrics_ <= 0) numHMetrics_ = numGlyphs_;
  if (hheaAsc_ <= 0.1f) hheaAsc_ = 0.8f;
  if (hheaDesc_ >= 0.0f) hheaDesc_ = -0.2f;

  style_ = FaceStyle{};
  if (oOff && oOff + 64 < data_.size()) {
    uint16_t fsSel = r.u16(oOff + 62);
    style_.italic = (fsSel & 0x01) != 0;
    style_.bold = (fsSel & 0x20) != 0;
  }
  std::string sub = lowerAscii(readName(17));
  if (sub.empty()) sub = lowerAscii(readName(2));
  if (sub.find("bold") != std::string::npos) style_.bold = true;
  if (sub.find("italic") != std::string::npos ||
      sub.find("oblique") != std::string::npos)
    style_.italic = true;
  family_ = readName(16);
  if (family_.empty()) family_ = readName(1);

  cmapFormat_ = 0;
  cmapSub_ = 0;
  if (cOff) {
    uint32_t count = r.u16(cOff + 2);
    if (count > 64) count = 64;
    int bestScore = -1;
    for (uint32_t i = 0; i < count; ++i) {
      size_t rec = cOff + 4 + size_t(i) * 8;
      uint16_t plat = r.u16(rec);
      uint16_t enc = r.u16(rec + 2);
      uint32_t sub = cOff + r.u32(rec + 4);
      uint16_t fmt = r.u16(sub);
      int score = -1;
      if (fmt == 12) score = (plat == 3 && enc == 10) ? 100 : 90;
      else if (fmt == 4) score = (plat == 3 && enc == 1) ? 80 : (plat == 0 ? 70 : 60);
      else if (fmt == 6) score = 40;
      if (score > bestScore) {
        bestScore = score;
        cmapSub_ = sub;
        cmapFormat_ = fmt;
      }
    }
  }
  if (!cmapSub_) return false;
  if (cmapFormat_ != 4 && cmapFormat_ != 6 && cmapFormat_ != 12) return false;
  ok_ = true;
  return true;
}

std::string Face::readName(int nameId) const {
  if (!nOff) return {};
  const Reader r{data_.data(), data_.size()};
  uint16_t count = r.u16(nOff + 2);
  size_t strBase = nOff + r.u16(nOff + 4);
  std::string fallback;
  for (uint16_t i = 0; i < count; ++i) {
    size_t rec = nOff + 6 + size_t(i) * 12;
    if (rec + 12 > data_.size()) break;
    uint16_t plat = r.u16(rec);
    uint16_t nid = r.u16(rec + 6);
    uint16_t len = r.u16(rec + 8);
    uint16_t off = r.u16(rec + 10);
    if (nid != nameId) continue;
    size_t p = strBase + off;
    if (p + len > data_.size()) continue;
    if (plat == 3 || plat == 0) {
      std::string s = utf8FromUtf16BE(data_.data() + p, len);
      if (!s.empty()) return s;
    } else if (plat == 1 && fallback.empty()) {
      fallback.assign((const char*)data_.data() + p, len);
    }
  }
  return fallback;
}

bool Face::loadMemory(std::vector<uint8_t> bytes, FaceStyle want) {
  data_ = std::move(bytes);
  std::vector<size_t> faces{0};
  {
    const Reader r{data_.data(), data_.size()};
    if (data_.size() > 16 && r.u32(0) == 0x74746366) {  // 'ttcf'
      uint32_t n = r.u32(8);
      if (n == 0 || n > 256) n = 1;
      faces.clear();
      for (uint32_t i = 0; i < n; ++i) faces.push_back(r.u32(12 + size_t(i) * 4));
    }
  }
  int bestScore = -1;
  size_t bestBase = 0;
  for (size_t f : faces) {
    ok_ = false;
    if (!parse(f)) continue;
    int score = 1;
    if (style_.bold == want.bold) score += 2;
    if (style_.italic == want.italic) score += 2;
    if (score > bestScore) {
      bestScore = score;
      bestBase = f;
    }
  }
  if (bestScore < 0) return false;
  ok_ = false;
  cache_.clear();
  return parse(bestBase);
}

bool Face::loadFile(const std::string& path, FaceStyle want) {
  std::vector<uint8_t> bytes;
  if (!readWholeFile(path, bytes)) return false;
  return loadMemory(std::move(bytes), want);
}

std::vector<std::string> Face::defaultSansCandidates() {
  std::vector<std::string> v;
  if (const char* e = envOr("MA_FONT_SANS")) v.push_back(e);
#if defined(_WIN32)
  std::string d = winFontDir();
  for (const char* n : {"segoeui.ttf", "tahoma.ttf", "arial.ttf", "verdana.ttf"})
    v.push_back(d + n);
#elif defined(__APPLE__)
  v.push_back("/System/Library/Fonts/HelveticaNeue.ttc");
  v.push_back("/System/Library/Fonts/Helvetica.ttc");
  v.push_back("/System/Library/Fonts/SFNS.ttf");
  v.push_back("/System/Library/Fonts/Supplemental/Arial.ttf");
  v.push_back("/Library/Fonts/Arial.ttf");
  v.push_back("/System/Library/Fonts/Geneva.ttf");
#else
  v.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
  v.push_back("/usr/share/fonts/TTF/DejaVuSans.ttf");
  v.push_back("/usr/share/fonts/dejavu/DejaVuSans.ttf");
  v.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
  v.push_back("/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf");
  v.push_back("/usr/share/fonts/noto/NotoSans-Regular.ttf");
  v.push_back("/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf");
  v.push_back("/usr/share/fonts/truetype/freefont/FreeSans.ttf");
#endif
  return v;
}

std::vector<std::string> Face::defaultMonoCandidates() {
  std::vector<std::string> v;
  if (const char* e = envOr("MA_FONT_MONO")) v.push_back(e);
#if defined(_WIN32)
  std::string d = winFontDir();
  for (const char* n : {"consola.ttf", "CascadiaMono.ttf", "Cousine-Regular.ttf", "cour.ttf"})
    v.push_back(d + n);
#elif defined(__APPLE__)
  v.push_back("/System/Library/Fonts/SFNSMono.ttf");
  v.push_back("/System/Library/Fonts/Menlo.ttc");
  v.push_back("/System/Library/Fonts/Monaco.ttf");
  v.push_back("/System/Library/Fonts/Supplemental/Courier New.ttf");
#else
  v.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf");
  v.push_back("/usr/share/fonts/TTF/DejaVuSansMono.ttf");
  v.push_back("/usr/share/fonts/dejavu/DejaVuSansMono.ttf");
  v.push_back("/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf");
  v.push_back("/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf");
  v.push_back("/usr/share/fonts/truetype/ubuntu/UbuntuMono-R.ttf");
#endif
  return v;
}

// ---------------------------------------------------------------- metrics ----

float Face::capHeightPx(float px) const {
  const GlyphImage& g = image(U'H', px);
  if (!g.empty()) return float(-g.yoff);
  return px * 0.7f;
}

float Face::xHeightPx(float px) const {
  const GlyphImage& g = image(U'x', px);
  if (!g.empty()) return float(-g.yoff);
  return px * 0.52f;
}

int Face::glyphIndex(char32_t cp) const {
  const Reader r{data_.data(), data_.size()};
  if (!cmapSub_) return 0;
  if (cmapFormat_ == 4) {
    size_t sub = cmapSub_;
    uint16_t segX2 = r.u16(sub + 6);
    if (segX2 == 0) return 0;
    size_t endBase = sub + 14;
    size_t startBase = endBase + segX2 + 2;
    size_t deltaBase = startBase + segX2;
    size_t rangeBase = deltaBase + segX2;
    int lo = 0, hi = int(segX2 / 2) - 1;
    while (lo <= hi) {
      int mid = (lo + hi) / 2;
      uint16_t endC = r.u16(endBase + size_t(mid) * 2);
      if (cp > endC) {
        lo = mid + 1;
        continue;
      }
      uint16_t startC = r.u16(startBase + size_t(mid) * 2);
      if (cp < startC) {
        hi = mid - 1;
        continue;
      }
      uint16_t ro = r.u16(rangeBase + size_t(mid) * 2);
      uint16_t delta = r.u16(deltaBase + size_t(mid) * 2);
      if (ro == 0) return int((cp + delta) & 0xFFFF);
      size_t addr = rangeBase + size_t(mid) * 2 + ro + (cp - startC) * 2;
      uint16_t g = r.u16(addr);
      if (g == 0) return 0;
      return int((g + delta) & 0xFFFF);
    }
    return 0;
  }
  if (cmapFormat_ == 6) {
    size_t sub = cmapSub_;
    uint16_t first = r.u16(sub + 6);
    uint16_t count = r.u16(sub + 8);
    if (cp < first || cp >= first + count) return 0;
    return int(r.u16(sub + 10 + size_t(cp - first) * 2));
  }
  if (cmapFormat_ == 12) {
    size_t sub = cmapSub_;
    uint32_t groups = r.u32(sub + 12);
    if (groups > 200000) return 0;
    int lo = 0, hi = int(groups) - 1;
    while (lo <= hi) {
      int mid = (lo + hi) / 2;
      size_t g = sub + 16 + size_t(mid) * 12;
      uint32_t startC = r.u32(g), endC = r.u32(g + 4);
      if (cp < startC) hi = mid - 1;
      else if (cp > endC) lo = mid + 1;
      else return int(r.u32(g + 8) + (cp - startC));
    }
    return 0;
  }
  return 0;
}

int Face::advanceUnits(int gid) const {
  const Reader r{data_.data(), data_.size()};
  if (gid < 0 || gid >= numGlyphs_) return 0;
  int idx = std::min(gid, numHMetrics_ - 1);
  return int(r.u16(xOff + size_t(idx) * 4));
}

bool Face::hasGlyph(char32_t cp) const {
  if (cp == U' ' || cp == U'\t') return true;
  return glyphIndex(cp) != 0;
}

float Face::advanceOf(char32_t cp, float px) const {
  int gid = glyphIndex(cp);
  if (gid == 0 && cp != 0) return px * 0.5f;
  return float(advanceUnits(gid)) / float(unitsPerEm_) * px;
}

float Face::measure(const std::string& utf8, float px) const {
  float w = 0;
  size_t i = 0;
  float tab = advanceOf(U' ', px) * 4.0f;
  while (i < utf8.size()) {
    char32_t cp = utf8Decode(utf8, i);
    w += (cp == '\t') ? tab : advanceOf(cp, px);
  }
  return w;
}

bool Face::glyphOutline(int gid, const float m[6], std::vector<Contour>& out,
                        int depth, float tol) const {
  if (depth > 6 || gid < 0 || gid >= numGlyphs_) return false;
  const Reader r{data_.data(), data_.size()};
  int step = locFormat_ ? 4 : 2;
  size_t locaA = lOff + size_t(gid) * size_t(step);
  size_t locaB = lOff + size_t(gid + 1) * size_t(step);
  uint32_t o0 = locFormat_ ? r.u32(locaA) : uint32_t(r.u16(locaA)) * 2u;
  uint32_t o1 = locFormat_ ? r.u32(locaB) : uint32_t(r.u16(locaB)) * 2u;
  if (o1 <= o0) return true;  // blank glyph
  size_t g = gOff + o0;
  if (g + 10 > data_.size()) return false;
  int16_t nc = r.i16(g);

  Affine M{m[0], m[1], m[2], m[3], m[4], m[5]};

  if (nc < 0) {  // composite
    size_t p = g + 10;
    bool more = true;
    while (more) {
      if (p + 4 > data_.size()) break;
      uint16_t flags = r.u16(p);
      uint16_t cg = r.u16(p + 2);
      p += 4;
      int dx = 0, dy = 0;
      if (flags & 1) {
        dx = r.i16(p);
        dy = r.i16(p + 2);
        p += 4;
      } else {
        dx = (int)(int8_t)r.u8(p);
        dy = (int)(int8_t)r.u8(p + 1);
        p += 2;
      }
      float sa = 1, sb = 0, sc = 0, sd = 1;
      if (flags & 8) {
        sa = sd = float(r.i16(p)) / 16384.0f;
        p += 2;
      } else if (flags & 0x40) {
        sa = float(r.i16(p)) / 16384.0f;
        sd = float(r.i16(p + 2)) / 16384.0f;
        p += 4;
      } else if (flags & 0x80) {
        sa = float(r.i16(p)) / 16384.0f;
        sb = float(r.i16(p + 2)) / 16384.0f;
        sc = float(r.i16(p + 4)) / 16384.0f;
        sd = float(r.i16(p + 6)) / 16384.0f;
        p += 8;
      }
      if (!(flags & 2)) {  // point-matching offsets: not supported, use zero
        dx = dy = 0;
      }
      Affine local{sa, sb, sc, sd, float(dx), float(dy)};
      Affine child = M.then(local);
      float cm[6] = {child.a, child.b, child.c, child.d, child.e, child.f};
      glyphOutline(cg, cm, out, depth + 1, tol);
      more = (flags & 0x20) != 0;
    }
    return true;
  }

  if (nc == 0) return true;
  size_t p = g + 10;
  std::vector<uint16_t> ends;
  ends.resize(size_t(nc));
  for (int i = 0; i < nc; ++i) {
    ends[size_t(i)] = r.u16(p);
    p += 2;
  }
  uint16_t instrLen = r.u16(p);
  p += 2 + instrLen;
  int npts = int(ends[size_t(nc) - 1]) + 1;
  if (npts <= 0 || npts > 20000) return true;

  std::vector<uint8_t> flags;
  flags.resize(size_t(npts));
  for (int i = 0; i < npts;) {
    uint8_t f = r.u8(p++);
    flags[size_t(i++)] = f;
    if (f & 8) {
      uint8_t rep = r.u8(p++);
      for (uint8_t k = 0; k < rep && i < npts; ++k) flags[size_t(i++)] = f;
    }
  }
  std::vector<int32_t> xs, ys;
  xs.resize(size_t(npts));
  ys.resize(size_t(npts));
  int32_t v = 0;
  for (int i = 0; i < npts; ++i) {
    uint8_t f = flags[size_t(i)];
    if (f & 2) {
      int32_t d = int32_t(r.u8(p++));
      v += (f & 16) ? d : -d;
    } else if (!(f & 16)) {
      v += r.i16(p);
      p += 2;
    }
    xs[size_t(i)] = v;
  }
  v = 0;
  for (int i = 0; i < npts; ++i) {
    uint8_t f = flags[size_t(i)];
    if (f & 4) {
      int32_t d = int32_t(r.u8(p++));
      v += (f & 32) ? d : -d;
    } else if (!(f & 32)) {
      v += r.i16(p);
      p += 2;
    }
    ys[size_t(i)] = v;
  }

  int startPt = 0;
  for (int c = 0; c < nc; ++c) {
    int endPt = int(ends[size_t(c)]);
    int n = endPt - startPt + 1;
    if (n < 2) {
      startPt = endPt + 1;
      continue;
    }
    auto P = [&](int idx) {
      return Point{float(xs[size_t(startPt + idx)]), float(ys[size_t(startPt + idx)])};
    };
    auto ON = [&](int idx) { return (flags[size_t(startPt + idx)] & 1) != 0; };

    int firstOn = -1;
    for (int i = 0; i < n; ++i) {
      if (ON(i)) {
        firstOn = i;
        break;
      }
    }
    Point startPtPos;
    int begin;
    if (firstOn < 0) {
      Point a = P(n - 1), b = P(0);
      startPtPos = Point{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
      begin = 0;
    } else {
      startPtPos = P(firstOn);
      begin = firstOn;
    }

    Contour ct;
    ct.pts.push_back(M.apply(startPtPos));
    Point cur = startPtPos;
    Point ctrl{};
    bool haveCtrl = false;
    auto quad = [&](Point a, Point cc, Point b) {
      flattenQuad(ct.pts, M.apply(a), M.apply(cc), M.apply(b), tol);
    };
    for (int k = 1; k <= n; ++k) {
      int idx = (begin + k) % n;
      Point q = P(idx);
      if (ON(idx)) {
        if (haveCtrl) {
          quad(cur, ctrl, q);
          haveCtrl = false;
        } else {
          ct.pts.push_back(M.apply(q));
        }
        cur = q;
      } else {
        if (haveCtrl) {
          Point mid{(ctrl.x + q.x) * 0.5f, (ctrl.y + q.y) * 0.5f};
          quad(cur, ctrl, mid);
          cur = mid;
        }
        ctrl = q;
        haveCtrl = true;
      }
    }
    if (haveCtrl) quad(cur, ctrl, startPtPos);
    if (ct.pts.size() >= 3) out.push_back(std::move(ct));
    startPt = endPt + 1;
  }
  return true;
}

const GlyphImage& Face::image(char32_t cp, float px, float slant) const {
  int pxInt = int(std::lround(px));
  if (pxInt < 1) pxInt = 1;
  if (pxInt > 400) pxInt = 400;
  bool sl = slant > 0.01f;
  int gid = glyphIndex(cp);
  uint64_t key = (uint64_t(uint32_t(gid)) << 20) | (uint64_t(pxInt) << 1) |
                 (sl ? 1u : 0u);
  auto it = cache_.find(key);
  if (it != cache_.end()) return it->second;

  GlyphImage img;
  if (!ok_ || gid <= 0) {
    auto res = cache_.emplace(key, std::move(img));
    return res.first->second;
  }

  float scale = float(pxInt) / float(unitsPerEm_);
  float tol = 0.07f * float(unitsPerEm_) / float(pxInt);
  std::vector<Contour> raw;
  float ident[6] = {1, 0, 0, 1, 0, 0};
  glyphOutline(gid, ident, raw, 0, tol);
  if (raw.empty()) {
    auto res = cache_.emplace(key, std::move(img));
    return res.first->second;
  }

  float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
  std::vector<std::vector<Point>> pxContours;
  pxContours.reserve(raw.size());
  for (const Contour& c : raw) {
    std::vector<Point> t;
    t.reserve(c.pts.size());
    for (const Point& p : c.pts) {
      float y = -p.y * scale;
      float x = p.x * scale - (sl ? slant * y : 0.0f);
      t.push_back(Point{x, y});
      minX = std::min(minX, x);
      maxX = std::max(maxX, x);
      minY = std::min(minY, y);
      maxY = std::max(maxY, y);
    }
    pxContours.push_back(std::move(t));
  }

  int x0 = int(std::floor(minX)), y0 = int(std::floor(minY));
  int x1 = int(std::ceil(maxX)), y1 = int(std::ceil(maxY));
  int w = x1 - x0, h = y1 - y0;
  if (w <= 0 || h <= 0 || w > 600 || h > 600) {
    auto res = cache_.emplace(key, std::move(img));
    return res.first->second;
  }
  img.xoff = x0;
  img.yoff = y0;
  img.w = w;
  img.h = h;
  img.stride = w;
  rasterize(pxContours, w, h, float(x0), float(y0), img.cov);

  auto res = cache_.emplace(key, std::move(img));
  return res.first->second;
}

// ------------------------------------------------------------------ text ----

float measureText(const TextStyle& st, const std::string& utf8) {
  if (!st.face || !st.face->valid()) return 0;
  float w = 0;
  float tab = st.face->advanceOf(U' ', st.size) * 4.0f;
  size_t i = 0;
  while (i < utf8.size()) {
    char32_t cp = utf8Decode(utf8, i);
    w += (cp == '\t') ? tab : st.face->advanceOf(cp, st.size);
    w += st.letterSpacing;
  }
  return w;
}

float drawText(Canvas& cv, const TextStyle& st, float x, float baselineY,
               const std::string& utf8, Color color) {
  if (!st.face || !st.face->valid()) return 0;
  float slant = (st.italic && !st.face->italic()) ? 0.20f : 0.0f;
  float tab = st.face->advanceOf(U' ', st.size) * 4.0f;
  float pen = x;
  int base = int(std::lround(baselineY));
  size_t i = 0;
  while (i < utf8.size()) {
    char32_t cp = utf8Decode(utf8, i);
    if (cp == '\t') {
      pen += tab;
      continue;
    }
    float adv = st.face->advanceOf(cp, st.size);
    const GlyphImage& g = st.face->image(cp, st.size, slant);
    if (!g.empty()) {
      int dx = int(std::lround(pen)) + g.xoff;
      int dy = base + g.yoff;
      cv.blitMask(dx, dy, g.w, g.h, g.cov.data(), g.stride, color);
      if (st.bold > 0.01f) {
        int ox = std::max(1, int(std::lround(st.bold)));
        cv.blitMask(dx + ox, dy, g.w, g.h, g.cov.data(), g.stride, color);
      }
    }
    pen += adv + st.letterSpacing;
  }
  return pen - x;
}

// ---------------------------------------------------------------- families --

bool FontFamily::load(const std::vector<std::string>& regular,
                      const std::vector<std::string>& bold,
                      const std::vector<std::string>& italic,
                      const std::vector<std::string>& boldItalic) {
  for (const std::string& p : regular) {
    if (!upright.loadFile(p, FaceStyle{false, false}) || !upright.valid()) continue;
    if (upright.bold() || upright.italic()) continue;
    std::vector<std::string> boldList = bold;
    boldList.insert(boldList.end(), regular.begin(), regular.end());
    std::vector<std::string> italicList = italic;
    italicList.insert(italicList.end(), regular.begin(), regular.end());
    std::vector<std::string> biList = boldItalic;
    biList.insert(biList.end(), regular.begin(), regular.end());
    hasBold = loadStyled(boldFace, boldList, FaceStyle{true, false});
    hasItalic = loadStyled(italicFace, italicList, FaceStyle{false, true});
    hasBoldItalic = loadStyled(boldItalicFace, biList, FaceStyle{true, true});
    if (!hasItalic && hasBoldItalic) {
      italicFace = boldItalicFace;
      hasItalic = true;
    }
    return true;
  }
  return false;
}

TextStyle FontFamily::resolve(bool bold, bool italic, float px) const {
  TextStyle st;
  st.size = px;
  const Face* f = &upright;
  bool wantBold = bold, wantItalic = italic;
  if (bold && italic) {
    if (hasBoldItalic) f = &boldItalicFace;
    else if (hasBold) f = &boldFace;
    else if (hasItalic) f = &italicFace;
  } else if (bold) {
    if (hasBold) f = &boldFace;
  } else if (italic) {
    if (hasItalic) f = &italicFace;
  }
  st.face = f;
  st.italic = wantItalic && !f->italic();
  st.bold = (wantBold && !f->bold()) ? std::max(0.55f, px * 0.040f) : 0.0f;
  return st;
}

bool Fonts::load() {
  std::vector<std::string> sansFiles = Face::defaultSansCandidates();
  std::vector<std::string> monoFiles = Face::defaultMonoCandidates();

  std::vector<std::string> sansBold, sansItalic, sansBI, monoBold;
  if (const char* e = envOr("MA_FONT_SANS_BOLD")) sansBold.push_back(e);
  if (const char* e = envOr("MA_FONT_SANS_ITALIC")) sansItalic.push_back(e);
  if (const char* e = envOr("MA_FONT_MONO_BOLD")) monoBold.push_back(e);
#if defined(_WIN32)
  std::string d = winFontDir();
  for (const char* n : {"segoeuib.ttf", "arialbd.ttf", "tahomabd.ttf"})
    sansBold.push_back(d + n);
  for (const char* n : {"segoeuii.ttf", "ariali.ttf"})
    sansItalic.push_back(d + n);
  for (const char* n : {"segoeuiz.ttf", "arialbi.ttf"})
    sansBI.push_back(d + n);
  for (const char* n : {"consolab.ttf", "CascadiaMono-Bold.ttf", "courbd.ttf"})
    monoBold.push_back(d + n);
#elif defined(__APPLE__)
  sansBold.push_back("/System/Library/Fonts/Supplemental/Arial Bold.ttf");
  sansItalic.push_back("/System/Library/Fonts/Supplemental/Arial Italic.ttf");
  sansBI.push_back("/System/Library/Fonts/Supplemental/Arial Bold Italic.ttf");
  monoBold.push_back("/System/Library/Fonts/Supplemental/Courier New Bold.ttf");
#else
  sansBold.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf");
  sansItalic.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans-Oblique.ttf");
  sansItalic.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans-Italic.ttf");
  sansBI.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf");
  sansBold.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf");
  sansItalic.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-Italic.ttf");
  sansBI.push_back("/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf");
  monoBold.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf");
  monoBold.push_back("/usr/share/fonts/truetype/liberation/LiberationMono-Bold.ttf");
#endif

#if !defined(_WIN32)
  // Distributions do not all keep their fonts where the fixed list looks;
  // fontconfig knows the real answer, so ask it before giving up on the system.
  auto appendFontconfig = [](std::vector<std::string>& list, const char* pattern) {
    const std::string file = fontconfigFile(pattern);
    if (!file.empty()) list.push_back(file);
  };
  appendFontconfig(sansFiles, "sans");
  appendFontconfig(monoFiles, "monospace");
  appendFontconfig(sansBold, "sans:weight=200");
  appendFontconfig(sansItalic, "sans:slant=100");
  appendFontconfig(sansBI, "sans:weight=200:slant=100");
  appendFontconfig(monoBold, "monospace:weight=200");
#endif

  bool okSans = sans.load(sansFiles, sansBold, sansItalic, sansBI);
  bool okMono = mono.load(monoFiles, monoBold, monoBold, {});
  return okSans && okMono;
}

}  // namespace ma

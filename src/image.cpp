// Markdown Author — image decoders.
// PNG (with a from-scratch zlib inflater), baseline/extended JPEG and BMP.
#include "image.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ma {
namespace {

std::string gError;

void fail(const std::string& why) { gError = why; }

uint32_t be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }

uint32_t le32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
         (uint32_t(p[3]) << 24);
}

// --------------------------------------------------------------- inflate ----

struct Inflater {
  const uint8_t* in;
  size_t n;
  size_t pos = 0;
  uint32_t buf = 0;
  int cnt = 0;
  bool err = false;
  std::vector<uint8_t>& out;

  int bits(int need) {
    while (cnt < need) {
      if (pos >= n) {
        err = true;
        return 0;
      }
      buf |= uint32_t(in[pos++]) << cnt;
      cnt += 8;
    }
    int v = int(buf & ((1u << need) - 1));
    buf >>= need;
    cnt -= need;
    return v;
  }

  void alignByte() {
    cnt = 0;
    buf = 0;
  }
};

struct Huffman {
  short count[16] = {};
  short symbol[320] = {};

  bool build(const uint8_t* lengths, int n) {
    for (int i = 0; i < 16; ++i) count[i] = 0;
    for (int i = 0; i < n; ++i) count[lengths[i]]++;
    if (count[0] == n) return true;
    int left = 1;
    for (int len = 1; len < 16; ++len) {
      left <<= 1;
      left -= count[len];
      if (left < 0) return false;
    }
    short offs[16] = {};
    for (int len = 1; len < 15; ++len) offs[len + 1] = short(offs[len] + count[len]);
    for (int i = 0; i < n; ++i) {
      if (lengths[i]) symbol[offs[lengths[i]]++] = short(i);
    }
    return true;
  }

  int decode(Inflater& s) const {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; ++len) {
      code |= s.bits(1);
      int c = count[len];
      if (code < first + c) return symbol[index + (code - first)];
      if (s.err) return -1;
      index += c;
      first += c;
      first <<= 1;
      code <<= 1;
    }
    s.err = true;
    return -1;
  }
};

const short kLenBase[29] = {3,  4,  5,  6,  7,  8,  9,  10,  11,  13,
                            15, 17, 19, 23, 27, 31, 35, 43,  51,  59,
                            67, 83, 99, 115, 131, 163, 195, 227, 258};
const short kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                             2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const short kDistBase[30] = {1,    2,    3,    4,    5,    7,     9,     13,
                             17,   25,   33,   49,   65,   97,    129,   193,
                             257,  385,  513,  769,  1025, 1537,  2049,  3073,
                             4097, 6145, 8193, 12289, 16385, 24577};
const short kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,
                              5, 5, 6, 6, 7, 7, 8, 8,  9,  9,  10, 10,
                              11, 11, 12, 12, 13, 13};

bool inflateData(const uint8_t* data, size_t n, size_t expected,
                 std::vector<uint8_t>& out) {
  if (n < 2) {
    fail("truncated zlib stream");
    return false;
  }
  int cmf = data[0], flg = data[1];
  if ((cmf & 0x0F) != 8 || ((cmf << 8) | flg) % 31 != 0 || (flg & 0x20)) {
    fail("bad zlib header");
    return false;
  }
  out.clear();
  out.reserve(expected);
  Inflater s{data, n, 2, 0, 0, false, out};

  bool final = false;
  while (!final && !s.err) {
    final = s.bits(1) != 0;
    int type = s.bits(2);
    if (s.err) break;
    if (type == 0) {
      s.alignByte();
      if (s.pos + 4 > s.n) {
        fail("truncated stored block");
        return false;
      }
      int len = int(s.in[s.pos]) | (int(s.in[s.pos + 1]) << 8);
      int nlen = int(s.in[s.pos + 2]) | (int(s.in[s.pos + 3]) << 8);
      if ((len ^ 0xFFFF) != nlen) {
        fail("bad stored block length");
        return false;
      }
      s.pos += 4;
      if (s.pos + size_t(len) > s.n) {
        fail("truncated stored block data");
        return false;
      }
      out.insert(out.end(), s.in + s.pos, s.in + s.pos + len);
      s.pos += size_t(len);
      continue;
    }
    if (type != 1 && type != 2) {
      fail("invalid deflate block type");
      return false;
    }

    Huffman lit, dist;
    if (type == 1) {
      uint8_t l[288];
      for (int i = 0; i < 144; ++i) l[i] = 8;
      for (int i = 144; i < 256; ++i) l[i] = 9;
      for (int i = 256; i < 280; ++i) l[i] = 7;
      for (int i = 280; i < 288; ++i) l[i] = 8;
      lit.build(l, 288);
      uint8_t d[30];
      for (int i = 0; i < 30; ++i) d[i] = 5;
      dist.build(d, 30);
    } else {
      int hlit = s.bits(5) + 257;
      int hdist = s.bits(5) + 1;
      int hclen = s.bits(4) + 4;
      if (s.err || hlit > 286 || hdist > 30) {
        fail("bad deflate table sizes");
        return false;
      }
      static const uint8_t order[19] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                        11, 4,  12, 3, 13, 2, 14, 1, 15};
      uint8_t tmp[320] = {};
      for (int i = 0; i < hclen; ++i) tmp[order[i]] = uint8_t(s.bits(3));
      Huffman clen;
      if (!clen.build(tmp, 19)) {
        fail("bad code length table");
        return false;
      }
      uint8_t lens[320] = {};
      int idx = 0;
      while (idx < hlit + hdist) {
        int sym = clen.decode(s);
        if (sym < 0 || s.err) {
          fail("corrupt deflate header");
          return false;
        }
        if (sym < 16) {
          lens[idx++] = uint8_t(sym);
        } else if (sym == 16) {
          if (idx == 0) {
            fail("corrupt repeat code");
            return false;
          }
          int rep = 3 + s.bits(2);
          uint8_t prev = lens[idx - 1];
          while (rep-- > 0 && idx < 320) lens[idx++] = prev;
        } else if (sym == 17) {
          int rep = 3 + s.bits(3);
          while (rep-- > 0 && idx < 320) lens[idx++] = 0;
        } else {
          int rep = 11 + s.bits(7);
          while (rep-- > 0 && idx < 320) lens[idx++] = 0;
        }
      }
      if (!lit.build(lens, hlit) || !dist.build(lens + hlit, hdist)) {
        fail("bad literal/distance table");
        return false;
      }
    }

    while (true) {
      int sym = lit.decode(s);
      if (sym < 0 || s.err) {
        fail("corrupt deflate data");
        return false;
      }
      if (sym < 256) {
        out.push_back(uint8_t(sym));
      } else if (sym == 256) {
        break;
      } else {
        sym -= 257;
        if (sym >= 29) {
          fail("bad deflate length code");
          return false;
        }
        int len = kLenBase[sym] + s.bits(kLenExtra[sym]);
        int dsym = dist.decode(s);
        if (dsym < 0 || dsym >= 30) {
          fail("bad deflate distance code");
          return false;
        }
        int d = kDistBase[dsym] + s.bits(kDistExtra[dsym]);
        if (size_t(d) > out.size()) {
          fail("deflate back-reference out of range");
          return false;
        }
        size_t from = out.size() - size_t(d);
        for (int k = 0; k < len; ++k) out.push_back(out[from + size_t(k)]);
      }
    }
  }
  if (s.err) {
    fail("truncated zlib stream");
    return false;
  }
  if (out.size() != expected) {
    fail("unexpected image data size");
    return false;
  }
  return true;
}

// ------------------------------------------------------------------- PNG ----

int pngChannels(int ctype) {
  switch (ctype) {
    case 0: return 1;
    case 2: return 3;
    case 3: return 1;
    case 4: return 2;
    case 6: return 4;
    default: return 0;
  }
}

bool pngFormatOk(int ctype, int depth) {
  switch (ctype) {
    case 0: return depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16;
    case 3: return depth == 1 || depth == 2 || depth == 4 || depth == 8;
    case 2:
    case 4:
    case 6: return depth == 8 || depth == 16;
    default: return false;
  }
}

Bitmap decodePng(const uint8_t* d, size_t n) {
  Bitmap out;
  static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (n < 8 || std::memcmp(d, sig, 8) != 0) {
    fail("not a PNG file");
    return out;
  }
  size_t p = 8;
  uint32_t w = 0, h = 0;
  int depth = 0, ctype = -1, interlace = 0;
  std::vector<uint8_t> idat, trns;
  std::vector<uint32_t> pal;

  while (p + 12 <= n) {
    uint32_t len = be32(d + p);
    const uint8_t* type = d + p + 4;
    const uint8_t* data = d + p + 8;
    if (size_t(len) > n || p + 12 + size_t(len) > n) break;
    if (!std::memcmp(type, "IHDR", 4) && len >= 13) {
      w = be32(data);
      h = be32(data + 4);
      depth = data[8];
      ctype = data[9];
      if (data[10] != 0 || data[11] != 0) {
        fail("unsupported PNG compression");
        return out;
      }
      interlace = data[12];
    } else if (!std::memcmp(type, "PLTE", 4)) {
      for (uint32_t i = 0; i + 2 < len; i += 3) {
        pal.push_back(0xFF000000u | (uint32_t(data[i]) << 16) |
                      (uint32_t(data[i + 1]) << 8) | uint32_t(data[i + 2]));
      }
    } else if (!std::memcmp(type, "tRNS", 4)) {
      trns.assign(data, data + len);
    } else if (!std::memcmp(type, "IDAT", 4)) {
      idat.insert(idat.end(), data, data + len);
    } else if (!std::memcmp(type, "IEND", 4)) {
      break;
    }
    p += 12 + size_t(len);
  }

  if (w == 0 || h == 0 || w > 20000 || h > 20000) {
    fail("invalid PNG size");
    return out;
  }
  if (!pngFormatOk(ctype, depth)) {
    fail("unsupported PNG colour format");
    return out;
  }
  if (ctype == 3 && pal.empty()) {
    fail("PNG palette missing");
    return out;
  }
  if (interlace != 0 && interlace != 1) {
    fail("unsupported PNG interlace mode");
    return out;
  }

  const int ch = pngChannels(ctype);
  static const int ax[7] = {0, 4, 0, 2, 0, 1, 0};
  static const int ay[7] = {0, 0, 4, 0, 2, 0, 1};
  static const int sx[7] = {8, 8, 4, 4, 2, 2, 1};
  static const int sy[7] = {8, 8, 8, 4, 4, 2, 2};
  const int passes = interlace ? 7 : 1;

  auto passSize = [&](int i, int& pw, int& ph) {
    int ox = interlace ? ax[i] : 0, oy = interlace ? ay[i] : 0;
    int dx = interlace ? sx[i] : 1, dy = interlace ? sy[i] : 1;
    pw = (int(w) - ox + dx - 1) / dx;
    ph = (int(h) - oy + dy - 1) / dy;
    if (pw < 0) pw = 0;
    if (ph < 0) ph = 0;
  };

  size_t expected = 0;
  for (int i = 0; i < passes; ++i) {
    int pw, ph;
    passSize(i, pw, ph);
    size_t rowBytes = (size_t(pw) * size_t(ch) * size_t(depth) + 7) / 8;
    expected += size_t(ph) * (rowBytes + 1);
  }

  std::vector<uint8_t> raw;
  if (!inflateData(idat.data(), idat.size(), expected, raw)) return out;

  out.w = int(w);
  out.h = int(h);
  out.px.assign(size_t(w) * size_t(h), 0xFFFFFFFFu);

  size_t rawPos = 0;
  for (int i = 0; i < passes; ++i) {
    int pw, ph, ox = 0, oy = 0, dx = 1, dy = 1;
    passSize(i, pw, ph);
    if (interlace) {
      ox = ax[i];
      oy = ay[i];
      dx = sx[i];
      dy = sy[i];
    }
    if (pw <= 0 || ph <= 0) continue;

    size_t rowBytes = (size_t(pw) * size_t(ch) * size_t(depth) + 7) / 8;
    int bpp = std::max(1, int((size_t(ch) * size_t(depth) + 7) / 8));
    std::vector<uint8_t> prev(rowBytes, 0), cur(rowBytes, 0);

    for (int y = 0; y < ph; ++y) {
      if (rawPos + rowBytes + 1 > raw.size()) {
        fail("truncated PNG scanline");
        return out;
      }
      int filter = raw[rawPos];
      const uint8_t* src = raw.data() + rawPos + 1;
      for (size_t k = 0; k < rowBytes; ++k) {
        int a = k >= size_t(bpp) ? cur[k - size_t(bpp)] : 0;
        int b = prev[k];
        int c = k >= size_t(bpp) ? prev[k - size_t(bpp)] : 0;
        int x = src[k];
        int v = 0;
        switch (filter) {
          case 0: v = x; break;
          case 1: v = x + a; break;
          case 2: v = x + b; break;
          case 3: v = x + ((a + b) >> 1); break;
          case 4: {
            int pp = a + b - c;
            int pa = std::abs(pp - a), pb = std::abs(pp - b), pc = std::abs(pp - c);
            int pr = (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
            v = x + pr;
            break;
          }
          default:
            fail("bad PNG filter type");
            return out;
        }
        cur[k] = uint8_t(v & 0xFF);
      }
      rawPos += rowBytes + 1;

      auto sample = [&](int px, int idx) -> int64_t {
        if (depth == 8) return cur[size_t(px) * size_t(ch) + size_t(idx)];
        if (depth == 16) {
          size_t o = (size_t(px) * size_t(ch) + size_t(idx)) * 2;
          return (int64_t(cur[o]) << 8) | cur[o + 1];
        }
        size_t bit = size_t(px) * size_t(ch) * size_t(depth) + size_t(idx) * size_t(depth);
        int shift = 8 - depth - int(bit % 8);
        return (cur[bit / 8] >> shift) & ((1 << depth) - 1);
      };
      auto to8 = [&](int64_t v) -> uint8_t {
        if (depth == 8) return uint8_t(v);
        if (depth == 16) return uint8_t(v >> 8);
        int maxv = (1 << depth) - 1;
        return uint8_t((v * 255 + maxv / 2) / maxv);
      };

      for (int px = 0; px < pw; ++px) {
        uint32_t argb = 0xFFFFFFFFu;
        if (ctype == 0) {
          int64_t g = sample(px, 0);
          uint8_t a = 255;
          if (trns.size() >= 2) {
            int64_t key = (int64_t(trns[0]) << 8) | trns[1];
            if (g == key) a = 0;
          }
          uint8_t gv = to8(g);
          argb = (uint32_t(a) << 24) | (uint32_t(gv) << 16) |
                 (uint32_t(gv) << 8) | gv;
        } else if (ctype == 2) {
          int64_t r = sample(px, 0), g = sample(px, 1), b = sample(px, 2);
          uint8_t a = 255;
          if (trns.size() >= 6) {
            int64_t kr = (int64_t(trns[0]) << 8) | trns[1];
            int64_t kg = (int64_t(trns[2]) << 8) | trns[3];
            int64_t kb = (int64_t(trns[4]) << 8) | trns[5];
            if (r == kr && g == kg && b == kb) a = 0;
          }
          argb = (uint32_t(a) << 24) | (uint32_t(to8(r)) << 16) |
                 (uint32_t(to8(g)) << 8) | to8(b);
        } else if (ctype == 3) {
          int64_t idx = sample(px, 0);
          if (idx < 0 || size_t(idx) >= pal.size()) {
            argb = 0xFFFF00FFu;
          } else {
            argb = pal[size_t(idx)];
            if (size_t(idx) < trns.size())
              argb = (argb & 0x00FFFFFFu) | (uint32_t(trns[size_t(idx)]) << 24);
            else
              argb |= 0xFF000000u;
          }
        } else if (ctype == 4) {
          uint8_t gv = to8(sample(px, 0));
          uint8_t a = to8(sample(px, 1));
          argb = (uint32_t(a) << 24) | (uint32_t(gv) << 16) |
                 (uint32_t(gv) << 8) | gv;
        } else {
          argb = (uint32_t(to8(sample(px, 3))) << 24) |
                 (uint32_t(to8(sample(px, 0))) << 16) |
                 (uint32_t(to8(sample(px, 1))) << 8) | to8(sample(px, 2));
        }
        size_t dxp = size_t(ox + px * dx);
        size_t dyp = size_t(oy + y * dy);
        out.px[dyp * size_t(w) + dxp] = argb;
      }
      prev.swap(cur);
    }
  }
  gError.clear();
  return out;
}

// ------------------------------------------------------------------ JPEG ----

const int kZigzag[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18,
                         11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20,
                         13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43,
                         36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45,
                         38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

float gCos[64];
float gC[8];
bool gCosReady = false;

void initCos() {
  if (gCosReady) return;
  const double pi = 3.14159265358979323846;
  for (int x = 0; x < 8; ++x)
    for (int u = 0; u < 8; ++u)
      gCos[x * 8 + u] = float(std::cos((2 * x + 1) * u * pi / 16.0));
  gC[0] = float(1.0 / std::sqrt(2.0));
  for (int i = 1; i < 8; ++i) gC[i] = 1.0f;
  gCosReady = true;
}

struct JpegHuff {
  uint8_t bits[17] = {};
  uint8_t vals[256] = {};
  int mincode[17] = {};
  int maxcode[18] = {};
  int valptr[17] = {};

  void build(const uint8_t* counts, const uint8_t* symbols) {
    int code = 0, k = 0;
    for (int l = 1; l <= 16; ++l) {
      bits[l] = counts[l - 1];
      mincode[l] = code;
      valptr[l] = k;
      code += counts[l - 1];
      k += counts[l - 1];
      maxcode[l] = counts[l - 1] ? code - 1 : -1;
      code <<= 1;
    }
    maxcode[17] = 0x7FFFFFFF;
    for (int i = 0; i < k && i < 256; ++i) vals[i] = symbols[i];
  }
};

struct JBit {
  const uint8_t* d;
  size_t n;
  size_t pos;
  uint32_t buf = 0;
  int cnt = 0;

  int nextByte() {
    if (pos >= n) return 0;
    int b = d[pos++];
    if (b == 0xFF) {
      if (pos >= n) return 0;
      int b2 = d[pos];
      if (b2 == 0) {
        ++pos;
        return 0xFF;
      }
      if (b2 == 0xD9 || (b2 >= 0xD0 && b2 <= 0xD7)) return 0;
      ++pos;
      return 0;
    }
    return b;
  }

  int bit() {
    if (cnt == 0) {
      buf = uint32_t(nextByte());
      cnt = 8;
    }
    int v = int((buf >> 7) & 1u);
    buf = (buf << 1) & 0xFFu;
    --cnt;
    return v;
  }

  int bits(int k) {
    int v = 0;
    for (int i = 0; i < k; ++i) v = (v << 1) | bit();
    return v;
  }

  int decode(const JpegHuff& h) {
    int code = 0;
    for (int l = 1; l <= 16; ++l) {
      code = (code << 1) | bit();
      if (h.maxcode[l] >= 0 && code <= h.maxcode[l])
        return h.vals[h.valptr[l] + code - h.mincode[l]];
    }
    return -1;
  }

  void syncRestart() {
    cnt = 0;
    buf = 0;
    while (pos + 1 < n) {
      if (d[pos] == 0xFF && d[pos + 1] >= 0xD0 && d[pos + 1] <= 0xD7) {
        pos += 2;
        return;
      }
      ++pos;
    }
  }
};

int jpegExtend(int v, int s) {
  return v < (1 << (s - 1)) ? v - (1 << s) + 1 : v;
}

struct JpegDecoder {
  const uint8_t* d = nullptr;
  size_t n = 0;
  int width = 0, height = 0, ncomp = 0, maxH = 1, maxV = 1;
  int restartInterval = 0;

  struct Comp {
    int id = 0, h = 1, v = 1, tq = 0, td = 0, ta = 0;
    int dcPred = 0, pw = 0, ph = 0;
    std::vector<uint8_t> plane;
  } comps[4];

  uint16_t qt[4][64] = {};
  bool qtSet[4] = {};
  JpegHuff dc[4], ac[4];
  bool huffSet[4][2] = {};
  float blk[64] = {};

  bool decodeBlock(JBit& br, Comp& cp) {
    std::fill(blk, blk + 64, 0.0f);
    int t = br.decode(dc[cp.td]);
    if (t < 0 || t > 11) return false;
    int diff = t ? jpegExtend(br.bits(t), t) : 0;
    cp.dcPred += diff;
    blk[0] = float(cp.dcPred) * float(qt[cp.tq][0]);
    for (int k = 1; k < 64;) {
      int rs = br.decode(ac[cp.ta]);
      if (rs < 0) return false;
      int s = rs & 15, r = rs >> 4;
      if (s == 0) {
        if (r == 15) {
          k += 16;
          continue;
        }
        break;
      }
      k += r;
      if (k > 63) return false;
      int v = jpegExtend(br.bits(s), s);
      blk[kZigzag[k]] = float(v) * float(qt[cp.tq][k]);
      ++k;
    }
    return true;
  }

  void idctInto(Comp& cp, int ox, int oy) {
    float tmp[64];
    for (int y = 0; y < 8; ++y) {
      for (int x = 0; x < 8; ++x) {
        float s = 0;
        for (int u = 0; u < 8; ++u) s += gC[u] * blk[y * 8 + u] * gCos[x * 8 + u];
        tmp[y * 8 + x] = s * 0.5f;
      }
    }
    for (int y = 0; y < 8; ++y) {
      int py = oy + y;
      if (py < 0 || py >= cp.ph) continue;
      for (int x = 0; x < 8; ++x) {
        float s = 0;
        for (int v = 0; v < 8; ++v) s += gC[v] * tmp[v * 8 + x] * gCos[y * 8 + v];
        int px = ox + x;
        if (px < 0 || px >= cp.pw) continue;
        int val = int(std::lround(s * 0.5f + 128.0f));
        cp.plane[size_t(py) * size_t(cp.pw) + size_t(px)] =
            uint8_t(std::min(255, std::max(0, val)));
      }
    }
  }

  bool decodeScan(size_t start) {
    initCos();
    for (int c = 0; c < ncomp; ++c) {
      Comp& cp = comps[c];
      cp.pw = (width * cp.h + maxH - 1) / maxH;
      cp.ph = (height * cp.v + maxV - 1) / maxV;
      cp.plane.assign(size_t(cp.pw) * size_t(cp.ph), 0);
      cp.dcPred = 0;
    }
    int mcuW = maxH * 8, mcuH = maxV * 8;
    int mcusX = (width + mcuW - 1) / mcuW;
    int mcusY = (height + mcuH - 1) / mcuH;
    JBit br{d, n, start};
    int todo = restartInterval > 0 ? restartInterval : 0x7FFFFFFF;

    for (int my = 0; my < mcusY; ++my) {
      for (int mx = 0; mx < mcusX; ++mx) {
        for (int c = 0; c < ncomp; ++c) {
          Comp& cp = comps[c];
          if (!huffSet[cp.td][0] || !huffSet[cp.ta][1] || !qtSet[cp.tq]) {
            fail("JPEG is missing a table");
            return false;
          }
          for (int by = 0; by < cp.v; ++by) {
            for (int bx = 0; bx < cp.h; ++bx) {
              if (!decodeBlock(br, cp)) {
                fail("corrupt JPEG scan data");
                return false;
              }
              idctInto(cp, (mx * cp.h + bx) * 8, (my * cp.v + by) * 8);
            }
          }
        }
        if (restartInterval > 0 && --todo == 0) {
          br.syncRestart();
          for (int c = 0; c < ncomp; ++c) comps[c].dcPred = 0;
          todo = restartInterval;
        }
      }
    }
    return true;
  }

  Bitmap assemble() {
    Bitmap out;
    out.w = width;
    out.h = height;
    out.px.resize(size_t(width) * size_t(height), 0xFFFFFFFFu);
    const Comp& yc = comps[0];
    const bool grey = ncomp == 1;
    for (int y = 0; y < height; ++y) {
      int sy = std::min(yc.ph - 1, int((int64_t(y) * yc.ph) / height));
      for (int x = 0; x < width; ++x) {
        int sx = std::min(yc.pw - 1, int((int64_t(x) * yc.pw) / width));
        int Y = yc.plane[size_t(sy) * size_t(yc.pw) + size_t(sx)];
        int r, g, b;
        if (grey) {
          r = g = b = Y;
        } else {
          const Comp& cb = comps[1];
          const Comp& cr = comps[2];
          int cy = std::min(cb.ph - 1, int((int64_t(y) * cb.ph) / height));
          int cx = std::min(cb.pw - 1, int((int64_t(x) * cb.pw) / width));
          int Cb = cb.plane[size_t(cy) * size_t(cb.pw) + size_t(cx)];
          int ry = std::min(cr.ph - 1, int((int64_t(y) * cr.ph) / height));
          int rx = std::min(cr.pw - 1, int((int64_t(x) * cr.pw) / width));
          int Cr = cr.plane[size_t(ry) * size_t(cr.pw) + size_t(rx)];
          float fy = float(Y), fcb = float(Cb) - 128.0f, fcr = float(Cr) - 128.0f;
          r = int(std::lround(fy + 1.402f * fcr));
          g = int(std::lround(fy - 0.344136f * fcb - 0.714136f * fcr));
          b = int(std::lround(fy + 1.772f * fcb));
        }
        r = std::min(255, std::max(0, r));
        g = std::min(255, std::max(0, g));
        b = std::min(255, std::max(0, b));
        out.px[size_t(y) * size_t(width) + size_t(x)] =
            0xFF000000u | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
      }
    }
    return out;
  }

  Bitmap parse() {
    Bitmap empty;
    if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) {
      fail("not a JPEG file");
      return empty;
    }
    size_t i = 2;
    while (i + 3 < n) {
      if (d[i] != 0xFF) {
        ++i;
        continue;
      }
      uint8_t m = d[i + 1];
      i += 2;
      if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) continue;
      if (m == 0xD9) break;
      if (i + 2 > n) break;
      int len = (int(d[i]) << 8) | d[i + 1];
      if (len < 2 || i + size_t(len) > n) {
        fail("truncated JPEG segment");
        return empty;
      }
      const uint8_t* seg = d + i + 2;
      int slen = len - 2;

      if (m == 0xDB) {
        int k = 0;
        while (k < slen) {
          int pq = seg[k] >> 4, tq = seg[k] & 15;
          ++k;
          if (tq > 3) {
            fail("bad JPEG quantisation table");
            return empty;
          }
          for (int j = 0; j < 64; ++j) {
            if (pq == 0) {
              if (k >= slen) return empty;
              qt[tq][j] = seg[k++];
            } else {
              if (k + 1 >= slen) return empty;
              qt[tq][j] = uint16_t((seg[k] << 8) | seg[k + 1]);
              k += 2;
            }
          }
          qtSet[tq] = true;
        }
      } else if (m == 0xC0 || m == 0xC1) {
        if (slen < 6) {
          fail("truncated JPEG frame header");
          return empty;
        }
        int precision = seg[0];
        height = (seg[1] << 8) | seg[2];
        width = (seg[3] << 8) | seg[4];
        ncomp = seg[5];
        if (precision != 8 || width <= 0 || height <= 0 || ncomp < 1 || ncomp > 4 ||
            slen < 6 + ncomp * 3) {
          fail("unsupported JPEG frame");
          return empty;
        }
        maxH = maxV = 1;
        for (int c = 0; c < ncomp; ++c) {
          Comp& cp = comps[c];
          cp.id = seg[6 + c * 3];
          cp.h = seg[7 + c * 3] >> 4;
          cp.v = seg[7 + c * 3] & 15;
          cp.tq = seg[8 + c * 3];
          if (cp.h < 1 || cp.h > 4 || cp.v < 1 || cp.v > 4) {
            fail("unsupported JPEG subsampling");
            return empty;
          }
          maxH = std::max(maxH, cp.h);
          maxV = std::max(maxV, cp.v);
        }
      } else if (m == 0xC2 || m == 0xC3 || m == 0xC5 || m == 0xC6 || m == 0xC7 ||
                 m == 0xC9 || m == 0xCA || m == 0xCB) {
        fail("progressive or lossless JPEG is not supported");
        return empty;
      } else if (m == 0xC4) {
        int k = 0;
        while (k < slen) {
          if (k + 17 > slen) return empty;
          int tc = seg[k] >> 4, th = seg[k] & 15;
          ++k;
          if (th > 3 || tc > 1) {
            fail("bad JPEG Huffman table");
            return empty;
          }
          const uint8_t* counts = seg + k;
          int total = 0;
          for (int j = 0; j < 16; ++j) total += counts[j];
          k += 16;
          if (k + total > slen || total > 256) {
            fail("bad JPEG Huffman table");
            return empty;
          }
          (tc == 0 ? dc[th] : ac[th]).build(counts, seg + k);
          huffSet[th][tc] = true;
          k += total;
        }
      } else if (m == 0xDD) {
        if (slen >= 2) restartInterval = (seg[0] << 8) | seg[1];
      } else if (m == 0xDA) {
        if (slen < 1) {
          fail("truncated JPEG scan header");
          return empty;
        }
        int ns = seg[0];
        if (slen < 1 + ns * 2 + 3) {
          fail("truncated JPEG scan header");
          return empty;
        }
        for (int c = 0; c < ns; ++c) {
          int id = seg[1 + c * 2];
          int td = seg[2 + c * 2] >> 4;
          int ta = seg[2 + c * 2] & 15;
          for (int cc = 0; cc < ncomp; ++cc)
            if (comps[cc].id == id) {
              comps[cc].td = td;
              comps[cc].ta = ta;
            }
        }
        if (width == 0 || height == 0 || ncomp == 0) {
          fail("JPEG frame header missing");
          return empty;
        }
        if (!decodeScan(i + size_t(len))) return empty;
        Bitmap out = assemble();
        gError.clear();
        return out;
      }
      i += size_t(len);
    }
    fail("no JPEG image data found");
    return empty;
  }
};

Bitmap decodeJpeg(const uint8_t* d, size_t n) {
  JpegDecoder dec;
  dec.d = d;
  dec.n = n;
  return dec.parse();
}

// ------------------------------------------------------------------- BMP ----

Bitmap decodeBmp(const uint8_t* d, size_t n) {
  Bitmap out;
  if (n < 54 || d[0] != 'B' || d[1] != 'M') {
    fail("not a BMP file");
    return out;
  }
  uint32_t dataOff = le32(d + 10);
  uint32_t hdrSize = le32(d + 14);
  int32_t w = int32_t(le32(d + 18));
  int32_t h = int32_t(le32(d + 22));
  int bpp = le16(d + 28);
  uint32_t comp = le32(d + 30);
  if (hdrSize < 40 || comp != 0 || (bpp != 24 && bpp != 32)) {
    fail("unsupported BMP variant");
    return out;
  }
  bool topDown = h < 0;
  if (topDown) h = -h;
  if (w <= 0 || h <= 0 || w > 20000 || h > 20000) {
    fail("invalid BMP size");
    return out;
  }
  size_t stride = ((size_t(w) * size_t(bpp) + 31) / 32) * 4;
  if (dataOff + stride * size_t(h) > n) {
    fail("truncated BMP data");
    return out;
  }
  out.w = w;
  out.h = h;
  out.px.resize(size_t(w) * size_t(h));
  for (int y = 0; y < h; ++y) {
    int sy = topDown ? y : h - 1 - y;
    const uint8_t* row = d + dataOff + size_t(sy) * stride;
    for (int x = 0; x < w; ++x) {
      const uint8_t* s = row + size_t(x) * size_t(bpp / 8);
      uint8_t a = bpp == 32 ? s[3] : 255;
      if (bpp == 32 && a == 0) a = 255;
      out.px[size_t(y) * size_t(w) + size_t(x)] = (uint32_t(a) << 24) |
                                                 (uint32_t(s[2]) << 16) |
                                                 (uint32_t(s[1]) << 8) | s[0];
    }
  }
  gError.clear();
  return out;
}

}  // namespace

Bitmap decodeImageData(const uint8_t* data, size_t size) {
  gError.clear();
  if (!data || size < 4) {
    fail("empty image file");
    return Bitmap();
  }
  if (size >= 8 && data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' &&
      data[3] == 'G') {
    return decodePng(data, size);
  }
  if (data[0] == 0xFF && data[1] == 0xD8) return decodeJpeg(data, size);
  if (data[0] == 'B' && data[1] == 'M') return decodeBmp(data, size);
  fail("unsupported image format");
  return Bitmap();
}

Bitmap loadImageFile(const std::string& path) {
  gError.clear();
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    fail("file not found");
    return Bitmap();
  }
  std::fseek(f, 0, SEEK_END);
  long len = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (len <= 0 || len > 96 * 1024 * 1024) {
    std::fclose(f);
    fail("image file is empty or too large");
    return Bitmap();
  }
  std::vector<uint8_t> data(size_t(len), 0);
  size_t got = std::fread(data.data(), 1, data.size(), f);
  std::fclose(f);
  if (got != data.size()) {
    fail("could not read the image file");
    return Bitmap();
  }
  return decodeImageData(data.data(), data.size());
}

const std::string& lastImageError() { return gError; }

}  // namespace ma

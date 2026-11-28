// Minimal PNG writer (stored deflate blocks) used for headless snapshots.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace ma {

namespace pngdetail {
inline uint32_t crcTable(uint32_t n) {
  uint32_t c = n;
  for (int k = 0; k < 8; ++k)
    c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
  return c;
}

inline uint32_t crc32(const uint8_t* data, size_t len, uint32_t crc = 0) {
  crc = ~crc;
  for (size_t i = 0; i < len; ++i)
    crc = crcTable((crc ^ data[i]) & 0xFF) ^ (crc >> 8);
  return ~crc;
}

inline void be32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t(v >> 24));
  out.push_back(uint8_t(v >> 16));
  out.push_back(uint8_t(v >> 8));
  out.push_back(uint8_t(v));
}

inline void chunk(std::vector<uint8_t>& out, const char* type,
                  const std::vector<uint8_t>& data) {
  be32(out, uint32_t(data.size()));
  size_t start = out.size();
  out.insert(out.end(), type, type + 4);
  out.insert(out.end(), data.begin(), data.end());
  uint32_t crc = crc32(out.data() + start, out.size() - start);
  be32(out, crc);
}
}  // namespace pngdetail

// framebuffer is 0xAARRGGBB, opaque.
inline bool writePng(const std::string& path, const uint32_t* px, int w, int h) {
  using namespace pngdetail;
  if (w <= 0 || h <= 0) return false;

  // Raw scanlines: filter byte 0 + RGB triples.
  std::vector<uint8_t> raw;
  raw.reserve(size_t(h) * (size_t(w) * 3 + 1));
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);
    for (int x = 0; x < w; ++x) {
      uint32_t v = px[size_t(y) * size_t(w) + size_t(x)];
      raw.push_back(uint8_t((v >> 16) & 0xFF));
      raw.push_back(uint8_t((v >> 8) & 0xFF));
      raw.push_back(uint8_t(v & 0xFF));
    }
  }

  std::vector<uint8_t> z;
  z.push_back(0x78);
  z.push_back(0x01);
  size_t pos = 0;
  while (pos < raw.size()) {
    size_t n = std::min<size_t>(65535, raw.size() - pos);
    bool last = (pos + n >= raw.size());
    z.push_back(last ? 1 : 0);
    z.push_back(uint8_t(n & 0xFF));
    z.push_back(uint8_t(n >> 8));
    z.push_back(uint8_t(~n & 0xFF));
    z.push_back(uint8_t((~n >> 8) & 0xFF));
    z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
    pos += n;
  }
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < raw.size(); ++i) {
    a = (a + raw[i]) % 65521;
    b = (b + a) % 65521;
  }
  uint32_t adler = (b << 16) | a;
  be32(z, adler);

  std::vector<uint8_t> out;
  const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  out.insert(out.end(), sig, sig + 8);

  std::vector<uint8_t> ihdr;
  be32(ihdr, uint32_t(w));
  be32(ihdr, uint32_t(h));
  ihdr.push_back(8);  // bit depth
  ihdr.push_back(2);  // colour type: truecolour
  ihdr.push_back(0);
  ihdr.push_back(0);
  ihdr.push_back(0);
  chunk(out, "IHDR", ihdr);
  chunk(out, "IDAT", z);
  chunk(out, "IEND", {});

  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  size_t wrote = std::fwrite(out.data(), 1, out.size(), f);
  std::fclose(f);
  return wrote == out.size();
}

}  // namespace ma

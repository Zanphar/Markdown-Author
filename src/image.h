// Markdown Author — image decoding (PNG, JPEG, BMP) with no external libraries.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ma {

struct Bitmap {
  int w = 0, h = 0;
  std::vector<uint32_t> px;  // 0xAARRGGBB

  bool empty() const { return w <= 0 || h <= 0 || px.empty(); }
};

// Decodes a PNG, baseline JPEG or BMP image held in memory.
Bitmap decodeImageData(const uint8_t* data, size_t size);

// Reads and decodes an image file.
Bitmap loadImageFile(const std::string& path);

// Human readable reason for the last failed decode ("" when it succeeded).
const std::string& lastImageError();

}  // namespace ma

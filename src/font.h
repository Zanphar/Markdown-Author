// Markdown Author — TrueType font engine.
// Parses TrueType/OpenType ("glyf") fonts, flattens outlines and rasterizes
// them with 4x4 supersampling. No external dependencies.
#pragma once

#include "core.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace ma {

struct GlyphImage {
  int w = 0, h = 0;        // coverage bitmap size in px
  int xoff = 0, yoff = 0;  // bitmap top-left relative to pen position / baseline
  int stride = 0;
  std::vector<uint8_t> cov;

  bool empty() const { return w <= 0 || h <= 0; }
};

struct FaceStyle {
  bool bold = false;
  bool italic = false;
};

class Face {
 public:
  bool loadFile(const std::string& path, FaceStyle want = {});
  bool loadMemory(std::vector<uint8_t> bytes, FaceStyle want = {});

  bool valid() const { return ok_; }
  bool bold() const { return style_.bold; }
  bool italic() const { return style_.italic; }
  const std::string& family() const { return family_; }

  float ascentPx(float px) const { return hheaAsc_ * px; }
  float descentPx(float px) const { return -hheaDesc_ * px; }
  float lineGapPx(float px) const { return hheaGap_ > 0 ? hheaGap_ * px : 0.0f; }
  float capHeightPx(float px) const;
  float xHeightPx(float px) const;

  float measure(const std::string& utf8, float px) const;
  float advanceOf(char32_t cp, float px) const;
  bool hasGlyph(char32_t cp) const;

  // Cached rasterized glyph. `slant` > 0 applies a synthetic italic shear.
  const GlyphImage& image(char32_t cp, float px, float slant = 0.0f) const;

  static std::vector<std::string> defaultSansCandidates();
  static std::vector<std::string> defaultMonoCandidates();

 private:
  struct Contour {
    std::vector<Point> pts;
  };
  bool parse(size_t base);
  int glyphIndex(char32_t cp) const;
  int advanceUnits(int gid) const;
  bool glyphOutline(int gid, const float m[6], std::vector<Contour>& out,
                    int depth, float tol) const;
  std::string readName(int nameId) const;

  std::vector<uint8_t> data_;
  bool ok_ = false;
  FaceStyle style_;
  std::string family_;

  uint32_t gOff = 0, lOff = 0, hOff = 0, mOff = 0, xOff = 0, cOff = 0;
  uint32_t nOff = 0, oOff = 0, hhOff = 0;
  int numGlyphs_ = 0, unitsPerEm_ = 1000, locFormat_ = 0, numHMetrics_ = 0;
  int cmapFormat_ = 0;
  uint32_t cmapSub_ = 0;
  float hheaAsc_ = 0.8f, hheaDesc_ = -0.2f, hheaGap_ = 0.0f;
  mutable std::unordered_map<uint64_t, GlyphImage> cache_;
};

struct TextStyle {
  const Face* face = nullptr;
  float size = 14.0f;
  bool italic = false;  // synthetic slant when face is upright
  float bold = 0.0f;    // synthetic extra weight offset in px
  float letterSpacing = 0.0f;
};

float measureText(const TextStyle& st, const std::string& utf8);
float drawText(Canvas& cv, const TextStyle& st, float x, float baselineY,
               const std::string& utf8, Color color);

struct FontFamily {
  Face upright, boldFace, italicFace, boldItalicFace;
  bool hasBold = false, hasItalic = false, hasBoldItalic = false;

  bool load(const std::vector<std::string>& regular,
            const std::vector<std::string>& bold = {},
            const std::vector<std::string>& italic = {},
            const std::vector<std::string>& boldItalic = {});

  TextStyle resolve(bool bold, bool italic, float px) const;
};

struct Fonts {
  FontFamily sans, mono;
  bool load();
  TextStyle ui(float px) const { return sans.resolve(false, false, px); }
  TextStyle uiBold(float px) const { return sans.resolve(true, false, px); }
  TextStyle code(float px) const { return mono.resolve(false, false, px); }
  TextStyle codeBold(float px) const { return mono.resolve(true, false, px); }
};

}  // namespace ma

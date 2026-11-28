// Markdown Author — UTF-8 text buffer with line/column helpers.
#pragma once

#include <string>
#include <vector>

#include "core.h"

namespace ma {

class TextBuffer {
 public:
  const std::string& text() const { return t_; }

  void setText(std::string s) {
    t_ = std::move(s);
    normalize();
  }

  void normalize() {
    std::string out;
    out.reserve(t_.size());
    for (size_t i = 0; i < t_.size(); ++i) {
      char c = t_[i];
      if (c == '\r') {
        if (i + 1 < t_.size() && t_[i + 1] == '\n') continue;
        out.push_back('\n');
      } else if (c == '\0') {
        continue;
      } else {
        out.push_back(c);
      }
    }
    t_.swap(out);
  }

  size_t size() const { return t_.size(); }

  void insert(size_t pos, const std::string& s) {
    if (pos > t_.size()) pos = t_.size();
    t_.insert(pos, s);
  }
  void erase(size_t pos, size_t len) {
    if (pos > t_.size()) return;
    if (pos + len > t_.size()) len = t_.size() - pos;
    t_.erase(pos, len);
  }
  std::string substr(size_t pos, size_t len) const {
    if (pos > t_.size()) return {};
    return t_.substr(pos, len);
  }

  size_t lineStart(size_t pos) const {
    pos = std::min(pos, t_.size());
    if (pos > 0 && (pos == t_.size() || t_[pos] != '\n')) {
      // walk back
    }
    size_t i = pos;
    while (i > 0 && t_[i - 1] != '\n') --i;
    return i;
  }

  size_t lineEnd(size_t pos) const {
    size_t i = std::min(pos, t_.size());
    while (i < t_.size() && t_[i] != '\n') ++i;
    return i;
  }

  size_t nextLineStart(size_t pos) const {
    size_t e = lineEnd(pos);
    return e < t_.size() ? e + 1 : t_.size();
  }

  size_t prevLineStart(size_t pos) const {
    size_t s = lineStart(pos);
    if (s == 0) return 0;
    return lineStart(s - 1);
  }

  int lineOf(size_t pos) const {
    int line = 0;
    size_t n = std::min(pos, t_.size());
    for (size_t i = 0; i < n; ++i)
      if (t_[i] == '\n') ++line;
    return line;
  }

  size_t lineStartOf(int line) const {
    size_t pos = 0;
    int l = 0;
    while (l < line && pos < t_.size()) {
      size_t e = lineEnd(pos);
      if (e >= t_.size()) return t_.size();
      pos = e + 1;
      ++l;
    }
    return std::min(pos, t_.size());
  }

  int lineCount() const {
    int n = 1;
    for (char c : t_)
      if (c == '\n') ++n;
    return n;
  }

  int columnOf(size_t pos) const {
    size_t s = lineStart(pos);
    int col = 1;
    size_t i = s;
    while (i < pos && i < t_.size()) {
      i = utf8Next(t_, i);
      ++col;
    }
    return col;
  }

  size_t clampPos(size_t pos) const { return std::min(pos, t_.size()); }

  // Word/character statistics for the status bar.
  void stats(int& words, int& chars, int& lines) const {
    chars = int(utf8Length(t_));
    lines = lineCount();
    words = 0;
    bool inWord = false;
    size_t i = 0;
    while (i < t_.size()) {
      char32_t cp = utf8Decode(t_, i);
      bool sep = cp == ' ' || cp == '\t' || cp == '\n';
      if (!sep && !inWord) {
        ++words;
        inWord = true;
      } else if (sep) {
        inWord = false;
      }
    }
  }

 private:
  std::string t_;
};

}  // namespace ma

#include "markdown.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

#include "core.h"

namespace ma {

std::vector<std::string> splitRow(const std::string& line);

namespace {

bool isSpace(char c) { return c == ' ' || c == '\t'; }
bool isBlank(const std::string& s) {
  for (char c : s)
    if (!isSpace(c)) return false;
  return true;
}
int indentOf(const std::string& s) {
  int n = 0;
  for (char c : s) {
    if (c == ' ') ++n;
    else if (c == '\t') n += 4 - (n % 4);
    else break;
  }
  return n;
}
std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && isSpace(s[a])) ++a;
  while (b > a && isSpace(s[b - 1])) --b;
  return s.substr(a, b - a);
}
std::string expandTabs(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 8);
  int col = 0;
  for (char c : s) {
    if (c == '\t') {
      int n = 4 - (col % 4);
      out.append(size_t(n), ' ');
      col += n;
    } else {
      out.push_back(c);
      ++col;
    }
  }
  return out;
}
std::string lower(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return s;
}

bool isThematicBreak(const std::string& line) {
  int ind = indentOf(line);
  if (ind > 3) return false;
  char ch = 0;
  int count = 0;
  for (size_t i = size_t(ind); i < line.size(); ++i) {
    char c = line[i];
    if (c == ' ' || c == '\t') continue;
    if (!ch) {
      if (c != '*' && c != '-' && c != '_') return false;
      ch = c;
    }
    if (c != ch) return false;
    ++count;
  }
  return count >= 3;
}

struct Fence {
  bool ok = false;
  char ch = 0;
  int len = 0;
  int indent = 0;
  std::string info;
};

Fence fenceOf(const std::string& line) {
  Fence f;
  int ind = indentOf(line);
  if (ind > 3) return f;
  size_t i = size_t(ind);
  if (i >= line.size()) return f;
  char c = line[i];
  if (c != '`' && c != '~') return f;
  int n = 0;
  while (i + size_t(n) < line.size() && line[i + size_t(n)] == c) ++n;
  if (n < 3) return f;
  f.ok = true;
  f.ch = c;
  f.len = n;
  f.indent = ind;
  f.info = trim(line.substr(i + size_t(n)));
  return f;
}

bool isFenceClose(const std::string& line, const Fence& open) {
  int ind = indentOf(line);
  if (ind > 3) return false;
  size_t i = size_t(ind);
  int n = 0;
  while (i + size_t(n) < line.size() && line[i + size_t(n)] == open.ch) ++n;
  if (n < open.len) return false;
  for (size_t k = i + size_t(n); k < line.size(); ++k)
    if (!isSpace(line[k])) return false;
  return true;
}

struct ListMarker {
  bool ok = false;
  bool ordered = false;
  int number = 1;
  int indent = 0;
  int contentIndent = 0;  // column where content starts
  char bullet = '-';
};

ListMarker listMarkerOf(const std::string& line) {
  ListMarker m;
  int ind = indentOf(line);
  if (ind > 3) return m;
  size_t i = size_t(ind);
  if (i >= line.size()) return m;
  char c = line[i];
  if (c == '-' || c == '*' || c == '+') {
    if (i + 1 < line.size() && !isSpace(line[i + 1])) return m;
    m.ok = true;
    m.bullet = c;
    m.indent = ind;
    size_t p = i + 1;
    int spaces = 0;
    while (p < line.size() && isSpace(line[p]) && spaces < 8) {
      ++p;
      ++spaces;
    }
    m.contentIndent = int(p);
    return m;
  }
  if (c >= '0' && c <= '9') {
    size_t p = i;
    int num = 0;
    int digits = 0;
    while (p < line.size() && line[p] >= '0' && line[p] <= '9' && digits < 9) {
      num = num * 10 + (line[p] - '0');
      ++p;
      ++digits;
    }
    if (p >= line.size()) return m;
    if (line[p] != '.' && line[p] != ')') return m;
    ++p;
    if (p < line.size() && !isSpace(line[p])) return m;
    m.ok = true;
    m.ordered = true;
    m.number = num;
    m.indent = ind;
    while (p < line.size() && isSpace(line[p])) ++p;
    m.contentIndent = int(p);
    return m;
  }
  return m;
}

bool startsBlock(const std::string& line) {
  if (isBlank(line)) return true;
  int ind = indentOf(line);
  if (ind >= 4) return false;
  std::string t = line.substr(size_t(ind));
  if (t.empty()) return false;
  if (t[0] == '#') {
    size_t h = t.find_first_not_of('#');
    if (h != std::string::npos && h <= 6 && (h >= t.size() || isSpace(t[h])))
      return true;
    if (h == std::string::npos) return true;
  }
  if (t[0] == '>') return true;
  if (t[0] == '`' || t[0] == '~') {
    if (fenceOf(line).ok) return true;
  }
  if (listMarkerOf(line).ok) return true;
  if (isThematicBreak(line)) return true;
  return false;
}

std::string unescape(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\\' && i + 1 < s.size() &&
        std::strchr("\\`*_{}[]()#+-.!<>|~\"'$", s[i + 1])) {
      out.push_back(s[i + 1]);
      ++i;
    } else if (s[i] == '&') {
      size_t semi = s.find(';', i);
      if (semi != std::string::npos && semi - i <= 10) {
        std::string ent = s.substr(i + 1, semi - i - 1);
        std::string e = lower(ent);
        const char* rep = nullptr;
        if (e == "amp") rep = "&";
        else if (e == "lt") rep = "<";
        else if (e == "gt") rep = ">";
        else if (e == "quot") rep = "\"";
        else if (e == "apos") rep = "'";
        else if (e == "nbsp") rep = " ";
        else if (e == "copy") rep = "\xC2\xA9";
        else if (e == "mdash") rep = "\xE2\x80\x94";
        else if (e == "ndash") rep = "\xE2\x80\x93";
        else if (e == "hellip") rep = "\xE2\x80\xA6";
        else if (e == "rarr") rep = "\xE2\x86\x92";
        else if (e == "larr") rep = "\xE2\x86\x90";
        else if (e.size() > 1 && (e[0] == '#') ) {
          unsigned long cp = 0;
          if (e.size() > 2 && (e[1] == 'x' || e[1] == 'X'))
            cp = std::strtoul(e.c_str() + 2, nullptr, 16);
          else
            cp = std::strtoul(e.c_str() + 1, nullptr, 10);
          if (cp > 0 && cp < 0x110000) {
            std::string u;
            utf8Encode(char32_t(cp), u);
            out += u;
            i = semi;
            continue;
          }
        }
        if (rep) {
          out += rep;
          i = semi;
          continue;
        }
      }
      out.push_back(s[i]);
    } else {
      out.push_back(s[i]);
    }
  }
  return out;
}

// ------------------------------------------------------------- inline pass ---

bool findCodeClose(const std::string& s, size_t from, int runLen, size_t& closePos) {
  size_t i = from;
  while (i < s.size()) {
    if (s[i] == '`') {
      int n = 0;
      while (i + size_t(n) < s.size() && s[i + size_t(n)] == '`') ++n;
      if (n == runLen) {
        closePos = i;
        return true;
      }
      i += size_t(n);
      continue;
    }
    ++i;
  }
  return false;
}

// Finds a closing delimiter run for emphasis at the same nesting level.
bool findEmphClose(const std::string& s, size_t from, char ch, int need,
                   size_t& pos) {
  size_t i = from;
  while (i < s.size()) {
    char c = s[i];
    if (c == '\\') {
      i += 2;
      continue;
    }
    if (c == '`') {
      int n = 0;
      while (i + size_t(n) < s.size() && s[i + size_t(n)] == '`') ++n;
      size_t close;
      if (findCodeClose(s, i + size_t(n), n, close)) {
        i = close + size_t(n);
      } else {
        i += size_t(n);
      }
      continue;
    }
    if (c == '[') {
      // Skip over links so their emphasis does not leak out.
      int depth = 1;
      size_t j = i + 1;
      while (j < s.size() && depth > 0) {
        if (s[j] == '\\') {
          j += 2;
          continue;
        }
        if (s[j] == '[') ++depth;
        if (s[j] == ']') --depth;
        ++j;
      }
      i = j;
      continue;
    }
    if (c == ch) {
      int n = 0;
      while (i + size_t(n) < s.size() && s[i + size_t(n)] == ch) ++n;
      bool prevSpace = (i == 0) || isSpace(s[i - 1]);
      bool nextSpace = (i + size_t(n) >= s.size()) || isSpace(s[i + size_t(n)]);
      bool canClose = !prevSpace;
      if (ch == '_' && i + size_t(n) < s.size() &&
          (std::isalnum((unsigned char)s[i + size_t(n)]) || s[i + size_t(n)] == '_'))
        canClose = false;
      if (canClose && int(n) >= need) {
        pos = i;
        return true;
      }
      (void)nextSpace;
      i += size_t(n);
      continue;
    }
    ++i;
  }
  return false;
}

bool parseInlineDestination(const std::string& s, size_t i, size_t& end,
                            std::string& dest, std::string& title) {
  // s[i] == '('
  size_t j = i + 1;
  while (j < s.size() && isSpace(s[j])) ++j;
  dest.clear();
  title.clear();
  if (j < s.size() && s[j] == '<') {
    size_t close = s.find('>', j);
    if (close == std::string::npos) return false;
    dest = s.substr(j + 1, close - j - 1);
    j = close + 1;
  } else {
    int depth = 0;
    size_t start = j;
    while (j < s.size()) {
      char c = s[j];
      if (c == '\\') {
        j += 2;
        continue;
      }
      if (c == '(') ++depth;
      if (c == ')') {
        if (depth == 0) break;
        --depth;
      }
      if (isSpace(c) && depth == 0) break;
      ++j;
    }
    dest = s.substr(start, j - start);
  }
  while (j < s.size() && isSpace(s[j])) ++j;
  if (j < s.size() && (s[j] == '"' || s[j] == '\'' || s[j] == '(')) {
    char quote = s[j] == '(' ? ')' : s[j];
    size_t close = s.find(quote, j + 1);
    if (close == std::string::npos) return false;
    title = s.substr(j + 1, close - j - 1);
    j = close + 1;
    while (j < s.size() && isSpace(s[j])) ++j;
  }
  if (j >= s.size() || s[j] != ')') return false;
  end = j + 1;
  dest = unescape(dest);
  title = unescape(title);
  return true;
}

void parseInlineText(const std::string& s, std::vector<Inline>& out);

void appendText(std::vector<Inline>& out, const std::string& t) {
  if (t.empty()) return;
  if (!out.empty() && out.back().kind == InlineKind::Text) {
    out.back().text += t;
    return;
  }
  out.push_back(Inline::lit(t));
}

struct RefDef {
  std::string href;
  std::string title;
};

// Link reference definitions active for the current parse.
const std::unordered_map<std::string, RefDef>*& currentRefs() {
  static const std::unordered_map<std::string, RefDef>* refs = nullptr;
  return refs;
}

class Parser {
 public:
  std::vector<std::string> lines;
  std::unordered_map<std::string, RefDef> refs;

  void parseBlocks(size_t from, size_t to, std::vector<Block>& out, int depth);
};

void collectRefs(Parser& p, size_t from, size_t to) {
  for (size_t i = from; i < to; ++i) {
    std::string t = trim(p.lines[i]);
    if (t.size() < 4 || t[0] != '[') continue;
    size_t close = t.find(']');
    if (close == std::string::npos || close + 1 >= t.size() || t[close + 1] != ':')
      continue;
    std::string label = lower(trim(t.substr(1, close - 1)));
    if (label.empty()) continue;
    std::string rest = trim(t.substr(close + 2));
    if (rest.empty()) continue;
    RefDef def;
    std::string title;
    if (!rest.empty() && rest[0] == '<') {
      size_t e = rest.find('>');
      if (e == std::string::npos) continue;
      def.href = rest.substr(1, e - 1);
      rest = trim(rest.substr(e + 1));
    } else {
      size_t sp = rest.find_first_of(" \t");
      def.href = sp == std::string::npos ? rest : rest.substr(0, sp);
      rest = sp == std::string::npos ? std::string() : trim(rest.substr(sp));
    }
    if (!rest.empty() && (rest[0] == '"' || rest[0] == '\'')) {
      size_t e = rest.find(rest[0], 1);
      if (e != std::string::npos) def.title = rest.substr(1, e - 1);
    }
    p.refs[label] = def;
  }
}

std::string linkLabel(const std::string& s) { return lower(trim(s)); }

void parseInlineText(const std::string& s, std::vector<Inline>& out) {
  size_t i = 0;
  std::string buffer;
  auto flush = [&]() {
    if (!buffer.empty()) {
      appendText(out, unescape(buffer));
      buffer.clear();
    }
  };

  while (i < s.size()) {
    char c = s[i];

    if (c == '\\' && i + 1 < s.size()) {
      char n = s[i + 1];
      if (n == '\n') {
        flush();
        out.push_back(Inline{InlineKind::HardBreak});
        i += 2;
        continue;
      }
      if (std::strchr("\\`*_{}[]()#+-.!<>|~\"'$", n)) {
        buffer.push_back(n);
        i += 2;
        continue;
      }
    }

    if (c == '\n') {
      bool hard = buffer.size() >= 2 && buffer[buffer.size() - 1] == ' ' &&
                  buffer[buffer.size() - 2] == ' ';
      if (hard) {
        while (!buffer.empty() && buffer.back() == ' ') buffer.pop_back();
      }
      flush();
      out.push_back(Inline{hard ? InlineKind::HardBreak : InlineKind::SoftBreak});
      ++i;
      continue;
    }

    if (c == '`') {
      int n = 0;
      while (i + size_t(n) < s.size() && s[i + size_t(n)] == '`') ++n;
      size_t close;
      if (findCodeClose(s, i + size_t(n), n, close)) {
        flush();
        Inline in;
        in.kind = InlineKind::Code;
        in.text = s.substr(i + size_t(n), close - (i + size_t(n)));
        // CommonMark: strip one space on each side when both present.
        if (in.text.size() >= 2 && in.text.front() == ' ' && in.text.back() == ' ' &&
            in.text.find_first_not_of(' ') != std::string::npos)
          in.text = in.text.substr(1, in.text.size() - 2);
        out.push_back(std::move(in));
        i = close + size_t(n);
        continue;
      }
      buffer.append(size_t(n), '`');
      i += size_t(n);
      continue;
    }

    if (c == '!' && i + 1 < s.size() && s[i + 1] == '[') {
      size_t close = s.find(']', i + 2);
      if (close != std::string::npos) {
        std::string alt = s.substr(i + 2, close - i - 2);
        if (close + 1 < s.size() && s[close + 1] == '(') {
          size_t end;
          std::string dest, title;
          if (parseInlineDestination(s, close + 1, end, dest, title)) {
            flush();
            Inline in;
            in.kind = InlineKind::Image;
            in.text = alt;
            in.href = dest;
            in.title = title;
            out.push_back(std::move(in));
            i = end;
            continue;
          }
        }
      }
    }

    if (c == '[') {
      size_t close = s.find(']', i + 1);
      if (close != std::string::npos) {
        std::string label = s.substr(i + 1, close - i - 1);
        // inline link
        if (close + 1 < s.size() && s[close + 1] == '(') {
          size_t end;
          std::string dest, title;
          if (parseInlineDestination(s, close + 1, end, dest, title)) {
            flush();
            Inline in;
            in.kind = InlineKind::Link;
            in.href = dest;
            in.title = title;
            parseInlineText(label, in.kids);
            out.push_back(std::move(in));
            i = end;
            continue;
          }
        }
        // reference link
        std::string refLabel = label;
        size_t after = close + 1;
        if (after < s.size() && s[after] == '[') {
          size_t c2 = s.find(']', after + 1);
          if (c2 != std::string::npos) {
            std::string explicitLabel = s.substr(after + 1, c2 - after - 1);
            if (!trim(explicitLabel).empty()) refLabel = explicitLabel;
            after = c2 + 1;
          }
        }
        if (!refLabel.empty() && currentRefs()) {
          auto it = currentRefs()->find(linkLabel(refLabel));
          if (it != currentRefs()->end()) {
            flush();
            Inline in;
            in.kind = InlineKind::Link;
            in.href = it->second.href;
            in.title = it->second.title;
            parseInlineText(label, in.kids);
            out.push_back(std::move(in));
            i = after;
            continue;
          }
        }
      }
    }

    if (c == '<') {
      size_t close = s.find('>', i + 1);
      if (close != std::string::npos) {
        std::string inner = s.substr(i + 1, close - i - 1);
        std::string low = lower(inner);
        if (low.rfind("http://", 0) == 0 || low.rfind("https://", 0) == 0 ||
            low.rfind("mailto:", 0) == 0 || low.rfind("ftp://", 0) == 0) {
          flush();
          Inline in;
          in.kind = InlineKind::Link;
          in.href = inner;
          in.kids.push_back(Inline::lit(inner.rfind("mailto:", 0) == 0
                                            ? inner.substr(7)
                                            : inner));
          out.push_back(std::move(in));
          i = close + 1;
          continue;
        }
        // Autolink-ish bare email
        if (inner.find('@') != std::string::npos &&
            inner.find(' ') == std::string::npos) {
          flush();
          Inline in;
          in.kind = InlineKind::Link;
          in.href = "mailto:" + inner;
          in.kids.push_back(Inline::lit(inner));
          out.push_back(std::move(in));
          i = close + 1;
          continue;
        }
        // Raw HTML tag: keep as literal text.
        buffer.append(s, i, close - i + 1);
        i = close + 1;
        continue;
      }
    }

    if (c == '*' || c == '_') {
      int run = 0;
      while (i + size_t(run) < s.size() && s[i + size_t(run)] == c) ++run;
      bool prevWord = i > 0 &&
                      (std::isalnum((unsigned char)s[i - 1]) || s[i - 1] == c);
      bool canOpen = !prevWord && i + size_t(run) < s.size() &&
                     !isSpace(s[i + size_t(run)]);
      if (c == '_' && prevWord) canOpen = false;
      if (canOpen) {
        int want = run >= 2 ? 2 : 1;
        if (run >= 3) want = 3;
        size_t closePos;
        if (findEmphClose(s, i + size_t(run), c, want, closePos)) {
          int closeRun = 1;
          while (closePos + size_t(closeRun) < s.size() &&
                 s[closePos + size_t(closeRun)] == c)
            ++closeRun;
          int use = std::min(want, closeRun);
          bool both = use >= 3;
          flush();
          std::string inner = s.substr(i + size_t(use), closePos - (i + size_t(use)));
          Inline in;
          if (both) {
            // ***text*** renders as emphasis around strong.
            Inline strong;
            strong.kind = InlineKind::Strong;
            parseInlineText(inner, strong.kids);
            in.kind = InlineKind::Em;
            in.kids.push_back(std::move(strong));
          } else {
            in.kind = use >= 2 ? InlineKind::Strong : InlineKind::Em;
            parseInlineText(inner, in.kids);
          }
          out.push_back(std::move(in));
          i = closePos + size_t(use);
          continue;
        }
      }
      buffer.append(s, i, size_t(run));
      i += size_t(run);
      continue;
    }

    if (c == '~' && i + 1 < s.size() && s[i + 1] == '~') {
      size_t closePos;
      if (findEmphClose(s, i + 2, '~', 2, closePos)) {
        flush();
        Inline in;
        in.kind = InlineKind::Strike;
        parseInlineText(s.substr(i + 2, closePos - i - 2), in.kids);
        out.push_back(std::move(in));
        i = closePos + 2;
        continue;
      }
    }

    if (c == '\r') {
      ++i;
      continue;
    }

    if (c == '&') {
      size_t semi = s.find(';', i);
      if (semi != std::string::npos && semi - i <= 10) {
        std::string ent = s.substr(i, semi - i + 1);
        std::string u = unescape(ent);
        if (u != ent) {
          buffer += u;
          i = semi + 1;
          continue;
        }
      }
    }

    if (c == '\v' || c == '\f') {
      ++i;
      continue;
    }

    buffer.push_back(c);
    ++i;
  }
  flush();
}

void Parser::parseBlocks(size_t from, size_t to, std::vector<Block>& out,
                         int depth) {
  if (depth > 12) return;
  size_t i = from;
  while (i < to) {
    std::string line = lines[i];
    if (isBlank(line)) {
      ++i;
      continue;
    }
    int ind = indentOf(line);

    // Fenced code
    Fence f = fenceOf(line);
    if (f.ok) {
      Block b;
      b.kind = BlockKind::Code;
      b.lang = f.info;
      size_t j = i + 1;
      while (j < to && !isFenceClose(lines[j], f)) {
        std::string l = lines[j];
        int strip = std::min<int>(f.indent, indentOf(l));
        b.literal += l.substr(size_t(strip));
        b.literal += "\n";
        ++j;
      }
      out.push_back(std::move(b));
      i = (j < to) ? j + 1 : j;
      continue;
    }

    // ATX heading
    {
      std::string t = trim(line);
      if (!t.empty() && t[0] == '#') {
        int h = 0;
        while (h < int(t.size()) && t[size_t(h)] == '#') ++h;
        if (h <= 6 && (h >= int(t.size()) || isSpace(t[size_t(h)]))) {
          std::string text = trim(t.substr(size_t(h)));
          // strip closing hashes
          size_t endPos = text.size();
          while (endPos > 0 && (text[endPos - 1] == '#' || isSpace(text[endPos - 1])))
            --endPos;
          while (endPos < text.size() && text[endPos] == '#') ++endPos;
          text = text.substr(0, endPos);
          Block b;
          b.kind = BlockKind::Heading;
          b.level = h;
          parseInlineText(trim(text), b.inlines);
          out.push_back(std::move(b));
          ++i;
          continue;
        }
      }
    }

    // Thematic break
    if (isThematicBreak(line)) {
      Block b;
      b.kind = BlockKind::Rule;
      out.push_back(std::move(b));
      ++i;
      continue;
    }

    // Blockquote
    if (ind < 4 && line[size_t(ind)] == '>') {
      std::vector<std::string> inner;
      size_t j = i;
      while (j < to) {
        std::string l = lines[j];
        int li = indentOf(l);
        if (li < 4 && li < int(l.size()) && l[size_t(li)] == '>') {
          std::string content = l.substr(size_t(li) + 1);
          if (!content.empty() && content[0] == ' ') content = content.substr(1);
          inner.push_back(content);
          ++j;
          continue;
        }
        if (isBlank(l)) break;
        // lazy continuation
        if (!inner.empty() && !startsBlock(l)) {
          inner.push_back(l);
          ++j;
          continue;
        }
        break;
      }
      Parser sub;
      sub.lines = inner;
      sub.refs = refs;
      Block b;
      b.kind = BlockKind::Quote;
      sub.parseBlocks(0, inner.size(), b.children, depth + 1);
      out.push_back(std::move(b));
      i = j;
      continue;
    }

    // List
    {
      ListMarker lm = listMarkerOf(line);
      if (lm.ok) {
        Block list;
        list.kind = BlockKind::List;
        list.ordered = lm.ordered;
        list.listStart = lm.number;
        bool loose = false;
        size_t j = i;
        while (j < to) {
          ListMarker cur = listMarkerOf(lines[j]);
          if (!cur.ok || cur.ordered != list.ordered) break;
          if (cur.indent >= lm.indent + 4) break;
          std::vector<std::string> item;
          std::string first = lines[j].substr(std::min<size_t>(size_t(cur.contentIndent),
                                                             lines[j].size()));
          item.push_back(first);
          size_t k = j + 1;
          bool sawBlank = false;
          while (k < to) {
            std::string l = lines[k];
            if (isBlank(l)) {
              size_t nk = k + 1;
              if (nk < to && indentOf(lines[nk]) >= cur.contentIndent) {
                item.push_back("");
                sawBlank = true;
                ++k;
                continue;
              }
              break;
            }
            int li = indentOf(l);
            if (li >= cur.contentIndent) {
              item.push_back(l.substr(std::min<size_t>(size_t(cur.contentIndent), l.size())));
              ++k;
              continue;
            }
            if (li > cur.indent && !startsBlock(l)) {
              item.push_back(trim(l));
              ++k;
              continue;
            }
            break;
          }
          if (sawBlank) loose = true;
          Parser sub;
          sub.lines = item;
          sub.refs = refs;
          Block itemBlock;
          itemBlock.kind = BlockKind::Quote;  // container for children
          sub.parseBlocks(0, item.size(), itemBlock.children, depth + 1);
          itemBlock.kind = BlockKind::Paragraph;  // not used for items
          // Task list detection on the first paragraph.
          for (auto& child : itemBlock.children) {
            if (child.kind == BlockKind::Paragraph && !child.inlines.empty() &&
                child.inlines[0].kind == InlineKind::Text) {
              const std::string& t = child.inlines[0].text;
              if (t.size() >= 3 && t[0] == '[' &&
                  (t[1] == ' ' || t[1] == 'x' || t[1] == 'X') && t[2] == ']') {
                itemBlock.taskState = (t[1] == ' ') ? 0 : 1;
                std::string rest = t.substr(3);
                if (!rest.empty() && rest[0] == ' ') rest = rest.substr(1);
                child.inlines[0].text = rest;
                break;
              }
            }
          }
          list.children.push_back(std::move(itemBlock));
          j = k;
        }
        list.tight = !loose;
        out.push_back(std::move(list));
        i = j;
        continue;
      }
    }

    // Indented code block
    if (ind >= 4) {
      Block b;
      b.kind = BlockKind::Code;
      size_t j = i;
      std::string lit;
      while (j < to) {
        std::string l = lines[j];
        if (isBlank(l)) {
          lit += "\n";
          ++j;
          continue;
        }
        if (indentOf(l) < 4) break;
        lit += l.substr(4);
        lit += "\n";
        ++j;
      }
      while (!lit.empty() && lit.back() == '\n') lit.pop_back();
      b.literal = lit;
      b.lang.clear();
      out.push_back(std::move(b));
      i = j;
      continue;
    }

    // HTML block
    if (line[size_t(ind)] == '<') {
      char n = ind + 1 < int(line.size()) ? line[size_t(ind) + 1] : 0;
      if (std::isalpha((unsigned char)n) || n == '/' || n == '!') {
        Block b;
        b.kind = BlockKind::HtmlBlock;
        size_t j = i;
        while (j < to && !isBlank(lines[j])) {
          b.literal += lines[j];
          b.literal += "\n";
          ++j;
        }
        out.push_back(std::move(b));
        i = j;
        continue;
      }
    }

    // Table
    if (line.find('|') != std::string::npos && i + 1 < to) {
      std::string delim = trim(lines[i + 1]);
      bool isDelim = delim.find('|') != std::string::npos ||
                     (delim.size() > 2 && delim[0] == '-' ) ;
      if (isDelim) {
        std::vector<int> aligns;
        std::vector<std::string> cells = splitRow(delim);
        bool good = !cells.empty();
        for (const std::string& c : cells) {
          std::string cc = trim(c);
          if (cc.empty()) {
            good = false;
            break;
          }
          bool left = cc.front() == ':';
          bool right = cc.back() == ':';
          std::string dash = cc;
          if (left) dash.erase(dash.begin());
          if (right && !dash.empty()) dash.pop_back();
          if (dash.empty() || dash.find_first_not_of('-') != std::string::npos) {
            good = false;
            break;
          }
          aligns.push_back(left && right ? 1 : (right ? 2 : 0));
        }
        if (good && !aligns.empty()) {
          Block b;
          b.kind = BlockKind::Table;
          b.alignments = aligns;
          std::vector<std::string> header = splitRow(line);
          std::vector<TableCell> hrow;
          for (size_t c = 0; c < aligns.size(); ++c) {
            TableCell cell;
            cell.align = aligns[c];
            std::string txt = c < header.size() ? trim(header[c]) : std::string();
            parseInlineText(txt, cell.inlines);
            hrow.push_back(std::move(cell));
          }
          b.rows.push_back(std::move(hrow));
          size_t j = i + 2;
          while (j < to && !isBlank(lines[j]) &&
                 lines[j].find('|') != std::string::npos) {
            std::vector<std::string> rc = splitRow(lines[j]);
            std::vector<TableCell> row;
            for (size_t c = 0; c < aligns.size(); ++c) {
              TableCell cell;
              cell.align = aligns[c];
              std::string txt = c < rc.size() ? trim(rc[c]) : std::string();
              parseInlineText(txt, cell.inlines);
              row.push_back(std::move(cell));
            }
            b.rows.push_back(std::move(row));
            ++j;
          }
          out.push_back(std::move(b));
          i = j;
          continue;
        }
      }
    }

    // Paragraph (with setext heading detection)
    {
      std::string text;
      size_t j = i;
      while (j < to) {
        std::string l = lines[j];
        if (isBlank(l)) break;
        if (j > i && startsBlock(l)) break;
        if (!text.empty()) text += "\n";
        text += trim(l);
        ++j;
        if (j < to && !isBlank(lines[j])) {
          std::string next = trim(lines[j]);
          bool allEq = !next.empty() &&
                       next.find_first_not_of('=') == std::string::npos;
          bool allDash = next.size() >= 2 &&
                         next.find_first_not_of('-') == std::string::npos;
          if (allEq || allDash) {
            Block b;
            b.kind = BlockKind::Heading;
            b.level = allEq ? 1 : 2;
            parseInlineText(text, b.inlines);
            out.push_back(std::move(b));
            i = j + 1;
            text.clear();
            break;
          }
        }
      }
      if (text.empty()) {
        if (i == j) ++i;
        continue;
      }
      Block b;
      b.kind = BlockKind::Paragraph;
      parseInlineText(text, b.inlines);
      out.push_back(std::move(b));
      i = j;
    }
  }
}

}  // namespace

// Split a table row on unescaped pipes.
std::vector<std::string> splitRow(const std::string& line) {
  std::vector<std::string> cells;
  std::string cur;
  std::string s = trim(line);
  if (!s.empty() && s.front() == '|') s.erase(s.begin());
  if (!s.empty() && s.back() == '|') s.pop_back();
  for (size_t i = 0; i < s.size(); ++i) {
    char c = s[i];
    if (c == '\\' && i + 1 < s.size()) {
      cur.push_back(c);
      cur.push_back(s[i + 1]);
      ++i;
      continue;
    }
    if (c == '|') {
      cells.push_back(cur);
      cur.clear();
      continue;
    }
    cur.push_back(c);
  }
  cells.push_back(cur);
  return cells;
}

MarkdownDoc MarkdownDoc::parse(const std::string& text) {
  Parser p;
  {
    std::string cur;
    for (size_t i = 0; i < text.size(); ++i) {
      char c = text[i];
      if (c == '\n') {
        p.lines.push_back(expandTabs(cur));
        cur.clear();
      } else if (c == '\r') {
        // swallow
      } else {
        cur.push_back(c);
      }
    }
    if (!cur.empty()) p.lines.push_back(expandTabs(cur));
  }
  collectRefs(p, 0, p.lines.size());
  currentRefs() = &p.refs;

  MarkdownDoc doc;
  p.parseBlocks(0, p.lines.size(), doc.blocks, 0);
  return doc;
}

std::string plainText(const std::vector<Inline>& inlines) {
  std::string out;
  for (const Inline& i : inlines) {
    switch (i.kind) {
      case InlineKind::Text:
      case InlineKind::Code:
        out += i.text;
        break;
      case InlineKind::SoftBreak:
        out += ' ';
        break;
      case InlineKind::HardBreak:
        out += ' ';
        break;
      case InlineKind::Image:
        out += i.text;
        break;
      case InlineKind::Link:
      case InlineKind::Em:
      case InlineKind::Strong:
      case InlineKind::Strike:
        out += plainText(i.kids);
        break;
    }
  }
  return out;
}

std::string firstHeadingText(const MarkdownDoc& doc) {
  for (const Block& b : doc.blocks) {
    if (b.kind == BlockKind::Heading) return plainText(b.inlines);
  }
  return {};
}

}  // namespace ma

// Markdown Author — Markdown parser (CommonMark subset + GFM extras).
#pragma once

#include <string>
#include <vector>

namespace ma {

enum class InlineKind {
  Text,
  Code,
  Em,
  Strong,
  Strike,
  Link,
  Image,
  SoftBreak,
  HardBreak,
};

struct Inline {
  InlineKind kind = InlineKind::Text;
  std::string text;  // literal text / code content / image alt
  std::string href;  // link or image destination
  std::string title;
  std::vector<Inline> kids;

  static Inline lit(const std::string& s) {
    Inline i;
    i.kind = InlineKind::Text;
    i.text = s;
    return i;
  }
};

enum class BlockKind {
  Paragraph,
  Heading,
  Code,
  Quote,
  List,
  Table,
  Rule,
  HtmlBlock,
};

struct TableCell {
  int align = 0;  // 0 left, 1 center, 2 right
  std::vector<Inline> inlines;
};

struct Block {
  BlockKind kind = BlockKind::Paragraph;
  int level = 0;         // heading level
  std::string lang;      // fenced code info string
  std::string literal;   // code block / html block content
  bool ordered = false;  // list
  int listStart = 1;
  bool tight = true;
  int taskState = -1;    // -1 no checkbox, 0 open, 1 done
  std::vector<Inline> inlines;
  std::vector<Block> children;              // quote / list items
  std::vector<std::vector<TableCell>> rows; // table
  std::vector<int> alignments;
};

struct MarkdownDoc {
  std::vector<Block> blocks;

  static MarkdownDoc parse(const std::string& text);
};

std::string plainText(const std::vector<Inline>& inlines);

// Strips markdown markers for a one-line summary (used by the outline/status).
std::string firstHeadingText(const MarkdownDoc& doc);

}  // namespace ma

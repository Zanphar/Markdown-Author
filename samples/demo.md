# A field guide to Markdown

Markdown is a *plain text* format for structured documents. This file doubles as
a rendering test: every construct below is drawn by Markdown Author's own parser
and typesetter.

## Text and emphasis

You can write **strong**, *emphasised*, ***both at once***, ~~struck through~~
and `inline code` — plus links such as [the CommonMark spec](https://commonmark.org)
and bare autolinks like <https://example.com>.

Line breaks inside a paragraph are reflowed when the preview is resized, so the
document reads well on any window size. A hard break, however, is preserved\
right here.

## Lists

1. Ordered lists count automatically
2. Nested items are indented
   - like this child item
   - and this sibling
3. Back to the top level

- Task lists carry checkboxes
- [x] Parsed by hand
- [x] Typeset by hand
- [ ] Rendered by someone else

## Code

```cpp
struct Point {
    double x = 0, y = 0;
};

Point midpoint(const Point& a, const Point& b) {
    return Point{(a.x + b.x) / 2, (a.y + b.y) / 2};
}
```

Indented code blocks work too:

    $ cmake -S . -B build
    $ cmake --build build

## Tables

| Construct | Supported | Notes |
| :-------- | :-------: | ----: |
| Headings | Yes | Levels 1–6 |
| Tables | Yes | GFM alignment |
| Footnotes | No | Not yet |

## Quotations

> Typography is the craft of endowing human language with a durable visual form.
>
> — Robert Bringhurst

---

## Images

Local images are decoded and embedded by the viewer itself — no network access,
no image libraries. Relative paths resolve against this document:

![Markdown Author](logo.png)

A missing file or an unsupported format shows a labelled card in its place.

That is the whole language. Everything else is a matter of taste.

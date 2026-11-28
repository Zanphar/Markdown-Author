# Markdown Author

A fast, native Markdown editor and viewer for **Windows, macOS and Linux**, written
from scratch in C++17. One self-contained binary with no framework, no runtime and no
third-party libraries: the Markdown parser, the typesetter, the image decoders, the
font rasterizer and the whole user interface are part of this source tree.

![Markdown Author, dark theme](docs/screenshot-dark.png)

The same document in the light theme:

![Markdown Author, light theme](docs/screenshot-light.png)

## What it does

- **Office-style ribbon** with **Home**, **Insert**, **Layout** and **View** tabs: grouped
  commands for headings, emphasis, lists, links, images, tables, indentation, line
  reordering, heading levels and the view/theme setting, all one click away

  ![The Home tab of the ribbon](docs/screenshot-ribbon.png)
- **Source + live preview**, side by side, or either pane full screen
- **Markdown**: ATX/setext headings, emphasis, strong, strikethrough, inline code,
  fenced and indented code blocks, block quotes, nested ordered/unordered lists, GFM
  task lists, GFM tables with alignment, rules, link reference definitions, autolinks,
  escapes and character entities
- **Embedded images**: `![alt](picture.png)` is decoded and laid out in the page, with
  relative paths resolved against the document, aspect-preserving scaling and rounded
  corners. PNG, JPEG and BMP are decoded in-house; anything else (or a missing file)
  becomes a labelled card instead of a broken image

  ![Images in the preview](docs/screenshot-image.png)
- **Syntax-aware source editor**: headings, list markers, quote markers, code fences,
  code spans, emphasis delimiters and links are all colour-coded
- **Real editing**: caret, selection, word-wise movement, undo/redo with typing
  coalescing, auto-continuation of list items, indent/unindent, wrap-in-bold/italic/link
- **Native file handling**: open/save dialogs, dirty tracking, unsaved-change prompt,
  UTF-8 text files, CRLF normalisation, atomic saves that keep the file's permissions
  and flush data to disk before publishing
- **Remembers how you like it**: theme, view mode, window size and the last document are
  restored on the next launch, while the window itself always opens centred. A fresh
  window starts blank, with an empty editor and an empty preview
- **Watches for outside edits**: if another program changes the open file, choose
  **Auto reload** or **Always ask** under **View → Outside edits**. Automatic mode
  reloads a clean document immediately; asking mode prompts even for a clean document.
  With unsaved edits, you always choose whether to reload or keep your work. Use
  **Reload** or `Ctrl/⌘ R` to read the file back from disk manually. Referenced image
  files are watched too, so changing or replacing an image refreshes the preview
  without reloading the document. Reopening a document that another program changed
  while it was closed offers the version on disk
- **File-type handler**: registers itself per user for `.md`, `.markdown`, `.mdown`,
  `.mkd`, `.mdwn`, `.mdtxt` and `.mdtext`, so double-clicking a Markdown file opens it here
- **Knows whether it is the default**: at launch it asks the OS which app opens Markdown
  files. If the answer is not this one, a blocking dialog offers *Set as default*
  (opening Markdown Author's own entry in Windows Default apps) or *Not now*. *Not now* is
  remembered, while the single-line *Set as default* banner stays available on later
  launches; dismissing the banner suppresses both prompts. The check runs again
  whenever the window comes back to the foreground, so the banner clears as soon as
  you change the setting
- **Crisp, consistent rendering everywhere**: a software renderer with anti-aliased
  shapes and a TrueType rasterizer draw the same pixels on every platform
- **Dark and light themes**, high-DPI aware, resizable, keyboard-first

## Build

Requires a C++17 compiler and CMake 3.16+. Nothing else.

### Windows

```bat
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
build\Markdown-Author.exe
```

With Visual Studio instead of MinGW: `cmake -S . -B build -A x64` then
`cmake --build build --config Release`. The MinGW build links the C++ runtime
statically, so `Markdown-Author.exe` is a single file you can copy anywhere.

### macOS

```sh
./builder.sh                  # Release build + "dist/macos/Markdown Author.app"
open "dist/macos/Markdown Author.app"
```

`builder.sh` configures, compiles, assembles the app bundle, builds
`Contents/Resources/app.icns` from `res/Markdown-Author.png` with `sips`/`iconutil`,
writes `PkgInfo`, sets `LSMinimumSystemVersion` to the deployment target, ad-hoc signs
the bundle and runs its `--self-test`. Apple silicon will not start an unsigned arm64
binary, so the signature is not optional there; pass `--no-sign` to skip it anyway.

```sh
./builder.sh Debug            # debug build
./builder.sh clean            # rebuild from scratch
./builder.sh --universal      # x86_64 + arm64 in one bundle (needs both SDK slices)
./builder.sh --no-zip         # bundle only, no .zip next to it
```

A plain CMake build still works and also produces the bundle:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
open build/*.app
```

CMake names the bundle after the target (`Markdown-Author.app`); `builder.sh` copies
it to `dist/macos/Markdown Author.app` under the display name. `./build.sh` does the same
with less output. The bundle declares
`net.daringfireball.markdown` ownership, so Finder's **Open With** lists it and
`--status` can report whether it is the default.

### Linux

```sh
sudo apt install build-essential cmake libx11-dev    # or your distro's equivalent
./builder.sh                  # Release build + dist/linux/Markdown-Author-<version>-linux-<arch>.tar.gz
./dist/linux/Markdown-Author-<version>-linux-<arch>/bin/Markdown-Author
```

The packaged tree keeps the usual prefix layout, so it can be copied straight into
`~/.local` or `/usr/local`:

```sh
cp -r dist/linux/Markdown-Author-*-linux-*/bin/. ~/.local/bin/
cp -r dist/linux/Markdown-Author-*-linux-*/share/. ~/.local/share/
```

That installs the binary, the desktop entry and the hicolor icon, which is what makes
Markdown Author appear in application menus with its icon. The window sets `WM_CLASS`
to match the desktop entry, so panels and task switchers group it correctly.

A plain CMake build works too, and `cmake --install build --prefix ~/.local` installs
the binary, desktop entry and icon without the script:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/Markdown-Author
```

The X11 backend runs on any X11 session and under a Wayland compositor through
XWayland, which every mainstream distribution ships. A pure Wayland session without
XWayland is not supported.

## Distribution

Every platform writes into its own folder under `dist/`, so a Linux or macOS build
never overwrites the Windows artifacts and vice versa:

```
dist/
  windows/    dist.bat
  macos/      builder.sh on macOS
  linux/      builder.sh on Linux
```

On Windows, `dist.bat` builds the static release executable and produces ready-to-ship
artifacts in `dist\windows\`:

| File | Purpose |
| --- | --- |
| `dist/windows/Markdown-Author-<version>-win64.zip` | Portable archive: application, README, changelog, licence, samples and documentation images |
| `dist/windows/Markdown-Author-<version>-win64-setup.exe` | Windows installer; all-users by default, with per-user settings |
| `dist/windows/SHA256SUMS.txt` | SHA-256 hashes of the artifacts |

Requirements: CMake 3.16+, MinGW-w64 (with `mingw32-make` on `PATH`) and, for the
installer, Inno Setup 6.5.2 or newer. The script configures and builds `build-dist/`,
stages the files, writes the ZIP and compiles `installer/Markdown-Author.iss`. If Inno
Setup is unavailable, the ZIP is still created and the script explains how to enable
the installer.

The installer defaults to a machine-wide install, so every account can run it. Setup
requests administrator approval, installs under `%ProgramFiles%\Markdown Author`, and
offers Start Menu and optional desktop shortcuts for all users. Its install-mode page
also offers a current-user install under `%LOCALAPPDATA%\Programs\Markdown Author`
without administrator approval. Settings are never shared: each Windows account keeps
its own `%APPDATA%\Markdown Author\settings.ini`, and the app registers Markdown file
types for that account on first launch. Uninstalling runs the app's `--unregister-all`
cleanup before removing the executable, so file associations are removed from the
account running setup and from every other profile it can open. Settings are left in
place across upgrades and uninstalls. Its wizard artwork is generated by
`scripts/make-installer-assets.ps1`; rerun that script after changing the artwork.
The installer is not code-signed, so Windows SmartScreen may show a warning until you
sign it with your own certificate.

On macOS and Linux, `builder.sh` produces the equivalent distributables:

| File | Purpose |
| --- | --- |
| `dist/macos/Markdown Author.app` | macOS application bundle: native or universal binary, `Info.plist`, `.icns` icon, ad-hoc signature |
| `dist/macos/Markdown-Author-<version>-macos-<arch>.zip` | The bundle, archived with `ditto` so the signature and resource forks survive |
| `dist/linux/Markdown-Author-<version>-linux-<arch>/` | Relocatable prefix tree: `bin/`, `share/applications/`, `share/icons/`, documentation |
| `dist/linux/Markdown-Author-<version>-linux-<arch>.tar.gz` | That tree, archived |

Both platforms run the packaged binary's self-test before the script reports success.
The macOS bundle is signed ad-hoc only, so a copy downloaded from the internet needs
right-click **Open** once (or an Apple Developer signature) before Gatekeeper allows it.

## Using it

```sh
Markdown-Author                 # reopen the last document
Markdown-Author notes.md        # open a file
Markdown-Author --help          # options
```

| Shortcut | Action |
| --- | --- |
| `Ctrl/⌘ N` | New document |
| `Ctrl/⌘ O` | Open |
| `Ctrl/⌘ S` | Save (dialog the first time) |
| `Ctrl/⌘ Shift S` | Save as |
| `Ctrl/⌘ W` | Close the document (asks first if it has unsaved changes) |
| `Ctrl/⌘ Shift T` | Reopen the document just closed, with its caret and scroll |
| `Alt+F4` | Close Markdown Author |
| `Ctrl/⌘ R` | Reload from disk (asks before discarding unsaved work) |
| `Ctrl/⌘ 1 / 2 / 3` | Editor / Split / Preview |
| `Ctrl/⌘ Z`, `Ctrl/⌘ Y` | Undo, redo |
| `Ctrl/⌘ B`, `Ctrl/⌘ I`, `Ctrl/⌘ K` | Bold, italic, link |
| `Ctrl/⌘ A`, `C`, `X`, `V` | Select all, copy, cut, paste |
| `Ctrl/⌘ Home / End` | Start / end of document |
| `Ctrl/⌘ ←/→` | Move by word |
| `Tab` | Insert two spaces (indents selected lines) |
| `Home` | First non-space, then column 0 |

A new window starts with both panes empty. Click a link in the preview to open it in
your browser. Drag a pane to scroll it; the wheel scrolls whichever pane the pointer
is over.

## Becoming the default Markdown app

The application registers itself for the Markdown extensions the first time it starts,
per user and without administrator rights, and re-registers if you move the executable.
It is safe to undo:

```sh
Markdown-Author --register        # register and exit
Markdown-Author --unregister      # remove the current account's registration
Markdown-Author --unregister-all  # remove it for every Windows account
Markdown-Author --no-register     # start without touching the registration
Markdown-Author --status          # print whether Markdown files open here, then exit
```

`--unregister` removes only the current account's registration. On Windows,
`--unregister-all` also removes every loaded profile and, when run elevated, every
offline profile whose user hive can be opened. The uninstaller runs it automatically
before deleting the executable; settings are not touched.

`--status` prints `default-handler: yes`, `no` or `unknown`, which is handy in a script.
On Linux, `--unregister` removes both the desktop entry and the `mimeapps.list`
association `--register` created, so `--status` returns to `no`. A `mimeapps.list`
that held nothing else is deleted, leaving an unregistered profile without a trace;
one that still lists other applications is kept so their associations survive.
The check follows the same rules the desktop uses: an explicit per-user choice first,
then the per-user registration, then the machine-wide one (on Windows), the
`xdg-mime` database (Linux) or LaunchServices (macOS).

- **Windows** — writes `HKCU\Software\Classes` entries (prog id `MarkdownAuthor.md`,
  `OpenWithProgids`, an `Applications\Markdown-Author.exe` entry and a `DefaultIcon`),
  then notifies Explorer. The installer's uninstaller runs `--unregister-all` to remove
  those entries for every profile it can open. If Windows already holds an explicit
  choice for `.md` in `UserChoice` (set through *Open with → Choose another app*), open
  that dialog once and pick Markdown Author; the entry is already listed there.
- **Linux** — installs `~/.local/share/applications/Markdown-Author.desktop` and points
  `text/markdown` and `text/x-markdown` at it with `xdg-mime` when available.
- **macOS** — declares `net.daringfireball.markdown` in the bundle's `Info.plist` and
  asks LaunchServices to make the app the default handler.

## Where your settings live

Theme, view mode, external-edit handling, window size, the last opened file and the
default-app prompt state are written to a small text file as they change (and again on
exit):

| Platform | Path |
| --- | --- |
| Windows | `%APPDATA%\Markdown Author\settings.ini` |
| macOS | `~/Library/Application Support/Markdown Author/settings.ini` |
| Linux | `$XDG_CONFIG_HOME/markdown-author/settings.ini` (`~/.config/...`) |

Window *position* is deliberately not stored: the window always opens centred on the
primary display, at the size you last used. Delete the file to return to defaults.

## How it is built

| File | Role |
| --- | --- |
| `src/core.h` | Geometry, colours, framebuffer, anti-aliased canvas (SDF rounded rects, shadows, masks), UTF-8 helpers |
| `src/font.h/.cpp` | TrueType/OpenType parser (cmap 4/6/12, `glyf` outlines, composites, `.ttc` collections) and a 4×4 supersampled scanline rasterizer with a glyph cache |
| `src/markdown.h/.cpp` | Block + inline Markdown parser with a delimiter stack for emphasis |
| `src/image.h/.cpp` | zlib inflater, PNG (all colour types, Adam7), baseline JPEG and BMP decoders |
| `src/file_watch.h/.cpp` | Last-write-time and size monitor for external edits to the document and its images |
| `src/settings.h/.cpp` | Reading and writing the user settings file |
| `src/buffer.h` | UTF-8 text buffer with line/column helpers |
| `src/app.h/.cpp` | Application state, file I/O, editing commands, caret and scroll logic, input handling |
| `src/ui_render.cpp` | Ribbon bar, window chrome, source editor with syntax colouring, status bar, modal dialogs |
| `src/preview_render.cpp` | Block layout and typesetting for the rendered document, including images |
| `src/png.h` | Minimal PNG encoder (used by `--screenshot`) |
| `src/platform_win32.cpp` | Win32 window, DIB presentation, dialogs, clipboard, dark title bar, file associations |
| `src/platform_x11.cpp` | X11 window, `XPutImage` presentation, X clipboard, zenity/kdialog dialogs, `.desktop` registration |
| `src/platform_mac.mm` | Cocoa window and view, `CGImage` presentation, `NSPasteboard`, AppKit panels, LaunchServices |

The portable core paints into a 32-bit framebuffer; each platform backend only has
to create a window, blit that buffer and deliver events. That is why the interface
looks identical on all three systems, and why the whole UI can be rendered headlessly
for testing and screenshots.

### Verification aids

```sh
Markdown-Author --self-test                       # drive editing/rendering, no window
Markdown-Author --screenshot out.png --dark       # render the UI to a PNG
Markdown-Author --screenshot out.png --banner     # include the default-app banner
Markdown-Author --screenshot out.png --ribbon 2   # show the Layout ribbon tab
Markdown-Author --screenshot out.png --mode 2 --scroll 400 --width 1100
scripts/make-assets.ps1                           # regenerate the sample image and icons
```

### Continuous integration

`.github/workflows/ci.yml` builds and tests both non-Windows backends on every push and
pull request:

- **Linux** (Ubuntu 24.04) installs `libx11-dev`, `xdg-utils` and Xvfb, builds the X11
  backend, runs `--self-test`, renders a screenshot headlessly, and opens a real window on
  a virtual display where it asserts `WM_CLASS`, `_NET_WM_NAME` and `_NET_WM_PID` are set.
  It then registers the app and checks both halves of registration: the desktop entry
  names the binary by absolute path with `%f` and covers the Markdown types, and
  `mimeapps.list` records those types so `--status` reports `default-handler: yes`;
  `--unregister` must undo both and return `--status` to `no`, deleting `mimeapps.list`
  when it holds nothing else but keeping it when another application's association
  remains, including when that handler shares the `text/markdown` value list with
  ours: only our entry is trimmed out of the list and the other one is left intact. Finally it packages with `builder.sh` and re-runs the self-test from the
  staged tree.
- **Windows** (`windows-latest`) builds the Win32 backend with the MinGW-w64 toolchain
  the image already ships in `C:\mingw64` — the job asserts it is GCC 13 or newer
  instead of spending minutes installing another copy — using the
  `MinGW Makefiles` generator, runs `--self-test`, then registers file types and checks
  the registry: the `MarkdownAuthor.md` prog id, its `"<exe>" "%1"` open command, the
  `text/markdown` content type on all seven extensions, the `Applications`
  entry and the `RegisteredApplications` + `Capabilities` pair that Default apps needs,
  with `--status` reporting `default-handler: yes` when the image has no per-user
  choice of its own. `--unregister` must remove all of it and return `--status` to `no`.
- **macOS** builds on an arm64 runner and once more as a universal (arm64 + x86_64)
  binary, runs the self-test from both the CMake bundle and the packaged
  `dist/macos/Markdown Author.app`, lints the `Info.plist`, verifies the code signature and
  icon, and launches the window.

## Fonts and artwork

Markdown Author reads fonts that ship with the operating system and never bundles or
downloads any: Segoe UI and Consolas on Windows, Helvetica Neue / Menlo on macOS,
DejaVu Sans / DejaVu Sans Mono or Liberation on Linux. When none of those files are
present, macOS and Linux fall back to whatever `fc-match` reports for the sans and
monospace families. Override them with
`MA_FONT_SANS`, `MA_FONT_MONO`, `MA_FONT_SANS_BOLD`, `MA_FONT_SANS_ITALIC`,
`MA_FONT_MONO_BOLD` if you prefer a different face.

The application icon (`res/app.ico`, `res/Markdown-Author.png`) and the hero image used
by `samples/demo.md` are generated by `scripts/make-assets.ps1`; the icon is embedded in
the executable, so no image files are needed at runtime.

## Known limitations

- Images: PNG, baseline/extended-sequential JPEG and BMP are decoded; progressive JPEG,
  GIF, WebP, TIFF and SVG are not. Remote images are never fetched.
- Raw HTML is shown as source text rather than interpreted.
- Text is laid out left-to-right; complex scripts requiring shaping (Arabic,
  Devanagari) and colour emoji are not shaped or fallback-resolved.
- On Linux, file dialogs use zenity or kdialog when installed; otherwise pass the
  file on the command line and save to an existing path with `Ctrl+S`.
- Kernel-side kerning (GPOS) is not applied, so spacing is marginally wider in a few
  glyph pairs.

## Changelog

See [CHANGES.md](CHANGES.md) for the release history.

## Licence

MIT. See `LICENSE`.

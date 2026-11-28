// Markdown Author — X11 backend (Linux / Unix).
#ifndef _WIN32
#if !defined(__APPLE__)

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/Xutil.h>

#include <fcntl.h>
#include <sys/select.h>
#include <sys/stat.h>
#ifdef MA_HAVE_LIBACL
#include <sys/acl.h>
#endif
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "platform.h"

namespace plat {
namespace {

struct XState {
  Display* dpy = nullptr;
  int screen = 0;
  ::Window win = 0;
  GC gc = 0;
  XImage* image = nullptr;
  Atom wmDelete = 0;
  Atom clipboardAtom = 0;
  Atom utf8Atom = 0;
  Atom targetsAtom = 0;
  Atom propAtom = 0;
  Atom netWmName = 0;
  XIM im = nullptr;
  XIC ic = nullptr;
  int width = 0, height = 0;
  double scale = 1.0;
  std::string error;
  std::string clipboard;
  bool ownsClipboard = false;
  int cursorKind = CursorArrow;
  ::Cursor cursors[3] = {0, 0, 0};
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};

XState g;

long monotonicMs() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now() - g.start).count();
}

KeyCode keyFromKeysym(KeySym ks) {
  if (ks >= XK_a && ks <= XK_z) return KeyCode(int('A' + (ks - XK_a)));
  if (ks >= XK_A && ks <= XK_Z) return KeyCode(int(ks));
  if (ks >= XK_0 && ks <= XK_9) return KeyCode(int(ks));
  switch (ks) {
    case XK_Left: return KeyCode::Left;
    case XK_Right: return KeyCode::Right;
    case XK_Up: return KeyCode::Up;
    case XK_Down: return KeyCode::Down;
    case XK_Home: return KeyCode::Home;
    case XK_End: return KeyCode::End;
    case XK_Page_Up: return KeyCode::PageUp;
    case XK_Page_Down: return KeyCode::PageDown;
    case XK_Insert: return KeyCode::Insert;
    case XK_Delete: return KeyCode::Delete;
    case XK_BackSpace: return KeyCode::Backspace;
    case XK_Return:
    case XK_KP_Enter: return KeyCode::Enter;
    case XK_Tab: return KeyCode::Tab;
    case XK_Escape: return KeyCode::Escape;
    case XK_space: return KeyCode::Space;
    case XK_F1: return KeyCode::F1;
    case XK_F2: return KeyCode::F2;
    case XK_F3: return KeyCode::F3;
    case XK_F4: return KeyCode::F4;
    case XK_F5: return KeyCode::F5;
    case XK_F6: return KeyCode::F6;
    case XK_F7: return KeyCode::F7;
    case XK_F8: return KeyCode::F8;
    case XK_F9: return KeyCode::F9;
    case XK_F10: return KeyCode::F10;
    case XK_F11: return KeyCode::F11;
    case XK_F12: return KeyCode::F12;
    default: return KeyCode::Unknown;
  }
}

void applyCursor() {
  if (!g.win) return;
  int idx = g.cursorKind;
  if (idx < 0 || idx > 2) idx = 0;
  if (!g.cursors[idx]) {
    unsigned int shape = XC_left_ptr;
    if (idx == CursorIBeam) shape = XC_xterm;
    else if (idx == CursorHand) shape = XC_hand2;
    g.cursors[idx] = XCreateFontCursor(g.dpy, shape);
  }
  XDefineCursor(g.dpy, g.win, g.cursors[idx]);
}

// The legacy Latin-1 name keeps old window managers happy; _NET_WM_NAME carries
// the UTF-8 title that modern ones display (file names are not always Latin-1).
void setWindowTitle(const std::string& title) {
  if (!g.dpy || !g.win) return;
  XStoreName(g.dpy, g.win, title.c_str());
  if (!g.netWmName || !g.utf8Atom) return;
  XChangeProperty(g.dpy, g.win, g.netWmName, g.utf8Atom, 8, PropModeReplace,
                  (const unsigned char*)title.data(), int(title.size()));
}

// --- clipboard ---------------------------------------------------------

void handleSelectionRequest(const XSelectionRequestEvent& req) {
  XSelectionEvent ev = {};
  ev.type = SelectionNotify;
  ev.display = req.display;
  ev.requestor = req.requestor;
  ev.selection = req.selection;
  ev.target = req.target;
  ev.time = req.time;
  ev.property = None;
  Atom prop = req.property ? req.property : req.target;
  if (req.target == g.targetsAtom) {
    Atom list[2] = {g.utf8Atom, XA_STRING};
    XChangeProperty(g.dpy, req.requestor, prop, XA_ATOM, 32, PropModeReplace,
                    (unsigned char*)list, 2);
    ev.property = prop;
  } else if (req.target == g.utf8Atom || req.target == XA_STRING) {
    XChangeProperty(g.dpy, req.requestor, prop, req.target, 8, PropModeReplace,
                    (const unsigned char*)g.clipboard.c_str(),
                    int(g.clipboard.size()));
    ev.property = prop;
  }
  XSendEvent(g.dpy, req.requestor, False, 0, (XEvent*)&ev);
  XFlush(g.dpy);
}

std::string fetchSelection(Atom selection, long timeoutMs) {
  if (g.ownsClipboard && selection == g.clipboardAtom) return g.clipboard;
  XConvertSelection(g.dpy, selection, g.utf8Atom, g.propAtom, g.win,
                    CurrentTime);
  XFlush(g.dpy);
  long start = monotonicMs();
  while (monotonicMs() - start < timeoutMs) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(ConnectionNumber(g.dpy), &fds);
    timeval tv{0, 20000};
    if (select(ConnectionNumber(g.dpy) + 1, &fds, nullptr, nullptr, &tv) <= 0)
      continue;
    while (XPending(g.dpy)) {
      XEvent ev;
      XNextEvent(g.dpy, &ev);
      if (ev.type == SelectionNotify) {
        if (ev.xselection.property == None) return std::string();
        std::string out;
        Atom type;
        int fmt = 0;
        unsigned long n = 0, extra = 0;
        unsigned char* data = nullptr;
        XGetWindowProperty(g.dpy, g.win, g.propAtom, 0, 4 * 1024 * 1024, False,
                           AnyPropertyType, &type, &fmt, &n, &extra, &data);
        if (data) {
          out.assign((const char*)data, n);
          XFree(data);
        }
        XDeleteProperty(g.dpy, g.win, g.propAtom);
        return out;
      }
    }
  }
  return std::string();
}

// --- dialogs -----------------------------------------------------------

std::string runCommand(const char* cmd) {
  FILE* p = popen(cmd, "r");
  if (!p) return std::string();
  std::string out;
  char buf[1024];
  while (std::fgets(buf, sizeof(buf), p)) out += buf;
  int status = pclose(p);
  if (status != 0) return std::string();
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r'))
    out.pop_back();
  return out;
}

bool hasCommand(const char* name) {
  std::string cmd = std::string("command -v ") + name + " >/dev/null 2>&1";
  return std::system(cmd.c_str()) == 0;
}

double queryScale() {
  if (const char* s = std::getenv("GDK_SCALE")) {
    double v = std::atof(s);
    if (v >= 0.75) return v;
  }
  std::string xrdb = runCommand("xrdb -query 2>/dev/null | grep -i '^Xft.dpi'");
  size_t colon = xrdb.find(':');
  if (colon != std::string::npos) {
    double dpi = std::atof(xrdb.c_str() + colon + 1);
    if (dpi > 40.0) return dpi / 96.0;
  }
  return 1.0;
}

void ensureImage() {
  if (!g.dpy || g.width <= 0 || g.height <= 0) return;
  if (g.image && g.image->width == g.width && g.image->height == g.height) return;
  if (g.image) {
    g.image->data = nullptr;
    XDestroyImage(g.image);
    g.image = nullptr;
  }
  int depth = DefaultDepth(g.dpy, g.screen);
  g.image = XCreateImage(g.dpy, DefaultVisual(g.dpy, g.screen),
                         unsigned(depth), ZPixmap, 0, nullptr, unsigned(g.width),
                         unsigned(g.height), 32, 0);
  if (g.image) g.image->data = nullptr;  // supplied by the caller
}

}  // namespace

bool init(const char* title, int width, int height) {
  g.dpy = XOpenDisplay(nullptr);
  if (!g.dpy) {
    g.error =
        "Could not open the X display. Set DISPLAY, or run under a Wayland "
        "compositor with XWayland.";
    return false;
  }
  g.screen = DefaultScreen(g.dpy);
  g.scale = queryScale();
  g.width = int(width * g.scale);
  g.height = int(height * g.scale);

  // Never open larger than the display, then centre the window on it.
  const int screenW = DisplayWidth(g.dpy, g.screen);
  const int screenH = DisplayHeight(g.dpy, g.screen);
  if (screenW > 200 && g.width > screenW - 60) g.width = screenW - 60;
  if (screenH > 200 && g.height > screenH - 80) g.height = screenH - 80;
  const int winX = screenW > g.width ? (screenW - g.width) / 2 : 0;
  const int winY = screenH > g.height ? (screenH - g.height) / 2 : 0;

  XSetWindowAttributes attrs = {};
  attrs.background_pixel = BlackPixel(g.dpy, g.screen);
  attrs.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask |
                     ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                     FocusChangeMask | PropertyChangeMask;
  g.win = XCreateWindow(g.dpy, RootWindow(g.dpy, g.screen), winX, winY,
                        unsigned(g.width), unsigned(g.height), 0,
                        CopyFromParent, InputOutput, CopyFromParent,
                        CWBackPixel | CWEventMask, &attrs);
  if (!g.win) {
    g.error = "Could not create the X window.";
    return false;
  }
  g.wmDelete = XInternAtom(g.dpy, "WM_DELETE_WINDOW", False);
  g.clipboardAtom = XInternAtom(g.dpy, "CLIPBOARD", False);
  g.utf8Atom = XInternAtom(g.dpy, "UTF8_STRING", False);
  g.targetsAtom = XInternAtom(g.dpy, "TARGETS", False);
  g.propAtom = XInternAtom(g.dpy, "MARKDOWN_AUTHOR_SELECTION", False);
  g.netWmName = XInternAtom(g.dpy, "_NET_WM_NAME", False);
  XSetWMProtocols(g.dpy, g.win, &g.wmDelete, 1);

  // Window managers match a window to its .desktop entry through WM_CLASS; this
  // is what gives the app its name and icon in panels and task switchers.
  XClassHint classHint;
  classHint.res_name = const_cast<char*>("Markdown-Author");
  classHint.res_class = const_cast<char*>("Markdown-Author");
  XSetClassHint(g.dpy, g.win, &classHint);
  const long pid = long(getpid());
  const Atom pidAtom = XInternAtom(g.dpy, "_NET_WM_PID", False);
  XChangeProperty(g.dpy, g.win, pidAtom, XA_CARDINAL, 32, PropModeReplace,
                  (const unsigned char*)&pid, 1);

  setWindowTitle(title ? title : "Markdown Author");

  // An input method context is what turns dead keys, compose sequences and
  // non-Latin layouts into text instead of stray key codes.
  XSetLocaleModifiers("");
  g.im = XOpenIM(g.dpy, nullptr, nullptr, nullptr);
  if (g.im) {
    g.ic = XCreateIC(g.im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                     XNClientWindow, g.win, XNFocusWindow, g.win,
                     (void*)nullptr);
  }
  if (g.ic) XSetICFocus(g.ic);

  g.gc = XCreateGC(g.dpy, g.win, 0, nullptr);

  // sensible minimum size
  XSizeHints* hints = XAllocSizeHints();
  if (hints) {
    hints->flags = PMinSize | PPosition;
    hints->min_width = int(640 * g.scale);
    hints->min_height = int(420 * g.scale);
    hints->x = winX;
    hints->y = winY;
    XSetWMNormalHints(g.dpy, g.win, hints);
    XFree(hints);
  }
  applyCursor();
  XMapWindow(g.dpy, g.win);
  XFlush(g.dpy);
  return true;
}

void shutdown() {
  if (!g.dpy) return;
  if (g.image) {
    g.image->data = nullptr;
    XDestroyImage(g.image);
    g.image = nullptr;
  }
  for (int i = 0; i < 3; ++i)
    if (g.cursors[i]) XFreeCursor(g.dpy, g.cursors[i]);
  if (g.ic) {
    XDestroyIC(g.ic);
    g.ic = nullptr;
  }
  if (g.im) {
    XCloseIM(g.im);
    g.im = nullptr;
  }
  if (g.gc) XFreeGC(g.dpy, g.gc);
  if (g.win) XDestroyWindow(g.dpy, g.win);
  XCloseDisplay(g.dpy);
  g.dpy = nullptr;
}

bool nextEvent(Event& ev, int timeoutMs) {
  ev.type = EventType::NoEvent;
  if (!g.dpy) return false;
  int fd = ConnectionNumber(g.dpy);
  if (!XPending(g.dpy) && timeoutMs > 0) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    select(fd + 1, &fds, nullptr, nullptr, &tv);
  }
  if (!XPending(g.dpy)) return false;
  XEvent e;
  XNextEvent(g.dpy, &e);
  switch (e.type) {
    case ClientMessage:
      if (Atom(e.xclient.data.l[0]) == g.wmDelete) {
        ev.type = EventType::Close;
        return true;
      }
      break;
    case ConfigureNotify:
      g.width = e.xconfigure.width;
      g.height = e.xconfigure.height;
      ev.type = EventType::Resize;
      ev.width = g.width;
      ev.height = g.height;
      return true;
    case Expose:
      ev.type = EventType::Resize;
      ev.width = g.width;
      ev.height = g.height;
      return true;
    case MotionNotify:
      ev.type = EventType::MouseMove;
      ev.x = e.xmotion.x;
      ev.y = e.xmotion.y;
      return true;
    case ButtonPress:
    case ButtonRelease: {
      unsigned int btn = e.xbutton.button;
      if (btn == Button4 || btn == Button5) {
        if (e.type == ButtonPress) {
          ev.type = EventType::MouseWheel;
          ev.x = e.xbutton.x;
          ev.y = e.xbutton.y;
          ev.wheelY = (btn == Button4) ? 1.0f : -1.0f;
          return true;
        }
        return false;
      }
      ev.type = e.type == ButtonPress ? EventType::MouseDown : EventType::MouseUp;
      ev.x = e.xbutton.x;
      ev.y = e.xbutton.y;
      ev.button = btn == Button1 ? 1 : (btn == Button2 ? 2 : (btn == Button3 ? 3 : 0));
      ev.shift = (e.xbutton.state & ShiftMask) != 0;
      ev.ctrl = (e.xbutton.state & ControlMask) != 0;
      ev.alt = (e.xbutton.state & Mod1Mask) != 0;
      return true;
    }
    case FocusIn:
      if (g.ic) XSetICFocus(g.ic);
      ev.type = EventType::FocusGained;
      return true;
    case FocusOut:
      if (g.ic) XUnsetICFocus(g.ic);
      ev.type = EventType::FocusLost;
      return true;
    case SelectionRequest:
      handleSelectionRequest(e.xselectionrequest);
      return false;
    case SelectionClear:
      g.ownsClipboard = false;
      return false;
    case KeyPress: {
      KeySym ks = NoSymbol;
      std::string text;
      const bool ctrl = (e.xkey.state & ControlMask) != 0;
      if (g.ic) {
        char buf[128] = {0};
        Status status = 0;
        const int n = Xutf8LookupString(g.ic, &e.xkey, buf, int(sizeof(buf)) - 1,
                                        &ks, &status);
        if (status != XBufferOverflow && n > 0 && !ctrl)
          text.assign(buf, size_t(n));
      } else {
        char buf[32] = {0};
        XComposeStatus compose = {};
        const int n = XLookupString(&e.xkey, buf, int(sizeof(buf)) - 1, &ks, &compose);
        if (n > 0 && !ctrl) text.assign(buf, size_t(n));
      }
      // Enter, Tab and friends are key presses, not text.
      if (!text.empty() && (unsigned char)text[0] < 32) text.clear();
      if (!text.empty()) {
        ev.type = EventType::Text;
        ev.text = text;
        return true;
      }
      ev.type = EventType::KeyDown;
      ev.key = keyFromKeysym(ks);
      ev.shift = (e.xkey.state & ShiftMask) != 0;
      ev.ctrl = ctrl;
      ev.alt = (e.xkey.state & Mod1Mask) != 0;
      if (ev.key == KeyCode::Unknown) return false;
      return true;
    }
    default:
      break;
  }
  return false;
}

void present(const ma::Framebuffer& fb) {
  if (!g.dpy || !g.win || fb.px.empty()) return;
  g.width = fb.w;
  g.height = fb.h;
  XWindowAttributes wa;
  if (XGetWindowAttributes(g.dpy, g.win, &wa)) {
    if (wa.width != g.width || wa.height != g.height) return;
  }
  ensureImage();
  if (!g.image) return;
  // XImage takes ownership of the pointer; detach before each use.
  g.image->data = (char*)fb.px.data();
  XPutImage(g.dpy, g.win, g.gc, g.image, 0, 0, 0, 0, unsigned(fb.w),
            unsigned(fb.h));
  g.image->data = nullptr;
  XFlush(g.dpy);
}

void setTitle(const std::string& title) {
  if (!g.dpy || !g.win) return;
  setWindowTitle(title);
}

void setCursor(int kind) {
  if (g.cursorKind == kind) return;
  g.cursorKind = kind;
  if (g.dpy && g.win) applyCursor();
}

void setDarkAppearance(bool dark) { (void)dark; }

double seconds() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now() - g.start).count();
}

double monitorScale() { return g.scale > 0 ? g.scale : 1.0; }

std::string openFileDialog() {
  if (hasCommand("zenity")) {
    std::string p = runCommand(
        "zenity --file-selection --title='Open Markdown file' "
        "--file-filter='Markdown files | *.md *.markdown' "
        "--file-filter='All files | *' 2>/dev/null");
    if (!p.empty()) return p;
  }
  if (hasCommand("kdialog")) {
    std::string p = runCommand(
        "kdialog --getopenfilename . '*.md *.markdown|Markdown files' "
        "2>/dev/null");
    if (!p.empty()) return p;
  }
  return std::string();
}

std::string saveFileDialog(const std::string& suggestedName) {
  std::string name = suggestedName.empty() ? "document.md" : suggestedName;
  if (hasCommand("zenity")) {
    std::string p = runCommand(
        ("zenity --file-selection --save --confirm-overwrite "
         "--title='Save Markdown file' --filename='" + name +
         "' 2>/dev/null").c_str());
    if (!p.empty()) return p;
  }
  if (hasCommand("kdialog")) {
    std::string p =
        runCommand(("kdialog --getsavefilename . '" + name + "' 2>/dev/null").c_str());
    if (!p.empty()) return p;
  }
  return std::string();
}

bool commitFile(const std::string& temp, const std::string& target) {
  // rename() swaps in a new inode, so carry the original metadata across before
  // publishing it; otherwise the temp file's umask-derived permissions win.
  struct stat st;
  const bool exists = ::stat(target.c_str(), &st) == 0;
  if (!exists && errno != ENOENT) return false;  // never publish without metadata
  if (exists && ::chmod(temp.c_str(), st.st_mode & 07777) != 0) return false;
#ifdef MA_HAVE_LIBACL
  if (exists) {
    acl_t acl = acl_get_file(target.c_str(), ACL_TYPE_ACCESS);
    if (acl) {
      const bool applied = acl_set_file(temp.c_str(), ACL_TYPE_ACCESS, acl) == 0;
      acl_free(acl);
      if (!applied) return false;
    } else if (errno != ENODATA && errno != ENOTSUP) {
      return false;  // an unreadable ACL must not be silently widened
    }
  }
#endif
  // Flush before publishing so the rename cannot expose unflushed data.
  const int fd = ::open(temp.c_str(), O_WRONLY);
  if (fd < 0) return false;
  const bool flushed = ::fsync(fd) == 0;
  ::close(fd);
  return flushed && std::rename(temp.c_str(), target.c_str()) == 0;
}

std::string clipboardGet() {
  if (!g.dpy) return std::string();
  std::string s = fetchSelection(g.clipboardAtom, 400);
  if (s.empty()) s = fetchSelection(XA_PRIMARY, 400);
  return s;
}

void clipboardSet(const std::string& text) {
  if (!g.dpy || !g.win) return;
  g.clipboard = text;
  g.ownsClipboard = true;
  XSetSelectionOwner(g.dpy, g.clipboardAtom, g.win, CurrentTime);
  XFlush(g.dpy);
}

void openUrl(const std::string& url) {
  if (url.empty()) return;
  pid_t pid = fork();
  if (pid == 0) {
    std::string u = url;
    execlp("xdg-open", "xdg-open", u.c_str(), (char*)nullptr);
    _exit(127);
  } else if (pid > 0) {
    int status = 0;
    waitpid(pid, &status, 0);
  }
}

std::string executablePath() {
  char buf[4096];
  ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  if (n > 0) return std::string(buf, size_t(n));
  return std::string();
}

namespace {

void makeDirectories(const std::string& path) {
  std::string acc;
  for (size_t i = 0; i < path.size(); ++i) {
    acc.push_back(path[i]);
    if (path[i] == '/' && acc.size() > 1) ::mkdir(acc.c_str(), 0755);
  }
  if (!acc.empty()) ::mkdir(acc.c_str(), 0755);
}

std::string shellQuote(const std::string& s) {
  std::string out = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\' || c == '$' || c == '`') out.push_back('\\');
    out.push_back(c);
  }
  out.push_back('"');
  return out;
}

}  // namespace

// $XDG_CONFIG_HOME, or ~/.config. Where xdg-mime keeps mimeapps.list.
std::string configHome() {
  std::string base;
  if (const char* xdg = std::getenv("XDG_CONFIG_HOME")) base = xdg;
  if (base.empty()) {
    if (const char* home = std::getenv("HOME")) base = std::string(home) + "/.config";
  }
  return base;
}

std::string configDir() {
  static std::string cached;
  if (!cached.empty()) return cached;
  const std::string base = configHome();
  if (base.empty()) return std::string();
  std::string dir = base + "/markdown-author";
  makeDirectories(dir);
  cached = dir;
  return cached;
}

void registerFileTypes() {
  std::string exe = executablePath();
  std::string home;
  if (const char* h = std::getenv("HOME")) home = h;
  if (home.empty() || exe.empty()) return;
  std::string dir = home + "/.local/share/applications";
  makeDirectories(dir);
  // xdg-mime writes the association into mimeapps.list but will not create the
  // directory holding it, and it reports success even when the write failed, so
  // the first association of a fresh profile would silently go missing.
  const std::string config = configHome();
  if (!config.empty()) makeDirectories(config);
  FILE* f = std::fopen((dir + "/Markdown-Author.desktop").c_str(), "wb");
  if (!f) return;
  std::fprintf(f,
               "[Desktop Entry]\n"
               "Type=Application\n"
               "Name=Markdown Author\n"
               "GenericName=Markdown Editor\n"
               "Comment=Write and read Markdown documents\n"
               "Exec=%s %%f\n"
               "Terminal=false\n"
               "Categories=Utility;TextEditor;Office;\n"
               "MimeType=text/markdown;text/x-markdown;\n"
               "StartupNotify=true\n",
               shellQuote(exe).c_str());
  std::fclose(f);
  std::system("xdg-mime default Markdown-Author.desktop text/markdown "
              ">/dev/null 2>&1");
  std::system("xdg-mime default Markdown-Author.desktop text/x-markdown "
              ">/dev/null 2>&1");
}

HandlerStatus handlerStatus() {
  FILE* pipe = popen("xdg-mime query default text/markdown 2>/dev/null", "r");
  if (!pipe) return HandlerStatus::Unknown;
  char buf[512];
  std::string out;
  while (std::fgets(buf, sizeof(buf), pipe)) out += buf;
  int rc = pclose(pipe);
  if (rc != 0) return HandlerStatus::Unknown;
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' '))
    out.pop_back();
  if (out.empty()) return HandlerStatus::NotDefault;
  return out == "Markdown-Author.desktop" ? HandlerStatus::Default
                                          : HandlerStatus::NotDefault;
}

void requestDefaultHandler() { registerFileTypes(); }

namespace {

bool isOurDesktopFile(const std::string& name) {
  return name == "Markdown-Author.desktop" || name == "markdown-author.desktop";
}

// True when a mimeapps.list holds nothing but section headers and blank lines,
// so deleting it takes no other application's association with it.
bool holdsNoEntries(const std::string& text) {
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t nl = text.find('\n', pos);
    std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    pos = nl == std::string::npos ? text.size() : nl + 1;
    const size_t first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos) continue;  // blank line
    const size_t last = line.find_last_not_of(" \t\r");
    line = line.substr(first, last - first + 1);
    if (line.front() == '[') continue;  // "[Default Applications]" and friends
    return false;                       // a key=value line, or a comment
  }
  return true;
}

// xdg-mime can set a default association but has no way to unset one, so
// unregistering has to take the entry out of mimeapps.list itself. Removes this
// application from the Markdown handler lists, keeping any other handler and the
// rest of the file byte for byte. Returns true when the file changed.
bool dropRegistrationsFrom(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::string text;
  char buf[4096];
  size_t got;
  while ((got = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, got);
  std::fclose(f);

  std::string out;
  bool changed = false;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t nl = text.find('\n', pos);
    const bool last = nl == std::string::npos;
    std::string line = text.substr(pos, last ? std::string::npos : nl - pos);
    pos = last ? text.size() : nl + 1;

    bool lineChanged = false;
    bool drop = false;
    const size_t eq = line.find('=');
    if (eq != std::string::npos) {
      const std::string key = line.substr(0, eq);
      if (key == "text/markdown" || key == "text/x-markdown") {
        // The value is a ';' separated list of desktop files.
        std::string kept;
        std::string name;
        for (size_t i = eq + 1; i <= line.size(); ++i) {
          if (i == line.size() || line[i] == ';') {
            if (!name.empty()) {
              if (isOurDesktopFile(name)) {
                lineChanged = true;
              } else {
                kept += name;
                kept.push_back(';');
              }
              name.clear();
            }
          } else {
            name.push_back(line[i]);
          }
        }
        if (lineChanged) {
          if (kept.empty()) drop = true;  // nothing left: drop the whole line
          else line = key + "=" + kept;
        }
      }
    }
    if (drop) {
      changed = true;
      continue;
    }
    if (lineChanged) changed = true;
    out += line;
    if (!last) out.push_back('\n');
  }

  if (!changed) return false;
  // An unregistered profile should not be left with an empty association file.
  if (holdsNoEntries(out)) {
    std::remove(path.c_str());
    return true;
  }
  const std::string tmp = path + ".tmp";
  FILE* w = std::fopen(tmp.c_str(), "wb");
  if (!w) return false;
  bool ok = std::fwrite(out.data(), 1, out.size(), w) == out.size();
  if (std::fclose(w) != 0) ok = false;
  if (!ok || std::rename(tmp.c_str(), path.c_str()) != 0) {
    std::remove(tmp.c_str());
    return false;
  }
  return true;
}

std::vector<std::string> mimeappsLists(const std::string& home) {
  std::vector<std::string> lists;
  std::string config = configHome();
  if (config.empty()) config = home + "/.config";
  lists.push_back(config + "/mimeapps.list");
  // Older xdg-mime releases wrote the association here instead.
  lists.push_back(home + "/.local/share/applications/mimeapps.list");
  return lists;
}

}  // namespace

void unregisterFileTypes(bool allUsers) {
  (void)allUsers;
  std::string home;
  if (const char* h = std::getenv("HOME")) home = h;
  if (home.empty()) return;
  std::remove((home + "/.local/share/applications/Markdown-Author.desktop").c_str());
  // A pre-rename launch installed the lowercase desktop file; remove it too.
  std::remove((home + "/.local/share/applications/markdown-author.desktop").c_str());
  // The default association outlives the desktop file and would quietly point at
  // an application that no longer exists, so drop it as well.
  for (const std::string& list : mimeappsLists(home)) dropRegistrationsFrom(list);
}

const std::string& lastError() { return g.error; }

}  // namespace plat

#endif  // !__APPLE__
#endif  // !_WIN32

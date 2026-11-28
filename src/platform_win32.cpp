// Markdown Author — Win32 backend.
#ifdef _WIN32

#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>

#include "platform.h"

namespace plat {
namespace {

struct WinState {
  HWND hwnd = nullptr;
  HDC hdc = nullptr;
  HINSTANCE inst = nullptr;
  int width = 0, height = 0;
  UINT dpi = 96;
  std::deque<Event> queue;
  std::string error;
  int cursorKind = CursorArrow;
  wchar_t highSurrogate = 0;
  LARGE_INTEGER freq{};
  LARGE_INTEGER start{};
};

WinState g;

std::wstring toWide(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
  if (n <= 0) return std::wstring();
  std::wstring w(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), &w[0], n);
  return w;
}

std::string toUtf8(const std::wstring& w) {
  if (w.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0,
                              nullptr, nullptr);
  if (n <= 0) return std::string();
  std::string s(size_t(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), &s[0], n, nullptr,
                      nullptr);
  return s;
}

KeyCode keyFromVirtual(WPARAM vk) {
  if (vk >= 'A' && vk <= 'Z') return KeyCode(int(vk));
  if (vk >= '0' && vk <= '9') return KeyCode(int(vk));
  switch (vk) {
    case VK_LEFT: return KeyCode::Left;
    case VK_RIGHT: return KeyCode::Right;
    case VK_UP: return KeyCode::Up;
    case VK_DOWN: return KeyCode::Down;
    case VK_HOME: return KeyCode::Home;
    case VK_END: return KeyCode::End;
    case VK_PRIOR: return KeyCode::PageUp;
    case VK_NEXT: return KeyCode::PageDown;
    case VK_INSERT: return KeyCode::Insert;
    case VK_DELETE: return KeyCode::Delete;
    case VK_BACK: return KeyCode::Backspace;
    case VK_RETURN: return KeyCode::Enter;
    case VK_TAB: return KeyCode::Tab;
    case VK_ESCAPE: return KeyCode::Escape;
    case VK_SPACE: return KeyCode::Space;
    case VK_F1: return KeyCode::F1;
    case VK_F2: return KeyCode::F2;
    case VK_F3: return KeyCode::F3;
    case VK_F4: return KeyCode::F4;
    case VK_F5: return KeyCode::F5;
    case VK_F6: return KeyCode::F6;
    case VK_F7: return KeyCode::F7;
    case VK_F8: return KeyCode::F8;
    case VK_F9: return KeyCode::F9;
    case VK_F10: return KeyCode::F10;
    case VK_F11: return KeyCode::F11;
    case VK_F12: return KeyCode::F12;
    default: return KeyCode::Unknown;
  }
}

bool ctrlDown() { return (GetKeyState(VK_CONTROL) & 0x8000) != 0; }
bool shiftDown() { return (GetKeyState(VK_SHIFT) & 0x8000) != 0; }
bool altDown() { return (GetKeyState(VK_MENU) & 0x8000) != 0; }

void applyDarkTitleBar(bool dark) {
  if (!g.hwnd) return;
  typedef HRESULT(WINAPI * DwmFn)(HWND, DWORD, LPCVOID, DWORD);
  HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
  if (!dwm) return;
  auto fn = (DwmFn)GetProcAddress(dwm, "DwmSetWindowAttribute");
  if (fn) {
    BOOL on = dark ? TRUE : FALSE;
    // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (19 on older builds)
    if (FAILED(fn(g.hwnd, 20, &on, sizeof(on))))
      fn(g.hwnd, 19, &on, sizeof(on));
  }
  FreeLibrary(dwm);
}

void applyCursor() {
  if (!g.hwnd) return;
  LPCWSTR id = (LPCWSTR)IDC_ARROW;
  if (g.cursorKind == CursorIBeam) id = (LPCWSTR)IDC_IBEAM;
  else if (g.cursorKind == CursorHand) id = (LPCWSTR)IDC_HAND;
  SetCursor(LoadCursorW(nullptr, id));
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

bool registerClass() {
  static bool done = false;
  if (done) return true;
  WNDCLASSEXW wc = {};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = g.inst;
  wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
  wc.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(2));
  if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
  wc.hIconSm = wc.hIcon;
  wc.lpszClassName = L"MarkdownAuthorWindow";
  if (!RegisterClassExW(&wc)) {
    g.error = "Could not register the window class.";
    return false;
  }
  done = true;
  return true;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CLOSE: {
      Event e;
      e.type = EventType::Close;
      g.queue.push_back(e);
      return 0;
    }
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      ValidateRect(hwnd, nullptr);
      Event e;
      e.type = EventType::Resize;
      RECT rc;
      GetClientRect(hwnd, &rc);
      e.width = rc.right - rc.left;
      e.height = rc.bottom - rc.top;
      g.width = e.width;
      g.height = e.height;
      g.queue.push_back(e);
      return 0;
    }
    case WM_SIZE: {
      g.width = int(LOWORD(lp));
      g.height = int(HIWORD(lp));
      Event e;
      e.type = EventType::Resize;
      e.width = g.width;
      e.height = g.height;
      g.queue.push_back(e);
      return 0;
    }
    case WM_DPICHANGED: {
      g.dpi = HIWORD(wp);
      RECT* r = (RECT*)lp;
      SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left,
                   r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_GETMINMAXINFO: {
      MINMAXINFO* mmi = (MINMAXINFO*)lp;
      float s = float(g.dpi) / 96.0f;
      mmi->ptMinTrackSize.x = LONG(640 * s);
      mmi->ptMinTrackSize.y = LONG(420 * s);
      return 0;
    }
    case WM_SETFOCUS: {
      Event e;
      e.type = EventType::FocusGained;
      g.queue.push_back(e);
      return 0;
    }
    case WM_KILLFOCUS: {
      Event e;
      e.type = EventType::FocusLost;
      g.queue.push_back(e);
      return 0;
    }
    case WM_SETCURSOR:
      if (LOWORD(lp) == HTCLIENT) {
        applyCursor();
        return TRUE;
      }
      break;
    case WM_MOUSEMOVE: {
      Event e;
      e.type = EventType::MouseMove;
      e.x = GET_X_LPARAM(lp);
      e.y = GET_Y_LPARAM(lp);
      e.shift = shiftDown();
      e.ctrl = ctrlDown();
      g.queue.push_back(e);
      return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP: {
      Event e;
      e.type = msg == WM_LBUTTONDOWN ? EventType::MouseDown : EventType::MouseUp;
      e.x = GET_X_LPARAM(lp);
      e.y = GET_Y_LPARAM(lp);
      e.button = 1;
      e.shift = shiftDown();
      e.ctrl = ctrlDown();
      if (msg == WM_LBUTTONDOWN) SetCapture(hwnd);
      else ReleaseCapture();
      g.queue.push_back(e);
      return 0;
    }
    case WM_MOUSEWHEEL: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ScreenToClient(hwnd, &pt);
      Event e;
      e.type = EventType::MouseWheel;
      e.x = pt.x;
      e.y = pt.y;
      e.wheelY = float(GET_WHEEL_DELTA_WPARAM(wp)) / 120.0f;
      e.shift = shiftDown();
      e.ctrl = ctrlDown();
      g.queue.push_back(e);
      return 0;
    }
    case WM_KEYDOWN: {
      KeyCode k = keyFromVirtual(wp);
      if (k == KeyCode::Unknown) return 0;
      Event e;
      e.type = EventType::KeyDown;
      e.key = k;
      e.shift = shiftDown();
      e.ctrl = ctrlDown();
      e.alt = altDown();
      e.repeat = (lp & (1 << 30)) != 0;
      g.queue.push_back(e);
      return 0;
    }
    case WM_SYSKEYDOWN:
      // Alt chords belong to the system: DefWindowProc turns Alt+F4 into a
      // close command and keeps Alt+Space, Alt+Tab and the menu key working.
      break;
    case WM_CHAR: {
      wchar_t ch = wchar_t(wp);
      if (ch < 32 || ch == 127) return 0;
      std::string utf8;
      if (ch >= 0xD800 && ch <= 0xDBFF) {
        g.highSurrogate = ch;
        return 0;
      }
      if (ch >= 0xDC00 && ch <= 0xDFFF) {
        if (!g.highSurrogate) return 0;
        char32_t cp = 0x10000 + ((char32_t(g.highSurrogate) - 0xD800) << 10) +
                      (char32_t(ch) - 0xDC00);
        g.highSurrogate = 0;
        ma::utf8Encode(cp, utf8);
      } else {
        g.highSurrogate = 0;
        ma::utf8Encode(char32_t(ch), utf8);
      }
      Event e;
      e.type = EventType::Text;
      e.text = utf8;
      g.queue.push_back(e);
      return 0;
    }
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

bool init(const char* title, int width, int height) {
  g.inst = GetModuleHandleW(nullptr);
  QueryPerformanceFrequency(&g.freq);
  QueryPerformanceCounter(&g.start);

  typedef BOOL(WINAPI * SetCtxFn)(void*);
  HMODULE user32 = GetModuleHandleW(L"user32.dll");
  if (user32) {
    auto setCtx =
        (SetCtxFn)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
    if (setCtx) setCtx((void*)-4);  // per-monitor v2
    else SetProcessDPIAware();
  }

  if (!registerClass()) return false;

  typedef UINT(WINAPI * GetDpiFn)(HWND);
  auto getDpi = (GetDpiFn)GetProcAddress(user32, "GetDpiForWindow");
  g.dpi = 96;
  if (!getDpi) {
    HDC screen = GetDC(nullptr);
    g.dpi = UINT(GetDeviceCaps(screen, LOGPIXELSX));
    ReleaseDC(nullptr, screen);
  }
  float scale = float(g.dpi) / 96.0f;

  RECT wr{0, 0, LONG(width * scale), LONG(height * scale)};
  typedef BOOL(WINAPI * AdjustFn)(LPRECT, DWORD, BOOL, DWORD, UINT);
  auto adjust = (AdjustFn)GetProcAddress(user32, "AdjustWindowRectExForDpi");
  if (adjust) adjust(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0, g.dpi);
  else AdjustWindowRectEx(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0);

  int w = wr.right - wr.left;
  int h = wr.bottom - wr.top;
  MONITORINFO mi = {};
  mi.cbSize = sizeof(mi);
  GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
  int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
  int y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h) / 2;

  g.hwnd = CreateWindowExW(0, L"MarkdownAuthorWindow", toWide(title ? title : "").c_str(),
                           WS_OVERLAPPEDWINDOW, x, y, w, h, nullptr, nullptr, g.inst,
                           nullptr);
  if (!g.hwnd) {
    g.error = "Could not create the application window.";
    return false;
  }
  g.hdc = GetDC(g.hwnd);
  if (getDpi) g.dpi = getDpi(g.hwnd);

  applyDarkTitleBar(true);
  ShowWindow(g.hwnd, SW_SHOW);
  UpdateWindow(g.hwnd);

  RECT rc;
  GetClientRect(g.hwnd, &rc);
  g.width = rc.right - rc.left;
  g.height = rc.bottom - rc.top;
  Event e;
  e.type = EventType::Resize;
  e.width = g.width;
  e.height = g.height;
  g.queue.push_back(e);
  return true;
}

void shutdown() {
  if (g.hdc && g.hwnd) ReleaseDC(g.hwnd, g.hdc);
  g.hdc = nullptr;
  if (g.hwnd) DestroyWindow(g.hwnd);
  g.hwnd = nullptr;
}

bool nextEvent(Event& ev, int timeoutMs) {
  if (g.queue.empty() && g.hwnd) {
    MsgWaitForMultipleObjectsEx(0, nullptr, DWORD(timeoutMs < 0 ? 0 : timeoutMs),
                                QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) {
        Event e;
        e.type = EventType::Quit;
        ev = e;
        return true;
      }
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  if (!g.queue.empty()) {
    ev = g.queue.front();
    g.queue.pop_front();
    return true;
  }
  ev.type = EventType::NoEvent;
  return false;
}

void present(const ma::Framebuffer& fb) {
  if (!g.hwnd || !g.hdc || fb.px.empty()) return;
  BITMAPINFO bi = {};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = fb.w;
  bi.bmiHeader.biHeight = -fb.h;
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;
  StretchDIBits(g.hdc, 0, 0, fb.w, fb.h, 0, 0, fb.w, fb.h, fb.px.data(), &bi,
                DIB_RGB_COLORS, SRCCOPY);
}

void setTitle(const std::string& title) {
  if (!g.hwnd) return;
  SetWindowTextW(g.hwnd, toWide(title).c_str());
}

void setCursor(int kind) {
  if (g.cursorKind == kind) return;
  g.cursorKind = kind;
  applyCursor();
}

void setDarkAppearance(bool dark) { applyDarkTitleBar(dark); }

double seconds() {
  LARGE_INTEGER now;
  QueryPerformanceCounter(&now);
  if (g.freq.QuadPart == 0) return double(GetTickCount64()) / 1000.0;
  return double(now.QuadPart - g.start.QuadPart) / double(g.freq.QuadPart);
}

double monitorScale() {
  typedef UINT(WINAPI * GetDpiFn)();
  HMODULE user32 = GetModuleHandleW(L"user32.dll");
  if (user32) {
    auto fn = (GetDpiFn)GetProcAddress(user32, "GetDpiForSystem");
    if (fn) return double(fn()) / 96.0;
  }
  HDC screen = GetDC(nullptr);
  double s = double(GetDeviceCaps(screen, LOGPIXELSX)) / 96.0;
  ReleaseDC(nullptr, screen);
  return s > 0 ? s : 1.0;
}

std::string openFileDialog() {
  wchar_t buf[4096] = L"";
  OPENFILENAMEW ofn = {};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = g.hwnd;
  ofn.lpstrFilter =
      L"Markdown files (*.md;*.markdown)\0*.md;*.markdown\0Text files "
      L"(*.txt)\0*.txt\0All files (*.*)\0*.*\0\0";
  ofn.lpstrFile = buf;
  ofn.nMaxFile = 4096;
  ofn.lpstrTitle = L"Open Markdown file";
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  ofn.lpstrDefExt = L"md";
  if (!GetOpenFileNameW(&ofn)) return std::string();
  return toUtf8(buf);
}

std::string saveFileDialog(const std::string& suggestedName) {
  wchar_t buf[4096] = L"";
  std::wstring init = toWide(suggestedName.empty() ? "document.md" : suggestedName);
  std::wcsncpy(buf, init.c_str(), 4095);
  OPENFILENAMEW ofn = {};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = g.hwnd;
  ofn.lpstrFilter =
      L"Markdown files (*.md)\0*.md\0Text files (*.txt)\0*.txt\0All files "
      L"(*.*)\0*.*\0\0";
  ofn.lpstrFile = buf;
  ofn.nMaxFile = 4096;
  ofn.lpstrTitle = L"Save Markdown file";
  ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  ofn.lpstrDefExt = L"md";
  if (!GetSaveFileNameW(&ofn)) return std::string();
  return toUtf8(buf);
}

bool commitFile(const std::string& temp, const std::string& target) {
  const std::wstring from = toWide(temp);
  const std::wstring to = toWide(target);

  // Flush the staged file first, so the rename cannot publish data that still
  // only exists in the OS cache.
  HANDLE file = CreateFileW(from.c_str(), GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  const bool flushed = FlushFileBuffers(file) != 0;
  CloseHandle(file);
  if (!flushed) return false;

  // ReplaceFileW merges the replaced file's ACLs, attributes and creation time
  // into the replacement; MoveFileExW would keep the temp file's descriptor, so
  // it is only used when there is no target yet.
  if (ReplaceFileW(to.c_str(), from.c_str(), nullptr, 0, nullptr, nullptr)) return true;
  const DWORD error = GetLastError();
  if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) return false;
  return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
}

std::string clipboardGet() {
  if (!OpenClipboard(g.hwnd)) return std::string();
  std::string out;
  HANDLE h = GetClipboardData(CF_UNICODETEXT);
  if (h) {
    auto* p = (wchar_t*)GlobalLock(h);
    if (p) {
      out = toUtf8(p);
      GlobalUnlock(h);
    }
  }
  CloseClipboard();
  return out;
}

void clipboardSet(const std::string& text) {
  if (!OpenClipboard(g.hwnd)) return;
  EmptyClipboard();
  std::wstring w = toWide(text);
  HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
  if (h) {
    auto* p = (wchar_t*)GlobalLock(h);
    if (p) {
      std::memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
      GlobalUnlock(h);
      SetClipboardData(CF_UNICODETEXT, h);
    }
  }
  CloseClipboard();
}

void openUrl(const std::string& url) {
  if (url.empty()) return;
  ShellExecuteW(nullptr, L"open", toWide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

std::string executablePath() {
  wchar_t buf[32768];
  DWORD n = GetModuleFileNameW(nullptr, buf, 32768);
  if (n == 0) return std::string();
  return toUtf8(std::wstring(buf, n));
}

std::string configDir() {
  static std::string cached;
  if (!cached.empty()) return cached;
  std::string base;
  if (const char* env = std::getenv("APPDATA")) base = env;
  if (base.empty()) {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
    if (n > 0) base = toUtf8(std::wstring(buf, n));
  }
  if (base.empty()) return std::string();
  std::wstring dir = toWide(base);
  if (!dir.empty() && dir.back() != L'\\') dir.push_back(L'\\');
  dir += L"Markdown Author";
  CreateDirectoryW(dir.c_str(), nullptr);
  cached = toUtf8(dir);
  return cached;
}

namespace {

void regSetStr(HKEY root, const std::wstring& sub, const wchar_t* name,
               const std::wstring& value) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(root, sub.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key,
                      nullptr) != ERROR_SUCCESS)
    return;
  RegSetValueExW(key, name, 0, REG_SZ,
                 reinterpret_cast<const BYTE*>(value.c_str()),
                 DWORD((value.size() + 1) * sizeof(wchar_t)));
  RegCloseKey(key);
}

void regSetNone(HKEY root, const std::wstring& sub, const wchar_t* name) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(root, sub.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key,
                      nullptr) != ERROR_SUCCESS)
    return;
  RegSetValueExW(key, name, 0, REG_NONE, nullptr, 0);
  RegCloseKey(key);
}

const wchar_t* const kExts[] = {L".md",     L".markdown", L".mdown",
                                L".mkd",    L".mdwn",     L".mdtxt",
                                L".mdtext"};

std::wstring regGetStr(HKEY root, const std::wstring& sub, const wchar_t* name) {
  HKEY key = nullptr;
  std::wstring out;
  if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) return out;
  wchar_t buf[1024];
  DWORD size = sizeof(buf);
  DWORD type = 0;
  if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buf), &size) ==
          ERROR_SUCCESS &&
      (type == REG_SZ || type == REG_EXPAND_SZ) && size >= sizeof(wchar_t)) {
    out.assign(buf, size_t(size / sizeof(wchar_t)));
    while (!out.empty() && out.back() == L'\0') out.pop_back();
    if (type == REG_EXPAND_SZ) {
      wchar_t expanded[2048];
      DWORD n = ExpandEnvironmentStringsW(out.c_str(), expanded, 2048);
      if (n > 0 && n <= 2048) out.assign(expanded, size_t(n - 1));
    }
  }
  RegCloseKey(key);
  return out;
}

// True when a shell command such as "C:\path\app.exe" "%1" runs this executable.
bool commandRunsExe(const std::wstring& command, const std::wstring& exe) {
  size_t i = 0;
  while (i < command.size() && command[i] == L' ') ++i;
  std::wstring path;
  if (i < command.size() && command[i] == L'"') {
    size_t end = command.find(L'"', i + 1);
    if (end == std::wstring::npos) return false;
    path = command.substr(i + 1, end - i - 1);
  } else {
    size_t end = command.find(L' ', i);
    path = command.substr(i, end == std::wstring::npos ? std::wstring::npos : end - i);
  }
  return !path.empty() && _wcsicmp(path.c_str(), exe.c_str()) == 0;
}

const DWORD kClassesAccess = KEY_READ | KEY_WRITE | DELETE;

bool isSystemSid(const std::wstring& sid) {
  return sid == L".DEFAULT" || sid == L"S-1-5-18" || sid == L"S-1-5-19" ||
         sid == L"S-1-5-20";
}

void deleteStringValueIf(HKEY key, const wchar_t* name, const wchar_t* expected) {
  wchar_t buf[256] = L"";
  DWORD size = sizeof(buf);
  DWORD type = 0;
  if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buf),
                       &size) == ERROR_SUCCESS &&
      type == REG_SZ && _wcsicmp(buf, expected) == 0)
    RegDeleteValueW(key, name);
}

// Removes the entries this program writes under a user's Software\Classes key.
// OpenWithProgids stores the prog id as a value name, not as a subkey.
void removeAssociationsUnderClasses(HKEY classes) {
  const std::wstring progId = L"MarkdownAuthor.md";
  for (const wchar_t* ext : kExts) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(classes, ext, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key) ==
        ERROR_SUCCESS) {
      wchar_t buf[256] = L"";
      DWORD size = sizeof(buf);
      DWORD type = 0;
      if (RegQueryValueExW(key, nullptr, nullptr, &type,
                           reinterpret_cast<BYTE*>(buf), &size) == ERROR_SUCCESS &&
          type == REG_SZ && _wcsicmp(buf, progId.c_str()) == 0)
        RegDeleteValueW(key, nullptr);
      deleteStringValueIf(key, L"Content Type", L"text/markdown");
      deleteStringValueIf(key, L"PerceivedType", L"text");
      RegCloseKey(key);
    }

    std::wstring openWith = std::wstring(ext) + L"\\OpenWithProgids";
    if (RegOpenKeyExW(classes, openWith.c_str(), 0,
                      KEY_QUERY_VALUE | KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
      RegDeleteValueW(key, progId.c_str());
      RegCloseKey(key);
    }
  }
  RegDeleteTreeW(classes, progId.c_str());
  RegDeleteTreeW(classes, L"Applications\\Markdown-Author.exe");
  // Releases before the rename registered the lowercase executable name.
  RegDeleteTreeW(classes, L"Applications\\markdown-author.exe");
}

// Removes the Default apps registration that lives outside Software\Classes:
// the RegisteredApplications value and the Capabilities key it points at.
void removeRegisteredApplication(HKEY root, const std::wstring& prefix) {
  HKEY registered = nullptr;
  const std::wstring path = prefix + L"Software\\RegisteredApplications";
  if (RegOpenKeyExW(root, path.c_str(), 0, KEY_SET_VALUE, &registered) == ERROR_SUCCESS) {
    RegDeleteValueW(registered, L"MarkdownAuthor");
    RegCloseKey(registered);
  }
  RegDeleteTreeW(root, (prefix + L"Software\\MarkdownAuthor").c_str());
}

void unregisterCurrentUserClasses() {
  HKEY classes = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes", 0, kClassesAccess,
                    &classes) == ERROR_SUCCESS) {
    removeAssociationsUnderClasses(classes);
    RegCloseKey(classes);
  }
  removeRegisteredApplication(HKEY_CURRENT_USER, L"");
}

void unregisterLoadedUserClasses() {
  HKEY users = nullptr;
  if (RegOpenKeyExW(HKEY_USERS, nullptr, 0, KEY_READ, &users) != ERROR_SUCCESS) return;
  for (DWORD index = 0;; ++index) {
    wchar_t name[256] = L"";
    DWORD length = 256;
    LSTATUS status =
        RegEnumKeyExW(users, index, name, &length, nullptr, nullptr, nullptr, nullptr);
    if (status == ERROR_NO_MORE_ITEMS) break;
    if (status != ERROR_SUCCESS) continue;
    std::wstring sid(name, length);
    if (isSystemSid(sid) ||
        (sid.size() >= 8 && sid.compare(sid.size() - 8, 8, L"_Classes") == 0))
      continue;
    HKEY classes = nullptr;
    std::wstring classesPath = sid + L"\\Software\\Classes";
    if (RegOpenKeyExW(HKEY_USERS, classesPath.c_str(), 0, kClassesAccess, &classes) ==
        ERROR_SUCCESS) {
      removeAssociationsUnderClasses(classes);
      RegCloseKey(classes);
    }
    removeRegisteredApplication(HKEY_USERS, sid + L"\\");
  }
  RegCloseKey(users);
}

void enableHivePrivilege(const wchar_t* name) {
  HANDLE token = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY,
                        &token))
    return;
  LUID luid;
  if (LookupPrivilegeValueW(nullptr, name, &luid)) {
    TOKEN_PRIVILEGES privileges = {};
    privileges.PrivilegeCount = 1;
    privileges.Privileges[0].Luid = luid;
    privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    AdjustTokenPrivileges(token, FALSE, &privileges, sizeof(privileges), nullptr,
                          nullptr);
  }
  CloseHandle(token);
}

// Profiles that are not currently loaded are cleaned by briefly mounting their
// NTUSER.DAT. This needs administrator rights; failures are ignored so a
// standard-user uninstall can still clean the current account.
void unregisterOfflineUserClasses() {
  enableHivePrivilege(L"SeRestorePrivilege");
  enableHivePrivilege(L"SeBackupPrivilege");

  const std::wstring profileList =
      L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";
  HKEY profiles = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, profileList.c_str(), 0, KEY_READ, &profiles) !=
      ERROR_SUCCESS)
    return;

  for (DWORD index = 0;; ++index) {
    wchar_t name[256] = L"";
    DWORD length = 256;
    LSTATUS status =
        RegEnumKeyExW(profiles, index, name, &length, nullptr, nullptr, nullptr, nullptr);
    if (status == ERROR_NO_MORE_ITEMS) break;
    if (status != ERROR_SUCCESS) continue;
    std::wstring sid(name, length);
    if (isSystemSid(sid)) continue;

    HKEY loaded = nullptr;
    if (RegOpenKeyExW(HKEY_USERS, sid.c_str(), 0, KEY_READ, &loaded) == ERROR_SUCCESS) {
      RegCloseKey(loaded);
      continue;  // already handled by unregisterLoadedUserClasses
    }

    std::wstring profilePath =
        regGetStr(HKEY_LOCAL_MACHINE, profileList + L"\\" + sid, L"ProfileImagePath");
    if (profilePath.empty()) continue;
    if (profilePath.back() != L'\\') profilePath.push_back(L'\\');
    profilePath += L"NTUSER.DAT";
    if (GetFileAttributesW(profilePath.c_str()) == INVALID_FILE_ATTRIBUTES) continue;

    std::wstring temp = L"MarkdownAuthorCleanup_" +
                        std::to_wstring(GetCurrentProcessId()) + L"_" +
                        std::to_wstring(index);
    if (RegLoadKeyW(HKEY_USERS, temp.c_str(), profilePath.c_str()) != ERROR_SUCCESS)
      continue;

    HKEY classes = nullptr;
    std::wstring classesPath = temp + L"\\Software\\Classes";
    if (RegOpenKeyExW(HKEY_USERS, classesPath.c_str(), 0, kClassesAccess, &classes) ==
        ERROR_SUCCESS) {
      removeAssociationsUnderClasses(classes);
      RegCloseKey(classes);
    }
    removeRegisteredApplication(HKEY_USERS, temp + L"\\");
    RegUnLoadKeyW(HKEY_USERS, temp.c_str());
  }
  RegCloseKey(profiles);
}

}  // namespace

void registerFileTypes() {
  std::string exeUtf8 = executablePath();
  if (exeUtf8.empty()) return;
  std::wstring exe = toWide(exeUtf8);
  const std::wstring classes = L"Software\\Classes\\";
  const std::wstring progId = L"MarkdownAuthor.md";
  const std::wstring icon = L"\"" + exe + L"\",0";
  const std::wstring command = L"\"" + exe + L"\" \"%1\"";

  regSetStr(HKEY_CURRENT_USER, classes + progId, nullptr, L"Markdown document");
  regSetStr(HKEY_CURRENT_USER, classes + progId, L"FriendlyTypeName",
            L"Markdown document");
  regSetStr(HKEY_CURRENT_USER, classes + progId + L"\\DefaultIcon", nullptr, icon);
  regSetStr(HKEY_CURRENT_USER, classes + progId + L"\\shell\\open\\command", nullptr,
            command);
  regSetStr(HKEY_CURRENT_USER, classes + progId + L"\\shell\\edit\\command", nullptr,
            command);

  for (const wchar_t* ext : kExts) {
    std::wstring key = classes + ext;
    regSetStr(HKEY_CURRENT_USER, key, nullptr, progId);
    regSetStr(HKEY_CURRENT_USER, key, L"Content Type", L"text/markdown");
    regSetStr(HKEY_CURRENT_USER, key, L"PerceivedType", L"text");
    regSetNone(HKEY_CURRENT_USER, key + L"\\OpenWithProgids", progId.c_str());
  }

  std::wstring appKey = classes + L"Applications\\Markdown-Author.exe";
  regSetStr(HKEY_CURRENT_USER, appKey, nullptr, L"Markdown Author");
  regSetStr(HKEY_CURRENT_USER, appKey, L"FriendlyAppName", L"Markdown Author");
  regSetStr(HKEY_CURRENT_USER, appKey + L"\\DefaultIcon", nullptr, icon);
  regSetStr(HKEY_CURRENT_USER, appKey + L"\\shell\\open\\command", nullptr, command);
  for (const wchar_t* ext : kExts)
    regSetNone(HKEY_CURRENT_USER, appKey + L"\\SupportedTypes", ext);

  // Default apps only deep-links to an app that appears under
  // Software\RegisteredApplications, with its types in a Capabilities key.
  const std::wstring capabilities = L"Software\\MarkdownAuthor\\Capabilities";
  regSetStr(HKEY_CURRENT_USER, capabilities, L"ApplicationName", L"Markdown Author");
  regSetStr(HKEY_CURRENT_USER, capabilities, L"ApplicationDescription",
            L"Markdown editor and viewer");
  for (const wchar_t* ext : kExts)
    regSetStr(HKEY_CURRENT_USER, capabilities + L"\\FileAssociations", ext, progId);
  regSetStr(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", L"MarkdownAuthor",
            capabilities);

  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

HandlerStatus handlerStatus() {
  std::string exeUtf8 = executablePath();
  if (exeUtf8.empty()) return HandlerStatus::Unknown;
  const std::wstring exe = toWide(exeUtf8);
  const std::wstring progId = L"MarkdownAuthor.md";
  const std::wstring classes = L"Software\\Classes\\";

  // Our own registration must still point at this executable.
  std::wstring command =
      regGetStr(HKEY_CURRENT_USER, classes + progId + L"\\shell\\open\\command", nullptr);
  if (command.empty() || !commandRunsExe(command, exe)) return HandlerStatus::NotDefault;

  // Each extension must resolve to our prog id: an explicit per-user choice wins,
  // then the user's Classes default, then the machine-wide one.
  bool resolvedAny = false;
  for (const wchar_t* ext : kExts) {
    std::wstring name = ext;
    std::wstring chosen = regGetStr(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\" + name +
            L"\\UserChoice",
        L"ProgId");
    if (chosen.empty()) chosen = regGetStr(HKEY_CURRENT_USER, classes + name, nullptr);
    if (chosen.empty()) chosen = regGetStr(HKEY_CLASSES_ROOT, name, nullptr);
    if (chosen.empty()) continue;
    resolvedAny = true;
    if (_wcsicmp(chosen.c_str(), progId.c_str()) != 0) return HandlerStatus::NotDefault;
  }
  return resolvedAny ? HandlerStatus::Default : HandlerStatus::NotDefault;
}

void requestDefaultHandler() {
  // Windows protects the per-user default choice, so send the user to this app's
  // entry in Default apps rather than writing UserChoice ourselves. The name is
  // the value registered under HKCU\Software\RegisteredApplications and is
  // already URI-safe.
  HINSTANCE r = ShellExecuteW(
      nullptr, L"open",
      L"ms-settings:defaultapps?registeredAppUser=MarkdownAuthor", nullptr, nullptr,
      SW_SHOWNORMAL);
  if (reinterpret_cast<INT_PTR>(r) <= 32)
    r = ShellExecuteW(nullptr, L"open", L"ms-settings:defaultapps", nullptr, nullptr,
                      SW_SHOWNORMAL);
  if (reinterpret_cast<INT_PTR>(r) <= 32)
    ShellExecuteW(nullptr, L"open", L"control.exe", L"/name Microsoft.DefaultPrograms",
                  nullptr, SW_SHOWNORMAL);
}

void unregisterFileTypes(bool allUsers) {
  unregisterCurrentUserClasses();
  if (allUsers) {
    unregisterLoadedUserClasses();
    unregisterOfflineUserClasses();
  }
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

const std::string& lastError() { return g.error; }

}  // namespace plat

#endif  // _WIN32

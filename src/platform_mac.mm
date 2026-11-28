// Markdown Author — macOS (Cocoa) backend.
#if defined(__APPLE__)

#import <Cocoa/Cocoa.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreServices/CoreServices.h>

#include <fcntl.h>
#include <mach/mach_time.h>
#include <sys/acl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "platform.h"

@class MAView;

namespace plat {
namespace detail {

struct MacState {
  NSWindow* window = nil;
  MAView* view = nil;
  id delegate = nil;
  std::deque<Event> queue;
  std::string error;
  std::string title = "Markdown Author";
  double scale = 1.0;
  uint64_t start = 0;
  mach_timebase_info_data_t timebase{1, 1};
  int width = 0, height = 0;
};

MacState g;

void post(const Event& ev) { g.queue.push_back(ev); }

void postClose() {
  Event e;
  e.type = EventType::Close;
  post(e);
}

void postSimple(EventType type) {
  Event e;
  e.type = type;
  post(e);
}

void postOpenFile(const std::string& path) {
  if (path.empty()) return;
  Event e;
  e.type = EventType::OpenFile;
  e.text = path;
  post(e);
}

// Window sizes and pointer positions arrive in points; the framebuffer is in
// device pixels, so everything crossing the boundary is scaled here.
int toPixels(double points) { return int(points * g.scale + 0.5); }

double nowSeconds() {
  const uint64_t now = mach_absolute_time();
  return double(now - g.start) * double(g.timebase.numer) /
         double(g.timebase.denom) / 1e9;
}

std::string utf8(NSString* s) {
  if (!s) return std::string();
  const char* c = [s UTF8String];
  return c ? std::string(c) : std::string();
}

KeyCode keyFromEvent(NSEvent* e) {
  switch ([e keyCode]) {
    case 123: return KeyCode::Left;
    case 124: return KeyCode::Right;
    case 125: return KeyCode::Down;
    case 126: return KeyCode::Up;
    case 115: return KeyCode::Home;
    case 119: return KeyCode::End;
    case 116: return KeyCode::PageUp;
    case 121: return KeyCode::PageDown;
    case 117: return KeyCode::Delete;
    case 51: return KeyCode::Backspace;
    case 36:
    case 76: return KeyCode::Enter;
    case 48: return KeyCode::Tab;
    case 53: return KeyCode::Escape;
    case 49: return KeyCode::Space;
    case 122: return KeyCode::F1;
    case 120: return KeyCode::F2;
    case 99: return KeyCode::F3;
    case 118: return KeyCode::F4;
    case 96: return KeyCode::F5;
    case 97: return KeyCode::F6;
    case 98: return KeyCode::F7;
    case 100: return KeyCode::F8;
    case 101: return KeyCode::F9;
    case 109: return KeyCode::F10;
    case 103: return KeyCode::F11;
    case 111: return KeyCode::F12;
    default: break;
  }
  NSString* chars = [e charactersIgnoringModifiers];
  if ([chars length] == 1) {
    const unichar c = [chars characterAtIndex:0];
    if (c >= 'a' && c <= 'z') return KeyCode(int('A' + (c - 'a')));
    if (c >= 'A' && c <= 'Z') return KeyCode(int(c));
    if (c >= '0' && c <= '9') return KeyCode(int(c));
  }
  return KeyCode::Unknown;
}

void postResize() {
  if (!g.window) return;
  NSScreen* screen = [g.window screen];
  if (screen) {
    const CGFloat s = [screen backingScaleFactor];
    if (s > 0) g.scale = double(s);
  }
  NSRect bounds = g.window.contentView ? [g.window.contentView bounds] : NSZeroRect;
  g.width = toPixels(bounds.size.width);
  g.height = toPixels(bounds.size.height);
  Event e;
  e.type = EventType::Resize;
  e.width = g.width;
  e.height = g.height;
  post(e);
}

// The view keeps the last frame; drawing happens inside -drawRect: where AppKit
// has already set up the context, so nothing is ever painted out of band.
void releasePixels(void* info, const void* data, size_t size) {
  (void)info;
  (void)size;
  std::free(const_cast<void*>(data));
}

}  // namespace detail
}  // namespace plat

@interface MAView : NSView {
 @private
  CGImageRef image_;
}
- (void)setFrameImage:(CGImageRef)image;
@end

@implementation MAView

- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)becomeFirstResponder { return YES; }

- (void)dealloc {
  if (image_) CGImageRelease(image_);
}

- (void)setFrameImage:(CGImageRef)image {
  if (image == image_) return;
  if (image) CGImageRetain(image);
  if (image_) CGImageRelease(image_);
  image_ = image;
  [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
  (void)dirtyRect;
  [[NSColor blackColor] setFill];
  NSRectFill([self bounds]);
  CGImageRef image = image_;
  if (!image) return;
  CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
  if (!ctx) return;
  const NSRect bounds = [self bounds];
  CGContextSaveGState(ctx);
  CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
  // The view is flipped, so undo the flip to draw the image the right way up.
  CGContextTranslateCTM(ctx, 0, NSHeight(bounds));
  CGContextScaleCTM(ctx, 1, -1);
  CGContextDrawImage(ctx, CGRectMake(0, 0, NSWidth(bounds), NSHeight(bounds)), image);
  CGContextRestoreGState(ctx);
}

- (void)keyDown:(NSEvent*)event {
  plat::Event ev;
  const NSEventModifierFlags flags = [event modifierFlags];
  ev.shift = (flags & NSEventModifierFlagShift) != 0;
  ev.ctrl = (flags & NSEventModifierFlagControl) != 0;
  ev.alt = (flags & NSEventModifierFlagOption) != 0;
  ev.meta = (flags & NSEventModifierFlagCommand) != 0;
  const plat::KeyCode code = plat::detail::keyFromEvent(event);
  if (code != plat::KeyCode::Unknown) {
    ev.type = plat::EventType::KeyDown;
    ev.key = code;
    ev.repeat = [event isARepeat];
    plat::detail::post(ev);
    return;
  }
  if (!ev.meta && !ev.ctrl) {
    NSString* chars = [event characters];
    if ([chars length] > 0) {
      const std::string text = plat::detail::utf8(chars);
      // Drop control characters such as return and backspace.
      std::string clean;
      for (char c : text)
        if ((unsigned char)c >= 32) clean.push_back(c);
      if (!clean.empty()) {
        ev.type = plat::EventType::Text;
        ev.text = clean;
        plat::detail::post(ev);
      }
    }
  }
}

- (void)keyUp:(NSEvent*)event {
  (void)event;
}

- (void)mouseDown:(NSEvent*)event {
  const NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
  plat::Event ev;
  ev.type = plat::EventType::MouseDown;
  ev.x = plat::detail::toPixels(p.x);
  ev.y = plat::detail::toPixels(p.y);
  ev.button = 1;
  ev.shift = ([event modifierFlags] & NSEventModifierFlagShift) != 0;
  plat::detail::post(ev);
}

- (void)mouseUp:(NSEvent*)event {
  const NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
  plat::Event ev;
  ev.type = plat::EventType::MouseUp;
  ev.x = plat::detail::toPixels(p.x);
  ev.y = plat::detail::toPixels(p.y);
  ev.button = 1;
  plat::detail::post(ev);
}

- (void)mouseDragged:(NSEvent*)event {
  [self mouseMoved:event];
}

- (void)mouseMoved:(NSEvent*)event {
  const NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
  plat::Event ev;
  ev.type = plat::EventType::MouseMove;
  ev.x = plat::detail::toPixels(p.x);
  ev.y = plat::detail::toPixels(p.y);
  plat::detail::post(ev);
}

- (void)scrollWheel:(NSEvent*)event {
  const NSPoint p = [self convertPoint:[event locationInWindow] fromView:nil];
  plat::Event ev;
  ev.type = plat::EventType::MouseWheel;
  ev.x = plat::detail::toPixels(p.x);
  ev.y = plat::detail::toPixels(p.y);
  double dy = [event scrollingDeltaY];
  if ([event hasPreciseScrollingDeltas]) dy /= 10.0;
  ev.wheelY = float(dy * -1.0);  // positive means scroll up
  plat::detail::post(ev);
}

// Dropping a Markdown file on the window opens it, like Finder's Open With.
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
  NSPasteboard* board = [sender draggingPasteboard];
  if ([board availableTypeFromArray:@[ NSPasteboardTypeFileURL ]])
    return NSDragOperationCopy;
  return NSDragOperationNone;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
  NSPasteboard* board = [sender draggingPasteboard];
  NSArray* urls = [board readObjectsForClasses:@[ [NSURL class] ]
                                       options:@{
                                         NSPasteboardURLReadingFileURLsOnlyKey : @YES
                                       }];
  NSURL* url = [urls firstObject];
  if (!url || ![url isFileURL]) return NO;
  plat::detail::postOpenFile(plat::detail::utf8([url path]));
  return YES;
}

@end

@interface MADelegate : NSObject <NSApplicationDelegate, NSWindowDelegate>
@end

@implementation MADelegate

// Closing the window goes through the application so unsaved work is offered a
// chance to be saved first; the window is closed from shutdown().
- (BOOL)windowShouldClose:(NSWindow*)sender {
  (void)sender;
  plat::detail::postClose();
  return NO;
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app {
  (void)app;
  return YES;
}

// Cmd+Q (menu, Dock or AppleScript) is routed back through the same prompt.
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)app {
  (void)app;
  plat::detail::postClose();
  return NSTerminateCancel;
}

- (BOOL)applicationShouldHandleReopen:(NSApplication*)app
                    hasVisibleWindows:(BOOL)visible {
  (void)app;
  if (!visible && plat::detail::g.window)
    [plat::detail::g.window makeKeyAndOrderFront:nil];
  return YES;
}

- (void)application:(NSApplication*)app openURLs:(NSArray<NSURL*>*)urls {
  (void)app;
  for (NSURL* url in urls) {
    if (![url isFileURL]) continue;
    plat::detail::postOpenFile(plat::detail::utf8([url path]));
  }
}

- (BOOL)applicationSupportsSecureRestorableState:(NSApplication*)app {
  (void)app;
  return YES;
}

// Regaining focus re-checks the default handler and the open file, matching the
// other backends; losing it leaves the caret unfocused.
- (void)windowDidBecomeKey:(NSNotification*)notification {
  (void)notification;
  plat::detail::postSimple(plat::EventType::FocusGained);
}

- (void)windowDidResignKey:(NSNotification*)notification {
  (void)notification;
  plat::detail::postSimple(plat::EventType::FocusLost);
}

- (void)windowDidResize:(NSNotification*)notification {
  (void)notification;
  plat::detail::postResize();
}

- (void)windowDidChangeBackingProperties:(NSNotification*)notification {
  (void)notification;
  plat::detail::postResize();
}

@end

namespace plat {
namespace detail {

// Replaces the view's frame with a copy of the framebuffer: the CGImage owns
// the pixels, so a resize in the caller cannot leave it pointing at freed
// memory.
void presentFrame(const ma::Framebuffer& fb) {
  if (!g.view || fb.px.empty()) return;
  const size_t bytes = fb.px.size() * sizeof(uint32_t);
  void* copy = std::malloc(bytes);
  if (!copy) return;
  std::memcpy(copy, fb.px.data(), bytes);
  CGDataProviderRef provider =
      CGDataProviderCreateWithData(nullptr, copy, bytes, releasePixels);
  if (!provider) {
    std::free(copy);
    return;
  }
  CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
  CGImageRef image = CGImageCreate(
      size_t(fb.w), size_t(fb.h), 8, 32, size_t(fb.w) * 4, space,
      kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little, provider, nullptr,
      false, kCGRenderingIntentDefault);
  if (space) CGColorSpaceRelease(space);
  CGDataProviderRelease(provider);  // the image retains what it needs
  if (!image) return;
  g.width = fb.w;
  g.height = fb.h;
  [g.view setFrameImage:image];
  CGImageRelease(image);
  [g.view display];
}

}  // namespace detail
}  // namespace plat

namespace plat {

bool init(const char* title, int width, int height) {
  @autoreleasepool {
    mach_timebase_info(&detail::g.timebase);
    detail::g.start = mach_absolute_time();

    NSApplication* app = [NSApplication sharedApplication];
    [app setActivationPolicy:NSApplicationActivationPolicyRegular];

    MADelegate* delegate = [[MADelegate alloc] init];
    detail::g.delegate = delegate;
    [app setDelegate:delegate];

    // A minimal menu bar: the application menu owns About and Quit, while every
    // editing command is handled by the view so the buffer stays authoritative.
    NSMenu* menuBar = [[NSMenu alloc] init];
    NSMenuItem* appItem = [[NSMenuItem alloc] init];
    [menuBar addItem:appItem];
    NSMenu* appMenu = [[NSMenu alloc] initWithTitle:@"Markdown Author"];
    [appMenu addItemWithTitle:@"About Markdown Author"
                       action:@selector(orderFrontStandardAboutPanel:)
                keyEquivalent:@""];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"Hide Markdown Author"
                       action:@selector(hide:)
                keyEquivalent:@"h"];
    [appMenu addItemWithTitle:@"Quit Markdown Author"
                       action:@selector(terminate:)
                keyEquivalent:@"q"];
    [appItem setSubmenu:appMenu];
    [app setMainMenu:menuBar];

    // A remembered window size can be wider than the display it is reopened on;
    // keep a margin so the title bar and both edges stay reachable.
    NSScreen* mainScreen = [NSScreen mainScreen];
    if (mainScreen) {
      const NSRect visible = [mainScreen visibleFrame];
      if (visible.size.width > 200 && width > visible.size.width - 40)
        width = int(visible.size.width - 40);
      if (visible.size.height > 200 && height > visible.size.height - 40)
        height = int(visible.size.height - 40);
    }

    const NSRect frame = NSMakeRect(0, 0, width, height);
    const NSWindowStyleMask style =
        NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
        NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    detail::g.window = [[NSWindow alloc] initWithContentRect:frame
                                                  styleMask:style
                                                    backing:NSBackingStoreBuffered
                                                      defer:NO];
    if (!detail::g.window) {
      detail::g.error = "Could not create the application window.";
      return false;
    }
    [detail::g.window setTitle:[NSString stringWithUTF8String:title ? title : ""]];
    [detail::g.window setMinSize:NSMakeSize(640, 420)];
    [detail::g.window setReleasedWhenClosed:NO];
    [detail::g.window setDelegate:delegate];
    [detail::g.window center];

    MAView* view = [[MAView alloc] initWithFrame:frame];
    [view registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
    [detail::g.window setContentView:view];
    [detail::g.window makeFirstResponder:view];
    detail::g.view = view;

    NSScreen* screen = [detail::g.window screen];
    detail::g.scale = screen ? double([screen backingScaleFactor]) : 1.0;
    if (detail::g.scale <= 0) detail::g.scale = 1.0;

    // The window is sized in points but the interface is rendered in pixels, so
    // the first Resize event reports the device-pixel size of the content view.
    [app finishLaunching];
    [detail::g.window makeKeyAndOrderFront:nil];
    [app activateIgnoringOtherApps:YES];
    detail::postResize();
  }
  return true;
}

void shutdown() {
  @autoreleasepool {
    [NSApp setDelegate:nil];
    detail::g.delegate = nil;
    if (detail::g.window) {
      [detail::g.window setDelegate:nil];
      [detail::g.window orderOut:nil];
      [detail::g.window close];
      detail::g.window = nil;
    }
    detail::g.view = nil;
  }
}

bool nextEvent(Event& ev, int timeoutMs) {
  @autoreleasepool {
    if (detail::g.queue.empty()) {
      NSDate* until =
          [NSDate dateWithTimeIntervalSinceNow:double(timeoutMs) / 1000.0];
      while (detail::g.queue.empty()) {
        NSEvent* e = [NSApp nextEventMatchingMask:NSEventMaskAny
                                        untilDate:until
                                           inMode:NSDefaultRunLoopMode
                                          dequeue:YES];
        if (!e) break;
        [NSApp sendEvent:e];
        // Keep draining what is already waiting, then wait again for the rest
        // of the timeout so a burst of input is not split across ticks.
        until = [NSDate distantPast];
      }
    }
    if (detail::g.queue.empty()) {
      ev.type = EventType::NoEvent;
      return false;
    }
    ev = std::move(detail::g.queue.front());
    detail::g.queue.pop_front();
    return true;
  }
}

void present(const ma::Framebuffer& fb) {
  @autoreleasepool {
    detail::presentFrame(fb);
  }
}

void setTitle(const std::string& title) {
  if (!detail::g.window) return;
  NSString* s = [NSString stringWithUTF8String:title.c_str()];
  [detail::g.window setTitle:s ? s : @""];
}

void setCursor(int kind) {
  if (kind == CursorIBeam)
    [[NSCursor IBeamCursor] set];
  else if (kind == CursorHand)
    [[NSCursor pointingHandCursor] set];
  else
    [[NSCursor arrowCursor] set];
}

void setDarkAppearance(bool dark) {
  NSAppearanceName name = dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua;
  NSAppearance* appearance = [NSAppearance appearanceNamed:name];
  if (!appearance) return;
  [NSApp setAppearance:appearance];
  if (detail::g.window) [detail::g.window setAppearance:appearance];
}

double seconds() { return detail::nowSeconds(); }

double monitorScale() {
  if (detail::g.window) {
    NSScreen* screen = [detail::g.window screen];
    if (screen) {
      const CGFloat s = [screen backingScaleFactor];
      if (s > 0) return double(s);
    }
  }
  if (detail::g.scale > 0) return detail::g.scale;
  NSScreen* screen = [NSScreen mainScreen];
  return screen ? double([screen backingScaleFactor]) : 1.0;
}

std::string openFileDialog() {
  @autoreleasepool {
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    [panel setCanChooseFiles:YES];
    [panel setCanChooseDirectories:NO];
    [panel setAllowsMultipleSelection:NO];
    [panel setAllowedFileTypes:@[ @"md", @"markdown", @"txt", @"text" ]];
    if ([panel runModal] == NSModalResponseOK) {
      NSURL* url = [[panel URLs] firstObject];
      if (url) return detail::utf8([url path]);
    }
  }
  return std::string();
}

std::string saveFileDialog(const std::string& suggestedName) {
  @autoreleasepool {
    NSSavePanel* panel = [NSSavePanel savePanel];
    [panel setAllowedFileTypes:@[ @"md", @"markdown", @"txt" ]];
    [panel setNameFieldStringValue:[NSString stringWithUTF8String:suggestedName.c_str()]];
    if ([panel runModal] == NSModalResponseOK) {
      NSURL* url = [panel URL];
      if (url) return detail::utf8([url path]);
    }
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
  if (exists) {
    acl_t acl = acl_get_file(target.c_str(), ACL_TYPE_EXTENDED);
    if (acl) {
      const bool applied = acl_set_file(temp.c_str(), ACL_TYPE_EXTENDED, acl) == 0;
      acl_free(acl);
      if (!applied) return false;
    }
  }
  // Flush before publishing so the rename cannot expose unflushed data.
  const int fd = ::open(temp.c_str(), O_WRONLY);
  if (fd < 0) return false;
#ifdef F_FULLFSYNC
  // fsync() only reaches the drive cache on macOS; ask for a hardware flush.
  bool flushed = ::fcntl(fd, F_FULLFSYNC) == 0;
  if (!flushed) flushed = ::fsync(fd) == 0;
#else
  bool flushed = ::fsync(fd) == 0;
#endif
  ::close(fd);
  return flushed && std::rename(temp.c_str(), target.c_str()) == 0;
}

std::string clipboardGet() {
  @autoreleasepool {
    NSPasteboard* board = [NSPasteboard generalPasteboard];
    NSString* s = [board stringForType:NSPasteboardTypeString];
    return detail::utf8(s);
  }
}

void clipboardSet(const std::string& text) {
  @autoreleasepool {
    NSPasteboard* board = [NSPasteboard generalPasteboard];
    [board clearContents];
    NSString* s = [NSString stringWithUTF8String:text.c_str()];
    if (s) [board setString:s forType:NSPasteboardTypeString];
  }
}

void openUrl(const std::string& url) {
  @autoreleasepool {
    NSString* s = [NSString stringWithUTF8String:url.c_str()];
    if (!s) return;
    NSURL* u = [NSURL URLWithString:s];
    if (u) [[NSWorkspace sharedWorkspace] openURL:u];
  }
}

std::string executablePath() {
  @autoreleasepool {
    return detail::utf8([[NSBundle mainBundle] executablePath]);
  }
}

std::string configDir() {
  static std::string cached;
  if (!cached.empty()) return cached;
  @autoreleasepool {
    NSArray* paths = NSSearchPathForDirectoriesInDomains(
        NSApplicationSupportDirectory, NSUserDomainMask, YES);
    if ([paths count] == 0) return std::string();
    NSString* dir = [[paths objectAtIndex:0]
        stringByAppendingPathComponent:@"Markdown Author"];
    [[NSFileManager defaultManager] createDirectoryAtPath:dir
                             withIntermediateDirectories:YES
                                              attributes:nil
                                                   error:nil];
    cached = detail::utf8(dir);
  }
  return cached;
}

void registerFileTypes() {
  @autoreleasepool {
    CFBundleRef bundle = CFBundleGetMainBundle();
    if (!bundle) return;
    CFStringRef bundleId = CFBundleGetIdentifier(bundle);
    if (!bundleId) return;  // an unbundled binary cannot own a file type
    LSSetDefaultRoleHandlerForContentType(CFSTR("net.daringfireball.markdown"),
                                          kLSRolesAll, bundleId);
  }
}

HandlerStatus handlerStatus() {
  @autoreleasepool {
    CFBundleRef bundle = CFBundleGetMainBundle();
    if (!bundle) return HandlerStatus::Unknown;
    CFStringRef bundleId = CFBundleGetIdentifier(bundle);
    if (!bundleId) return HandlerStatus::Unknown;
    CFStringRef current = nullptr;
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
    current = LSCopyDefaultRoleHandlerForContentType(
        CFSTR("net.daringfireball.markdown"), kLSRolesViewer);
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
    if (!current) return HandlerStatus::NotDefault;
    const bool same = CFStringCompare(current, bundleId, 0) == kCFCompareEqualTo;
    CFRelease(current);
    return same ? HandlerStatus::Default : HandlerStatus::NotDefault;
  }
}

void requestDefaultHandler() { registerFileTypes(); }

void unregisterFileTypes(bool allUsers) {
  (void)allUsers;
  // LaunchServices does not let an application drop its own association without
  // user confirmation; the registration is simply left in place.
}

const std::string& lastError() { return detail::g.error; }

}  // namespace plat

#endif  // __APPLE__

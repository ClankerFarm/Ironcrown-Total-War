#include "stability.h"
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/message.h>
#import <objc/runtime.h>

#include "window_cocoa.h"

#include <cmath>
#include <cstdio>

#include "input_cocoa.h"
#include "qol_features.h"

namespace mfmtw::feral {

namespace {

Class GameWindowClass() {
  static Class cls = objc_getClass("CFeralNSWindow");
  return cls;
}

double UptimeSeconds() { return NSProcessInfo.processInfo.systemUptime; }

bool LeftMouseButtonDown() { return (NSEvent.pressedMouseButtons & 1u) != 0; }

// Calls an argument-less method that only Feral's window class declares.
void SendIfAvailable(id target, const char* name) {
  const SEL sel = sel_registerName(name);
  if ([target respondsToSelector:sel]) {
    reinterpret_cast<void (*)(id, SEL)>(objc_msgSend)(target, sel);
  }
}

mfmtw::qol::WindowResizeGuard::Size RoundedSize(NSSize size) {
  return {static_cast<int>(std::lround(size.width)), static_cast<int>(std::lround(size.height))};
}

}  // namespace

bool IsGameWindow(NSWindow* window) {
  return window && GameWindowClass() && [window isKindOfClass:GameWindowClass()];
}

bool GameWindowTakesMouse(NSWindow* window) {
  if (!window || !window.isKeyWindow || !NSApp.isActive || window.ignoresMouseEvents ||
      window.attachedSheet) {
    return false;
  }
  NSWindow* modal = NSApp.modalWindow;
  return !modal || modal == window;
}

int FeralFrameState(NSWindow* window) {
  if (!IsGameWindow(window)) return mfmtw::qol::kFrameStateIdle;
  static Ivar ivar = class_getInstanceVariable(GameWindowClass(), "mFrameState");
  if (!ivar) return mfmtw::qol::kFrameStateIdle;
  const auto* base = reinterpret_cast<const char*>((__bridge const void*)window);
  return *reinterpret_cast<const int*>(base + ivar_getOffset(ivar));
}

void ReleaseStuckFrameState(NSWindow* window) {
  if (!NSThread.isMainThread || !IsGameWindow(window)) return;
  static mfmtw::qol::StuckFrameStateGuard guard;
  static int last_logged = mfmtw::qol::kFrameStateIdle;
  const int state = FeralFrameState(window);
  if (state != last_logged) {
    mfmtw::qol::DiagLog("display", "Feral mFrameState %d -> %d inLiveResize=%d buttons=0x%lx",
                        last_logged, state, window.inLiveResize ? 1 : 0,
                        static_cast<unsigned long>(NSEvent.pressedMouseButtons));
    last_logged = state;
  }
  if (!guard.Update(state, LeftMouseButtonDown(), window.inLiveResize, UptimeSeconds())) return;

  ironstats::Record(ironstats::FrameRelease);
  const bool drag = state == mfmtw::qol::kFrameStateLiveDrag;
  std::fprintf(stderr, "[ironcrown-feral][display] ended stuck Feral live %s (mFrameState=%d)\n",
               drag ? "drag" : "resize", state);
  if (drag) {
    SendIfAvailable(window, "didEndLiveDrag");
  } else {
    const SEL did_end = sel_registerName("windowDidEndLiveResize:");
    if ([window respondsToSelector:did_end]) {
      NSNotification* note =
          [NSNotification notificationWithName:NSWindowDidEndLiveResizeNotification object:window];
      reinterpret_cast<void (*)(id, SEL, NSNotification*)>(objc_msgSend)(window, did_end, note);
    }
  }
  if (FeralFrameState(window) != mfmtw::qol::kFrameStateIdle) {
    SendIfAvailable(window, "didEndFrameChange");
  }
}

void StartFrameStateWatch() {
  dispatch_async(dispatch_get_main_queue(), ^{
    NSTimer* timer = [NSTimer timerWithTimeInterval:0.2
                                            repeats:YES
                                              block:^(__unused NSTimer* t) {
                                                for (NSWindow* window in NSApp.windows) {
                                                  ReleaseStuckFrameState(window);
                                                }
                                              }];
    [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
  });
}

void RestoreCachedWindowFocus(NSWindow* window) {
  if (!NSThread.isMainThread || !IsGameWindow(window) || !window.isVisible ||
      !GameWindowTakesMouse(window)) {
    return;
  }
  const SEL getter = sel_registerName("cachedIsActive");
  const SEL setter = sel_registerName("setCachedIsActive:");
  if (![window respondsToSelector:getter] || ![window respondsToSelector:setter]) return;
  if (reinterpret_cast<BOOL (*)(id, SEL)>(objc_msgSend)(window, getter)) return;
  if (!window.isOnActiveSpace) return;
  reinterpret_cast<void (*)(id, SEL, BOOL)>(objc_msgSend)(window, setter, YES);
  std::fprintf(stderr,
               "[ironcrown-feral][click] restored cached focus on active game window\n");
}

void InstallWindowResizeGuard() {
  Class cls = GameWindowClass();
  const SEL sel = @selector(setFrame:display:);
  Method method = cls ? class_getInstanceMethod(cls, sel) : nullptr;
  if (!method) return;
  using SetFrameFn = void (*)(id, SEL, NSRect, BOOL);
  const auto original = reinterpret_cast<SetFrameFn>(method_getImplementation(method));

  IMP replacement = imp_implementationWithBlock(^(NSWindow* window, NSRect frame, BOOL display) {
    if (NSThread.isMainThread) {
      static mfmtw::qol::WindowResizeGuard guard;
      static __weak NSWindow* last_window = nil;
      static __weak NSScreen* last_screen = nil;
      if (last_window != window || last_screen != window.screen) {
        guard.Reset();
        last_window = window;
        last_screen = window.screen;
      }
      const bool eligible = window.isVisible && window.screen && window.isKeyWindow &&
                            NSApp.isActive && !window.inLiveResize && !window.isMiniaturized &&
                            (window.styleMask & NSWindowStyleMaskFullScreen) == 0 &&
                            NSEvent.pressedMouseButtons == 0;
      const auto current = RoundedSize(window.frame.size);
      const auto next = RoundedSize(frame.size);
      if (!(current == next)) {
        mfmtw::qol::DiagLog("display", "setFrame:display: %dx%d -> %dx%d eligible=%d", current.w,
                            current.h, next.w, next.h, eligible ? 1 : 0);
      }
      if (guard.ShouldSuppress(current, next, UptimeSeconds(), eligible)) {
        const auto total = ironstats::Record(ironstats::ResizeSuppressed);
        // Keep the first event even on a forced quit. Sample repeated loop requests.
        if ((total & (total - 1)) == 0) {
          std::fprintf(stderr, "[ironcrown-feral][resize] blocked %dx%d -> %dx%d total=%llu\n",
                       current.w, current.h, next.w, next.h, static_cast<unsigned long long>(total));
        }
        mfmtw::qol::DiagLog("display", "suppressed repeated window shrink to %.0fx%.0f",
                            frame.size.width, frame.size.height);
        return;
      }
    }
    original(window, sel, frame, display);
  });
  class_replaceMethod(cls, sel, replacement, method_getTypeEncoding(method));
}

namespace {

void LogWindowNote(NSNotification* note) {
  if (![note.object isKindOfClass:NSWindow.class] || !IsGameWindow(note.object)) return;
  NSWindow* window = note.object;
  const NSSize content = window.contentView ? window.contentView.bounds.size : NSZeroSize;
  const NSSize screen = window.screen ? window.screen.frame.size : NSZeroSize;
  mfmtw::qol::DiagLog(
      "display",
      "%s window=%ld frame=%.0fx%.0f content=%.0fx%.0f screen=%.0fx%.0f backing=%.2f "
      "fullscreen=%d key=%d active=%d",
      note.name.UTF8String, static_cast<long>(window.windowNumber), window.frame.size.width,
      window.frame.size.height, content.width, content.height, screen.width, screen.height,
      window.backingScaleFactor, (window.styleMask & NSWindowStyleMaskFullScreen) != 0 ? 1 : 0,
      window.isKeyWindow ? 1 : 0, NSApp.isActive ? 1 : 0);
}

void LogViewNote(NSNotification* note) {
  static Class metal_view = objc_getClass("CFeralMetalView");
  static Class feral_view = objc_getClass("CFeralNSView");
  if (![note.object isKindOfClass:NSView.class]) return;
  NSView* view = note.object;
  if (!(metal_view && [view isKindOfClass:metal_view]) &&
      !(feral_view && [view isKindOfClass:feral_view])) {
    return;
  }
  mfmtw::qol::DiagLog("display", "%s view=%s frame=%.0fx%.0f@(%.0f,%.0f) bounds=%.0fx%.0f",
                      note.name.UTF8String, object_getClassName(view), view.frame.size.width,
                      view.frame.size.height, view.frame.origin.x, view.frame.origin.y,
                      view.bounds.size.width, view.bounds.size.height);
}

bool SizeChanged(NSSize a, NSSize b) {
  return std::lround(a.width) != std::lround(b.width) ||
         std::lround(a.height) != std::lround(b.height);
}

// Replaces a CAMetalLayer setter with one that logs through `make_block(original)`.
void WrapLayerSetter(const char* name, id (^make_block)(IMP original, SEL sel)) {
  Class cls = objc_getClass("CAMetalLayer");
  const SEL sel = sel_registerName(name);
  Method method = cls ? class_getInstanceMethod(cls, sel) : nullptr;
  if (!method) return;
  IMP replacement = imp_implementationWithBlock(make_block(method_getImplementation(method), sel));
  class_replaceMethod(cls, sel, replacement, method_getTypeEncoding(method));
}

}  // namespace

void InstallCocoaDisplayDiagnostics() {
  if (!GameWindowClass()) {
    mfmtw::qol::DiagLog("display", "Feral window class unavailable");
    return;
  }
  NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
  for (NSNotificationName name in @[
         NSWindowDidBecomeKeyNotification, NSWindowDidResignKeyNotification,
         NSWindowDidResizeNotification, NSWindowDidChangeScreenNotification,
         NSWindowDidChangeBackingPropertiesNotification, NSWindowWillEnterFullScreenNotification,
         NSWindowDidEnterFullScreenNotification, NSWindowWillExitFullScreenNotification,
         NSWindowDidExitFullScreenNotification
       ]) {
    [center addObserverForName:name
                        object:nil
                         queue:nil
                    usingBlock:^(NSNotification* note) { LogWindowNote(note); }];
  }
  [center addObserverForName:NSApplicationDidChangeScreenParametersNotification
                      object:nil
                       queue:nil
                  usingBlock:^(__unused NSNotification* note) {
                    mfmtw::qol::DiagLog("display", "screen parameters changed");
                  }];
  for (NSNotificationName name in
       @[ NSViewFrameDidChangeNotification, NSViewBoundsDidChangeNotification ]) {
    [center addObserverForName:name
                        object:nil
                         queue:nil
                    usingBlock:^(NSNotification* note) { LogViewNote(note); }];
  }

  WrapLayerSetter("setDrawableSize:", ^id(IMP original, SEL sel) {
    return ^(CALayer* layer, CGSize next) {
      const CGSize current = [[layer valueForKey:@"drawableSize"] sizeValue];
      if (SizeChanged(current, next)) {
        mfmtw::qol::DiagLog("display", "CAMetalLayer setDrawableSize: %.0fx%.0f -> %.0fx%.0f",
                            current.width, current.height, next.width, next.height);
      }
      reinterpret_cast<void (*)(id, SEL, CGSize)>(original)(layer, sel, next);
    };
  });
  WrapLayerSetter("setBounds:", ^id(IMP original, SEL sel) {
    return ^(CALayer* layer, CGRect next) {
      const CGSize current = layer.bounds.size;
      if (SizeChanged(current, next.size)) {
        mfmtw::qol::DiagLog("display", "CAMetalLayer setBounds: %.0fx%.0f -> %.0fx%.0f",
                            current.width, current.height, next.size.width, next.size.height);
      }
      reinterpret_cast<void (*)(id, SEL, CGRect)>(original)(layer, sel, next);
    };
  });
  WrapLayerSetter("setContentsScale:", ^id(IMP original, SEL sel) {
    return ^(CALayer* layer, CGFloat next) {
      if (std::fabs(layer.contentsScale - next) > 0.01) {
        mfmtw::qol::DiagLog("display", "CAMetalLayer setContentsScale: %.2f -> %.2f",
                            layer.contentsScale, next);
      }
      reinterpret_cast<void (*)(id, SEL, CGFloat)>(original)(layer, sel, next);
    };
  });
  mfmtw::qol::DiagLog("display", "window diagnostics installed");
}

}  // namespace mfmtw::feral

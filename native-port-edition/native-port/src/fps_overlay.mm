#include "fps_overlay.h"

#if defined(__APPLE__)
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <SDL3/SDL.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>

#include "runtime/hle/user32_window.h"

@interface MfmtwFpsOverlayView : NSView
@property(nonatomic, strong) NSTextField* label;
- (void)updateFps:(double)fps frameMs:(double)frameMs;
@end

@implementation MfmtwFpsOverlayView

- (instancetype)initWithFrame:(NSRect)frameRect {
  self = [super initWithFrame:frameRect];
  if (self) {
    self.wantsLayer = YES;
    self.layer.backgroundColor = [[NSColor colorWithWhite:0.06 alpha:0.74] CGColor];
    self.layer.cornerRadius = 7.0;
    self.layer.borderWidth = 1.0;
    self.layer.borderColor = [[NSColor colorWithWhite:1.0 alpha:0.18] CGColor];
    self.autoresizingMask = NSViewMinXMargin | NSViewMinYMargin;

    _label = [NSTextField labelWithString:@"-- FPS"];
    _label.font = [NSFont monospacedDigitSystemFontOfSize:12.5 weight:NSFontWeightSemibold];
    _label.textColor = [NSColor systemGreenColor];
    _label.alignment = NSTextAlignmentCenter;
    _label.frame = NSMakeRect(8, 3, frameRect.size.width - 16, frameRect.size.height - 6);
    _label.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [self addSubview:_label];
  }
  return self;
}

- (NSInteger)tag {
  return 0x4D465053;  // 'MFPS'
}

- (NSView*)hitTest:(NSPoint)point {
  (void)point;
  return nil;  // Click-through so mouse clicks always reach the game
}

- (void)updateFps:(double)fps frameMs:(double)frameMs {
  char buf[48];
  std::snprintf(buf, sizeof buf, "%.0f FPS  •  %.1f ms", fps, frameMs);
  _label.stringValue = [NSString stringWithUTF8String:buf];
  if (fps >= 55.0) {
    _label.textColor = [NSColor colorWithRed:0.35 green:0.95 blue:0.48 alpha:1.0];
  } else if (fps >= 30.0) {
    _label.textColor = [NSColor colorWithRed:1.0 green:0.78 blue:0.25 alpha:1.0];
  } else {
    _label.textColor = [NSColor colorWithRed:1.0 green:0.38 blue:0.35 alpha:1.0];
  }
}

@end

namespace mfmtw::fps {

void EnsureAppIcon() {
  static std::atomic<bool> applied{false};
  if (applied.load(std::memory_order_acquire)) return;

  const char* icon_env = std::getenv("MFMTW_APP_ICON");
  if (!icon_env || !*icon_env) {
    applied.store(true, std::memory_order_release);
    return;
  }
  if (!NSApp) return;
  if (applied.exchange(true, std::memory_order_acq_rel)) return;

  NSString* iconPath = [NSString stringWithUTF8String:icon_env];
  dispatch_async(dispatch_get_main_queue(), ^{
    NSImage* img = [[NSImage alloc] initWithContentsOfFile:iconPath];
    if (img) [NSApp setApplicationIconImage:img];
  });
}

void OnFramePresented(double fps, double frame_ms) {
  SDL_Window* sdl_win = recomp::PrimarySdlWindow();
  if (!sdl_win) return;
  void* raw_nswin = SDL_GetPointerProperty(
      SDL_GetWindowProperties(sdl_win),
      SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
      nullptr);
  if (!raw_nswin) return;
  NSWindow* ns_win = (__bridge NSWindow*)raw_nswin;

  dispatch_async(dispatch_get_main_queue(), ^{
    NSView* content = ns_win.contentView;
    if (!content) return;
    static const NSInteger kOverlayTag = 0x4D465053;  // 'MFPS'
    MfmtwFpsOverlayView* hud = [content viewWithTag:kOverlayTag];
    if (!hud) {
      const CGFloat w = 154.0;
      const CGFloat h = 26.0;
      const NSRect b = content.bounds;
      hud = [[MfmtwFpsOverlayView alloc]
          initWithFrame:NSMakeRect(b.size.width - w - 12.0, b.size.height - h - 12.0, w, h)];
      [content addSubview:hud positioned:NSWindowAbove relativeTo:nil];
    }
    [hud updateFps:fps frameMs:frame_ms];
  });
}

}  // namespace mfmtw::fps

#else

namespace mfmtw::fps {
void OnFramePresented(double, double) {}
void EnsureAppIcon() {}
}  // namespace mfmtw::fps

#endif

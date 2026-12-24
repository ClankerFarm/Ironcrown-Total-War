#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>

#include "fps_overlay.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <thread>

#include "qol_features.h"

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
  return nil;  // Click-through so mouse clicks always reach the game.
}

- (void)updateFps:(double)fps frameMs:(double)frameMs {
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.0f FPS  •  %.1f ms", fps, frameMs);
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

@interface MfmtwSessionTimerView : NSView
@property(nonatomic, strong) NSTextField* label;
- (void)updateElapsedSeconds:(uint64_t)totalSeconds;
@end

@implementation MfmtwSessionTimerView

- (instancetype)initWithFrame:(NSRect)frameRect {
  self = [super initWithFrame:frameRect];
  if (self) {
    self.wantsLayer = YES;
    self.layer.backgroundColor = [[NSColor colorWithWhite:0.06 alpha:0.74] CGColor];
    self.layer.cornerRadius = 7.0;
    self.layer.borderWidth = 1.0;
    self.layer.borderColor = [[NSColor colorWithWhite:1.0 alpha:0.18] CGColor];
    self.autoresizingMask = NSViewMinXMargin | NSViewMinYMargin;

    _label = [NSTextField labelWithString:@"00:00"];
    _label.font = [NSFont monospacedDigitSystemFontOfSize:12.5 weight:NSFontWeightSemibold];
    _label.textColor = [NSColor colorWithWhite:0.94 alpha:1.0];
    _label.alignment = NSTextAlignmentCenter;
    _label.frame = NSMakeRect(8, 3, frameRect.size.width - 16, frameRect.size.height - 6);
    _label.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [self addSubview:_label];
  }
  return self;
}

- (NSInteger)tag {
  return 0x4D544D52;  // 'MTMR'
}

- (NSView*)hitTest:(NSPoint)point {
  (void)point;
  return nil;  // Click-through so mouse clicks always reach the game.
}

- (void)updateElapsedSeconds:(uint64_t)totalSeconds {
  const uint64_t hours = totalSeconds / 3600ULL;
  const uint64_t mins = (totalSeconds % 3600ULL) / 60ULL;
  const uint64_t secs = totalSeconds % 60ULL;
  char buf[32];
  if (hours > 0) {
    std::snprintf(buf, sizeof(buf), "%llu:%02llu:%02llu",
                  static_cast<unsigned long long>(hours),
                  static_cast<unsigned long long>(mins),
                  static_cast<unsigned long long>(secs));
  } else {
    std::snprintf(buf, sizeof(buf), "%02llu:%02llu",
                  static_cast<unsigned long long>(mins),
                  static_cast<unsigned long long>(secs));
  }
  _label.stringValue = [NSString stringWithUTF8String:buf];
}

@end

// tdebug: a click-through text panel that grows with its text.
@interface MfmtwTdebugView : NSView
@property(nonatomic, strong) NSTextField* label;
- (void)showText:(NSString*)text;
- (void)moveToPointer:(NSPoint)pointer in:(NSRect)bounds;
@end

@implementation MfmtwTdebugView

- (instancetype)initWithFrame:(NSRect)frameRect {
  self = [super initWithFrame:frameRect];
  if (self) {
    self.wantsLayer = YES;
    self.layer.backgroundColor = [[NSColor colorWithWhite:0.05 alpha:0.80] CGColor];
    self.layer.cornerRadius = 7.0;
    self.layer.borderWidth = 1.0;
    self.layer.borderColor = [[NSColor colorWithWhite:1.0 alpha:0.18] CGColor];
    self.autoresizingMask = NSViewNotSizable;

    _label = [NSTextField labelWithString:@""];
    _label.font = [NSFont monospacedSystemFontOfSize:11.0 weight:NSFontWeightRegular];
    _label.textColor = [NSColor colorWithWhite:0.94 alpha:1.0];
    _label.maximumNumberOfLines = 0;
    [self addSubview:_label];
  }
  return self;
}

- (NSInteger)tag {
  return 0x4D544442;  // 'MTDB'
}

- (NSView*)hitTest:(NSPoint)point {
  (void)point;
  return nil;  // Click-through so mouse clicks always reach the game.
}

- (void)showText:(NSString*)text {
  _label.stringValue = text;
  [_label sizeToFit];
  const NSSize size = _label.frame.size;
  [self setFrameSize:NSMakeSize(size.width + 16.0, size.height + 12.0)];
  [_label setFrameOrigin:NSMakePoint(8.0, 6.0)];
}

- (void)moveToPointer:(NSPoint)pointer in:(NSRect)bounds {
  const NSSize size = self.frame.size;
  const auto spot = mfmtw::qol::PlacePanelAtPointer(
      static_cast<float>(pointer.x * bounds.size.width),
      static_cast<float>((1.0 - pointer.y) * bounds.size.height), static_cast<float>(size.width),
      static_cast<float>(size.height), static_cast<float>(bounds.size.width),
      static_cast<float>(bounds.size.height));
  const NSPoint origin = NSMakePoint(std::round(spot.x), std::round(spot.y));
  if (!NSEqualPoints(origin, self.frame.origin)) [self setFrameOrigin:origin];
}

@end

namespace mfmtw::feral {

namespace {

NSWindow* FindGameWindow() {
  if (!NSApp) return nil;
  NSWindow* win = [NSApp keyWindow];
  if (win && win.isVisible && !win.isSheet && win.contentView &&
      win.contentView.bounds.size.width >= 320.0) {
    return win;
  }
  win = [NSApp mainWindow];
  if (win && win.isVisible && !win.isSheet && win.contentView &&
      win.contentView.bounds.size.width >= 320.0) {
    return win;
  }
  for (NSWindow* candidate in [NSApp windows]) {
    if (candidate.isVisible && !candidate.isSheet && candidate.contentView &&
        candidate.contentView.bounds.size.width >= 320.0) {
      return candidate;
    }
  }
  return nil;
}

void PublishFpsSample(double fps, double frame_ms) {
  dispatch_async(dispatch_get_main_queue(), ^{
    NSWindow* win = FindGameWindow();
    if (!win) return;
    NSView* content = win.contentView;
    if (!content) return;

    static constexpr NSInteger kOverlayTag = 0x4D465053;  // 'MFPS'
    MfmtwFpsOverlayView* hud = [content viewWithTag:kOverlayTag];
    if (!hud) {
      constexpr CGFloat kW = 154.0;
      constexpr CGFloat kH = 26.0;
      const NSRect b = content.bounds;
      hud = [[MfmtwFpsOverlayView alloc]
          initWithFrame:NSMakeRect(b.size.width - kW - 12.0, b.size.height - kH - 12.0, kW, kH)];
      [content addSubview:hud positioned:NSWindowAbove relativeTo:nil];
    }
    [hud updateFps:fps frameMs:frame_ms];
  });
}

void PublishSessionTimer(uint64_t elapsed_seconds, bool below_fps) {
  dispatch_async(dispatch_get_main_queue(), ^{
    NSWindow* win = FindGameWindow();
    if (!win) return;
    NSView* content = win.contentView;
    if (!content) return;

    static constexpr NSInteger kTimerTag = 0x4D544D52;  // 'MTMR'
    MfmtwSessionTimerView* hud = [content viewWithTag:kTimerTag];
    if (!hud) {
      constexpr CGFloat kW = 92.0;
      constexpr CGFloat kH = 26.0;
      const CGFloat top_offset = below_fps ? (12.0 + 26.0 + 6.0) : 12.0;
      const NSRect b = content.bounds;
      hud = [[MfmtwSessionTimerView alloc]
          initWithFrame:NSMakeRect(b.size.width - kW - 12.0, b.size.height - kH - top_offset,
                                   kW, kH)];
      [content addSubview:hud positioned:NSWindowAbove relativeTo:nil];
    }
    [hud updateElapsedSeconds:elapsed_seconds];
  });
}

constexpr NSInteger kTdebugPanelTag = 0x4D544442;  // 'MTDB'
std::atomic<float> g_tdebug_pointer_x{0.0f};
std::atomic<float> g_tdebug_pointer_y{0.0f};
std::atomic<bool> g_tdebug_move_queued{false};

void PlaceTdebugPanel(MfmtwTdebugView* panel, NSView* content) {
  [panel moveToPointer:NSMakePoint(g_tdebug_pointer_x.load(), g_tdebug_pointer_y.load())
                    in:content.bounds];
}

}  // namespace

void MoveTdebugPanel(float pointer_x, float pointer_y) {
  g_tdebug_pointer_x.store(pointer_x);
  g_tdebug_pointer_y.store(pointer_y);
  if (g_tdebug_move_queued.exchange(true)) return;  // The queued move takes the newest position.
  dispatch_async(dispatch_get_main_queue(), ^{
    g_tdebug_move_queued.store(false);
    NSView* content = FindGameWindow().contentView;
    MfmtwTdebugView* panel = [content viewWithTag:kTdebugPanelTag];
    if (panel) PlaceTdebugPanel(panel, content);
  });
}

void PublishTdebugPanel(const std::string& text) {
  NSString* shown = [[NSString alloc] initWithBytes:text.data()
                                             length:text.size()
                                           encoding:NSUTF8StringEncoding];
  if (!shown) {  // The game's names may hold single-byte accented letters.
    shown = [[NSString alloc] initWithBytes:text.data()
                                     length:text.size()
                                   encoding:NSISOLatin1StringEncoding];
  }
  dispatch_async(dispatch_get_main_queue(), ^{
    NSView* content = FindGameWindow().contentView;
    if (!content) return;
    MfmtwTdebugView* panel = [content viewWithTag:kTdebugPanelTag];
    if (shown.length == 0) {
      [panel removeFromSuperview];
      return;
    }
    if (!panel) {
      panel = [[MfmtwTdebugView alloc] initWithFrame:NSMakeRect(12.0, 12.0, 100.0, 30.0)];
      [content addSubview:panel positioned:NSWindowAbove relativeTo:nil];
    }
    [panel showText:shown];
    PlaceTdebugPanel(panel, content);
  });
}

void TickFrameLimiter() {
  const int limit = mfmtw::qol::GetConfig().fps_limit;
  if (limit <= 0) return;
  using Clock = std::chrono::steady_clock;
  static thread_local Clock::time_point next_frame{};
  const auto period = std::chrono::nanoseconds(1000000000LL / limit);
  constexpr auto kSpinMargin = std::chrono::microseconds(1500);
  const auto now = Clock::now();
  if (next_frame.time_since_epoch().count() == 0 || now > next_frame + 4 * period) {
    // First frame, or we fell far behind (loading screen, hitch): restart pacing from now.
    next_frame = now + period;
    return;
  }
  if (now + kSpinMargin < next_frame) {
    std::this_thread::sleep_until(next_frame - kSpinMargin);
  }
  while (Clock::now() < next_frame) {
    std::this_thread::yield();
  }
  next_frame += period;
  const auto after = Clock::now();
  if (after > next_frame) {
    next_frame = after + period;
  }
}

void TickFpsOverlay() {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.fps_overlay && !cfg.session_timer) return;

  using Clock = std::chrono::steady_clock;
  static const Clock::time_point g_session_start = Clock::now();
  static std::mutex g_fps_mu;
  static Clock::time_point g_window_start{};
  static uint32_t g_frames = 0;

  double sample_fps = 0.0;
  double sample_ms = 0.0;
  uint64_t elapsed_seconds = 0;
  bool emit = false;
  {
    std::lock_guard<std::mutex> lock(g_fps_mu);
    const auto now = Clock::now();
    if (g_window_start.time_since_epoch().count() == 0) {
      g_window_start = now;
      g_frames = 0;
      return;
    }
    ++g_frames;
    const double elapsed_s = std::chrono::duration<double>(now - g_window_start).count();
    if (elapsed_s >= 0.50) {
      sample_fps = static_cast<double>(g_frames) / elapsed_s;
      sample_ms = (elapsed_s * 1000.0) / static_cast<double>(g_frames);
      elapsed_seconds = static_cast<uint64_t>(
          std::chrono::duration_cast<std::chrono::seconds>(now - g_session_start).count());
      g_window_start = now;
      g_frames = 0;
      emit = true;
    }
  }

  if (emit) {
    if (cfg.fps_overlay) {
      PublishFpsSample(sample_fps, sample_ms);
    }
    if (cfg.session_timer) {
      PublishSessionTimer(elapsed_seconds, cfg.fps_overlay);
    }
  }
}

}  // namespace mfmtw::feral

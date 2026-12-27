#import <AppKit/AppKit.h>
#import <objc/runtime.h>

#include "input_cocoa.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>

#include "feral_addresses.h"
#include "hook_engine.h"
#include "qol_features.h"
#include "window_cocoa.h"

namespace mfmtw::feral {

namespace {

// Apple HIToolbox Carbon virtual keycodes.
constexpr unsigned short kVK_ANSI_A = 0x00;
constexpr unsigned short kVK_ANSI_S = 0x01;
constexpr unsigned short kVK_ANSI_D = 0x02;
constexpr unsigned short kVK_ANSI_Q = 0x0C;
constexpr unsigned short kVK_ANSI_W = 0x0D;
constexpr unsigned short kVK_ANSI_E = 0x0E;
constexpr unsigned short kVK_ANSI_U = 0x20;
constexpr unsigned short kVK_ANSI_P = 0x23;
constexpr unsigned short kVK_ANSI_K = 0x28;
constexpr unsigned short kVK_ANSI_N = 0x2D;
constexpr unsigned short kVK_ANSI_M = 0x2E;
constexpr unsigned short kVK_Space = 0x31;
constexpr unsigned short kVK_Escape = 0x35;
constexpr unsigned short kVK_RightCommand = 0x36;
constexpr unsigned short kVK_Command = 0x37;
constexpr unsigned short kVK_Shift = 0x38;
constexpr unsigned short kVK_Option = 0x3A;
constexpr unsigned short kVK_Control = 0x3B;
constexpr unsigned short kVK_RightShift = 0x3C;
constexpr unsigned short kVK_RightOption = 0x3D;
constexpr unsigned short kVK_RightControl = 0x3E;
constexpr unsigned short kVK_Home = 0x73;
constexpr unsigned short kVK_LeftArrow = 0x7B;
constexpr unsigned short kVK_RightArrow = 0x7C;
constexpr unsigned short kVK_DownArrow = 0x7D;
constexpr unsigned short kVK_UpArrow = 0x7E;

std::mutex g_input_mu;
RawInputSnapshot g_raw{};
bool g_polled_space = false;
uint64_t g_drag_event_ms = 0;     // Last press or drag motion of a formation drag.
uint64_t g_drag_up_since_ms = 0;  // See IsDragReleaseLost.
mfmtw::qol::InputFilterState g_filter{};
std::atomic<float> g_backing_scale{1.0f};
std::atomic<float> g_view_aspect{16.0f / 9.0f};
uint64_t g_free_look_up_since_ms = 0;  // See IsDragReleaseLost.
std::atomic<bool> g_pointer_frozen{false};
std::atomic<bool> g_pointer_hide_wanted{false};
bool g_swizzled = false;

std::atomic<bool> g_tactical_zoom_toggle{false};
std::atomic<bool> g_tactical_zoom_cancel{false};
std::atomic<bool> g_tactical_zoom_active{false};
std::atomic<bool> g_battle_hud_hidden{false};
std::atomic<bool> g_battle_ai_toggle{false};
std::atomic<bool> g_mute_toggle{false};
bool g_swallow_m_up = false;
bool g_swallow_n_up = false;
bool g_swallow_k_up = false;
bool g_swallow_u_up = false;
bool g_swallow_esc_up = false;

void* TopCameraController() {
  auto* depth_ptr = GamePtr<uint32_t>(addr::kCamStackDepth);
  auto* stack_ptr = GamePtr<void**>(addr::kCamStackPtr);
  if (!depth_ptr || !stack_ptr) return nullptr;
  const uint32_t depth = *depth_ptr;
  void** stack = *stack_ptr;
  if (depth == 0 || !stack) return nullptr;
  return stack[depth - 1];
}

uint32_t MapCarbonKeycodeToScancode(unsigned short kc) {
  switch (kc) {
    case kVK_ANSI_A: return mfmtw::qol::kScancodeA;
    case kVK_ANSI_D: return mfmtw::qol::kScancodeD;
    case kVK_ANSI_E: return mfmtw::qol::kScancodeE;
    case kVK_ANSI_Q: return mfmtw::qol::kScancodeQ;
    case kVK_ANSI_S: return mfmtw::qol::kScancodeS;
    case kVK_ANSI_W: return mfmtw::qol::kScancodeW;
    case kVK_Escape: return mfmtw::qol::kScancodeEscape;
    case kVK_Home: return mfmtw::qol::kScancodeHome;
    case kVK_RightArrow: return mfmtw::qol::kScancodeRight;
    case kVK_LeftArrow: return mfmtw::qol::kScancodeLeft;
    case kVK_DownArrow: return mfmtw::qol::kScancodeDown;
    case kVK_UpArrow: return mfmtw::qol::kScancodeUp;
    case kVK_Control: return mfmtw::qol::kScancodeLCtrl;
    case kVK_Option: return mfmtw::qol::kScancodeLAlt;
    case kVK_Command: return mfmtw::qol::kScancodeLGui;
    case kVK_RightControl: return mfmtw::qol::kScancodeRCtrl;
    case kVK_RightOption: return mfmtw::qol::kScancodeRAlt;
    case kVK_RightCommand: return mfmtw::qol::kScancodeRGui;
    default: return 0;
  }
}

void UpdateModifiersFromFlagsLocked(NSEventModifierFlags flags) {
  g_raw.cmd = (flags & NSEventModifierFlagCommand) != 0;
  g_raw.ctrl = (flags & NSEventModifierFlagControl) != 0;
  g_raw.opt = (flags & NSEventModifierFlagOption) != 0;
  g_raw.shift = (flags & NSEventModifierFlagShift) != 0;
}

uint64_t SteadyMs() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count());
}

// Pointer position of a mouse event in backing pixels from the top left of the content view, with
// the size of that view so the position can be scaled to the game's client area. False when there
// is no usable view or, unless allow_outside, when the pointer is not over it.
bool ReadContentPoint(NSEvent* event, mfmtw::qol::ClickEdge* out, bool allow_outside) {
  NSView* view = event.window.contentView;
  if (!view) return false;
  const NSRect bounds = view.bounds;
  const NSPoint point = [view convertPoint:event.locationInWindow fromView:nil];
  const bool inside = NSPointInRect(point, bounds);
  if (NSIsEmptyRect(bounds) || (!allow_outside && !inside)) return false;
  const NSRect backing = [view convertRectToBacking:bounds];
  const NSPoint backing_point = [view convertPointToBacking:point];
  out->view_w = static_cast<int32_t>(std::lround(backing.size.width));
  out->view_h = static_cast<int32_t>(std::lround(backing.size.height));
  if (out->view_w <= 0 || out->view_h <= 0) return false;
  out->x = static_cast<int32_t>(std::floor(backing_point.x - backing.origin.x));
  out->y = static_cast<int32_t>(
      std::floor(view.isFlipped ? backing_point.y - backing.origin.y
                                : backing.origin.y + backing.size.height - backing_point.y));
  if (inside) {
    out->x = std::clamp(out->x, 0, out->view_w - 1);
    out->y = std::clamp(out->y, 0, out->view_h - 1);
  }
  out->t_ms = SteadyMs();
  return true;
}

uint32_t ModifierMk(const mfmtw::qol::InputEvent& ev) {
  return (ev.mod_shift ? 0x4u : 0u) | (ev.mod_ctrl ? 0x8u : 0u);  // MK_SHIFT, MK_CONTROL
}

// Hides or shows the pointer to match g_pointer_hide_wanted. AppKit counts hides, so each one must
// be undone exactly once. Main thread only.
void SyncPointerHidden() {
  static bool hidden = false;
  const bool wanted = g_pointer_hide_wanted.load();
  if (hidden == wanted) return;
  hidden = wanted;
  if (wanted) [NSCursor hide];
  else [NSCursor unhide];
}

// While the middle button turns the camera the pointer is hidden and held still, so the view can
// keep turning past the edge of the screen and the pointer comes back where it was. Feral's
// fullscreen mode may already have detached the pointer; it is then only hidden.
void SetPointerCaptured(bool captured) {
  if (g_pointer_hide_wanted.exchange(captured) != captured) {
    if ([NSThread isMainThread]) SyncPointerHidden();
    else dispatch_async(dispatch_get_main_queue(), ^{ SyncPointerHidden(); });
  }
  if (g_pointer_frozen.load() == captured) return;
  if (captured && *GamePtr<const uint8_t>(addr::kMouseManager) == 0) return;
  g_pointer_frozen.store(captured);
  CGAssociateMouseAndMouseCursorPosition(!captured);
}

}  // namespace

void SetPointerFreeForMenu(bool free) {
  dispatch_async(dispatch_get_main_queue(), ^{
    static bool options_changed = false, was_detached = false;
    static NSApplicationPresentationOptions before = 0;
    constexpr NSApplicationPresentationOptions kReveal =
        NSApplicationPresentationAutoHideDock | NSApplicationPresentationAutoHideMenuBar;
    constexpr NSApplicationPresentationOptions kHidden =
        NSApplicationPresentationHideDock | NSApplicationPresentationHideMenuBar;
    if (free != IsEscapeMenuOpen()) return;  // Already out of date.
    auto* mouse = GamePtr<uint8_t>(addr::kMouseManager);
    auto associate = GameFn<void (*)(void*, uint8_t)>(addr::kFnSetMouseAssociated);
    @try {
      if (free) {
        SetPointerCaptured(false);
        if (*mouse == 0) {
          was_detached = true;
          associate(mouse, 1u);
        }
        const NSApplicationPresentationOptions now = NSApp.currentSystemPresentationOptions;
        if (NSApp.active && (now & kHidden) != 0 && (now & NSApplicationPresentationFullScreen) == 0) {
          before = now;
          options_changed = true;
          NSApp.presentationOptions = kReveal;
          mfmtw::qol::DiagLog("display", "Escape menu: pointer free (options %lu, detached %d)",
                              static_cast<unsigned long>(now), was_detached ? 1 : 0);
        }
      } else {
        if (options_changed) NSApp.presentationOptions = before;
        options_changed = false;
        if (was_detached && *mouse != 0) associate(mouse, 0u);
        was_detached = false;
      }
    } @catch (NSException* e) {
      std::fprintf(stderr, "[ironcrown-feral] Escape menu: %s\n", e.reason.UTF8String);
    }
  });
}

namespace {

// Only clicks the game window itself takes: a focus-acquiring click (window not yet key)
// and clicks outside the content view are left to Feral, as is the release of such a press.
bool g_rescue_down_noted[2] = {false, false};

void NoteMouseEdgeForRescue(NSEvent* event, mfmtw::qol::ClickButton button, bool down,
                            bool swallowed, const mfmtw::qol::InputEvent& ev) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode && !cfg.diagnostic_log) return;
  const size_t bi = (button == mfmtw::qol::ClickButton::Right) ? 1u : 0u;
  // Cocoa counts clicks across buttons: left then right in quick succession has clickCount 2.
  static int last_down_button = -1;
  const int previous_button = last_down_button;
  if (down) last_down_button = static_cast<int>(bi);
  NSWindow* win = event.window;
  if (down) {
    g_rescue_down_noted[bi] = false;
    if (swallowed || !GameWindowTakesMouse(win)) return;
  } else {
    const bool had_down = g_rescue_down_noted[bi];
    g_rescue_down_noted[bi] = false;
    if (!had_down || swallowed || !win) return;
  }
  mfmtw::qol::ClickEdge e;
  if (!ReadContentPoint(event, &e, /*allow_outside=*/!down)) return;
  e.button = button;
  e.down = down;
  e.double_click = down && event.clickCount >= 2 && (event.clickCount % 2 == 0) &&
                   previous_button == static_cast<int>(bi);
  e.mk = (down ? (button == mfmtw::qol::ClickButton::Right ? 0x2u : 0x1u) : 0u) | ModifierMk(ev);
  NoteCocoaClickEdge(e);
  if (down) g_rescue_down_noted[bi] = true;
}

// Reports where the pointer is while no button is held, so hover highlights and tooltips recover
// when the game misses mouse moves.
void NoteMouseHover(NSEvent* event, const mfmtw::qol::InputEvent& ev) {
  NSWindow* win = event.window;
  mfmtw::qol::ClickEdge e;
  const bool usable = GameWindowTakesMouse(win) && win.isVisible &&
                      NSEvent.pressedMouseButtons == 0 &&
                      ReadContentPoint(event, &e, /*allow_outside=*/false);
  e.mk = ModifierMk(ev);
  NoteCocoaHover(usable ? &e : nullptr);
}

// MFMTW_DIAGNOSTIC_LOG: zoom and speed keys, scrolling and trackpad gestures.
void LogGestureDiagnostics(NSEvent* event) {
  switch (event.type) {
    case NSEventTypeKeyDown:
      switch (event.keyCode) {
        case 0x18: case 0x1B: case 0x1E: case 0x21:  // = - ] [
        case kVK_ANSI_P: case kVK_Space: case 0x45: case 0x4E:  // keypad + -
          mfmtw::qol::DiagLog("input", "key down kc=0x%x mods=0x%lx", event.keyCode,
                              static_cast<unsigned long>(event.modifierFlags & 0xffff0000u));
          break;
        default: break;
      }
      break;
    case NSEventTypeScrollWheel: {
      static uint64_t last_ms = 0;
      const uint64_t now = SteadyMs();
      if (now < last_ms + 250) break;
      last_ms = now;
      mfmtw::qol::DiagLog("input", "scroll dy=%.2f precise=%d phase=%lu momentum=%lu",
                          event.scrollingDeltaY, event.hasPreciseScrollingDeltas ? 1 : 0,
                          static_cast<unsigned long>(event.phase),
                          static_cast<unsigned long>(event.momentumPhase));
      break;
    }
    case NSEventTypeMagnify:
      mfmtw::qol::DiagLog("display", "NSEventTypeMagnify mag=%.3f phase=%lu", event.magnification,
                          static_cast<unsigned long>(event.phase));
      break;
    case NSEventTypeSmartMagnify:
      mfmtw::qol::DiagLog("display", "NSEventTypeSmartMagnify");
      break;
    case NSEventTypeBeginGesture:
    case NSEventTypeSwipe:
      mfmtw::qol::DiagLog("input", "gesture type=%ld dx=%.2f dy=%.2f",
                          static_cast<long>(event.type), event.deltaX, event.deltaY);
      break;
    default: break;
  }
}

// Command+U: queues the AI-control toggle for the game thread. Plain U stays the game's own key. Logs the outcome whether or not detailed
// logging is on; presses outside a battle stay quiet.
bool HandleBattleAiKey(const mfmtw::qol::InputEvent& ev, bool text_active) {
  const bool battle_cam = IsBattleCameraActive();
  const auto* battle = *GamePtr<const uint8_t*>(addr::kBattleStatePtr);
  const int phase = battle ? *reinterpret_cast<const int32_t*>(battle) : -1;
  const char* refused = nullptr;
  if (text_active) refused = "a text box has the keyboard";
  else if (ev.mod_ctrl || ev.mod_alt || ev.mod_shift) refused = "another modifier key held";
  else if (!battle_cam || IsStratCameraActive()) refused = "no battle camera";
  if (!refused) {
    g_battle_ai_toggle.store(true, std::memory_order_relaxed);
    std::fprintf(stderr, "[ironcrown-feral][ai] Command+U pressed: phase=%d\n", phase);
    return true;
  }
  if (battle_cam || phase == 5) {
    std::fprintf(stderr, "[ironcrown-feral][ai] Command+U refused: %s (phase=%d)\n", refused, phase);
  }
  return false;
}

// A Command+U press: true if it was taken. Reached from an event monitor, which runs before AppKit
// looks for menu shortcuts, and from the window; the second look at one event repeats the answer.
bool TakeBattleAiShortcut(NSEvent* event) {
  if (!mfmtw::qol::GetConfig().battle_ai_control || event.type != NSEventTypeKeyDown ||
      event.keyCode != kVK_ANSI_U || !(event.modifierFlags & NSEventModifierFlagCommand)) {
    return false;
  }
  if (event.isARepeat) return g_swallow_u_up;
  static NSTimeInterval last_time = -1.0;
  static bool last_taken = false;
  if (event.timestamp == last_time) return last_taken;
  mfmtw::qol::InputEvent ev{};
  ev.mod_cmd = true;
  ev.mod_ctrl = (event.modifierFlags & NSEventModifierFlagControl) != 0;
  ev.mod_alt = (event.modifierFlags & NSEventModifierFlagOption) != 0;
  ev.mod_shift = (event.modifierFlags & NSEventModifierFlagShift) != 0;
  last_time = event.timestamp;
  last_taken = HandleBattleAiKey(ev, IsTextInputActive());
  g_swallow_u_up = last_taken;
  return last_taken;
}

bool ProcessCocoaEvent(NSEvent* event) {
  if (!event) return false;
  // Added at the first event, when the game's NSApplication is up and running.
  static bool monitoring = false;
  if (!monitoring && mfmtw::qol::GetConfig().battle_ai_control) {
    monitoring = true;
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                          handler:^NSEvent*(NSEvent* key_event) {
                                            return TakeBattleAiShortcut(key_event) ? nil : key_event;
                                          }];
  }
  if (NSWindow* win = event.window) {
    const double sf = win.backingScaleFactor;
    if (sf > 0.0) {
      g_backing_scale.store(static_cast<float>(sf), std::memory_order_relaxed);
    }
  }
  const NSEventType type = [event type];
  const NSEventModifierFlags flags = [event modifierFlags];
  const auto& cfg = mfmtw::qol::GetConfig();

  mfmtw::qol::InputEvent ev{};
  ev.mod_cmd = (flags & NSEventModifierFlagCommand) != 0;
  ev.mod_ctrl = (flags & NSEventModifierFlagControl) != 0;
  ev.mod_alt = (flags & NSEventModifierFlagOption) != 0;
  ev.mod_shift = (flags & NSEventModifierFlagShift) != 0;

  bool track_in_filter = false;
  bool allow_swallow = false;
  bool space_changed = false;
  bool space_val = false;
  unsigned short keycode = 0;

  switch (type) {
    case NSEventTypeFlagsChanged: {
      keycode = [event keyCode];
      ev.scancode = MapCarbonKeycodeToScancode(keycode);
      bool down = false;
      if (keycode == kVK_Command || keycode == kVK_RightCommand) {
        down = ev.mod_cmd;
      } else if (keycode == kVK_Control || keycode == kVK_RightControl) {
        down = ev.mod_ctrl;
      } else if (keycode == kVK_Option || keycode == kVK_RightOption) {
        down = ev.mod_alt;
      } else if (keycode == kVK_Shift || keycode == kVK_RightShift) {
        down = ev.mod_shift;
      }
      if (ev.scancode != 0) {
        ev.kind = down ? mfmtw::qol::EventKind::KeyDown : mfmtw::qol::EventKind::KeyUp;
        track_in_filter = true;
      }
      break;
    }
    case NSEventTypeKeyDown:
    case NSEventTypeKeyUp: {
      const bool down = (type == NSEventTypeKeyDown);
      keycode = [event keyCode];
      if (keycode == kVK_Space) {
        space_changed = true;
        space_val = down;
      }
      ev.scancode = MapCarbonKeycodeToScancode(keycode);
      if (ev.scancode != 0) {
        ev.kind = down ? mfmtw::qol::EventKind::KeyDown : mfmtw::qol::EventKind::KeyUp;
        track_in_filter = true;
        // Let WASD/Arrows flow to CFeralKeyboard; Doze GetKeyboardState + WndProc
        // remap/suppress them cleanly. Only swallow strat rotate Q/E/Home or Escape drag cancel.
        if (ev.scancode == mfmtw::qol::kScancodeQ ||
            ev.scancode == mfmtw::qol::kScancodeE ||
            ev.scancode == mfmtw::qol::kScancodeHome ||
            ev.scancode == mfmtw::qol::kScancodeEscape) {
          allow_swallow = true;
        }
      }
      break;
    }
    case NSEventTypeLeftMouseDown:
      ev.kind = mfmtw::qol::EventKind::MouseButtonDown;
      ev.button = mfmtw::qol::kMouseButtonLeft;
      track_in_filter = true;
      allow_swallow = true;
      break;
    case NSEventTypeLeftMouseUp:
      ev.kind = mfmtw::qol::EventKind::MouseButtonUp;
      ev.button = mfmtw::qol::kMouseButtonLeft;
      track_in_filter = true;
      allow_swallow = true;
      break;
    case NSEventTypeRightMouseDown:
      ev.kind = mfmtw::qol::EventKind::MouseButtonDown;
      ev.button = mfmtw::qol::kMouseButtonRight;
      track_in_filter = true;
      allow_swallow = true;
      break;
    case NSEventTypeRightMouseUp:
      ev.kind = mfmtw::qol::EventKind::MouseButtonUp;
      ev.button = mfmtw::qol::kMouseButtonRight;
      track_in_filter = true;
      allow_swallow = true;
      break;
    case NSEventTypeOtherMouseDown:
      if ([event buttonNumber] == 2) {
        ev.kind = mfmtw::qol::EventKind::MouseButtonDown;
        ev.button = mfmtw::qol::kMouseButtonMiddle;
        track_in_filter = true;
        allow_swallow = true;
      }
      break;
    case NSEventTypeOtherMouseUp:
      if ([event buttonNumber] == 2) {
        ev.kind = mfmtw::qol::EventKind::MouseButtonUp;
        ev.button = mfmtw::qol::kMouseButtonMiddle;
        track_in_filter = true;
        allow_swallow = true;
      }
      break;
    case NSEventTypeMouseMoved:
    case NSEventTypeLeftMouseDragged:
    case NSEventTypeOtherMouseDragged:
      ev.kind = mfmtw::qol::EventKind::MouseMotion;
      ev.motion_xrel = static_cast<int32_t>([event deltaX]);
      ev.motion_frac = static_cast<float>([event deltaX]) - static_cast<float>(ev.motion_xrel);
      ev.motion_dy = static_cast<float>([event deltaY]);
      track_in_filter = true;
      allow_swallow = true;
      break;
    default:
      break;
  }

  ev.has_button_modifiers = ev.kind == mfmtw::qol::EventKind::MouseButtonDown;
  if (cfg.diagnostic_log) LogGestureDiagnostics(event);
  if (cfg.m2ex_mode) {
    if (type >= NSEventTypeLeftMouseDown && type <= NSEventTypeRightMouseDragged) {
      RestoreCachedWindowFocus(event.window);
      if (type == NSEventTypeMouseMoved) NoteMouseHover(event, ev);
    } else if (type == NSEventTypeKeyDown && keycode == kVK_Escape) {
      CancelPendingMousePresses();
    }
  }
  const bool is_left_edge =
      (type == NSEventTypeLeftMouseDown || type == NSEventTypeLeftMouseUp);
  const bool is_right_edge =
      (type == NSEventTypeRightMouseDown || type == NSEventTypeRightMouseUp);
  if (cfg.diagnostic_log && (is_left_edge || is_right_edge)) {
    NSWindow* win = event.window;
    NSPoint point = event.locationInWindow;
    const char* label =
        (type == NSEventTypeLeftMouseDown) ? "down" :
        (type == NSEventTypeLeftMouseUp) ? "up" :
        (type == NSEventTypeRightMouseDown) ? "rdown" : "rup";
    mfmtw::qol::DiagLog("click", "cocoa %s key=%d active=%d pos=%.1f,%.1f size=%.1fx%.1f clicks=%ld",
        label, win.isKeyWindow, NSApp.isActive,
        point.x, point.y, win.contentView.bounds.size.width, win.contentView.bounds.size.height,
        static_cast<long>(event.clickCount));
  }
  const bool text_active = IsTextInputActive();
  // Option+M, anywhere in the game: the mute shortcut, moved off Option+S.
  if (type == NSEventTypeKeyDown && keycode == kVK_ANSI_M) {
    if (ev.mod_alt && !ev.mod_cmd && !ev.mod_ctrl && !ev.mod_shift && !text_active) {
      if (![event isARepeat]) g_mute_toggle.store(true, std::memory_order_relaxed);
      g_swallow_m_up = true;
      return true;
    }
    g_swallow_m_up = false;
  } else if (type == NSEventTypeKeyUp && keycode == kVK_ANSI_M && g_swallow_m_up) {
    g_swallow_m_up = false;
    return true;
  }
  if (type == NSEventTypeKeyDown && keycode == kVK_ANSI_U) {
    if (TakeBattleAiShortcut(event)) return true;
    // AppKit may drop the release of a key pressed with Command, so a new press clears it.
    g_swallow_u_up = false;
  }
  if ((type == NSEventTypeKeyDown || type == NSEventTypeKeyUp) && !text_active) {
    const bool no_mods = !ev.mod_cmd && !ev.mod_ctrl && !ev.mod_alt;
    const bool in_battle = IsBattleCameraActive() && !IsStratCameraActive();
    if (type == NSEventTypeKeyDown) {
      if (in_battle && no_mods && !ev.mod_shift && ![event isARepeat]) {
        if (cfg.tactical_zoom && keycode == kVK_ANSI_N) {
          g_tactical_zoom_toggle.store(true, std::memory_order_relaxed);
          g_swallow_n_up = true;
          return true;
        }
        if (cfg.hide_battle_hud && keycode == kVK_ANSI_K) {
          const bool next = !g_battle_hud_hidden.load(std::memory_order_relaxed);
          g_battle_hud_hidden.store(next, std::memory_order_relaxed);
          mfmtw::qol::DiagLog("ui", "battle HUD %s (K key)", next ? "hidden" : "shown");
          g_swallow_k_up = true;
          return true;
        }
      }
      if (in_battle && keycode == kVK_Escape) {
        if (g_battle_hud_hidden.load(std::memory_order_relaxed)) {
          g_battle_hud_hidden.store(false, std::memory_order_relaxed);
        }
        if (g_tactical_zoom_active.load(std::memory_order_relaxed) && ![event isARepeat]) {
          g_tactical_zoom_cancel.store(true, std::memory_order_relaxed);
          g_swallow_esc_up = true;
          return true;
        }
      }
    } else {
      if (keycode == kVK_Escape && g_swallow_esc_up) {
        g_swallow_esc_up = false;
        return true;
      }
      if (keycode == kVK_ANSI_N && g_swallow_n_up) {
        g_swallow_n_up = false;
        return true;
      }
      if (keycode == kVK_ANSI_K && g_swallow_k_up) {
        g_swallow_k_up = false;
        return true;
      }
      if (keycode == kVK_ANSI_U && g_swallow_u_up) {
        g_swallow_u_up = false;
        return true;
      }
    }
  }
  if (track_in_filter) {
    ev.can_start_battle_drag = IsBattleMenuReadyForDrag();
    ev.strat_camera_active = IsStratCameraActive();
    ev.battle_camera_active = IsBattleCameraActive();
    ev.battle_fps_keyset = IsBattleFpsKeysetActive();
    if (cfg.free_look && ev.button == mfmtw::qol::kMouseButtonMiddle) {
      ev.time_ms = SteadyMs();
      mfmtw::qol::ClickEdge p;
      if (ReadContentPoint(event, &p, /*allow_outside=*/false)) {
        g_view_aspect.store(static_cast<float>(p.view_w) / static_cast<float>(p.view_h),
                            std::memory_order_relaxed);
        ev.free_look_camera = ev.strat_camera_active || IsRtsBattleCameraActive() ||
                              IsTotalWarBattleCameraActive();
      }
    }
  }

  bool swallow = false;
  {
    std::lock_guard<std::mutex> lock(g_input_mu);
    UpdateModifiersFromFlagsLocked(flags);
    if (space_changed) g_raw.space = space_val;

    if (track_in_filter) {
      // Safety guards: never leave drag/MMB swallow states latched outside their active mode.
      if (g_filter.battle_drag_mode != mfmtw::qol::FormationDragMode::None && !ev.battle_camera_active) {
        g_filter.battle_drag_mode = mfmtw::qol::FormationDragMode::None;
        g_filter.battle_drag_release_pending = false;
        g_filter.battle_drag_cancel_pending = true;
        mfmtw::qol::DiagLog("input", "cleared stale battle_drag_mode outside battle camera");
      }
      if (g_filter.strat_mmb_down && type == NSEventTypeLeftMouseDown &&
          (([NSEvent pressedMouseButtons] & (1u << 2)) == 0)) {
        g_filter.strat_mmb_down = false;
        mfmtw::qol::DiagLog("input", "cleared stale strat_mmb_down on LMB down");
      }

      // Plain motion means no button is down, so the release of a free look was lost.
      if (g_filter.free_look_held &&
          (type == NSEventTypeMouseMoved || type == NSEventTypeLeftMouseDown) &&
          ([NSEvent pressedMouseButtons] & (1u << 2)) == 0) {
        mfmtw::qol::EndFreeLook(g_filter);
        SetPointerCaptured(false);
        mfmtw::qol::DiagLog("camera", "free look ended: release never arrived");
      }

      const bool look_before = g_filter.free_look_held;
      const auto drag_before = g_filter.battle_drag_mode;
      const bool consumed = mfmtw::qol::TransformInputEvent(
          ev, g_filter, cfg.wasd, cfg.cmd_drag, cfg.campaign_rotate_camera,
          text_active, cfg.drag_rotate_option, cfg.m2ex_mode, cfg.free_look);
      if (g_filter.free_look_held != look_before) {
        g_free_look_up_since_ms = 0;
        SetPointerCaptured(g_filter.free_look_held);
        mfmtw::qol::DiagLog("camera", "free look %s", g_filter.free_look_held ? "held" : "released");
      }
      swallow = allow_swallow && consumed;
      if (drag_before != mfmtw::qol::FormationDragMode::None &&
          g_filter.battle_drag_mode == mfmtw::qol::FormationDragMode::None) {
        mfmtw::qol::DiagLog("input", "formation drag cancelled: %s",
                            type == NSEventTypeKeyDown ? "Escape"
                            : is_right_edge           ? "right click"
                                                      : "new left press without drag modifier");
      }
      if (g_filter.battle_drag_mode != mfmtw::qol::FormationDragMode::None &&
          !g_filter.battle_drag_release_pending &&
          (type == NSEventTypeLeftMouseDown || type == NSEventTypeLeftMouseDragged)) {
        g_drag_event_ms = SteadyMs();
        g_drag_up_since_ms = 0;
        mfmtw::qol::ClickEdge p;
        if (ReadContentPoint(event, &p, /*allow_outside=*/true)) {
          p.x = std::clamp(p.x, 0, p.view_w - 1);
          p.y = std::clamp(p.y, 0, p.view_h - 1);
          p.mk = ModifierMk(ev);
          NoteCocoaFormationDragPointer(p);
        }
      }
      if (is_left_edge) {
        NoteMouseEdgeForRescue(event, mfmtw::qol::ClickButton::Left,
                               type == NSEventTypeLeftMouseDown, swallow, ev);
      } else if (is_right_edge) {
        NoteMouseEdgeForRescue(event, mfmtw::qol::ClickButton::Right,
                               type == NSEventTypeRightMouseDown, swallow, ev);
      }
      if (swallow && (is_left_edge || is_right_edge)) {
        mfmtw::qol::DiagLog("input", "cocoa swallowed %s type=%d drag_mode=%d battle_cam=%d",
                            is_right_edge ? "RMB" : "LMB",
                            static_cast<int>(type), static_cast<int>(g_filter.battle_drag_mode),
                            ev.battle_camera_active ? 1 : 0);
      }
    }
  }
  if (!swallow &&
      (type == NSEventTypeKeyDown || type == NSEventTypeKeyUp || type == NSEventTypeFlagsChanged)) {
    uint16_t vk = 0;
    uint8_t sc = 0;
    bool ext = false;
    switch (keycode) {
      case 0x35: vk = 0x1B; sc = 0x01; break;             // Escape
      case 0x31: vk = 0x20; sc = 0x39; break;             // Space
      case 0x24: vk = 0x0D; sc = 0x1C; break;             // Return
      case 0x4C: vk = 0x0D; sc = 0x1C; ext = true; break; // Numpad Enter
      case 0x30: vk = 0x09; sc = 0x0F; break;             // Tab
      case 0x33: vk = 0x08; sc = 0x0E; break;             // Backspace
      case 0x75: vk = 0x2E; sc = 0x53; ext = true; break; // Delete
      case 0x73: vk = 0x24; sc = 0x47; ext = true; break; // Home
      case 0x77: vk = 0x23; sc = 0x4F; ext = true; break; // End
      case 0x74: vk = 0x21; sc = 0x49; ext = true; break; // PageUp
      case 0x79: vk = 0x22; sc = 0x51; ext = true; break; // PageDown
      case 0x7B: vk = 0x25; sc = 0x4B; ext = true; break; // Left
      case 0x7C: vk = 0x27; sc = 0x4D; ext = true; break; // Right
      case 0x7D: vk = 0x28; sc = 0x50; ext = true; break; // Down
      case 0x7E: vk = 0x26; sc = 0x48; ext = true; break; // Up
      case 0x38: vk = 0x10; sc = 0x2A; break;             // LShift
      case 0x3C: vk = 0x10; sc = 0x36; break;             // RShift
      case 0x3B: vk = 0x11; sc = 0x1D; break;             // LControl
      case 0x3E: vk = 0x11; sc = 0x1D; ext = true; break; // RControl
      case 0x3A: vk = 0x12; sc = 0x38; break;             // LOption
      case 0x3D: vk = 0x12; sc = 0x38; ext = true; break; // ROption
      case 0x00: vk = 'A'; sc = 0x1E; break;
      case 0x0B: vk = 'B'; sc = 0x30; break;
      case 0x08: vk = 'C'; sc = 0x2E; break;
      case 0x02: vk = 'D'; sc = 0x20; break;
      case 0x0E: vk = 'E'; sc = 0x12; break;
      case 0x03: vk = 'F'; sc = 0x21; break;
      case 0x05: vk = 'G'; sc = 0x22; break;
      case 0x04: vk = 'H'; sc = 0x23; break;
      case 0x22: vk = 'I'; sc = 0x17; break;
      case 0x26: vk = 'J'; sc = 0x24; break;
      case 0x28: vk = 'K'; sc = 0x25; break;
      case 0x25: vk = 'L'; sc = 0x26; break;
      case 0x2E: vk = 'M'; sc = 0x32; break;
      case 0x2D: vk = 'N'; sc = 0x31; break;
      case 0x1F: vk = 'O'; sc = 0x18; break;
      case 0x23: vk = 'P'; sc = 0x19; break;
      case 0x0C: vk = 'Q'; sc = 0x10; break;
      case 0x0F: vk = 'R'; sc = 0x13; break;
      case 0x01: vk = 'S'; sc = 0x1F; break;
      case 0x11: vk = 'T'; sc = 0x14; break;
      case 0x20: vk = 'U'; sc = 0x16; break;
      case 0x09: vk = 'V'; sc = 0x2F; break;
      case 0x0D: vk = 'W'; sc = 0x11; break;
      case 0x07: vk = 'X'; sc = 0x2D; break;
      case 0x10: vk = 'Y'; sc = 0x15; break;
      case 0x06: vk = 'Z'; sc = 0x2C; break;
      case 0x1D: vk = '0'; sc = 0x0B; break;
      case 0x12: vk = '1'; sc = 0x02; break;
      case 0x13: vk = '2'; sc = 0x03; break;
      case 0x14: vk = '3'; sc = 0x04; break;
      case 0x15: vk = '4'; sc = 0x05; break;
      case 0x17: vk = '5'; sc = 0x06; break;
      case 0x16: vk = '6'; sc = 0x07; break;
      case 0x1A: vk = '7'; sc = 0x08; break;
      case 0x1C: vk = '8'; sc = 0x09; break;
      case 0x19: vk = '9'; sc = 0x0A; break;
      case 0x7A: vk = 0x70; sc = 0x3B; break;             // F1
      case 0x78: vk = 0x71; sc = 0x3C; break;             // F2
      case 0x63: vk = 0x72; sc = 0x3D; break;             // F3
      case 0x76: vk = 0x73; sc = 0x3E; break;             // F4
      case 0x60: vk = 0x74; sc = 0x3F; break;             // F5
      case 0x61: vk = 0x75; sc = 0x40; break;             // F6
      case 0x62: vk = 0x76; sc = 0x41; break;             // F7
      case 0x64: vk = 0x77; sc = 0x42; break;             // F8
      case 0x65: vk = 0x78; sc = 0x43; break;             // F9
      case 0x6D: vk = 0x79; sc = 0x44; break;             // F10
      case 0x67: vk = 0x7A; sc = 0x57; break;             // F11
      case 0x6F: vk = 0x7B; sc = 0x58; break;             // F12
      case 0x32: vk = 0xC0; sc = 0x29; break;             // ` ~
      case 0x1B: vk = 0xBD; sc = 0x0C; break;             // - _
      case 0x18: vk = 0xBB; sc = 0x0D; break;             // = +
      case 0x21: vk = 0xDB; sc = 0x1A; break;             // [ {
      case 0x1E: vk = 0xDD; sc = 0x1B; break;             // ] }
      case 0x2A: vk = 0xDC; sc = 0x2B; break;             // \ |
      case 0x29: vk = 0xBA; sc = 0x27; break;             // ; :
      case 0x27: vk = 0xDE; sc = 0x28; break;             // ' "
      case 0x2B: vk = 0xBC; sc = 0x33; break;             // , <
      case 0x2F: vk = 0xBE; sc = 0x34; break;             // . >
      case 0x2C: vk = 0xBF; sc = 0x35; break;             // / ?
      default: break;
    }
    if (vk != 0) {
      if (type == NSEventTypeKeyDown) {
        if (!ev.mod_cmd && ![event isARepeat]) {
          const bool pause_key = keycode == kVK_ANSI_P && !text_active && !ev.mod_shift &&
                                 !ev.mod_ctrl && !ev.mod_alt;
          if (!pause_key || !NoteCocoaPauseKey()) NoteCocoaKeyEdge(vk, sc, ext, true);
        }
      } else if (type == NSEventTypeKeyUp) {
        if (!ev.mod_cmd) {
          NoteCocoaKeyEdge(vk, sc, ext, false);
        }
      } else if (type == NSEventTypeFlagsChanged) {
        bool mod_down = false;
        if (vk == 0x10) mod_down = ev.mod_shift;
        else if (vk == 0x11) mod_down = ev.mod_ctrl;
        else if (vk == 0x12) mod_down = (([event modifierFlags] & NSEventModifierFlagOption) != 0);
        NoteCocoaKeyEdge(vk, sc, ext, mod_down);
      }
    }
  }
  return swallow;
}

void HandleFocusLost() {
  g_rescue_down_noted[0] = g_rescue_down_noted[1] = false;
  ResetClickRescue();
  std::lock_guard<std::mutex> lock(g_input_mu);
  g_raw = {};
  g_polled_space = false;
  if (g_filter.battle_drag_mode != mfmtw::qol::FormationDragMode::None) {
    mfmtw::qol::DiagLog("input", "formation drag cancelled: focus lost");
  }
  mfmtw::qol::InputEvent ev{};
  ev.kind = mfmtw::qol::EventKind::FocusLost;
  const auto& cfg = mfmtw::qol::GetConfig();
  mfmtw::qol::TransformInputEvent(ev, g_filter, cfg.wasd, cfg.cmd_drag,
                                   cfg.campaign_rotate_camera, false,
                                   cfg.drag_rotate_option, cfg.m2ex_mode);
  SetPointerCaptured(false);
}

}  // namespace

// The game opens its console on the key Apple calls kVK_ANSI_Grave (keycode 50: ` ~ above Tab on
// US keyboards). On ISO/Nordic layouts that physical key is elsewhere or types something else, so
// with "Expanded Console Commands" on, an unmodified ' (apostrophe, on any layout) is delivered as
// that key instead: ' opens and closes the console. Shift+' (") and modified presses pass through.
NSEvent* RemapConsoleKey(NSEvent* event) {
  constexpr unsigned short kVK_ANSI_Grave = 0x32;
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!event || (!cfg.expanded_console && !cfg.m2ex_mode)) return event;
  const NSEventType type = [event type];
  if (type != NSEventTypeKeyDown && type != NSEventTypeKeyUp) return event;
  const NSEventModifierFlags mods = [event modifierFlags] &
      (NSEventModifierFlagShift | NSEventModifierFlagControl | NSEventModifierFlagOption |
       NSEventModifierFlagCommand);
  if (mods != 0 || [event keyCode] == kVK_ANSI_Grave) return event;
  NSString* chars = [event charactersIgnoringModifiers];
  if (chars.length != 1 || [chars characterAtIndex:0] != '\'') return event;
  NSEvent* mapped = [NSEvent keyEventWithType:type
                                     location:[event locationInWindow]
                                modifierFlags:[event modifierFlags]
                                    timestamp:[event timestamp]
                                 windowNumber:[event windowNumber]
                                      context:nil
                                   characters:@"`"
                  charactersIgnoringModifiers:@"`"
                                    isARepeat:[event isARepeat]
                                      keyCode:kVK_ANSI_Grave];
  static bool logged = false;
  if (mapped && type == NSEventTypeKeyDown && !logged) {
    logged = true;
    std::fprintf(stderr, "[ironcrown-feral] console key: ' delivered as the console key\n");
  }
  return mapped ? mapped : event;
}

}  // namespace mfmtw::feral

@interface NSWindow (IroncrownFeralInputSwizzle)
- (void)ic_feralSendEvent:(NSEvent*)event;
@end

@implementation NSWindow (IroncrownFeralInputSwizzle)
- (void)ic_feralSendEvent:(NSEvent*)event {
  event = mfmtw::feral::RemapConsoleKey(event);
  // Feral's window still needs the release that ends a live drag or resize, even when a battle
  // gesture consumed it.
  if (event && mfmtw::feral::ProcessCocoaEvent(event) &&
      (event.type != NSEventTypeLeftMouseUp ||
       mfmtw::feral::FeralFrameState(self) == mfmtw::qol::kFrameStateIdle)) {
    return;
  }
  [self ic_feralSendEvent:event];
  mfmtw::feral::ReleaseStuckFrameState(self);
}
@end

namespace mfmtw::feral {

void InstallCocoaInputHook() {
  if (g_swizzled) return;
  Class target_cls = objc_getClass("CFeralNSWindow");
  const char* cls_name = "CFeralNSWindow";
  if (!target_cls) {
    target_cls = [NSWindow class];
    cls_name = "NSWindow";
  }

  Method orig = class_getInstanceMethod(target_cls, @selector(sendEvent:));
  Method swiz = class_getInstanceMethod([NSWindow class], @selector(ic_feralSendEvent:));
  if (!orig || !swiz) {
    std::fprintf(stderr, "[ironcrown-feral] hook cocoa_sendEvent: method lookup failed (%s)\n", cls_name);
    return;
  }

  if (class_addMethod(target_cls, @selector(ic_feralSendEvent:),
                      method_getImplementation(swiz), method_getTypeEncoding(swiz))) {
    swiz = class_getInstanceMethod(target_cls, @selector(ic_feralSendEvent:));
  }
  method_exchangeImplementations(orig, swiz);

  [[NSNotificationCenter defaultCenter]
      addObserverForName:NSApplicationDidResignActiveNotification
                  object:nil
                   queue:nil
              usingBlock:^(__unused NSNotification* note) {
                HandleFocusLost();
              }];

  // Switching windows within the app need not deactivate the app.
  [[NSNotificationCenter defaultCenter]
      addObserverForName:NSWindowDidResignKeyNotification object:nil queue:nil
              usingBlock:^(NSNotification* note) {
                if (![note.object isKindOfClass:target_cls]) return;
                HandleFocusLost();
                mfmtw::qol::DiagLog("click", "game window resigned key");
              }];

  StartFrameStateWatch();
  g_swizzled = true;
  std::fprintf(stderr, "[ironcrown-feral] hook cocoa_sendEvent on %s OK\n", cls_name);
}

bool IsTextInputActive() {
  auto* p = GamePtr<uint8_t>(addr::kShortcutsEnabled);
  return p != nullptr && *p == 0;
}

bool IsStratCameraActive() {
  auto* view_ptr = GamePtr<void*>(addr::kStratMapViewPtr);
  if (!view_ptr || !*view_ptr) return false;
  void* top = TopCameraController();
  if (!top) return false;
  const uint64_t vt = *reinterpret_cast<const uint64_t*>(top);
  return vt == GameAddr(addr::kVtCamStratMap);
}

bool IsBattleCameraActive() {
  void* top = TopCameraController();
  if (!top) return false;
  const uint64_t vt = *reinterpret_cast<const uint64_t*>(top);
  for (uint64_t static_vt : addr::kVtBattleCams) {
    if (vt == GameAddr(static_vt)) return true;
  }
  return false;
}

bool IsRtsBattleCameraActive() {
  void* top = TopCameraController();
  if (!top) return false;
  const uint64_t vt = *reinterpret_cast<const uint64_t*>(top);
  return vt == GameAddr(addr::kVtBattleCams[0]);
}

bool IsTotalWarBattleCameraActive() {
  void* top = TopCameraController();
  if (!top) return false;
  const uint64_t vt = *reinterpret_cast<const uint64_t*>(top);
  return vt == GameAddr(addr::kVtBattleCams[1]);
}

bool IsBattleFpsKeysetActive() {
  auto* keyset = GamePtr<uint32_t>(addr::kActiveKeyset);
  return keyset != nullptr && *keyset == 1;
}

float GetGameWindowBackingScale() {
  return g_backing_scale.load(std::memory_order_relaxed);
}

RawInputSnapshot GetRawInputSnapshot() {
  std::lock_guard<std::mutex> lock(g_input_mu);
  return g_raw;
}

bool IsSpaceHeld() {
  std::lock_guard<std::mutex> lock(g_input_mu);
  return g_raw.space || g_polled_space;
}

bool IsWalkModifierHeld() {
  const auto& cfg = mfmtw::qol::GetConfig();
  std::lock_guard<std::mutex> lock(g_input_mu);
  if (cfg.cmd_drag) {
    return g_raw.ctrl;
  }
  return g_raw.ctrl || g_raw.cmd;
}

void UpdatePolledSpaceState(bool down) {
  std::lock_guard<std::mutex> lock(g_input_mu);
  g_polled_space = down;
}

void ConsumeBattleDragState(mfmtw::qol::FormationDragMode* out_mode,
                            bool* out_release,
                            bool* out_cancel,
                            bool* out_shift,
                            float* out_rot_dx) {
  std::lock_guard<std::mutex> lock(g_input_mu);
  if (g_filter.battle_drag_mode != mfmtw::qol::FormationDragMode::None &&
      !g_filter.battle_drag_release_pending &&
      mfmtw::qol::IsDragReleaseLost(([NSEvent pressedMouseButtons] & 1u) != 0, SteadyMs(),
                                    g_drag_event_ms, &g_drag_up_since_ms)) {
    g_filter.battle_drag_mode = mfmtw::qol::FormationDragMode::None;
    g_filter.battle_drag_cancel_pending = true;
    g_drag_up_since_ms = 0;
    mfmtw::qol::DiagLog("input", "formation drag cancelled: left button up, release never arrived");
  }
  if (out_mode) *out_mode = g_filter.battle_drag_mode;
  if (out_release) {
    *out_release = g_filter.battle_drag_release_pending;
    g_filter.battle_drag_release_pending = false;
  }
  if (out_cancel) {
    *out_cancel = g_filter.battle_drag_cancel_pending;
    g_filter.battle_drag_cancel_pending = false;
  }
  if (out_shift) *out_shift = g_filter.battle_drag_shift;
  if (out_rot_dx) {
    *out_rot_dx = g_filter.battle_drag_rot_dx;
    g_filter.battle_drag_rot_dx = 0.0f;
  }
}

void ClearCocoaBattleDragState() {
  std::lock_guard<std::mutex> lock(g_input_mu);
  g_filter.battle_drag_mode = mfmtw::qol::FormationDragMode::None;
  g_filter.battle_drag_release_pending = false;
  g_filter.battle_drag_cancel_pending = false;
  g_filter.battle_drag_rot_dx = 0.0f;
}

void ConsumeStratCameraInput(bool* out_q_down,
                             bool* out_e_down,
                             float* out_mmb_dx,
                             bool* out_reset_yaw) {
  std::lock_guard<std::mutex> lock(g_input_mu);
  if (out_q_down) *out_q_down = g_filter.strat_q_down;
  if (out_e_down) *out_e_down = g_filter.strat_e_down;
  if (out_mmb_dx) {
    *out_mmb_dx = g_filter.strat_mmb_dx;
    g_filter.strat_mmb_dx = 0.0f;
  }
  if (out_reset_yaw) {
    *out_reset_yaw = g_filter.strat_reset_yaw;
    g_filter.strat_reset_yaw = false;
  }
}

FreeLookInput ConsumeFreeLookInput() {
  std::lock_guard<std::mutex> lock(g_input_mu);
  const uint64_t now = SteadyMs();
  if (g_filter.free_look_held &&
      mfmtw::qol::IsDragReleaseLost(([NSEvent pressedMouseButtons] & (1u << 2)) != 0, now,
                                    g_filter.free_look_press_ms, &g_free_look_up_since_ms)) {
    mfmtw::qol::EndFreeLook(g_filter);
    g_free_look_up_since_ms = 0;
    SetPointerCaptured(false);
    mfmtw::qol::DiagLog("camera", "free look ended: middle button up, release never arrived");
  }
  FreeLookInput in;
  in.held = g_filter.free_look_held;
  in.reset = g_filter.free_look_reset;
  in.dx = g_filter.free_look_dx;
  in.dy = g_filter.free_look_dy;
  g_filter.free_look_reset = false;
  g_filter.free_look_dx = 0.0f;
  g_filter.free_look_dy = 0.0f;
  return in;
}

bool IsFreeLookHeld() {
  std::lock_guard<std::mutex> lock(g_input_mu);
  return g_filter.free_look_held;
}

float GetGameViewAspect() { return g_view_aspect.load(std::memory_order_relaxed); }

bool ConsumeTacticalZoomToggle() {
  return g_tactical_zoom_toggle.exchange(false, std::memory_order_relaxed);
}

bool ConsumeTacticalZoomCancel() {
  return g_tactical_zoom_cancel.exchange(false, std::memory_order_relaxed);
}

void SetTacticalZoomActive(bool active) {
  g_tactical_zoom_active.store(active, std::memory_order_relaxed);
}

bool IsBattleHudHidden() {
  return g_battle_hud_hidden.load(std::memory_order_relaxed);
}

void SetBattleHudHidden(bool hidden) {
  g_battle_hud_hidden.store(hidden, std::memory_order_relaxed);
}

bool ConsumeMuteToggle() { return g_mute_toggle.exchange(false, std::memory_order_relaxed); }

bool ConsumeBattleAiControlToggle() {
  return g_battle_ai_toggle.exchange(false, std::memory_order_relaxed);
}

}  // namespace mfmtw::feral

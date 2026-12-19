#import <AppKit/AppKit.h>
#import <objc/runtime.h>

#include "input_cocoa.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>

#include "feral_addresses.h"
#include "hook_engine.h"
#include "qol_features.h"

namespace mfmtw::feral {

namespace {

// Apple HIToolbox Carbon virtual keycodes.
constexpr unsigned short kVK_ANSI_A = 0x00;
constexpr unsigned short kVK_ANSI_S = 0x01;
constexpr unsigned short kVK_ANSI_D = 0x02;
constexpr unsigned short kVK_ANSI_Q = 0x0C;
constexpr unsigned short kVK_ANSI_W = 0x0D;
constexpr unsigned short kVK_ANSI_E = 0x0E;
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
mfmtw::qol::InputFilterState g_filter{};
std::atomic<float> g_backing_scale{1.0f};
bool g_swizzled = false;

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

// Only clicks the game window itself takes: a focus-acquiring click (window not yet key)
// and clicks outside the content view are left to Feral, as is the release of such a press.
bool g_rescue_down_noted[2] = {false, false};

void NoteMouseEdgeForRescue(NSEvent* event, mfmtw::qol::ClickButton button, bool down,
                            bool swallowed, const mfmtw::qol::InputEvent& ev) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode && !cfg.diagnostic_log) return;
  const size_t bi = (button == mfmtw::qol::ClickButton::Right) ? 1u : 0u;
  NSWindow* win = event.window;
  if (down) {
    g_rescue_down_noted[bi] = false;
    if (swallowed || !win || !win.isKeyWindow || !NSApp.isActive) return;
    const NSRect b = win.contentView.bounds;
    const NSPoint p = event.locationInWindow;
    if (p.x < 0 || p.y < 0 || p.x >= b.size.width || p.y >= b.size.height) return;
  } else {
    const bool had_down = g_rescue_down_noted[bi];
    g_rescue_down_noted[bi] = false;
    if (!had_down || swallowed || !win) return;
  }
  const NSRect b = win.contentView.bounds;
  const NSPoint p = event.locationInWindow;
  const double sf = win.backingScaleFactor > 0 ? win.backingScaleFactor : 1.0;
  mfmtw::qol::ClickEdge e;
  e.button = button;
  e.down = down;
  e.double_click = down && event.clickCount >= 2 && (event.clickCount % 2 == 0);
  e.x = static_cast<int32_t>(std::max(0.0, p.x) * sf);
  e.y = static_cast<int32_t>(std::max(0.0, b.size.height - p.y) * sf);
  e.mk = (down ? (button == mfmtw::qol::ClickButton::Right ? 0x2u : 0x1u) : 0u) |
         (ev.mod_shift ? 0x4u : 0u) | (ev.mod_ctrl ? 0x8u : 0u);
  e.t_ms = SteadyMs();
  NoteCocoaClickEdge(e);
  if (down) g_rescue_down_noted[bi] = true;
}

bool ProcessCocoaEvent(NSEvent* event) {
  if (!event) return false;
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
      track_in_filter = true;
      allow_swallow = true;
      break;
    default:
      break;
  }

  ev.has_button_modifiers = ev.kind == mfmtw::qol::EventKind::MouseButtonDown;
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
  if (track_in_filter) {
    ev.can_start_battle_drag = IsBattleMenuReadyForDrag();
    ev.strat_camera_active = IsStratCameraActive();
    ev.battle_camera_active = IsBattleCameraActive();
    ev.battle_fps_keyset = IsBattleFpsKeysetActive();
  }

  std::lock_guard<std::mutex> lock(g_input_mu);
  UpdateModifiersFromFlagsLocked(flags);
  if (space_changed) g_raw.space = space_val;

  if (!track_in_filter) return false;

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

  const bool consumed = mfmtw::qol::TransformInputEvent(
      ev, g_filter, cfg.wasd, cfg.cmd_drag, cfg.campaign_rotate_camera,
      text_active, cfg.drag_rotate_option, cfg.m2ex_mode);
  const bool swallow = allow_swallow && consumed;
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
  return swallow;
}

void HandleFocusLost() {
  g_rescue_down_noted[0] = g_rescue_down_noted[1] = false;
  ResetClickRescue();
  std::lock_guard<std::mutex> lock(g_input_mu);
  g_raw = {};
  g_polled_space = false;
  mfmtw::qol::InputEvent ev{};
  ev.kind = mfmtw::qol::EventKind::FocusLost;
  const auto& cfg = mfmtw::qol::GetConfig();
  mfmtw::qol::TransformInputEvent(ev, g_filter, cfg.wasd, cfg.cmd_drag,
                                   cfg.campaign_rotate_camera, false,
                                   cfg.drag_rotate_option, cfg.m2ex_mode);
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
  if (mfmtw::feral::ProcessCocoaEvent(event)) {
    return;
  }
  [self ic_feralSendEvent:event];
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

}  // namespace mfmtw::feral

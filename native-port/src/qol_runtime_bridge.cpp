#include <atomic>
#include "qol_features.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <mutex>

#include "runtime/runtime.h"

namespace mfmtw::qol {

static_assert(SDL_SCANCODE_A == kScancodeA);
static_assert(SDL_SCANCODE_D == kScancodeD);
static_assert(SDL_SCANCODE_E == kScancodeE);
static_assert(SDL_SCANCODE_Q == kScancodeQ);
static_assert(SDL_SCANCODE_S == kScancodeS);
static_assert(SDL_SCANCODE_W == kScancodeW);
static_assert(SDL_SCANCODE_ESCAPE == kScancodeEscape);
static_assert(SDL_SCANCODE_HOME == kScancodeHome);
static_assert(SDL_SCANCODE_RIGHT == kScancodeRight);
static_assert(SDL_SCANCODE_LEFT == kScancodeLeft);
static_assert(SDL_SCANCODE_DOWN == kScancodeDown);
static_assert(SDL_SCANCODE_UP == kScancodeUp);
static_assert(SDL_SCANCODE_KP_1 == kScancodeKp1);
static_assert(SDL_SCANCODE_KP_3 == kScancodeKp3);
static_assert(SDL_SCANCODE_LCTRL == kScancodeLCtrl);
static_assert(SDL_SCANCODE_RCTRL == kScancodeRCtrl);
static_assert(SDL_SCANCODE_LALT == kScancodeLAlt);
static_assert(SDL_SCANCODE_RALT == kScancodeRAlt);
static_assert(SDL_SCANCODE_LGUI == kScancodeLGui);
static_assert(SDL_SCANCODE_RGUI == kScancodeRGui);
static_assert(SDL_BUTTON_LEFT == kMouseButtonLeft);
static_assert(SDL_BUTTON_MIDDLE == kMouseButtonMiddle);
static_assert(SDL_BUTTON_RIGHT == kMouseButtonRight);
static_assert(SDL_BUTTON_LMASK == kMouseMaskLeft);
static_assert(SDL_BUTTON_RMASK == kMouseMaskRight);

namespace {

std::mutex g_input_mutex;
InputFilterState g_input_state{};
constexpr recomp::gaddr kShortcutsEnabledAddr = 0x01643FE8u;
constexpr recomp::gaddr kStratMapViewPtrAddr = 0x0196A004u;
constexpr recomp::gaddr kCamStackPtrAddr = 0x0193D6F0u;
constexpr recomp::gaddr kCamStackDepthAddr = 0x0193D6F8u;
constexpr recomp::gaddr kActiveKeysetAddr = 0x02C6D850u;
constexpr uint32_t kCamControlStratMapVtable = 0x0133A2F4u;
constexpr uint32_t kCamControlRtsVtable = 0x0133A2A8u;
constexpr uint32_t kCamControlTotalWarVtable = 0x0133A37Cu;
constexpr uint32_t kCamControlUnitVtable = 0x0133A3C4u;
constexpr uint32_t kCamControlGeneralVtable = 0x0133A3F0u;
constexpr uint32_t kCamControlBattlePreVtable = 0x0133A424u;
constexpr uint32_t kCamControlBattleAltVtable = 0x0133A450u;
constexpr uint32_t kFpsKeysetIndex = 1u;

bool SafeRd32Mem(recomp::gaddr va, uint32_t* out) {
  if (!recomp::g_proc || !recomp::g_proc->mem.IsCommitted(va)) return false;
  *out = recomp::Rd32(va);
  return true;
}

bool IsTextInputActive() {
  if (recomp::g_proc && recomp::g_proc->mem.IsCommitted(kShortcutsEnabledAddr)) {
    // 0x01643FE8 is 0 while the console or a text box has keyboard focus.
    return recomp::Rd8(kShortcutsEnabledAddr) == 0;
  }
  return false;
}

bool GetTopCameraVtable(uint32_t* out_vtable) {
  uint32_t depth = 0;
  uint32_t stack = 0;
  if (!SafeRd32Mem(kCamStackDepthAddr, &depth) || depth == 0 || depth > 16) return false;
  if (!SafeRd32Mem(kCamStackPtrAddr, &stack) || stack == 0) return false;
  uint32_t top_ctrl = 0;
  if (!SafeRd32Mem(stack + (depth - 1u) * 4u, &top_ctrl) || top_ctrl == 0) return false;
  return SafeRd32Mem(top_ctrl, out_vtable);
}

bool IsStratCameraActive() {
  uint32_t strat_view = 0;
  uint32_t vtable = 0;
  if (!SafeRd32Mem(kStratMapViewPtrAddr, &strat_view) || strat_view == 0) return false;
  if (!GetTopCameraVtable(&vtable)) return false;
  return vtable == kCamControlStratMapVtable;
}

bool IsBattleCameraActive() {
  uint32_t vtable = 0;
  if (GetTopCameraVtable(&vtable)) {
    if (vtable == kCamControlRtsVtable || vtable == kCamControlTotalWarVtable ||
        vtable == kCamControlUnitVtable || vtable == kCamControlGeneralVtable ||
        vtable == kCamControlBattlePreVtable || vtable == kCamControlBattleAltVtable) {
      return true;
    }
  }
  return IsBattleActive();
}

bool IsBattleFpsKeysetActive() {
  uint32_t keyset = 0;
  if (!SafeRd32Mem(kActiveKeysetAddr, &keyset)) return false;
  return keyset == kFpsKeysetIndex;
}

bool InputLog() {
  if (GetConfig().diagnostic_log) return true;
  static const bool on = std::getenv("MFMTW_INPUT_LOG") != nullptr;
  return on;
}

}  // namespace

void FilterDInputKeyboard(uint8_t keys[256]) {
  const bool strat = IsStratCameraActive();
  const bool battle = !strat && IsBattleCameraActive();
  FilterDInputKeyboardState(keys, IsTextInputActive(), strat, battle,
                            battle && IsBattleFpsKeysetActive());
}

namespace {
std::atomic<bool> g_space_held{false};
}  // namespace

bool IsSpaceHeld() { return g_space_held.load(std::memory_order_relaxed); }

bool IsWalkModifierHeld() {
  const SDL_Keymod mod = SDL_GetModState();
  const Config& cfg = GetConfig();
  // Walk follows the key the guest sees as Control: Option while the default
  // Control-rotates layout swaps the two, plain Control otherwise.
  const bool swapped = cfg.cmd_drag && !cfg.drag_rotate_option;
  return (mod & (swapped ? SDL_KMOD_ALT : SDL_KMOD_CTRL)) != 0;
}

bool FilterSdlEvent(void* sdl_event) {
  auto* e = static_cast<SDL_Event*>(sdl_event);
  if (!e) return false;

  const Config& cfg = GetConfig();
  InputEvent ev;
  switch (e->type) {
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      ev.kind = EventKind::FocusLost;
      g_space_held.store(false, std::memory_order_relaxed);
      DiagLog("input", "window focus lost");
      break;
    case SDL_EVENT_KEY_DOWN: {
      ev.kind = EventKind::KeyDown;
      ev.scancode = static_cast<uint32_t>(e->key.scancode);
      if (e->key.scancode == SDL_SCANCODE_SPACE)
        DiagLog("input", "space down%s", e->key.repeat ? " (repeat)" : ""),
            g_space_held.store(true, std::memory_order_relaxed);
      ev.keycode = static_cast<uint32_t>(e->key.key);
      const bool strat = IsStratCameraActive();
      ev.strat_camera_active = cfg.campaign_rotate_camera && strat;
      if (!strat && (ev.scancode == kScancodeQ || ev.scancode == kScancodeE ||
                     ev.scancode == kScancodeA || ev.scancode == kScancodeD)) {
        ev.battle_camera_active = IsBattleCameraActive();
        ev.battle_fps_keyset = ev.battle_camera_active && IsBattleFpsKeysetActive();
      }
      break;
    }
    case SDL_EVENT_KEY_UP: {
      ev.kind = EventKind::KeyUp;
      ev.scancode = static_cast<uint32_t>(e->key.scancode);
      if (e->key.scancode == SDL_SCANCODE_SPACE) {
        DiagLog("input", "space up");
        g_space_held.store(false, std::memory_order_relaxed);
      }
      ev.keycode = static_cast<uint32_t>(e->key.key);
      ev.strat_camera_active = cfg.campaign_rotate_camera && IsStratCameraActive();
      break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
      ev.kind = EventKind::MouseButtonDown;
      ev.button = e->button.button;
      const SDL_Keymod mod = SDL_GetModState();
      ev.mod_cmd = (mod & SDL_KMOD_GUI) != 0;
      ev.mod_ctrl = (mod & SDL_KMOD_CTRL) != 0;
      ev.mod_alt = (mod & SDL_KMOD_ALT) != 0;
      ev.mod_shift = (mod & SDL_KMOD_SHIFT) != 0;
      if (cfg.cmd_drag && ev.button == kMouseButtonLeft &&
          (ev.mod_cmd || (cfg.drag_rotate_option ? ev.mod_alt : ev.mod_ctrl))) {
        ev.can_start_battle_drag = CanStartBattleFormationDrag();
      }
      if (cfg.campaign_rotate_camera && ev.button == kMouseButtonMiddle) {
        ev.strat_camera_active = IsStratCameraActive();
      }
      break;
    }
    case SDL_EVENT_TEXT_INPUT:
      ev.kind = EventKind::TextInput;
      if (e->text.text && e->text.text[0] && !e->text.text[1])
        ev.text_char = static_cast<unsigned char>(e->text.text[0]);
      ev.strat_camera_active = cfg.campaign_rotate_camera && IsStratCameraActive();
      break;
    case SDL_EVENT_MOUSE_BUTTON_UP: {
      ev.kind = EventKind::MouseButtonUp;
      ev.button = e->button.button;
      const SDL_Keymod mod = SDL_GetModState();
      ev.mod_shift = (mod & SDL_KMOD_SHIFT) != 0;
      break;
    }
    case SDL_EVENT_MOUSE_MOTION:
      ev.kind = EventKind::MouseMotion;
      ev.state = static_cast<uint32_t>(e->motion.state);
      ev.motion_xrel = static_cast<int32_t>(e->motion.xrel);
      {
        const SDL_Keymod mod = SDL_GetModState();
        ev.mod_ctrl = (mod & SDL_KMOD_CTRL) != 0;
        ev.mod_alt = (mod & SDL_KMOD_ALT) != 0;
      }
      break;
    default:
      return false;
  }

  const uint8_t button_before = ev.button;
  bool consumed = false;
  FormationDragMode drag_mode = FormationDragMode::None;
  bool cmd_down = false;
  bool alt_down = false;
  {
    std::lock_guard<std::mutex> lock(g_input_mutex);
    consumed = TransformInputEvent(ev, g_input_state, cfg.wasd, cfg.cmd_drag,
                                   cfg.campaign_rotate_camera, IsTextInputActive(),
                                   cfg.drag_rotate_option);
    drag_mode = g_input_state.battle_drag_mode;
    cmd_down = g_input_state.cmd_down() || ev.mod_cmd;
    alt_down = g_input_state.alt_down() || ev.mod_alt;
  }

  if (InputLog() && (ev.kind == EventKind::MouseButtonDown || ev.kind == EventKind::MouseButtonUp)) {
    std::fprintf(stderr, "qol: mouse %s button %u (cmd=%d alt=%d drag=%u consumed=%d)\n",
                 ev.kind == EventKind::MouseButtonDown ? "down" : "up", button_before,
                 int(cmd_down), int(alt_down), static_cast<unsigned>(drag_mode), int(consumed));
  }

  switch (ev.kind) {
    case EventKind::KeyDown:
    case EventKind::KeyUp:
      e->key.scancode = static_cast<SDL_Scancode>(ev.scancode);
      break;
    case EventKind::MouseMotion:
      e->motion.state = static_cast<SDL_MouseButtonFlags>(ev.state);
      break;
    default:
      break;
  }
  return consumed;
}

FormationDragSnapshot ConsumeFormationDragInput() {
  std::lock_guard<std::mutex> lock(g_input_mutex);
  FormationDragSnapshot snap;
  snap.mode = g_input_state.battle_drag_mode;
  snap.release_pending = g_input_state.battle_drag_release_pending;
  snap.cancel_pending = g_input_state.battle_drag_cancel_pending;
  snap.shift_down = g_input_state.battle_drag_shift;
  snap.option_rotate_held =
      (g_input_state.battle_drag_mode == FormationDragMode::Translate) &&
      g_input_state.rotate_mod_down(GetConfig().drag_rotate_option);
  snap.rotate_dx = g_input_state.battle_drag_rot_dx;
  g_input_state.battle_drag_rot_dx = 0.0f;
  if (g_input_state.battle_drag_release_pending) {
    g_input_state.battle_drag_mode = FormationDragMode::None;
    g_input_state.battle_drag_release_pending = false;
  }
  g_input_state.battle_drag_cancel_pending = false;
  return snap;
}

void ConsumeStratCameraInput(bool* q_down, bool* e_down, float* mmb_dx, bool* reset_yaw) {
  std::lock_guard<std::mutex> lock(g_input_mutex);
  if (q_down) *q_down = g_input_state.strat_q_down;
  if (e_down) *e_down = g_input_state.strat_e_down;
  if (mmb_dx) *mmb_dx = g_input_state.strat_mmb_dx;
  if (reset_yaw) *reset_yaw = g_input_state.strat_reset_yaw;
  g_input_state.strat_mmb_dx = 0.0f;
  g_input_state.strat_reset_yaw = false;
}

void OnFrame() {}

}  // namespace mfmtw::qol

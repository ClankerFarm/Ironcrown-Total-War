#include "qol_features.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>

#include "runtime/runtime.h"

namespace mfmtw::qol {

static_assert(SDL_SCANCODE_A == kScancodeA);
static_assert(SDL_SCANCODE_D == kScancodeD);
static_assert(SDL_SCANCODE_S == kScancodeS);
static_assert(SDL_SCANCODE_W == kScancodeW);
static_assert(SDL_SCANCODE_RIGHT == kScancodeRight);
static_assert(SDL_SCANCODE_LEFT == kScancodeLeft);
static_assert(SDL_SCANCODE_DOWN == kScancodeDown);
static_assert(SDL_SCANCODE_UP == kScancodeUp);
static_assert(SDL_SCANCODE_LCTRL == kScancodeLCtrl);
static_assert(SDL_SCANCODE_RCTRL == kScancodeRCtrl);
static_assert(SDL_SCANCODE_LALT == kScancodeLAlt);
static_assert(SDL_SCANCODE_RALT == kScancodeRAlt);
static_assert(SDL_SCANCODE_LGUI == kScancodeLGui);
static_assert(SDL_SCANCODE_RGUI == kScancodeRGui);
static_assert(SDL_BUTTON_LEFT == kMouseButtonLeft);
static_assert(SDL_BUTTON_RIGHT == kMouseButtonRight);
static_assert(SDL_BUTTON_LMASK == kMouseMaskLeft);
static_assert(SDL_BUTTON_RMASK == kMouseMaskRight);

namespace {

InputFilterState g_input_state{};
// Command-drag move: the right-button release sent after the injected press.
SDL_Event g_pending_up{};
int g_pending_up_frames = -1;
constexpr recomp::gaddr kShortcutsEnabledAddr = 0x01643FE8u;

bool IsTextInputActive() {
  if (recomp::g_proc && recomp::g_proc->mem.IsCommitted(kShortcutsEnabledAddr)) {
    // 0x01643FE8 is 0 while the console or a text box has keyboard focus.
    return recomp::Rd8(kShortcutsEnabledAddr) == 0;
  }
  return false;
}

bool InputLog() {
  static const bool on = std::getenv("MFMTW_INPUT_LOG") != nullptr;
  return on;
}

}  // namespace

void FilterDInputKeyboard(uint8_t keys[256]) {
  FilterDInputKeyboardState(keys, IsTextInputActive());
}

bool FilterSdlEvent(void* sdl_event) {
  auto* e = static_cast<SDL_Event*>(sdl_event);
  if (!e) return false;

  InputEvent ev;
  switch (e->type) {
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      ev.kind = EventKind::FocusLost;
      break;
    case SDL_EVENT_KEY_DOWN:
      ev.kind = EventKind::KeyDown;
      ev.scancode = static_cast<uint32_t>(e->key.scancode);
      ev.keycode = static_cast<uint32_t>(e->key.key);
      break;
    case SDL_EVENT_KEY_UP:
      ev.kind = EventKind::KeyUp;
      ev.scancode = static_cast<uint32_t>(e->key.scancode);
      ev.keycode = static_cast<uint32_t>(e->key.key);
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
      ev.kind = EventKind::MouseButtonDown;
      ev.button = e->button.button;
      const SDL_Keymod mod = SDL_GetModState();
      ev.mod_cmd = (mod & SDL_KMOD_GUI) != 0;
      ev.mod_alt = (mod & SDL_KMOD_ALT) != 0;
      break;
    }
    case SDL_EVENT_TEXT_INPUT:
      ev.kind = EventKind::TextInput;
      if (e->text.text && e->text.text[0] && !e->text.text[1])
        ev.text_char = static_cast<unsigned char>(e->text.text[0]);
      break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
      ev.kind = EventKind::MouseButtonUp;
      ev.button = e->button.button;
      break;
    case SDL_EVENT_MOUSE_MOTION:
      ev.kind = EventKind::MouseMotion;
      ev.state = static_cast<uint32_t>(e->motion.state);
      break;
    default:
      return false;
  }

  const Config& cfg = GetConfig();
  const uint8_t button_before = ev.button;
  const bool consumed =
      TransformInputEvent(ev, g_input_state, cfg.wasd, cfg.cmd_drag, IsTextInputActive());
  if (InputLog() && (ev.kind == EventKind::MouseButtonDown || ev.kind == EventKind::MouseButtonUp))
    std::fprintf(stderr, "qol: mouse %s button %u -> %u (cmd=%d alt=%d drag=%d)\n",
                 ev.kind == EventKind::MouseButtonDown ? "down" : "up", button_before, ev.button,
                 int(g_input_state.cmd_down() || ev.mod_cmd),
                 int(g_input_state.alt_down() || ev.mod_alt), int(g_input_state.left_as_right_active));
  switch (ev.kind) {
    case EventKind::KeyDown:
    case EventKind::KeyUp:
      e->key.scancode = static_cast<SDL_Scancode>(ev.scancode);
      break;
    case EventKind::MouseButtonDown:
    case EventKind::MouseButtonUp:
      if (ev.kind == EventKind::MouseButtonDown && e->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        // Command-drag release turned into a right press at this point.
        e->type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e->button.down = true;
        e->button.clicks = 1;
        g_pending_up = *e;
        g_pending_up.type = SDL_EVENT_MOUSE_BUTTON_UP;
        g_pending_up.button.down = false;
        g_pending_up_frames = 1;  // OnFrame runs every 250 ms: release 250-500 ms later
        g_input_state.pending_right_up = false;
      }
      e->button.button = ev.button;
      break;
    case EventKind::MouseMotion:
      e->motion.state = static_cast<SDL_MouseButtonFlags>(ev.state);
      break;
    default:
      break;
  }
  return consumed;
}

void OnFrame() {
  if (g_pending_up_frames < 0) return;
  if (g_pending_up_frames-- > 0) return;
  g_pending_up_frames = -1;
  g_pending_up.button.timestamp = SDL_GetTicksNS();
  if (InputLog()) std::fprintf(stderr, "qol: command-drag move: right button up\n");
  SDL_PushEvent(&g_pending_up);
}

}  // namespace mfmtw::qol

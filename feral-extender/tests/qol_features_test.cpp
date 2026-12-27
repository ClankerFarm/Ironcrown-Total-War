#include "garrison.h"
#include "feralex_config.h"
#include "qol_features.h"

#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>

using namespace mfmtw::qol;

namespace {

void TestWasdSdlIsolation() {
  InputFilterState st;
  InputEvent ev{};

  // D down with WASD enabled -> Right down (blocks Win32 'D' Diplomacy hotkey too)
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeD;
  TransformInputEvent(ev, st, /*wasd=*/true, /*cmd_drag=*/false, /*cam_rot=*/false, /*text_input=*/false);
  assert(ev.scancode == kScancodeRight);
  assert((st.wasd_remapped_mask & (1u << 3)) != 0);

  // Even if text_input flips true before key-up, D up still emits Right up (no stuck key)
  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeD;
  TransformInputEvent(ev, st, /*wasd=*/true, /*cmd_drag=*/false, /*cam_rot=*/false, /*text_input=*/true);
  assert(ev.scancode == kScancodeRight);
  assert((st.wasd_remapped_mask & (1u << 3)) == 0);

  // D down while text_input is active -> stays D for typing
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeD;
  TransformInputEvent(ev, st, /*wasd=*/true, /*cmd_drag=*/false, /*cam_rot=*/false, /*text_input=*/true);
  assert(ev.scancode == kScancodeD);

  // Ctrl + S -> stays S (save shortcut)
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeLCtrl;
  TransformInputEvent(ev, st, true, false, false, false);
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeS;
  TransformInputEvent(ev, st, true, false, false, false);
  assert(ev.scancode == kScancodeS);
  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeLCtrl;
  TransformInputEvent(ev, st, true, false, false, false);

  // W/A/S all map to Up/Left/Down when enabled
  for (auto [src, dst] : {std::pair{kScancodeW, kScancodeUp},
                          std::pair{kScancodeA, kScancodeLeft},
                          std::pair{kScancodeS, kScancodeDown}}) {
    ev = {};
    ev.kind = EventKind::KeyDown;
    ev.scancode = src;
    TransformInputEvent(ev, st, true, false, false, false);
    assert(ev.scancode == dst);
    ev = {};
    ev.kind = EventKind::KeyUp;
    ev.scancode = src;
    TransformInputEvent(ev, st, true, false, false, false);
    assert(ev.scancode == dst);
  }
}

void TestWasdDInputSafetyNet() {
  uint8_t keys[256] = {};
  Config cfg;
  cfg.wasd = true;
  cfg.campaign_rotate_camera = true;
  SetConfigForTest(cfg);
  keys[0x11] = 0x80;
  keys[0x20] = 0x80;
  keys[0x10] = 0x80;  // DIK_Q
  keys[0x12] = 0x80;  // DIK_E
  FilterDInputKeyboardState(keys, /*text_input_active=*/false, /*strat_camera_active=*/true);
  assert(keys[0xC8] == 0x80);
  assert(keys[0xCD] == 0x80);
  assert(keys[0x11] == 0);
  assert(keys[0x20] == 0);
  assert(keys[0x10] == 0);
  assert(keys[0x12] == 0);
}

void TestCmdDrag() {
  InputFilterState st;

  // Command key is consumed so it does not leak as a Windows key.
  InputEvent ev{};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeLGui;
  assert(TransformInputEvent(ev, st, false, true, false, false));
  assert(st.cmd_down());

  // Command + left press on valid battle terrain starts Translate drag.
  ev = {};
  ev.kind = EventKind::MouseButtonDown;
  ev.button = kMouseButtonLeft;
  ev.can_start_battle_drag = true;
  assert(TransformInputEvent(ev, st, false, true, false, false));
  assert(st.battle_drag_mode == FormationDragMode::Translate);
  assert(!st.battle_drag_release_pending);

  // Motion strips LMB mask but does not consume so battle_menu updates cursor terrain coords.
  ev = {};
  ev.kind = EventKind::MouseMotion;
  ev.state = kMouseMaskLeft;
  assert(!TransformInputEvent(ev, st, false, true, false, false));
  assert(ev.state == 0);

  // Holding Ctrl mid-Command-drag accumulates horizontal mouse delta for live rotation,
  // while Ctrl itself is swapped to Alt for the guest.
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeLCtrl;
  assert(!TransformInputEvent(ev, st, false, true, false, false));
  assert(ev.scancode == kScancodeLAlt);
  assert(st.ctrl_down());

  ev = {};
  ev.kind = EventKind::MouseMotion;
  ev.state = kMouseMaskLeft;
  ev.motion_xrel = 42;
  assert(!TransformInputEvent(ev, st, false, true, false, false));
  assert(ev.state == 0);
  assert(st.battle_drag_mode == FormationDragMode::Translate);
  assert(st.battle_drag_rot_dx == 42.0f);

  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeLCtrl;
  assert(!TransformInputEvent(ev, st, false, true, false, false));
  assert(ev.scancode == kScancodeLAlt);
  assert(!st.ctrl_down());

  // Option (Alt) maps to Ctrl for the guest when cmd_drag is enabled.
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeLAlt;
  assert(!TransformInputEvent(ev, st, false, true, false, false));
  assert(ev.scancode == kScancodeLCtrl);
  assert(st.alt_down());
  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeLAlt;
  assert(!TransformInputEvent(ev, st, false, true, false, false));
  assert(ev.scancode == kScancodeLCtrl);
  assert(!st.alt_down());

  // Left release marks release_pending and is consumed.
  ev = {};
  ev.kind = EventKind::MouseButtonUp;
  ev.button = kMouseButtonLeft;
  ev.mod_shift = true;
  assert(TransformInputEvent(ev, st, false, true, false, false));
  assert(st.battle_drag_release_pending && st.battle_drag_shift);

  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeLGui;
  assert(TransformInputEvent(ev, st, false, true, false, false));
  assert(!st.cmd_down());

  // Ctrl + left drag starts Rotate mode.
  st = {};
  st.ctrl_left_down = true;
  ev = {};
  ev.kind = EventKind::MouseButtonDown;
  ev.button = kMouseButtonLeft;
  ev.can_start_battle_drag = true;
  assert(TransformInputEvent(ev, st, false, true, false, false));
  assert(st.battle_drag_mode == FormationDragMode::Rotate);

  // Right-click during drag cancels cleanly.
  ev = {};
  ev.kind = EventKind::MouseButtonDown;
  ev.button = kMouseButtonRight;
  assert(TransformInputEvent(ev, st, false, true, false, false));
  assert(st.battle_drag_mode == FormationDragMode::None);
  assert(st.battle_drag_cancel_pending);

  // Focus lost during drag cancels cleanly and resets modifiers.
  st = {};
  st.cmd_right_down = true;
  st.battle_drag_mode = FormationDragMode::Translate;
  ev = {};
  ev.kind = EventKind::FocusLost;
  TransformInputEvent(ev, st, true, true, false, false);
  assert(!st.cmd_down());
  assert(st.battle_drag_mode == FormationDragMode::None);
  assert(st.battle_drag_cancel_pending);

  // Ineligible click (e.g. over HUD or outside battle) passes through untouched.
  st = {};
  ev = {};
  ev.kind = EventKind::MouseButtonDown;
  ev.button = kMouseButtonLeft;
  ev.mod_cmd = true;
  ev.can_start_battle_drag = false;
  assert(!TransformInputEvent(ev, st, false, true, false, false));
  assert(st.battle_drag_mode == FormationDragMode::None);

  // Disabled: a plain left click stays left.
  ev = {};
  ev.kind = EventKind::MouseButtonDown;
  ev.button = kMouseButtonLeft;
  ev.mod_cmd = true;
  ev.can_start_battle_drag = true;
  assert(!TransformInputEvent(ev, st, false, false, false, false));
  assert(ev.button == kMouseButtonLeft);
}

void TestMissedMouseRelease() {
  for (bool battle : {false, true}) {
    InputFilterState state{};
    state.cmd_left_down = state.ctrl_right_down = state.alt_left_down = true;
    state.battle_drag_mode = FormationDragMode::Translate;
    InputEvent click{};
    click.kind = EventKind::MouseButtonDown;
    click.button = kMouseButtonLeft;
    click.has_button_modifiers = true;
    click.can_start_battle_drag = battle;
    assert(!TransformInputEvent(click, state, true, true, true, false));
    assert(!state.cmd_down() && !state.ctrl_down() && !state.alt_down());
    assert(state.battle_drag_cancel_pending && state.battle_drag_mode == FormationDragMode::None);
    click.kind = EventKind::MouseButtonUp;
    assert(!TransformInputEvent(click, state, true, true, true, false));
    click.kind = EventKind::MouseButtonDown;
    click.mod_cmd = true;
    assert(TransformInputEvent(click, state, true, true, true, false) == battle);
  }
}

void TestCmdDragOptionRotate() {
  // Option-rotate layout: Control and Option reach the guest unchanged.
  InputFilterState st;
  InputEvent ev{};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeLCtrl;
  assert(!TransformInputEvent(ev, st, false, true, false, false, /*option_rotates=*/true));
  assert(ev.scancode == kScancodeLCtrl);
  assert(st.ctrl_down() && !st.rotate_mod_down(true));
  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeLCtrl;
  assert(!TransformInputEvent(ev, st, false, true, false, false, true));
  assert(ev.scancode == kScancodeLCtrl);

  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeRAlt;
  assert(!TransformInputEvent(ev, st, false, true, false, false, true));
  assert(ev.scancode == kScancodeRAlt);
  assert(st.rotate_mod_down(true));

  // Option + left press starts Rotate mode.
  ev = {};
  ev.kind = EventKind::MouseButtonDown;
  ev.button = kMouseButtonLeft;
  ev.can_start_battle_drag = true;
  assert(TransformInputEvent(ev, st, false, true, false, false, true));
  assert(st.battle_drag_mode == FormationDragMode::Rotate);

  // Control + left press does not start a drag: Control stays the game's.
  st = {};
  st.ctrl_left_down = true;
  ev = {};
  ev.kind = EventKind::MouseButtonDown;
  ev.button = kMouseButtonLeft;
  ev.can_start_battle_drag = true;
  ev.mod_ctrl = true;
  assert(!TransformInputEvent(ev, st, false, true, false, false, true));
  assert(st.battle_drag_mode == FormationDragMode::None);

  // Option held during a Command drag turns it live; Control does not.
  st = {};
  st.cmd_left_down = true;
  ev = {};
  ev.kind = EventKind::MouseButtonDown;
  ev.button = kMouseButtonLeft;
  ev.can_start_battle_drag = true;
  assert(TransformInputEvent(ev, st, false, true, false, false, true));
  assert(st.battle_drag_mode == FormationDragMode::Translate);
  ev = {};
  ev.kind = EventKind::MouseMotion;
  ev.state = kMouseMaskLeft;
  ev.motion_xrel = 10;
  ev.mod_ctrl = true;
  assert(!TransformInputEvent(ev, st, false, true, false, false, true));
  assert(st.battle_drag_rot_dx == 0.0f);
  ev = {};
  ev.kind = EventKind::MouseMotion;
  ev.state = kMouseMaskLeft;
  ev.motion_xrel = 7;
  ev.mod_alt = true;
  assert(!TransformInputEvent(ev, st, false, true, false, false, true));
  assert(st.battle_drag_rot_dx == 7.0f);
}

void TestStratCameraRotateInput() {
  InputFilterState st;
  InputEvent ev{};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeQ;
  ev.strat_camera_active = true;
  assert(TransformInputEvent(ev, st, false, false, true, false));
  assert(st.strat_q_down);

  ev = {};
  ev.kind = EventKind::MouseButtonDown;
  ev.button = kMouseButtonMiddle;
  ev.strat_camera_active = true;
  assert(TransformInputEvent(ev, st, false, false, true, false));
  assert(st.strat_mmb_down);

  ev = {};
  ev.kind = EventKind::MouseMotion;
  ev.motion_xrel = 25;
  assert(TransformInputEvent(ev, st, false, false, true, false));
  assert(st.strat_mmb_dx == 25.0f);

  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeHome;
  ev.strat_camera_active = true;
  assert(TransformInputEvent(ev, st, false, false, true, false));
  assert(st.strat_reset_yaw);
}

void TestBattleCameraRotateInput() {
  InputFilterState st;
  InputEvent ev{};

  // Without M2EX Mode or WASD, Q / E stay untouched (no leak in Extras-only/stock).
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeQ;
  ev.battle_camera_active = true;
  assert(!TransformInputEvent(ev, st, false, false, false, false, /*option_rotates=*/false, /*m2ex_mode=*/false));
  assert(ev.scancode == kScancodeQ);
  assert(st.battle_qe_mask == 0u);

  // Q / E in battle -> Numpad 1 / 3 when M2EX Mode (or WASD) is enabled.
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeQ;
  ev.battle_camera_active = true;
  assert(!TransformInputEvent(ev, st, false, false, false, false, /*option_rotates=*/false, /*m2ex_mode=*/true));
  assert(ev.scancode == kScancodeKp1);
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeE;
  ev.battle_camera_active = true;
  assert(!TransformInputEvent(ev, st, false, false, false, false, /*option_rotates=*/false, /*m2ex_mode=*/true));
  assert(ev.scancode == kScancodeKp3);
  assert(st.battle_qe_mask == 3u);

  // The typed q is swallowed while Q rotates.
  ev = {};
  ev.kind = EventKind::TextInput;
  ev.text_char = 'q';
  assert(TransformInputEvent(ev, st, false, false, false, false, /*option_rotates=*/false, /*m2ex_mode=*/true));

  // Key-up is remapped even after the battle ends (no stuck arrow).
  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeQ;
  assert(!TransformInputEvent(ev, st, false, false, false, false, /*option_rotates=*/false, /*m2ex_mode=*/true));
  assert(ev.scancode == kScancodeKp1);
  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeE;
  TransformInputEvent(ev, st, false, false, false, false, /*option_rotates=*/false, /*m2ex_mode=*/true);
  assert(ev.scancode == kScancodeKp3);
  assert(st.battle_qe_mask == 0u);

  // Outside battle, while typing, or with a modifier: Q stays Q.
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeQ;
  TransformInputEvent(ev, st, false, false, false, false);
  assert(ev.scancode == kScancodeQ);
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeQ;
  ev.battle_camera_active = true;
  TransformInputEvent(ev, st, false, false, false, /*text_input=*/true);
  assert(ev.scancode == kScancodeQ);
  st.ctrl_left_down = true;
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeE;
  ev.battle_camera_active = true;
  TransformInputEvent(ev, st, false, false, false, false);
  assert(ev.scancode == kScancodeE);
  st.ctrl_left_down = false;

  // The campaign 360° camera still owns Q / E on the campaign map.
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeQ;
  ev.strat_camera_active = true;
  ev.battle_camera_active = true;
  assert(TransformInputEvent(ev, st, false, false, true, false));
  assert(st.strat_q_down);
  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeQ;
  assert(TransformInputEvent(ev, st, false, false, true, false));
  assert(!st.strat_q_down);

  // With WASD enabled in battle (default keyset): A / D map to Left / Right (move
  // sideways) while Q / E map to Numpad 1 / 3 (turn), so the two never collide.
  st = {};
  for (auto [src, dst] : {std::pair{kScancodeA, kScancodeLeft},
                          std::pair{kScancodeD, kScancodeRight}}) {
    ev = {};
    ev.kind = EventKind::KeyDown;
    ev.scancode = src;
    ev.battle_camera_active = true;
    assert(!TransformInputEvent(ev, st, /*wasd=*/true, false, false, false));
    assert(ev.scancode == dst);
    // Stuck-key safety: releasing outside battle emits the same Left / Right.
    ev = {};
    ev.kind = EventKind::KeyUp;
    ev.scancode = src;
    assert(!TransformInputEvent(ev, st, /*wasd=*/true, false, false, false));
    assert(ev.scancode == dst);
  }
  assert(st.wasd_remapped_mask == 0);

  // In FPS battle keyset: Q / E / WASD pass through untouched (game binds them natively).
  st = {};
  for (uint32_t key : {kScancodeQ, kScancodeE, kScancodeA, kScancodeD}) {
    ev = {};
    ev.kind = EventKind::KeyDown;
    ev.scancode = key;
    ev.battle_camera_active = true;
    ev.battle_fps_keyset = true;
    assert(!TransformInputEvent(ev, st, /*wasd=*/true, false, false, false));
    assert(ev.scancode == key);
  }

  // DirectInput: Q / E -> Numpad 1 / 3 and A / D -> Left / Right in non-FPS battle only.
  Config cfg;
  cfg.wasd = true;
  SetConfigForTest(cfg);
  uint8_t keys[256] = {};
  keys[0x10] = 0x80;  // DIK_Q
  keys[0x12] = 0x80;  // DIK_E
  keys[0x1E] = 0x80;  // DIK_A
  keys[0x20] = 0x80;  // DIK_D
  FilterDInputKeyboardState(keys, false, false, /*battle=*/true, /*fps=*/false);
  assert(keys[0x10] == 0 && keys[0x12] == 0 && keys[0x4F] == 0x80 && keys[0x51] == 0x80);
  assert(keys[0x1E] == 0 && keys[0x20] == 0 && keys[0xCB] == 0x80 && keys[0xCD] == 0x80);

  std::memset(keys, 0, sizeof keys);
  keys[0x10] = 0x80;
  keys[0x1E] = 0x80;
  FilterDInputKeyboardState(keys, false, false, /*battle=*/true, /*fps=*/true);
  assert(keys[0x10] == 0x80 && keys[0x1E] == 0x80 && keys[0xCB] == 0 && keys[0x4F] == 0);

  std::memset(keys, 0, sizeof keys);
  keys[0x10] = 0x80;
  FilterDInputKeyboardState(keys, false, false, /*battle=*/false, /*fps=*/false);
  assert(keys[0x10] == 0x80 && keys[0xCB] == 0);
}

void TestBattleSpeed12x() {
  auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
  // Ultra Fast-Forward: 1 -> 6 (stock), 6 -> 12, 12 stays 12; never while paused.
  assert(ExtendedBattleSpeedRequest(6.0f, 1.0f, false) == 6.0f);
  assert(ExtendedBattleSpeedRequest(6.0f, 6.0f, false) == 12.0f);
  assert(ExtendedBattleSpeedRequest(6.0f, 12.0f, false) == 12.0f);
  assert(ExtendedBattleSpeedRequest(6.0f, 6.0f, true) == 6.0f);
  // Clamping to [0.0f, 12.0f].
  assert(ExtendedBattleSpeedRequest(-2.0f, 1.0f, false) == 0.0f);
  assert(ExtendedBattleSpeedRequest(20.0f, 1.0f, false) == 12.0f);
  // Other requests (play, pause, decelerate, Ctrl+T back to 1x) are untouched.
  assert(ExtendedBattleSpeedRequest(1.0f, 12.0f, false) == 1.0f);
  assert(ExtendedBattleSpeedRequest(0.0f, 12.0f, false) == 0.0f);
  assert(ExtendedBattleSpeedRequest(2.0f, 6.0f, false) == 2.0f);

  // 9-point M2EX preset table: accel 0 -> 0.5 -> 1 -> 2 -> 4 -> 6 -> 8 -> 10 -> 12 -> 12.
  const float presets[] = {0.0f, 0.5f, 1.0f, 2.0f, 4.0f, 6.0f, 8.0f, 10.0f, 12.0f};
  for (size_t i = 0; i + 1 < sizeof(presets) / sizeof(presets[0]); ++i) {
    assert(near(ExtendedBattleSpeedAccel(presets[i], false, false), presets[i + 1]));
  }
  assert(near(ExtendedBattleSpeedAccel(12.0f, false, false), 12.0f));
  // Accel while paused treats effective speed as 0.0f -> 0.5f (or 0.1f fine).
  assert(near(ExtendedBattleSpeedAccel(6.0f, true, false), 0.5f));
  assert(near(ExtendedBattleSpeedAccel(6.0f, true, true), 0.1f));

  // 9-point M2EX preset table: decel 12 -> 10 -> 8 -> 6 -> 4 -> 2 -> 1 -> 0.5 -> 0 -> 0.
  for (size_t i = sizeof(presets) / sizeof(presets[0]) - 1; i > 0; --i) {
    assert(near(ExtendedBattleSpeedDecel(presets[i], false, false), presets[i - 1]));
  }
  assert(near(ExtendedBattleSpeedDecel(0.0f, false, false), 0.0f));
  // Decel while paused returns 0.0f.
  assert(near(ExtendedBattleSpeedDecel(4.0f, true, false), 0.0f));
  assert(near(ExtendedBattleSpeedDecel(4.0f, true, true), 0.0f));

  // Fine 0.1x stepping in both directions.
  assert(near(ExtendedBattleSpeedAccel(6.0f, false, true), 6.1f));
  assert(near(ExtendedBattleSpeedAccel(11.95f, false, true), 12.0f));
  assert(near(ExtendedBattleSpeedAccel(0.0f, false, true), 0.1f));
  assert(near(ExtendedBattleSpeedDecel(6.0f, false, true), 5.9f));
  assert(near(ExtendedBattleSpeedDecel(0.14f, false, true), 0.0f));  // < 0.05 snaps to 0.0
  assert(near(ExtendedBattleSpeedDecel(0.2f, false, true), 0.1f));
}

void TestConsoleParser() {
  // Removed redundant add_gold / set_gold aliases -> fall through (Kind::None)
  assert(ParseExtraConsoleCommand("add_gold 500000").kind == ParsedExtraCommand::Kind::None);
  assert(ParseExtraConsoleCommand("set_gold 500000").kind == ParsedExtraCommand::Kind::None);

  {
    auto p = ParseExtraConsoleCommand("add_money 500000");
    assert(p.kind == ParsedExtraCommand::Kind::AddMoney && p.valid);
    assert(p.target.empty() && p.amount == 500000);
  }
  {
    auto p = ParseExtraConsoleCommand("add_money gondor -1000000");
    assert(p.kind == ParsedExtraCommand::Kind::AddMoney && p.valid);
    assert(p.target == "gondor" && p.amount == -1000000);
  }
  {
    auto p = ParseExtraConsoleCommand("set_money 250000");
    assert(p.kind == ParsedExtraCommand::Kind::SetMoney && p.valid);
    assert(p.target.empty() && p.amount == 250000);
  }
  {
    auto p = ParseExtraConsoleCommand("add_population \"Imperial City\" 50000");
    assert(p.kind == ParsedExtraCommand::Kind::AddPopulation && p.valid);
    assert(p.target == "Imperial City" && p.amount == 50000);
  }
  {
    auto p = ParseExtraConsoleCommand("remove_unit_caps");
    assert(p.kind == ParsedExtraCommand::Kind::RemoveUnitCaps && p.valid && p.target.empty());
  }
  {
    auto p = ParseExtraConsoleCommand("refill_pools gondor");
    assert(p.kind == ParsedExtraCommand::Kind::RemoveUnitCaps && p.valid && p.target == "gondor");
  }
  {
    auto p = ParseExtraConsoleCommand("finish_all_buildings");
    assert(p.kind == ParsedExtraCommand::Kind::FinishAllBuildings && p.valid);
  }
  {
    auto p = ParseExtraConsoleCommand("finish_all_recruitment");
    assert(p.kind == ParsedExtraCommand::Kind::FinishAllRecruitment && p.valid);
  }
  {
    auto p = ParseExtraConsoleCommand("refill_mp");
    assert(p.kind == ParsedExtraCommand::Kind::RefillMp && p.valid);
  }
  {
    auto p = ParseExtraConsoleCommand("max_population");
    assert(p.kind == ParsedExtraCommand::Kind::MaxPopulation && p.valid);
  }
  {
    auto p = ParseExtraConsoleCommand("extra_help");
    assert(p.kind == ParsedExtraCommand::Kind::Help && p.valid);
  }
  {
    auto p = ParseExtraConsoleCommand("toggle_fow");
    assert(p.kind == ParsedExtraCommand::Kind::None);
  }
  {
    auto p = ParseExtraConsoleCommand("add_money not_a_number");
    assert(p.kind == ParsedExtraCommand::Kind::AddMoney && !p.valid);
  }
  using K = ParsedExtraCommand::Kind;
  {
    auto p = ParseExtraConsoleCommand("unlimited_movement");
    assert(p.kind == K::UnlimitedMovement && p.valid && p.target == "toggle");
    p = ParseExtraConsoleCommand("unlimited_movement on");
    assert(p.kind == K::UnlimitedMovement && p.valid && p.target == "on");
    p = ParseExtraConsoleCommand("infinite_mp OFF");
    assert(p.kind == K::UnlimitedMovement && p.valid && p.target == "off");
    assert(!ParseExtraConsoleCommand("unlimited_movement sometimes").valid);
    assert(!ParseExtraConsoleCommand("unlimited_movement toggle").valid);
    assert(!ParseExtraConsoleCommand("unlimited_movement on extra").valid);
    p = ParseExtraConsoleCommand("always_win");
    assert(p.kind == K::AlwaysWin && p.valid && p.target == "toggle");
    p = ParseExtraConsoleCommand("always_win OFF");
    assert(p.kind == K::AlwaysWin && p.valid && p.target == "off");
    assert(!ParseExtraConsoleCommand("always_win defender").valid);
    assert(!ParseExtraConsoleCommand("always_win on extra").valid);
    assert(AlwaysWinSide(true, false, false) == 1 && AlwaysWinSide(false, true, false) == 0);
    assert(AlwaysWinSide(false, false, false) == -1 && AlwaysWinSide(true, true, false) == -1);
    assert(AlwaysWinSide(true, false, true) == -1);
    p = ParseExtraConsoleCommand("movement_status");
    assert(p.kind == K::MovementStatus && p.valid);
  }
  {
    auto p = ParseExtraConsoleCommand("build_all \"Imperial City\"");
    assert(p.kind == K::FinishBuildings && p.valid && p.target == "Imperial City");
    p = ParseExtraConsoleCommand("finish_queues Bruma");
    assert(p.kind == K::FinishQueues && p.valid && p.target == "Bruma");
    p = ParseExtraConsoleCommand("recruit_all");
    assert(p.kind == K::FinishRecruitment && !p.valid);
  }
  {
    auto p = ParseExtraConsoleCommand("force_ally england");
    assert(p.kind == K::Diplomacy && p.valid && p.stance == "allied" && p.target == "england" &&
           p.target2.empty());
    p = ParseExtraConsoleCommand("force_war england france");
    assert(p.kind == K::Diplomacy && p.valid && p.stance == "war" && p.target2 == "france");
    p = ParseExtraConsoleCommand("force_peace");
    assert(p.kind == K::Diplomacy && !p.valid);
    p = ParseExtraConsoleCommand("peace_all");
    assert(p.kind == K::StanceAll && p.valid && p.stance == "neutral" && p.target.empty());
    p = ParseExtraConsoleCommand("ally_all scotland");
    assert(p.kind == K::StanceAll && p.valid && p.stance == "allied" && p.target == "scotland");
  }
  {
    auto p = ParseExtraConsoleCommand("yesman");
    assert(p.kind == K::Yesman && p.vanilla == "force_diplomacy accept");
    p = ParseExtraConsoleCommand("yesman off");
    assert(p.vanilla == "force_diplomacy off");
    p = ParseExtraConsoleCommand("annex \"Imperial City\"");
    assert(p.kind == K::ForwardVanilla && p.vanilla == "capture_settlement \"Imperial City\"");
    p = ParseExtraConsoleCommand("annex");
    assert(!p.valid);
    p = ParseExtraConsoleCommand("reveal_map");
    assert(p.kind == K::ForwardVanilla && p.vanilla == "toggle_fow");
    p = ParseExtraConsoleCommand("fast_ai");
    assert(p.valid && p.vanilla == "ai_turn_speed 64");
    assert(ParseExtraConsoleCommand("fast_ai 127").vanilla == "ai_turn_speed 127");
    // The game stores the speed in a signed byte.
    for (const char* bad : {"fast_ai 128", "fast_ai 0", "fast_ai -3", "fast_ai quick", "fast_ai 2 3"})
      assert(!ParseExtraConsoleCommand(bad).valid);
    assert(!ParseExtraConsoleCommand("yesman perhaps").valid);
  }
  {
    auto p = ParseExtraConsoleCommand("tdebug");
    assert(p.kind == K::Tdebug && p.valid && p.target.empty());
    p = ParseExtraConsoleCommand("TDEBUG Off");
    assert(p.kind == K::Tdebug && p.valid && p.target == "off");
    assert(!ParseExtraConsoleCommand("tdebug maybe").valid);
  }
  {
    // Commas separate arguments like in the stock console and in campaign scripts.
    auto p = ParseExtraConsoleCommand("force_ally england,spain");
    assert(p.valid && p.target == "england" && p.target2 == "spain");
    p = ParseExtraConsoleCommand("add_money hre, -5000");
    assert(p.valid && p.target == "hre" && p.amount == -5000);
  }
  // Every help line fits the console comfortably.
  size_t total = 0;
  for (const auto& l : ExtraHelpLines()) total += l.size() + 1;
  assert(total < 1600);
}

void TestFactionsAndHistory() {
  const auto names = ParseFactionNames(
      "; comment\nfaction\t\t\tengland\n  culture northern\nfaction\tslave\n"
      "faction\t\thre, spawned_on_event\r\nfaction england\n");
  assert(names.size() == 2 && names[0] == "england" && names[1] == "hre");

}

}  // namespace

void TestGarrison() {
  namespace g = mfmtw::garrison;
  const auto units = g::ParseUnits(
      "type             Town Militia\ncategory infantry\nclass spearmen\nstat_cost 1, 200, 100\n"
      "type Knights ; elite\ncategory cavalry\nclass heavy\nstat_cost 1, 900, 200\n"
      "type Archers\ncategory infantry\nclass missile\nstat_cost 1, 300, 100\n"
      "type Swordsmen\r\ncategory infantry\r\nclass heavy\r\nstat_cost 1, 500, 150\r\n"
      "type Ram\ncategory siege\nclass light\nstat_cost 1, 100, 50\n"
      "type General\ncategory cavalry\nclass heavy\nattributes general_unit, sea_faring\n"
      "stat_cost 1, 1000, 100\n"
      "type Sellswords\ncategory infantry\nclass heavy\nattributes sea_faring, mercenary_unit\n"
      "stat_cost 1, 1200, 900\n");
  assert(units.size() == 7);
  assert(units.at("town militia").role == g::Role::Melee && units.at("town militia").cost == 200);
  assert(units.at("knights").role == g::Role::Cavalry);
  assert(units.at("archers").role == g::Role::Missile);
  assert(units.at("swordsmen").cost == 500);
  assert(units.at("ram").role == g::Role::Skip && units.at("general").role == g::Role::Skip);
  assert(units.at("sellswords").role == g::Role::Skip);

  const std::string edb =
      "building core_building\n{\n    levels wooden_pallisade wooden_wall stone_wall \n}\n"
      "building core_castle_building\n{\n    levels motte_and_bailey castle\n}\n";
  assert(g::ParseBuildingLevels(edb, "core_building").size() == 3);
  assert(g::ParseBuildingLevels(edb, "core_castle_building")[1] == "castle");
  assert(g::ParseBuildingLevels(edb, "missing").empty());

  const std::string edb_recruits =
      "building recruitment_lannister\n"
      "{\n"
      "    levels levy_mustering_field mustering_field\n"
      "    {\n"
      "        levy_mustering_field requires factions { england, }\n"
      "        {\n"
      "            capability\n"
      "            {\n"
      "                recruit_pool \"Spear Levy\" 1 0.3 3 0 requires factions { england, } and event_counter ec 1 ; comment\n"
      "            }\n"
      "        }\n"
      "        mustering_field requires factions { england, }\n"
      "        {\n"
      "            capability\n"
      "            {\n"
      "                recruit_pool \"Lannister Spearmen\" 1 0.3 3 0 requires factions { england, }\n"
      "                recruit_pool \"Militia\" 1 0.3 3 0\n"
      "            }\n"
      "        }\n"
      "    }\n"
      "}\n";
  const auto recruits = g::ParseBuildingRecruits(edb_recruits);
  assert(recruits.at("levy_mustering_field").size() == 1);
  assert(recruits.at("levy_mustering_field")[0].unit == "spear levy");
  assert(recruits.at("levy_mustering_field")[0].factions == std::vector<std::string>{"england"});
  assert(recruits.at("mustering_field").size() == 2);
  assert(recruits.at("mustering_field")[0].unit == "lannister spearmen");
  assert(recruits.at("mustering_field")[1].unit == "militia");
  assert(recruits.at("mustering_field")[1].factions.empty());

  const std::vector<std::string> caps{"Town Militia", "Archers", "Swordsmen", "Sellswords", "Ram"};

  // Sizes grow with the tier, castles field more, never close to 20.
  assert(g::GarrisonSize(0, false) == 1 && g::GarrisonSize(5, false) == 8);
  assert(g::GarrisonSize(5, true) == 10 && g::GarrisonSize(9, true) == 10);
  for (int t = 0; t < 5; t++) assert(g::GarrisonSize(t + 1, false) > g::GarrisonSize(t, false));

  auto count = [](const std::vector<std::pair<std::string, int>>& plan) {
    int n = 0;
    for (const auto& p : plan) n += p.second;
    return n;
  };
  // Tier 4 city: 6 units: 2 missile, 1 cavalry (none here -> melee), best melee first.
  auto plan = g::PlanGarrison(4, false, caps, units);
  assert(count(plan) == 6);
  assert(plan[0].first == "Swordsmen");  // the best melee unit leads
  bool has_archers = false, has_ram = false, has_sellswords = false;
  for (const auto& p : plan) {
    has_archers |= p.first == "Archers" && p.second == 2;
    has_ram |= p.first == "Ram";
    has_sellswords |= p.first == "Sellswords";
  }
  assert(has_archers && !has_ram && !has_sellswords);
  // With stables: one cavalry unit at 6+.
  auto with_cav = caps;
  with_cav.push_back("Knights");
  plan = g::PlanGarrison(4, false, with_cav, units);
  int knights = 0;
  for (const auto& p : plan)
    if (p.first == "Knights") knights = p.second;
  assert(knights == 1 && count(plan) == 6);
  // Nothing recruitable: no units.
  assert(g::PlanGarrison(3, true, {}, units).empty());

  assert(g::PlanUpkeep({{"Swordsmen", 2}, {"Missing", 3}}, units) == 300);  // unknown units: 0
  const auto up = g::ParseUnits("type A\ncategory infantry\nclass light\nstat_cost 1, 300, 120, 1\n");
  assert(up.at("a").upkeep == 120 && g::PlanUpkeep({{"A", 3}}, up) == 360);

  const auto normal = g::RatesForLevel(2), fast = g::RatesForLevel(3);
  assert(normal.field < normal.camp && normal.camp < normal.city);
  assert(fast.city > normal.city && g::RatesForLevel(0).city == 0);
  assert(g::SoldiersToAdd(60, 120, 0.08) == 10);   // ceil(9.6)
  assert(g::SoldiersToAdd(115, 120, 0.2) == 5);    // never past full
  assert(g::SoldiersToAdd(119, 120, 0.001) == 1);  // at least one
  assert(g::SoldiersToAdd(0, 120, 0.2) == 0);      // destroyed units stay gone
  assert(g::SoldiersToAdd(50, 120, 0) == 0);

  using K = ParsedExtraCommand::Kind;
  auto p = ParseExtraConsoleCommand("garrison_info \"Imperial City\"");
  assert(p.kind == K::GarrisonInfo && p.valid && p.target == "Imperial City");
  assert(ParseExtraConsoleCommand("mfmtw_garrison Bruma").kind == K::None);  // script era, gone
}

void TestDiagnosticLog() {
  setenv("MFMTW_DIAGNOSTIC_LOG", "1", 1);
  InitFromEnv();
  assert(GetConfig().diagnostic_log == true);
  DiagLog("test", "diagnostic test line %d %s", 42, "ok");

  setenv("MFMTW_DIAGNOSTIC_LOG", "0", 1);
  InitFromEnv();
  assert(GetConfig().diagnostic_log == false);
  DiagLog("test", "suppressed line");
  unsetenv("MFMTW_DIAGNOSTIC_LOG");
}

void TestCompatMode() {
  unsetenv("MFMTW_M2EX_MODE");
  unsetenv("MFMTW_COMPAT_MODE");
  unsetenv("MFMTW_EXTENDED_LIMITS");
  InitFromEnv();
  assert(GetConfig().m2ex_mode == false);
  assert(GetConfig().extended_compat == false);
  assert(GetConfig().extended_limits == false);
  assert(GetConfig().health_bars == false);

  // Extras-only mode MUST force all M2EX flags off even if set in env.
  setenv("MFMTW_M2EX_MODE", "0", 1);
  setenv("MFMTW_COMPAT_MODE", "extended", 1);
  setenv("MFMTW_EXTENDED_LIMITS", "1", 1);
  setenv("MFMTW_FIX_PIKEMEN", "1", 1);
  InitFromEnv();
  assert(GetConfig().m2ex_mode == false);
  assert(GetConfig().extended_compat == false);
  assert(GetConfig().extended_limits == false);
  assert(GetConfig().fix_pikemen == false);

  // M2EX mode enables extended_compat and M2EX baseline; explicit standard overrides.
  setenv("MFMTW_M2EX_MODE", "1", 1);
  setenv("MFMTW_COMPAT_MODE", "standard", 1);
  setenv("MFMTW_EXTENDED_LIMITS", "1", 1);
  InitFromEnv();
  assert(GetConfig().m2ex_mode == true);
  assert(GetConfig().extended_compat == false);
  assert(GetConfig().extended_limits == true);

  setenv("MFMTW_COMPAT_MODE", "extended", 1);
  InitFromEnv();
  assert(GetConfig().extended_compat == true);

  // The fixed camera angle has its own switch, with or without M2EX Mode.
  for (const char* m2ex : {"0", "1"}) {
    setenv("MFMTW_M2EX_MODE", m2ex, 1);
    unsetenv("MFMTW_NO_CAMERA_TILT");
    InitFromEnv();
    assert(!GetConfig().no_camera_tilt);
    setenv("MFMTW_NO_CAMERA_TILT", "1", 1);
    InitFromEnv();
    assert(GetConfig().no_camera_tilt);
  }
  unsetenv("MFMTW_NO_CAMERA_TILT");

  unsetenv("MFMTW_M2EX_MODE");
  unsetenv("MFMTW_COMPAT_MODE");
  unsetenv("MFMTW_EXTENDED_LIMITS");
  unsetenv("MFMTW_FIX_PIKEMEN");
}

void TestPhase5AndCombatEnvFlags() {
  unsetenv("MFMTW_M2EX_MODE");
  unsetenv("MFMTW_FPS_OVERLAY");
  unsetenv("MFMTW_FIX_PIKEMEN");
  unsetenv("MFMTW_FIX_TWO_HANDERS");
  unsetenv("MFMTW_FIX_GUNPOWDER");
  unsetenv("MFMTW_EXTENDED_REGIONS");
  unsetenv("MFMTW_EXTENDED_FACTIONS");
  unsetenv("MFMTW_SKIP_INTRO_MOVIES");
  unsetenv("MFMTW_HEALTH_BARS");
  InitFromEnv();

  // When M2EX Mode is off and env vars are unset, every flag defaults to false.
  assert(GetConfig().m2ex_mode == false);
  assert(GetConfig().fps_overlay == false);
  assert(GetConfig().health_bars == false);
  assert(GetConfig().fix_pikemen == false);
  assert(GetConfig().fix_two_handers == false);
  assert(GetConfig().fix_gunpowder == false);
  assert(GetConfig().battle_speed_12x == false);
  assert(GetConfig().cmd_drag == false);
  assert(GetConfig().drag_rotate_option == false);
  assert(GetConfig().extended_regions == false);
  assert(GetConfig().extended_factions == false);
  assert(GetConfig().skip_intro_movies == false);

  // Inside M2EX Mode, combat fixes, 12x speed and formation drag default true and can be overridden explicitly.
  // pop_on_disband and easy_nightfight default false so mods stay in control.
  setenv("MFMTW_M2EX_MODE", "1", 1);
  setenv("MFMTW_FPS_OVERLAY", "1", 1);
  setenv("MFMTW_FIX_PIKEMEN", "0", 1);
  setenv("MFMTW_FIX_TWO_HANDERS", "0", 1);
  setenv("MFMTW_FIX_GUNPOWDER", "0", 1);
  unsetenv("MFMTW_POP_ON_DISBAND");
  unsetenv("MFMTW_EASY_NIGHTFIGHT");
  unsetenv("MFMTW_BATTLE_SPEED_12X");
  unsetenv("MFMTW_CMD_DRAG");
  setenv("MFMTW_EXTENDED_REGIONS", "1", 1);
  setenv("MFMTW_EXTENDED_FACTIONS", "1", 1);
  setenv("MFMTW_SKIP_INTRO_MOVIES", "1", 1);
  InitFromEnv();

  assert(GetConfig().m2ex_mode == true);
  assert(GetConfig().fps_overlay == true);
  assert(GetConfig().fix_pikemen == false);
  assert(GetConfig().fix_two_handers == false);
  assert(GetConfig().fix_gunpowder == false);
  assert(GetConfig().pop_on_disband == false);
  assert(GetConfig().easy_nightfight == false);
  assert(GetConfig().battle_speed_12x == true);
  assert(GetConfig().cmd_drag == true);
  assert(GetConfig().extended_regions == true);
  assert(GetConfig().extended_factions == true);
  assert(GetConfig().skip_intro_movies == true);

  setenv("MFMTW_FPS_OVERLAY", "0", 1);
  setenv("MFMTW_FIX_PIKEMEN", "1", 1);
  setenv("MFMTW_FIX_TWO_HANDERS", "1", 1);
  setenv("MFMTW_FIX_GUNPOWDER", "1", 1);
  setenv("MFMTW_EXTENDED_REGIONS", "0", 1);
  setenv("MFMTW_EXTENDED_FACTIONS", "0", 1);
  setenv("MFMTW_SKIP_INTRO_MOVIES", "0", 1);
  InitFromEnv();

  assert(GetConfig().fps_overlay == false);
  assert(GetConfig().fix_pikemen == true);
  assert(GetConfig().fix_two_handers == true);
  assert(GetConfig().fix_gunpowder == true);
  assert(GetConfig().extended_regions == false);
  assert(GetConfig().extended_factions == false);
  assert(GetConfig().skip_intro_movies == false);

  unsetenv("MFMTW_M2EX_MODE");
  unsetenv("MFMTW_FPS_OVERLAY");
  unsetenv("MFMTW_FIX_PIKEMEN");
  unsetenv("MFMTW_FIX_TWO_HANDERS");
  unsetenv("MFMTW_FIX_GUNPOWDER");
  unsetenv("MFMTW_EXTENDED_REGIONS");
  unsetenv("MFMTW_EXTENDED_FACTIONS");
  unsetenv("MFMTW_SKIP_INTRO_MOVIES");
  unsetenv("MFMTW_HEALTH_BARS");
}

void TestM2exConfigParser() {
  M2exConfig cfg;
  ParseDescrEx(
      "; comment\r\n"
      "easy_nightfight true\r\n"
      "camera_min_height 0.01\r\n"
      "camera_max_height 180.5\r\n"
      "unit_replenish_rate 150\r\n"
      "unit_replenish_cost 0.5\r\n"
      "siege_surrender true\r\n"
      "siege_surrender_odds 5.0\r\n"
      "min_rightclick_drag 30.0\r\n"
      "rolloff_factor 1.75\r\n"
      "stratmap_rolloff_factor 0.5\r\n"
      "doppler_factor 2.25\r\n",
      &cfg);
  assert(cfg.easy_nightfight == true);
  assert(cfg.easy_nightfight_set == true);
  assert(cfg.camera_min_height == 0.1f);
  assert(cfg.camera_max_height == 180.5f);
  assert(cfg.unit_replenish_rate == 100);
  assert(cfg.unit_replenish_cost == 0.5f);
  assert(cfg.siege_surrender == true);
  assert(cfg.siege_surrender_odds == 5.0f);
  assert(cfg.min_rightclick_drag == 30.0f);
  assert(cfg.rolloff_factor == 1.75f);
  assert(cfg.stratmap_rolloff_factor == 0.5f);
  assert(cfg.doppler_factor == 2.25f);

  // Explicit false in descr_ex.txt sets easy_nightfight_set so mod can veto env flag.
  M2exConfig veto_cfg;
  assert(veto_cfg.easy_nightfight_set == false);
  ParseDescrEx("easy_nightfight false\n", &veto_cfg);
  assert(veto_cfg.easy_nightfight == false);
  assert(veto_cfg.easy_nightfight_set == true);

  ParseDescrCapsEx(
      "armour_upgrade_gating per_unit\n"
      "population_on_disband true\n",
      &cfg);
  assert(cfg.armour_upgrade_gating_universal == false);
  assert(cfg.armour_upgrade_gating_set == true);
  assert(cfg.population_on_disband == true);
  assert(cfg.population_on_disband_set == true);

  M2exConfig defaults;
  assert(defaults.armour_upgrade_gating_set == false);
  assert(defaults.population_on_disband_set == false);

  std::vector<std::pair<std::string, DifficultyModifiers>> diffs;
  ParseDescrDifficulty(
      "difficulty fair\n"
      "fatigue_modifier 1.00\n"
      "morale_modifier 0\n"
      "difficulty hell\n"
      "fatigue_modifier 1.55\n"
      "morale_modifier -4\n",
      &diffs);
  assert(diffs.size() == 2);
  assert(diffs[0].first == "fair" && diffs[0].second.fatigue == 1.0f && diffs[0].second.morale == 0);
  assert(diffs[1].first == "hell" && diffs[1].second.morale == -4);

  // M2EX brace format + EffectiveBattleFatigue fallback/clamp
  ParseDescrDifficulty(
      "battle_difficulty {\n"
      "  easy { fatigue_modifier 0.65 morale_modifier 12 }\n"
      "  normal { fatigue_modifier 0.85 morale_modifier 0 }\n"
      "  very_hard { fatigue_modifier 25.0 morale_modifier -6 }\n"
      "}\n",
      &diffs);
  SetDifficultyModifiersForTest(diffs);
  DifficultyModifiers dm{};
  assert(LookupBattleDifficulty(0, &dm) && dm.fatigue == 0.65f && dm.morale == 12);
  assert(LookupBattleDifficulty(1, &dm) && dm.fatigue == 0.85f);
  assert(!LookupBattleDifficulty(2, &dm));  // hard absent -> vanilla
  assert(EffectiveBattleFatigue(0) == 0.65f);
  assert(EffectiveBattleFatigue(1) == 0.85f);
  assert(EffectiveBattleFatigue(2) == VanillaBattleFatigue(2));
  assert(EffectiveBattleFatigue(3) == 10.0f);  // clamped
  assert(EffectiveBattleMorale(0) == 12);
  assert(EffectiveBattleMorale(1) == 0);
  assert(EffectiveBattleMorale(3) == -6);
  SetDifficultyModifiersForTest({});
}

void TestM2exCapsHelpers() {
  int64_t cost = -1;
  // Free when cost_factor == 0
  assert(M2exAffordableReplenish(10, 100, 500, 0.0f, 0, &cost) == 10 && cost == 0);
  // Full affordable: 10 men * (500/100) * 0.5 = 25
  assert(M2exAffordableReplenish(10, 100, 500, 0.5f, 100, &cost) == 10 && cost == 25);
  // Partial affordable when treasury is tight
  assert(M2exAffordableReplenish(10, 100, 500, 1.0f, 17, &cost) == 3 && cost == 15);
  // Zero treasury
  assert(M2exAffordableReplenish(10, 100, 500, 1.0f, 0, &cost) == 0 && cost == 0);
  // Rounding never exceeds available money
  assert(M2exAffordableReplenish(10, 3, 10, 1.0f, 10, &cost) == 3 && cost <= 10);

  // Battle clock multiplier with fractional carry accumulation
  double frac = 0.0;
  assert(AdvanceBattleClockMs(1000, 1.0f, &frac) == 1100 && frac == 0.0);
  assert(AdvanceBattleClockMs(1000, 0.5f, &frac) == 1050 && frac == 0.0);
  uint32_t t = AdvanceBattleClockMs(0, 0.125f, &frac);  // +12.5 ms (exact in binary float)
  assert(t == 12 && frac == 0.5);
  t = AdvanceBattleClockMs(t, 0.125f, &frac);           // +12.5 ms -> 25 ms
  assert(t == 25 && frac == 0.0);
  // 0.0x freezes clock
  frac = 0.0;
  assert(AdvanceBattleClockMs(500, 0.0f, &frac) == 500);
  // Runtime override for battle_time_multiplier (including 0.0f freeze)
  M2exConfig prev_m2 = GetM2exConfig();
  M2exConfig m2_time{};
  m2_time.battle_time_multiplier = 2.0f;
  SetM2exConfigForTest(m2_time);
  SetRuntimeBattleTimeMultiplier(-1.0f);
  assert(EffectiveBattleTimeMultiplier() == 2.0f);
  SetRuntimeBattleTimeMultiplier(0.0f);
  assert(EffectiveBattleTimeMultiplier() == 0.0f);
  assert(AdvanceBattleClockMs(500, EffectiveBattleTimeMultiplier(), &frac) == 500);
  SetRuntimeBattleTimeMultiplier(0.5f);
  assert(EffectiveBattleTimeMultiplier() == 0.5f);
  SetRuntimeBattleTimeMultiplier(-1.0f);
  SetM2exConfigForTest(prev_m2);
  // Saturation guard near uint32_t max
  assert(AdvanceBattleClockMs(0xFFFFFFF0u, 1.0f, &frac) == 0xFFFFFFFFu);
}

void TestClickRescue() {
  auto edge = [](bool down, uint64_t t) { ClickEdge e; e.down = down; e.x = 10; e.t_ms = t; return e; };
  std::vector<ClickEdge> out;
  // Normal delivery: core messages consume the queued edges; nothing is rescued.
  ClickRescue r;
  r.NoteCocoa(edge(true, 0));
  assert(r.OnCoreMessage(true, 3, &out) && out.empty());
  r.NoteCocoa(edge(false, 90));
  r.Tick(95, &out);
  assert(r.OnCoreMessage(false, 96, &out) && out.empty() && r.pending() == 0);
  // Dropped click: both edges rescued in order after two frames and the delay.
  r.NoteCocoa(edge(true, 1000));
  r.NoteCocoa(edge(false, 1010));
  r.Tick(1020, &out);
  r.Tick(1040, &out);
  assert(out.empty());
  r.Tick(1075, &out);
  assert(out.size() == 2 && out[0].down && !out[1].down && r.pending() == 0);
  // A late real copy of a rescued edge is dropped, once per rescued edge.
  out.clear();
  assert(!r.OnCoreMessage(true, 1100, &out));
  assert(!r.OnCoreMessage(false, 1101, &out));
  assert(r.OnCoreMessage(true, 1102, &out));
  // Missing down, delivered up: the down is sent first.
  r.Reset();
  r.NoteCocoa(edge(true, 2000));
  r.NoteCocoa(edge(false, 2050));
  assert(r.OnCoreMessage(false, 2052, &out));
  assert(out.size() == 1 && out[0].down && r.pending() == 0);
  // A newer pending click wins over suppression of an older rescued one.
  out.clear();
  r.Reset();
  r.NoteCocoa(edge(true, 3000));
  r.Tick(3070, &out); r.Tick(3080, &out);
  assert(out.size() == 1);
  r.NoteCocoa(edge(true, 3100));
  assert(r.OnCoreMessage(true, 3101, &out) && r.pending() == 0);
}

void TestClickRescueRightAndIndependentQueues() {
  auto edge = [](ClickButton btn, bool down, uint64_t t, bool dbl = false) {
    ClickEdge e;
    e.button = btn;
    e.down = down;
    e.double_click = dbl;
    e.x = (btn == ClickButton::Right) ? 42 : 10;
    e.t_ms = t;
    return e;
  };
  std::vector<ClickEdge> out;
  ClickRescue r;

  // Right-button rescue preserves button and double_click flag.
  r.NoteCocoa(edge(ClickButton::Right, true, 1000, /*dbl=*/true));
  r.NoteCocoa(edge(ClickButton::Right, false, 1010));
  r.Tick(1020, &out);
  assert(out.empty());
  r.Tick(1075, &out);
  assert(out.size() == 2);
  assert(out[0].button == ClickButton::Right && out[0].down && out[0].double_click);
  assert(out[1].button == ClickButton::Right && !out[1].down && !out[1].double_click);
  assert(r.pending() == 0);

  // Late duplicate drop on RMB does not affect LMB.
  out.clear();
  r.NoteCocoa(edge(ClickButton::Left, true, 1080));
  assert(!r.OnCoreMessage(ClickButton::Right, true, 1100, &out));
  assert(!r.OnCoreMessage(ClickButton::Right, false, 1101, &out));
  assert(r.OnCoreMessage(ClickButton::Right, true, 1102, &out));
  assert(r.pending() == 1);  // LMB edge untouched
  assert(r.OnCoreMessage(ClickButton::Left, true, 1103, &out) && out.empty() && r.pending() == 0);

  // Independent queues: unmatched LMB does not delay or get consumed by RMB, and vice versa.
  out.clear();
  r.Reset();
  r.NoteCocoa(edge(ClickButton::Left, true, 2000));
  r.NoteCocoa(edge(ClickButton::Right, true, 2005));
  assert(r.pending() == 2);
  assert(r.OnCoreMessage(ClickButton::Right, true, 2006, &out) && out.empty());
  assert(r.pending() == 1);  // LMB still queued
  r.NoteCocoa(edge(ClickButton::Right, false, 2010));
  assert(r.OnCoreMessage(ClickButton::Left, true, 2012, &out) && out.empty());
  assert(r.pending() == 1);  // RMB up still queued
  r.Tick(2050, &out);
  r.Tick(2080, &out);
  assert(out.size() == 1 && out[0].button == ClickButton::Right && !out[0].down);
  assert(r.pending() == 0);

  // Reset clears both queues.
  out.clear();
  r.NoteCocoa(edge(ClickButton::Left, true, 3000));
  r.NoteCocoa(edge(ClickButton::Right, true, 3000));
  assert(r.pending() == 2);
  r.Reset();
  assert(r.pending() == 0);
  r.Tick(3100, &out);
  r.Tick(3200, &out);
  assert(out.empty());
}

void TestComputeRmbDragThresholdSq() {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  assert(ComputeRmbDragThresholdSq(25.0f, 1.0f) == 625.0f);
  assert(ComputeRmbDragThresholdSq(25.0f, 2.0f) == 2500.0f);
  // Floor at 10 px for 0, negative, and NaN.
  assert(ComputeRmbDragThresholdSq(0.0f, 1.0f) == 100.0f);
  assert(ComputeRmbDragThresholdSq(-5.0f, 1.0f) == 100.0f);
  assert(ComputeRmbDragThresholdSq(nan, 1.0f) == 100.0f);
  assert(ComputeRmbDragThresholdSq(0.0f, 2.0f) == 400.0f);
  assert(ComputeRmbDragThresholdSq(-5.0f, 2.0f) == 400.0f);
  assert(ComputeRmbDragThresholdSq(nan, 2.0f) == 400.0f);
  // Scale floor at 1x for 0, negative, and NaN.
  assert(ComputeRmbDragThresholdSq(25.0f, 0.0f) == 625.0f);
  assert(ComputeRmbDragThresholdSq(25.0f, -2.0f) == 625.0f);
  assert(ComputeRmbDragThresholdSq(25.0f, nan) == 625.0f);
  // Upper clamps: >200 px clamps to 200, >4 scale clamps to 4.
  assert(ComputeRmbDragThresholdSq(300.0f, 1.0f) == 40000.0f);
  assert(ComputeRmbDragThresholdSq(25.0f, 6.0f) == 10000.0f);
  assert(ComputeRmbDragThresholdSq(500.0f, 8.0f) == 640000.0f);
}

void TestRmbDownAfterCmdDragReleasePending() {
  InputFilterState st{};
  st.battle_drag_mode = FormationDragMode::Translate;
  st.battle_drag_release_pending = true;
  InputEvent ev{};
  ev.kind = EventKind::MouseButtonDown;
  ev.button = kMouseButtonRight;
  assert(!TransformInputEvent(ev, st, false, true, false, false));
  assert(st.battle_drag_mode == FormationDragMode::Translate);
  assert(st.battle_drag_release_pending);
  assert(!st.battle_drag_cancel_pending);
}

void TestStratOverlayZBias() {
  // Near zoom (0.20f) preserves near bias (15).
  assert(ComputeStratOverlayZBias(0.20f, 15, 0) == 15);
  // Below min zoom clamps to near bias.
  assert(ComputeStratOverlayZBias(0.05f, 15, 0) == 15);
  // Old stock max zoom (1.08f) stays safely positive (no sinking under terrain).
  assert(ComputeStratOverlayZBias(1.08f, 15, 0) >= 2);
  // Extended max zoom (1.80f) clamps to minimum +2 even when stock far_bias is 0.
  assert(ComputeStratOverlayZBias(1.80f, 15, 0) == 2);
  // Beyond extended max zoom still stays positive.
  assert(ComputeStratOverlayZBias(3.00f, 15, 0) == 2);
  // Respects higher custom far_bias when set.
  assert(ComputeStratOverlayZBias(1.80f, 15, 6) == 6);
}

void TestStratCullingRadii() {
  // rotate=true, improved=true -> all 4 radii == 62, ring_w == ring_h == 126, 2*r+1 <= 128
  {
    const auto r = ComputeStratCullingRadii(40, 30, 20, 15, /*improved_camera=*/true,
                                            /*rotate_camera=*/true);
    assert(r.half_width_far == 62 && r.half_width_near == 62 &&
           r.depth_far == 62 && r.depth_near == 62);
    assert(r.ring_w == 126 && r.ring_h == 126);
    assert(2 * r.half_width_far + 1 <= 128);
  }
  // rotate=true, improved=false -> all 4 radii == 54, ring_w == ring_h == 110
  {
    const auto r = ComputeStratCullingRadii(40, 30, 20, 15, /*improved_camera=*/false,
                                            /*rotate_camera=*/true);
    assert(r.half_width_far == 54 && r.half_width_near == 54 &&
           r.depth_far == 54 && r.depth_near == 54);
    assert(r.ring_w == 110 && r.ring_h == 110);
  }
  // rotate=false, improved=true -> 55, 46, 33, 29, ring_w == 112, ring_h == 64
  {
    const auto r = ComputeStratCullingRadii(40, 30, 20, 15, /*improved_camera=*/true,
                                            /*rotate_camera=*/false);
    assert(r.half_width_far == 55 && r.half_width_near == 46 &&
           r.depth_far == 33 && r.depth_near == 29);
    assert(r.ring_w == 112 && r.ring_h == 64);
  }
  // Larger stock inputs are preserved (not shrunk)
  {
    const auto r_rot = ComputeStratCullingRadii(70, 50, 40, 30, true, true);
    assert(r_rot.half_width_far == 70 && r_rot.half_width_near == 70 &&
           r_rot.depth_far == 70 && r_rot.depth_near == 70);
    assert(r_rot.ring_w == 142 && r_rot.ring_h == 142);

    const auto r_imp = ComputeStratCullingRadii(60, 50, 40, 35, true, false);
    assert(r_imp.half_width_far == 60 && r_imp.half_width_near == 50 &&
           r_imp.depth_far == 40 && r_imp.depth_near == 35);
    assert(r_imp.ring_w == 122 && r_imp.ring_h == 77);
  }
}

void TestComputeRotatedFormationFrontLeft() {
  auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
  const float ax = 100.0f, az = -50.0f;
  const float ox = -12.0f, oz = 7.0f;
  float x = 0.0f, z = 0.0f;

  // Null safety.
  ComputeRotatedFormationFrontLeft(ax, az, ox, oz, 0, nullptr, &z);
  ComputeRotatedFormationFrontLeft(ax, az, ox, oz, 0, &x, nullptr);

  // heading = 0 (0 deg): (anchor_x + off_x, anchor_z + off_z)
  ComputeRotatedFormationFrontLeft(ax, az, ox, oz, 0x0000, &x, &z);
  assert(near(x, ax + ox) && near(z, az + oz));

  // heading = 0x4000 (+90 deg): (anchor_x + off_z, anchor_z - off_x)
  ComputeRotatedFormationFrontLeft(ax, az, ox, oz, 0x4000, &x, &z);
  assert(near(x, ax + oz) && near(z, az - ox));
  // Verify front-right = fl + width * (c, -s) equals (fl_x, fl_z - width),
  // matching SelMgr::OrderMoveDrag's atan2(-dz, dx).
  {
    constexpr float kTwoPiOver65536 = 6.28318530717958647692f / 65536.0f;
    const float rad = static_cast<float>(0x4000) * kTwoPiOver65536;
    const float c = std::cos(rad), s = std::sin(rad);
    const float width = 20.0f;
    const float fr_x = x + width * c;
    const float fr_z = z - width * s;
    assert(near(fr_x, x) && near(fr_z, z - width));
    const float dx = fr_x - x;
    const float dz = fr_z - z;
    assert(near(std::atan2(-dz, dx), rad));
  }

  // heading = 0x8000 (180 deg): (anchor_x - off_x, anchor_z - off_z)
  ComputeRotatedFormationFrontLeft(ax, az, ox, oz, 0x8000, &x, &z);
  assert(near(x, ax - ox) && near(z, az - oz));

  // heading = 0xC000 (270 deg): (anchor_x - off_z, anchor_z + off_x)
  ComputeRotatedFormationFrontLeft(ax, az, ox, oz, 0xC000, &x, &z);
  assert(near(x, ax - oz) && near(z, az + ox));

  // heading = 0x2000 (45 deg): exact distance preservation.
  ComputeRotatedFormationFrontLeft(ax, az, ox, oz, 0x2000, &x, &z);
  assert(near(std::hypot(x - ax, z - az), std::hypot(ox, oz)));
}

void TestClampBattleRtsCloseZoomLookAt() {
  auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };

  // Null safety.
  {
    const float eye[3] = {0.0f, 1.05f, 0.0f};
    float look[3] = {0.0f, 1.86f, 1.0f};
    ClampBattleRtsCloseZoomLookAt(nullptr, look, 1.05f);
    assert(look[1] == 1.86f);
    ClampBattleRtsCloseZoomLookAt(eye, nullptr, 1.05f);
  }

  // height = 3.0f and 10.0f: skyward look[1] > eye[1] (e.g. walls/uphill) is also clamped
  // so the camera never snaps upward to look at the sky.
  for (float h : {3.0f, 10.0f}) {
    const float eye[3] = {0.0f, h, 0.0f};
    float look[3] = {0.0f, h + 2.0f, 1.0f};
    ClampBattleRtsCloseZoomLookAt(eye, look, h);
    assert(near(look[1], h - 0.08f));
  }

  // height = 1.5f and 1.05f flat ground: clamped to eye[1] - 0.08f.
  {
    const float eye[3] = {0.0f, 1.05f, 0.0f};
    float look[3] = {0.0f, 1.86f, 1.0f};
    ClampBattleRtsCloseZoomLookAt(eye, look, 1.05f);
    assert(near(look[1], 0.97f));
  }
  {
    const float eye[3] = {0.0f, 1.5f, 0.0f};
    float look[3] = {0.0f, 2.2f, 1.0f};
    ClampBattleRtsCloseZoomLookAt(eye, look, 1.5f);
    assert(near(look[1], 1.42f));
  }

  // height = 1.5f downhill slope: clamped to 1.42f.
  {
    const float eye[3] = {0.0f, 1.5f, 0.0f};
    float look[3] = {0.0f, 4.5f, 1.0f};
    ClampBattleRtsCloseZoomLookAt(eye, look, 1.5f);
    assert(near(look[1], 1.42f));
  }

  // height = 1.5f already looking steeply downward: stays 0.2f.
  {
    const float eye[3] = {0.0f, 1.5f, 0.0f};
    float look[3] = {0.0f, 0.2f, 1.0f};
    ClampBattleRtsCloseZoomLookAt(eye, look, 1.5f);
    assert(near(look[1], 0.2f));
  }

  // NaN height: untouched.
  {
    const float eye[3] = {0.0f, 1.5f, 0.0f};
    float look[3] = {0.0f, 3.0f, 1.0f};
    ClampBattleRtsCloseZoomLookAt(eye, look, std::numeric_limits<float>::quiet_NaN());
    assert(look[1] == 3.0f);
  }

  // Degenerate zero horiz_dist: untouched.
  {
    const float eye[3] = {5.0f, 1.5f, 5.0f};
    float look[3] = {5.0f, 3.0f, 5.0f};
    ClampBattleRtsCloseZoomLookAt(eye, look, 1.5f);
    assert(look[1] == 3.0f);
  }
}

void TestFormationDragSlowRotation() {
  using namespace mfmtw::qol;
  InputFilterState st{};
  st.battle_drag_mode = FormationDragMode::Translate;
  st.ctrl_left_down = true;
  InputEvent ev{};
  ev.kind = EventKind::MouseMotion;
  ev.motion_frac = 0.25f;
  for (int i = 0; i < 4; ++i) TransformInputEvent(ev, st, false, true, false, false, false);
  assert(st.battle_drag_rot_dx == 1.0f);
  ev.motion_xrel = -1;
  ev.motion_frac = -0.5f;
  TransformInputEvent(ev, st, false, true, false, false, false);
  assert(st.battle_drag_rot_dx == -0.5f);
}

void TestDragReleaseLost() {
  using namespace mfmtw::qol;
  uint64_t up_since = 0;
  assert(!IsDragReleaseLost(true, 10000, 1000, &up_since));  // Held still for seconds.
  assert(up_since == 0);
  assert(!IsDragReleaseLost(false, 10000, 10000, &up_since));  // Release may still be queued.
  assert(!IsDragReleaseLost(false, 10000 + kDragReleaseLostMs - 1, 10000, &up_since));
  assert(IsDragReleaseLost(false, 10000 + kDragReleaseLostMs, 10000, &up_since));
  up_since = 0;
  assert(!IsDragReleaseLost(false, 20000, 1000, &up_since));  // First frame seen up.
  // Drag motion is still arriving, so the button is held whatever the poll says.
  assert(!IsDragReleaseLost(false, 21000, 20900, &up_since));
}

void TestDragStallDetector() {
  using namespace mfmtw::qol;
  DragStallSample s;
  s.ground_hit = true;
  s.accepted = true;
  DragStallDetector d;
  // A drag that follows the pointer never reports.
  for (int i = 0; i < 100; ++i) {
    s.now_ms = 1000 + i * 20;
    s.pointer_x = i * 10;
    s.ground_x = static_cast<float>(i);
    assert(d.Update(s) == DragStall::None);
  }
  auto first_report = [](DragStallDetector& det, DragStallSample v, bool pointer_moves) {
    for (int i = 0; i < 100; ++i) {
      v.now_ms = 1000 + i * 20;
      if (pointer_moves) v.pointer_x = i * 10;
      const DragStall r = det.Update(v);
      if (r != DragStall::None) {
        assert(v.now_ms >= 1000 + kDragStallMs);
        return r;
      }
    }
    return DragStall::None;
  };
  d.Reset();
  s.ground_x = 5.0f;
  assert(first_report(d, s, false) == DragStall::None);  // Holding the mouse still is fine.
  // Starting to move after a long still hold is not a stall before the pick can catch up.
  s.now_ms = 9980;
  assert(d.Update(s) == DragStall::None);
  s.now_ms = 10000;
  s.pointer_x = 500;
  assert(d.Update(s) == DragStall::None);
  d.Reset();
  assert(first_report(d, s, true) == DragStall::PickNotFollowing);
  d.Reset();
  s.ground_hit = false;
  assert(first_report(d, s, true) == DragStall::NoGround);
  d.Reset();
  s.ground_hit = true;
  s.accepted = false;
  assert(first_report(d, s, true) == DragStall::PlacementRejected);
  d.Reset();
  s.position_locked = true;
  assert(first_report(d, s, true) == DragStall::RotateModifier);
  // Rate limit.
  int reports = 0;
  d.Reset();
  for (int i = 0; i < 300; ++i) {
    s.now_ms = 1000 + i * 10;
    s.pointer_x = i * 10;
    if (d.Update(s) != DragStall::None) ++reports;
  }
  assert(reports == 3);
}

void TestBlockedShortcutAction() {
  assert(IsBlockedShortcutAction("toggle_sound"));
  assert(!IsBlockedShortcutAction("toggle_skirmish"));
  assert(!IsBlockedShortcutAction("toggle_sound_extra"));
  assert(!IsBlockedShortcutAction(""));
  assert(!IsBlockedShortcutAction(nullptr));
}

void TestFindNearestDragSpot() {
  using namespace mfmtw::qol;
  DragSpot out;
  // Nothing beyond x = 50 fits: stop just short of it, on the line to the pointer.
  auto wall = [](const DragSpot& p) { return p.x < 50.0f; };
  assert(FindNearestDragSpot({0, 0}, {100, 0}, true, wall, &out));
  assert(out.x < 50.0f && out.x > 47.0f && out.z == 0.0f);
  // Up against the wall it slides along it instead of sticking.
  assert(FindNearestDragSpot({49.9f, 0}, {100, 40}, true, wall, &out));
  assert(out.x < 50.0f && out.z > 35.0f);
  // The far side of an obstacle is reached when the pointer is past it.
  auto house = [](const DragSpot& p) { return p.x < 40.0f || p.x > 60.0f; };
  assert(FindNearestDragSpot({0, 0}, {59, 0}, true, house, &out) && out.x < 40.0f);
  assert(FindNearestDragSpot({0, 0}, {70, 0}, true, house, &out) && out.x > 60.0f);
  // Turned so it no longer fits where it stands: the closest spot around it.
  assert(FindNearestDragSpot({0, 0}, {0, 0}, false, [](const DragSpot& p) { return p.z > 7.0f; }, &out));
  assert(out.z > 7.0f && out.z < 11.0f);
  // Never away from a spot that already fits, and nothing when nothing fits.
  assert(!FindNearestDragSpot({0, 0}, {0, 0}, true, wall, &out));
  int calls = 0;
  assert(!FindNearestDragSpot({0, 0}, {9, 9}, false,
                              [&](const DragSpot&) { ++calls; return false; }, &out));
  assert(calls <= 50);
}

void TestFindNearestDragAngle() {
  using namespace mfmtw::qol;
  uint16_t out = 0;
  assert(FindNearestDragAngle(100, 900, [](uint16_t) { return true; }, &out) && out == 900);
  assert(FindNearestDragAngle(0, 800, [](uint16_t a) { return a <= 450; }, &out) && out == 400);
  // Across north, the short way round.
  assert(FindNearestDragAngle(65000, 264, [](uint16_t a) { return a > 60000; }, &out));
  assert(out > 65000);
  assert(!FindNearestDragAngle(0, 800, [](uint16_t) { return false; }, &out));
}

void TestBatch1Helpers() {
  using namespace mfmtw::qol;
  // No Camera Tilt keeps a constant pitch ratio across heights.
  const float orig_eye[3] = {0.0f, 30.0f, -40.0f};
  const float look_base[3] = {0.0f, 10.0f, 0.0f};
  float prev_slope = -1.0f;
  for (float h : {3.0f, 12.0f, 40.0f, 95.0f}) {
    float eye_xz[2] = {};
    assert(ComputeBattleRtsNoTiltEyeXz(orig_eye, look_base, h, eye_xz));
    float eye[3] = {eye_xz[0], 10.0f + h, eye_xz[1]};
    float look[3] = {look_base[0], look_base[1], look_base[2]};
    ApplyBattleRtsNoTiltLookY(eye, look);
    const float d = std::hypot(look[0] - eye[0], look[2] - eye[2]);
    const float slope = (eye[1] - look[1]) / d;
    if (prev_slope > 0.0f) {
      assert(std::fabs(slope - prev_slope) < 0.001f);
    }
    prev_slope = slope;
    assert(std::fabs(look[1] - 10.0f) < 0.01f);
  }

  // Modern Total War-style N tactical zoom optical FOV calculation (~2x zoom, clamped [0.35, 0.55]).
  assert(std::fabs(ComputeTacticalZoomTargetFov(0.7853982f) - 0.3926991f) < 0.001f);
  assert(std::fabs(ComputeTacticalZoomTargetFov(0.50f) - 0.35f) < 0.001f);
  assert(std::fabs(ComputeTacticalZoomTargetFov(1.40f) - 0.55f) < 0.001f);
  assert(std::fabs(ComputeTacticalZoomTargetFov(0.0f) - 0.3926991f) < 0.001f);
  assert(std::fabs(ComputeTacticalZoomTargetFov(9.0f) - 0.3926991f) < 0.001f);

  // Mouse-aimed Tactical Zoom target validation & clamp.
  const float base[3] = {100.0f, 10.0f, 100.0f};
  const float near_cur[3] = {140.0f, 12.0f, 130.0f};
  float aim[3] = {};
  assert(ClampTacticalZoomCursorTarget(base, near_cur, aim));
  assert(aim[0] == 140.0f && aim[1] == 12.0f && aim[2] == 130.0f);
  const float far_cur[3] = {1100.0f, 10.0f, 100.0f};  // 1000m away -> clamped to 600m
  assert(ClampTacticalZoomCursorTarget(base, far_cur, aim));
  assert(std::fabs(aim[0] - 700.0f) < 0.01f && std::fabs(aim[2] - 100.0f) < 0.01f);
  const float crazy_cur[3] = {5000.0f, 10.0f, 100.0f};  // >2000m -> rejected
  assert(!ClampTacticalZoomCursorTarget(base, crazy_cur, aim));

  // AI always attacks: only an AI side in an open battle, and only instead of a passive plan.
  for (const uint32_t passive : {kSituationWithdraw, kSituationAmbush, kSituationDefend, kSituationDefendLine}) {
    for (const uint32_t open : {0u, 1u, 2u}) {
      assert(AlwaysAttackSituation(passive, open, true, false) == kSituationAttack);
      assert(AlwaysAttackSituation(passive, open, false, false) == passive);  // Still placing the army.
      assert(AlwaysAttackSituation(passive, open, true, true) == passive);    // The player's side.
    }
    assert(AlwaysAttackSituation(passive, kBattleTypeSiege, true, false) == passive);
    assert(AlwaysAttackSituation(passive, kBattleTypeSally, true, false) == passive);
  }
  for (const uint32_t other : {0u, 3u, 5u, 6u, 7u, 8u, 10u}) {
    assert(AlwaysAttackSituation(other, 2u, true, false) == other);
  }

  // An attack may not stand still: it marches after 30 seconds of lining up, also when split in parts.
  {
    AttackProgress p;
    for (uint32_t t = 1000; t < 1300; ++t) TrackAttack(p, kStepReform, t);
    assert(!p.march);
    TrackAttack(p, kStepReform, 1300);
    assert(p.march && !p.charge);
    TrackAttack(p, kStepMoveToTarget, 1350);
    assert(p.march);  // No going back to lining up.
    TrackAttack(p, kStepFight, 1360);
    assert(!p.march && p.waiting == 0u);
    for (uint32_t t = 1360; t <= 1360 + kAttackMaxShootTicks; t += 10) TrackAttack(p, kStepShootout, t);
    assert(p.march && p.charge);
    TrackAttack(p, kStepReform, 5);  // A new battle starts from nothing.
    assert(!p.march && !p.charge);
    for (uint32_t t = 5; t < 5000; t += 10) TrackAttack(p, kStepMoveToTarget, t);
    assert(!p.march);  // Marching is not standing still.
  }
  for (const uint32_t open : {0u, 1u, 2u}) {
    assert(AlwaysAttackMayPush(open, kPlanAttack, false));
    assert(!AlwaysAttackMayPush(open, kPlanAttack, true));
    assert(!AlwaysAttackMayPush(open, kPlanDefend, false));
  }
  // A campaign script may not hold an enemy army back in the open, but may in sieges and sallies.
  for (const uint32_t passive : {kPlanDefend, kPlanDefendCrossing, kPlanHide, kPlanAmbush, kPlanWithdraw}) {
    assert(AlwaysAttackDropsScriptedPlan(2u, passive, true, false));
    assert(!AlwaysAttackDropsScriptedPlan(2u, passive, false, false));
    assert(!AlwaysAttackDropsScriptedPlan(2u, passive, true, true));
    assert(!AlwaysAttackDropsScriptedPlan(kBattleTypeSiege, passive, true, false));
    assert(!AlwaysAttackDropsScriptedPlan(kBattleTypeSally, passive, true, false));
  }
  assert(!AlwaysAttackDropsScriptedPlan(2u, kPlanAttack, true, false));
  assert(!AlwaysAttackMayPush(kBattleTypeSiege, kPlanAttack, false));
  assert(!AlwaysAttackMayPush(kBattleTypeSally, kPlanAttack, false));

  // Command+U: the army never leaves or hides, and the AI's own choice to attack or hold is kept.
  for (const uint32_t idle : {kPlanWithdraw, kPlanHide, kPlanScout}) {
    for (const uint32_t open : {0u, 1u, 2u}) {
      assert(HandedOverPlan(idle, open, false) == kPlanAttack);
      assert(HandedOverPlan(idle, open, true) == kPlanDefend);
    }
    assert(HandedOverPlan(idle, kBattleTypeSiege, false) == kPlanAttackSettlement);
    assert(HandedOverPlan(idle, kBattleTypeSiege, true) == kPlanDefendSettlement);
    assert(HandedOverPlan(idle, kBattleTypeSally, false) == kPlanSallyOut);
    assert(HandedOverPlan(idle, kBattleTypeSally, true) == kPlanDefend);
  }
  for (const uint32_t own : {0u, 1u, 2u, 3u, 5u, 8u, 9u, 10u}) {
    for (const uint32_t type : {0u, 1u, 2u, 3u, 4u}) {
      assert(HandedOverPlan(own, type, false) == own && HandedOverPlan(own, type, true) == own);
    }
  }

  // Heavy fog weather filter: catches heavy/dense/thick fog only.
  assert(IsHeavyFogWeatherName("heavy fog"));
  assert(IsHeavyFogWeatherName("heavy fog winter"));
  assert(IsHeavyFogWeatherName("DENSE_FOG"));
  assert(IsHeavyFogWeatherName("Thick Fog"));
  assert(!IsHeavyFogWeatherName("light fog"));
  assert(!IsHeavyFogWeatherName("light fog winter"));
  assert(!IsHeavyFogWeatherName("clear"));
  assert(!IsHeavyFogWeatherName("rain"));
  assert(!IsHeavyFogWeatherName("storm"));
  assert(!IsHeavyFogWeatherName("snow"));
  assert(!IsHeavyFogWeatherName("blizzard"));
  assert(!IsHeavyFogWeatherName(nullptr));
  assert(!IsHeavyFogWeatherName(""));
}

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

void TestBattleNearScale() {
  // At the engine's own heights nothing changes, whichever way the camera looks.
  for (float height : {3.0f, 5.0f, 20.0f, 100.0f}) {
    for (float pitch = kFreeLookMinPitch; pitch <= kFreeLookMaxPitch; pitch += 0.1f) {
      const float eye[3] = {10.0f, 200.0f + height, -40.0f};
      float look[3] = {10.0f, eye[1], -30.0f};
      SetViewPitch(eye, look, pitch);
      assert(BattleNearScale(eye, look, 1.309f, 2.05f, 200.0f) == 1.0f);
    }
  }
  // Close to the ground, no visible ground may be nearer than the cut-off (1 m x scale).
  for (float height = 0.1f; height < 3.0f; height += 0.05f) {
    for (float pitch = -1.55f; pitch <= 0.3f; pitch += 0.05f) {
      const float eye[3] = {0.0f, 50.0f + height, 0.0f};
      float look[3] = {0.0f, eye[1], 10.0f};
      SetViewPitch(eye, look, pitch);
      const float scale = BattleNearScale(eye, look, 1.309f, 2.05f, 50.0f);
      assert(scale >= kBattleNearScaleMin && scale <= 1.0f);
      const float bottom = std::sin(-pitch) + std::tan(1.309f * 0.5f) * std::cos(pitch);
      if (bottom > 0.0f) assert(scale < height / bottom);
    }
  }
  // Straight down from 10 cm, on the ground, and nonsense input.
  const float eye[3] = {0.0f, 50.1f, 0.0f};
  const float down[3] = {0.0f, 40.0f, 0.0f};
  assert(BattleNearScale(eye, down, 1.309f, 2.05f, 50.0f) < 0.08f);
  assert(BattleNearScale(eye, down, 1.309f, 2.05f, 60.0f) == kBattleNearScaleMin);
  assert(BattleNearScale(eye, eye, 1.309f, 2.05f, 50.0f) == 1.0f);
  assert(BattleNearScale(eye, down, 1.309f, 2.05f, NAN) == 1.0f);
}

void TestFreeLookInput() {
  InputFilterState st;
  auto button = [&](EventKind kind, uint64_t ms, bool camera = true, bool enabled = true,
                    bool text = false, bool strat = false, bool rotate = false) {
    InputEvent ev{};
    ev.kind = kind;
    ev.button = kMouseButtonMiddle;
    ev.free_look_camera = camera;
    ev.strat_camera_active = strat;
    ev.time_ms = ms;
    return TransformInputEvent(ev, st, false, false, rotate, text, false, false, enabled);
  };
  auto move = [&](int dx, float dy) {
    InputEvent ev{};
    ev.kind = EventKind::MouseMotion;
    ev.motion_xrel = dx;
    ev.motion_frac = dx ? 0.25f : 0.0f;
    ev.motion_dy = dy;
    return TransformInputEvent(ev, st, false, false, false, false, false, false, true);
  };

  // Off, on another camera, or while typing: the game keeps its middle button.
  assert(!button(EventKind::MouseButtonDown, 1000, true, false));
  assert(!button(EventKind::MouseButtonDown, 1000, false));
  assert(!button(EventKind::MouseButtonDown, 1000, true, true, true));
  assert(!st.free_look_held);
  assert(!button(EventKind::MouseButtonUp, 1010));
  assert(!move(5, 5.0f));

  // Hold and move turns; motion after the release does nothing.
  assert(button(EventKind::MouseButtonDown, 2000));
  assert(move(10, -4.5f));
  assert(move(2, 1.0f));
  assert(Near(st.free_look_dx, 12.5f) && Near(st.free_look_dy, -3.5f));
  assert(button(EventKind::MouseButtonUp, 2100));
  assert(!st.free_look_held && !st.free_look_reset);
  assert(!move(50, 50.0f));
  assert(Near(st.free_look_dx, 12.5f));

  // Quick drags one after the other are not a double-click.
  for (uint64_t t : {2200u, 2400u, 2600u}) {
    assert(button(EventKind::MouseButtonDown, t));
    move(6, 0.0f);
    assert(button(EventKind::MouseButtonUp, t + 80));
    assert(!st.free_look_reset);
  }
  // A drag then a tap is not one either; a second tap is.
  assert(button(EventKind::MouseButtonDown, 2750));
  assert(button(EventKind::MouseButtonUp, 2800));
  assert(!st.free_look_reset);
  assert(button(EventKind::MouseButtonDown, 2900));
  assert(button(EventKind::MouseButtonUp, 2950));
  assert(st.free_look_reset);
  st.free_look_reset = false;
  // A third tap starts over, and two slow taps are not a double-click.
  button(EventKind::MouseButtonDown, 3050);
  button(EventKind::MouseButtonUp, 3100);
  assert(!st.free_look_reset);
  button(EventKind::MouseButtonDown, 4000);
  button(EventKind::MouseButtonUp, 4050);
  assert(!st.free_look_reset);
  // A long still press is not a tap.
  button(EventKind::MouseButtonDown, 4100);
  button(EventKind::MouseButtonUp, 4900);
  assert(!st.free_look_reset);

  // On the campaign map it replaces the older middle-button rotation, and only when switched on.
  st = {};
  assert(button(EventKind::MouseButtonDown, 5000, true, true, false, true, true));
  assert(st.free_look_held && !st.strat_mmb_down);
  st = {};
  assert(button(EventKind::MouseButtonDown, 5000, false, false, false, true, true));
  assert(!st.free_look_held && st.strat_mmb_down);

  // Losing focus or the release ends it. A formation drag is never interrupted.
  st = {};
  button(EventKind::MouseButtonDown, 6000);
  InputEvent lost{};
  lost.kind = EventKind::FocusLost;
  TransformInputEvent(lost, st, false, false, false, false);
  assert(!st.free_look_held);
  button(EventKind::MouseButtonDown, 6000);
  EndFreeLook(st);
  assert(!st.free_look_held);
  st.battle_drag_mode = FormationDragMode::Translate;
  assert(button(EventKind::MouseButtonDown, 7000));
  assert(!st.free_look_held && st.battle_drag_mode == FormationDragMode::Translate);
}

void TestFreeLookBattleMath() {
  constexpr float kPi = 3.14159265f;
  assert(Near(WrapAngle(3.0f * kPi / 2.0f), -kPi / 2.0f));
  assert(WrapAngle(NAN) == 0.0f);

  // Turning keeps the eye, the distance and (without dpitch) the tilt.
  const float eye[3] = {100.0f, 20.0f, -50.0f};
  float look[3] = {100.0f, 10.0f, -30.0f};
  const float d = std::hypot(0.0f, 10.0f, 20.0f);
  const float pitch = ViewPitch(eye, look);
  RotateView(eye, look, kPi / 2.0f, 0.0f);
  assert(Near(look[0], 120.0f) && Near(look[1], 10.0f) && Near(look[2], -50.0f));
  RotateView(eye, look, 0.0f, 9.0f);
  assert(Near(ViewPitch(eye, look), kFreeLookMaxPitch));
  RotateView(eye, look, 0.0f, -9.0f);
  assert(Near(ViewPitch(eye, look), kFreeLookMinPitch));
  assert(Near(std::hypot(look[0] - eye[0], look[1] - eye[1], look[2] - eye[2]), d));
  SetViewPitch(eye, look, pitch);
  assert(Near(look[0], 120.0f) && Near(look[1], 10.0f) && Near(look[2], -50.0f));
  float same[3] = {100.0f, 20.0f, -50.0f};
  RotateView(eye, same, 1.0f, 1.0f);  // Looking at itself: left alone, no NaN.
  assert(same[0] == 100.0f && same[1] == 20.0f && same[2] == -50.0f);

  // Focus distance: the engine's own curve, and the fixed slope of No Camera Tilt.
  assert(Near(BattleRtsFocusDistance(1.0f, false), 1.0f));
  assert(Near(BattleRtsFocusDistance(40.0f, false), 54.2f, 0.01f));
  assert(Near(BattleRtsFocusDistance(40.0f, true), 69.28f, 0.01f));

  // Eye = focus - distance * heading stays put through a full turn in many small steps.
  float target[3] = {500.0f, 3.0f, -200.0f};
  const float dist = 69.28f;
  uint16_t yaw = 65000;
  auto eye_x = [&] { return target[0] - dist * std::sin(yaw * 2.0f * kPi / 65536.0f); };
  auto eye_z = [&] { return target[2] - dist * std::cos(yaw * 2.0f * kPi / 65536.0f); };
  const float ex = eye_x();
  const float ez = eye_z();
  for (int i = 0; i < 700; ++i) {
    const auto next = static_cast<uint16_t>(yaw + 97);
    PivotBattleRtsFocus(target, yaw, next, dist);
    yaw = next;
    assert(Near(eye_x(), ex, 0.05f) && Near(eye_z(), ez, 0.05f));
  }
  assert(target[1] == 3.0f);

  // Going home takes the short way round, never overshoots and finishes quickly.
  float yaw_left = 1.9f * kPi;
  float pitch_left = -0.8f;
  int frames = 0;
  while (!EaseFreeLookHome(&yaw_left, &pitch_left, 0.0167f)) {
    assert(yaw_left <= 0.0f && pitch_left <= 0.0f);
    assert(++frames < 60);
  }
}

void TestFreeLookCampaignMath() {
  constexpr float kFov = 0.7853982f;
  constexpr float kAspect = 1.6f;
  // The game's own view at zoom 0.2, 1.08 and 1.8: eye height, eye z, look z from the focus.
  const float views[3][3] = {{4.8f, -16.5f, -7.7f}, {33.3f, -22.7f, 0.2f}, {60.7f, -13.8f, -0.4f}};
  auto corner = [&](float y, float ez, float lz) {
    const float e = std::atan2(y, lz - ez);
    const float t = std::tan(kFov / 2.0f);
    const float down = std::sin(e) - std::cos(e) * t;
    if (down <= 0.0f) return 1e9f;
    const float k = y / down;
    return std::hypot(k * t * kAspect, ez + k * (std::cos(e) + std::sin(e) * t));
  };
  for (const auto& v : views) {
    const float reach = std::hypot(v[0], v[2] - v[1]);
    const float normal = std::atan2(v[0], v[2] - v[1]);
    for (float want : {-3.0f, -0.4f, -0.1f, 0.0f, 0.1f, 3.0f}) {
      float y = v[0];
      float z = v[1];
      float offset = want;
      TiltCampaignView(&y, &z, v[2], kFov, kAspect, 60.0f, true, &offset);
      assert(y > 0.0f && Near(std::hypot(y, v[2] - z), reach, 0.01f));
      assert(corner(y, z, v[2]) <= 60.1f);  // Never past the drawn map.
      assert(std::fabs(offset) <= std::fabs(want) + 1e-4f);
      if (want == 0.0f) assert(Near(y, v[0], 0.01f) && Near(z, v[1], 0.01f));
      if (want == 3.0f) assert(Near(normal + offset, 1.48f, 0.01f));
    }
    // A limit reached by zooming only limits the picture; the wanted tilt is kept.
    float y = v[0];
    float z = v[1];
    float offset = -3.0f;
    TiltCampaignView(&y, &z, v[2], kFov, kAspect, 60.0f, false, &offset);
    assert(offset == -3.0f);
  }
  // A window so wide that the normal view already shows the edge is not tilted lower still.
  assert(Near(CampaignMinElevation(60.7f, -13.8f, -0.4f, kFov, 4.0f, 60.0f),
              std::atan2(60.7f, 13.4f)));
  // Useful range at the ordinary zoom.
  assert(CampaignMinElevation(33.3f, -22.7f, 0.2f, kFov, kAspect, 60.0f) < 0.85f);
}

void TestPlacePanelAtPointer() {
  auto inside = [](const PanelSpot& s, float w, float h) {
    return s.x >= 4.0f && s.y >= 4.0f && s.x + w <= 1276.0f && s.y + h <= 796.0f;
  };
  // Middle of a 1280 x 800 view: right of the pointer and below it.
  PanelSpot s = PlacePanelAtPointer(640, 400, 300, 200, 1280, 800);
  assert(s.x == 658.0f && s.y == 182.0f);
  // Right edge and bottom edge: the other side of the pointer.
  s = PlacePanelAtPointer(1200, 100, 300, 200, 1280, 800);
  assert(s.x == 882.0f && s.y == 118.0f);
  // Anywhere, also just outside the view: fully visible and never under the pointer.
  for (float x = -20.0f; x <= 1300.0f; x += 20.0f) {
    for (float y = -20.0f; y <= 820.0f; y += 20.0f) {
      s = PlacePanelAtPointer(x, y, 420, 330, 1280, 800);
      assert(inside(s, 420, 330));
      const bool over = x >= s.x && x <= s.x + 420.0f && y >= s.y && y <= s.y + 330.0f;
      assert(!over);
    }
  }
  // Taller than the view: the top lines stay readable.
  s = PlacePanelAtPointer(640, 400, 300, 900, 1280, 800);
  assert(s.y + 900.0f == 796.0f);
}

void TestScrollPreserveTracker() {
  ScrollPreserveTracker tracker;
  const int train_frame = 1, build_frame = 2;
  const int sett_a = 10, sett_b = 20;

  // First open of settlement A, Recruit tab: do not preserve (nothing shown yet).
  auto d = tracker.BeginPopulate(&train_frame, &sett_a, 1, /*cards=*/0, /*row=*/0);
  assert(!d.preserve && d.saved_row == 0);
  assert(ScrollPreserveTracker::TargetRowAfterPopulate(d, true, 5, true) == -1);

  // Player scrolls to row 3 and clicks recruit (PopulateUnits fires twice per click):
  // both calls preserve exact row 3 with zero drift.
  for (int pass = 0; pass < 2; ++pass) {
    d = tracker.BeginPopulate(&train_frame, &sett_a, 1, /*cards=*/24, /*row=*/3);
    assert(d.preserve && d.saved_row == 3);
    assert(ScrollPreserveTracker::TargetRowAfterPopulate(d, true, 5, true) == 3);
  }

  // List shrinks (last unit on bottom row depleted): clamps row 4 -> new max 2.
  d = tracker.BeginPopulate(&train_frame, &sett_a, 1, /*cards=*/20, /*row=*/4);
  assert(d.preserve && d.saved_row == 4);
  assert(ScrollPreserveTracker::TargetRowAfterPopulate(d, true, 2, true) == 2);

  // List shrinks to fit on 1 page (slider hidden with stale max=2): do not restore.
  d = tracker.BeginPopulate(&train_frame, &sett_a, 1, /*cards=*/12, /*row=*/2);
  assert(d.preserve && d.saved_row == 2);
  assert(ScrollPreserveTracker::TargetRowAfterPopulate(d, /*slider_visible=*/false, 2, true) == -1);

  // Switch to different settlement B while scrolled to row 3: reset to 0 (and force thumb reset
  // when zeroed_before_orig is true).
  d = tracker.BeginPopulate(&train_frame, &sett_b, 1, /*cards=*/24, /*row=*/3);
  assert(!d.preserve && d.saved_row == 3);
  assert(ScrollPreserveTracker::TargetRowAfterPopulate(d, true, 4, /*zeroed=*/true) == 0);
  assert(ScrollPreserveTracker::TargetRowAfterPopulate(d, true, 4, /*zeroed=*/false) == -1);

  // Switch Recruit (mode 1) -> Retrain (mode 2) on same settlement B: reset.
  d = tracker.BeginPopulate(&train_frame, &sett_b, 2, /*cards=*/24, /*row=*/2);
  assert(!d.preserve);

  // Construction frame tracks independently from Recruitment frame.
  d = tracker.BeginPopulate(&build_frame, &sett_b, 0, /*cards=*/0, /*row=*/0);
  assert(!d.preserve);
  d = tracker.BeginPopulate(&build_frame, &sett_b, 0, /*cards=*/18, /*row=*/2);
  assert(d.preserve && d.saved_row == 2);
  assert(ScrollPreserveTracker::TargetRowAfterPopulate(d, true, 3, false) == 2);

  // Switching Build -> Repair (mode 0 -> 1) resets.
  d = tracker.BeginPopulate(&build_frame, &sett_b, 1, /*cards=*/18, /*row=*/2);
  assert(!d.preserve);

  // Switching panel away clears cards (card_count_before == 0 on return): resets.
  d = tracker.BeginPopulate(&build_frame, &sett_b, 1, /*cards=*/0, /*row=*/2);
  assert(!d.preserve);

  // Closing the settlement scroll invalidates the frame so reopening the same settlement resets.
  d = tracker.BeginPopulate(&build_frame, &sett_b, 1, /*cards=*/10, /*row=*/2);
  assert(d.preserve);
  tracker.Invalidate(&build_frame);
  d = tracker.BeginPopulate(&build_frame, &sett_b, 1, /*cards=*/10, /*row=*/2);
  assert(!d.preserve);
}

int main() {
  TestScrollPreserveTracker();
  TestPlacePanelAtPointer();
  TestBattleNearScale();
  TestFreeLookInput();
  TestFreeLookBattleMath();
  TestFreeLookCampaignMath();
  TestFindNearestDragAngle();
  TestFindNearestDragSpot();
  TestFormationDragSlowRotation();
  TestDragReleaseLost();
  TestDragStallDetector();
  TestWasdSdlIsolation();
  TestWasdDInputSafetyNet();
  TestCmdDrag();
  TestMissedMouseRelease();
  TestClickRescue();
  TestClickRescueRightAndIndependentQueues();
  TestComputeRmbDragThresholdSq();
  TestRmbDownAfterCmdDragReleasePending();
  TestCmdDragOptionRotate();
  TestStratCameraRotateInput();
  TestBattleCameraRotateInput();
  TestBattleSpeed12x();
  TestStratOverlayZBias();
  TestStratCullingRadii();
  TestComputeRotatedFormationFrontLeft();
  TestClampBattleRtsCloseZoomLookAt();
  TestBatch1Helpers();
  TestConsoleParser();
  TestFactionsAndHistory();
  TestGarrison();
  TestDiagnosticLog();
  TestCompatMode();
  TestPhase5AndCombatEnvFlags();
  TestM2exConfigParser();
  TestM2exCapsHelpers();
  TestBlockedShortcutAction();
  std::cout << "qol_features_test: all assertions passed\n";
  return 0;
}

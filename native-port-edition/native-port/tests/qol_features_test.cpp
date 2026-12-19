#include "garrison.h"
#include "qol_features.h"

#include <cassert>
#include <cstring>
#include <iostream>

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

  // Q / E in battle -> Numpad 1 / 3 (the keys that turn the battle camera).
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeQ;
  ev.battle_camera_active = true;
  assert(!TransformInputEvent(ev, st, false, false, false, false));
  assert(ev.scancode == kScancodeKp1);
  ev = {};
  ev.kind = EventKind::KeyDown;
  ev.scancode = kScancodeE;
  ev.battle_camera_active = true;
  assert(!TransformInputEvent(ev, st, false, false, false, false));
  assert(ev.scancode == kScancodeKp3);
  assert(st.battle_qe_mask == 3u);

  // The typed q is swallowed while Q rotates.
  ev = {};
  ev.kind = EventKind::TextInput;
  ev.text_char = 'q';
  assert(TransformInputEvent(ev, st, false, false, false, false));

  // Key-up is remapped even after the battle ends (no stuck arrow).
  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeQ;
  assert(!TransformInputEvent(ev, st, false, false, false, false));
  assert(ev.scancode == kScancodeKp1);
  ev = {};
  ev.kind = EventKind::KeyUp;
  ev.scancode = kScancodeE;
  TransformInputEvent(ev, st, false, false, false, false);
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
  // Ultra Fast-Forward: 1 -> 6 (stock), 6 -> 12, 12 stays 12; never while paused.
  assert(ExtendedBattleSpeedRequest(6.0f, 1.0f, false) == 6.0f);
  assert(ExtendedBattleSpeedRequest(6.0f, 6.0f, false) == 12.0f);
  assert(ExtendedBattleSpeedRequest(6.0f, 12.0f, false) == 12.0f);
  assert(ExtendedBattleSpeedRequest(6.0f, 6.0f, true) == 6.0f);
  // Other requests (play, pause, decelerate, Ctrl+T back to 1x) are untouched.
  assert(ExtendedBattleSpeedRequest(1.0f, 12.0f, false) == 1.0f);
  assert(ExtendedBattleSpeedRequest(0.0f, 12.0f, false) == 0.0f);
  assert(ExtendedBattleSpeedRequest(2.0f, 6.0f, false) == 2.0f);
  // Accelerate: the stock table handles everything below 6x.
  assert(ExtendedBattleSpeedAccel(1.0f, false) < 0.0f);
  assert(ExtendedBattleSpeedAccel(2.0f, false) < 0.0f);
  assert(ExtendedBattleSpeedAccel(6.0f, false) == 12.0f);
  assert(ExtendedBattleSpeedAccel(12.0f, false) < 0.0f);
  const float fine = ExtendedBattleSpeedAccel(6.0f, true);
  assert(fine > 6.05f && fine < 6.15f);
  assert(ExtendedBattleSpeedAccel(11.95f, true) == 12.0f);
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
    assert(p.kind == K::UnlimitedMovement && p.valid && p.target == "on");
    p = ParseExtraConsoleCommand("infinite_mp OFF");
    assert(p.kind == K::UnlimitedMovement && p.valid && p.target == "off");
    assert(!ParseExtraConsoleCommand("unlimited_movement sometimes").valid);
    assert(!ParseExtraConsoleCommand("unlimited_movement on extra").valid);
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
    assert(p.vanilla == "ai_turn_speed 64");
  }
  // Every help line fits the console comfortably.
  size_t total = 0;
  for (const auto& l : ExtraHelpLines()) total += l.size() + 1;
  assert(total < 1500);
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
  unsetenv("MFMTW_COMPAT_MODE");
  InitFromEnv();
  assert(GetConfig().extended_compat == true);

  setenv("MFMTW_COMPAT_MODE", "standard", 1);
  InitFromEnv();
  assert(GetConfig().extended_compat == false);

  setenv("MFMTW_COMPAT_MODE", "extended", 1);
  InitFromEnv();
  assert(GetConfig().extended_compat == true);

  unsetenv("MFMTW_COMPAT_MODE");
}

int main() {
  TestWasdSdlIsolation();
  TestWasdDInputSafetyNet();
  TestCmdDrag();
  TestCmdDragOptionRotate();
  TestStratCameraRotateInput();
  TestBattleCameraRotateInput();
  TestBattleSpeed12x();
  TestConsoleParser();
  TestFactionsAndHistory();
  TestGarrison();
  TestDiagnosticLog();
  TestCompatMode();
  std::cout << "qol_features_test: all assertions passed\n";
  return 0;
}

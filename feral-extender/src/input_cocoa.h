#pragma once

#include "qol_features.h"

namespace mfmtw::feral {

struct RawInputSnapshot {
  bool cmd = false;
  bool ctrl = false;
  bool opt = false;
  bool shift = false;
  bool space = false;
};

// Installs the Cocoa NSWindow/CFeralNSWindow sendEvent: swizzle and app
// resign-active observer. Safe to call once during extender initialization.
void InstallCocoaInputHook();

// M2EX Mode: refuses a repeated shrink-and-restore loop of the game window. See WindowResizeGuard.
void InstallWindowResizeGuard();

// MFMTW_DIAGNOSTIC_LOG: logs window, screen, view and Metal layer size changes.
void InstallCocoaDisplayDiagnostics();

// Live runtime context queries against Feral globals.
bool IsTextInputActive();
// The Escape menu (battle or campaign) is on screen. UpdateEscapeMenuState runs once per drawn frame.
bool IsEscapeMenuOpen();
void UpdateEscapeMenuState(const void* ui_mgr);
// Lets the pointer leave the game and shows the menu bar and Dock at the screen edges, or puts the
// game's own full screen back. Safe to repeat.
void SetPointerFreeForMenu(bool free);
bool IsStratCameraActive();
bool IsBattleCameraActive();
bool IsRtsBattleCameraActive();
bool IsTotalWarBattleCameraActive();
bool IsBattleFpsKeysetActive();

// Implemented in hooks_input_battle.cpp to gate formation drag start cleanly.
bool IsBattleMenuReadyForDrag();

// Click & key rescue (hooks_input_battle.cpp): queue mouse/keyboard edges Cocoa passed to the
// game, and drop the queues when the game window loses focus.
void NoteCocoaClickEdge(const mfmtw::qol::ClickEdge& edge);
void NoteCocoaKeyEdge(uint16_t vk, uint8_t sc, bool ext, bool down);
// Pointer position with no button held, or nullptr when the pointer is not over the game.
void NoteCocoaHover(const mfmtw::qol::ClickEdge* edge);

// Pointer position while a formation drag holds the left button. The game never saw that button
// go down, so it is moved there explicitly once per frame.
void NoteCocoaFormationDragPointer(const mfmtw::qol::ClickEdge& edge);
// Battle pause key (P). False when its own rescue is off and NoteCocoaKeyEdge must cover it.
bool NoteCocoaPauseKey();
// Escape: presses the game has not seen yet must not land after the player cancelled.
void CancelPendingMousePresses();
void ResetClickRescue();
float GetGameWindowBackingScale();

RawInputSnapshot GetRawInputSnapshot();
bool IsSpaceHeld();
bool IsWalkModifierHeld();

// Mirrors spacebar state from polled VK_SPACE as a fallback alongside Cocoa.
void UpdatePolledSpaceState(bool down);

// Atomically consumes accumulated battle formation drag / rotate deltas.
void ConsumeBattleDragState(mfmtw::qol::FormationDragMode* out_mode,
                            bool* out_release,
                            bool* out_cancel,
                            bool* out_shift,
                            float* out_rot_dx);

// Synchronously clears battle drag mode inside UI::BATTLE_MENU handlers
// (e.g. after a release order, cancel, or leaving battle).
void ClearCocoaBattleDragState();

// Atomically reads current strat camera rotate keys & consumes MMB delta/reset.
void ConsumeStratCameraInput(bool* out_q_down,
                             bool* out_e_down,
                             float* out_mmb_dx,
                             bool* out_reset_yaw);

// Free look: mouse motion since the last call while the middle button is held, and a double-click
// asking for the normal view.
struct FreeLookInput {
  bool held = false;
  bool reset = false;
  float dx = 0.0f;
  float dy = 0.0f;
};
FreeLookInput ConsumeFreeLookInput();
bool IsFreeLookHeld();
// Width / height of the game window's picture area.
float GetGameViewAspect();

// Battle camera optical zoom (N key), battle HUD hide (K key), and AI control toggle (Cmd+U).
bool ConsumeTacticalZoomToggle();
bool ConsumeTacticalZoomCancel();
void SetTacticalZoomActive(bool active);
bool IsBattleHudHidden();
void SetBattleHudHidden(bool hidden);
bool ConsumeBattleAiControlToggle();
// Option+M: mute or unmute the game.
bool ConsumeMuteToggle();

}  // namespace mfmtw::feral

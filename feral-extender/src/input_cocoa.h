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

// Live runtime context queries against Feral globals.
bool IsTextInputActive();
bool IsStratCameraActive();
bool IsBattleCameraActive();
bool IsBattleFpsKeysetActive();

// Implemented in hooks_input_battle.cpp to gate formation drag start cleanly.
bool IsBattleMenuReadyForDrag();

// Click & key rescue (hooks_input_battle.cpp): queue mouse/keyboard edges Cocoa passed to the
// game, and drop the queues when the game window loses focus.
void NoteCocoaClickEdge(const mfmtw::qol::ClickEdge& edge);
void NoteCocoaKeyEdge(uint16_t vk, uint8_t sc, bool ext, bool down);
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

}  // namespace mfmtw::feral

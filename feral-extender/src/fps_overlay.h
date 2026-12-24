#pragma once

#include <string>

namespace mfmtw::feral {

// Called once per frame from HookedDozeGetKeyboardState. When MFMTW_FPS_OVERLAY=1
// is enabled, attaches a click-through Retina HUD pill to the game's NSWindow
// and updates rolling FPS / frame duration every ~250 ms.
void TickFpsOverlay();

// Called once per frame from the same place. When MFMTW_FPS_LIMIT=N (N > 0) the game thread
// sleeps so frames are at least 1/N s apart (launcher "Frame rate limit": 30/60/120/off).
void TickFrameLimiter();

// Shows `text` in the tdebug panel beside the game's mouse pointer; empty text removes it.
void PublishTdebugPanel(const std::string& text);
// Moves the panel with the pointer, given as fractions of the picture from its top left.
void MoveTdebugPanel(float pointer_x, float pointer_y);

}  // namespace mfmtw::feral

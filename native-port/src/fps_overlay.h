#pragma once

namespace mfmtw::fps {

// Called from PresentFrame() on the render/main thread with rolling FPS and
// average frame duration (ms). Attaches a click-through Retina HUD overlay to
// the game's NSWindow when MFMTW_FPS_OVERLAY=1 is enabled.
void OnFramePresented(double fps, double frame_ms);

// Sets the macOS Dock icon for the running game process from MFMTW_APP_ICON
// once AppKit/NSApp is initialized. Safe to call on every frame.
void EnsureAppIcon();

}  // namespace mfmtw::fps

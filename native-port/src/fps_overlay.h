#pragma once

namespace mfmtw::fps {

// Called from PresentFrame() on the render/main thread with rolling FPS and
// average frame duration (ms). Attaches a click-through Retina HUD overlay to
// the game's NSWindow when MFMTW_FPS_OVERLAY=1 is enabled.
void OnFramePresented(double fps, double frame_ms);

}  // namespace mfmtw::fps

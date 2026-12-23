#pragma once

// Feral's own game window (CFeralNSWindow): focus and frame state repairs, the resize-loop guard and
// display diagnostics. Main thread only, except the installers.

#import <AppKit/AppKit.h>

namespace mfmtw::feral {

bool IsGameWindow(NSWindow* window);

// Key window of the active app, accepting mouse events, with no sheet or other modal window on it.
bool GameWindowTakesMouse(NSWindow* window);

// CFeralNSWindow.mFrameState; kFrameStateIdle for any other window.
int FeralFrameState(NSWindow* window);

// Ends a live drag or resize that Feral still believes in after the mouse button is up, once it has
// lasted StuckFrameStateGuard::kStuckSeconds.
void ReleaseStuckFrameState(NSWindow* window);
// Runs ReleaseStuckFrameState five times a second, so recovery does not depend on an input event.
void StartFrameStateWatch();

// Feral caches whether its window is active and ignores the mouse while the cache says no. Sets the
// cache right when the window really is the key window of the active app.
void RestoreCachedWindowFocus(NSWindow* window);

}  // namespace mfmtw::feral

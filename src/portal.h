#pragma once

// Setup mode: hotspot + captive web page. Never returns: restarts into normal
// mode after "Save & finish" (or "Exit without saving").
[[noreturn]] void runSetupMode();
// How the setup page's "Try it on the screen" draws the main screen (set by main)
void portalSetPreview(void (*draw)());

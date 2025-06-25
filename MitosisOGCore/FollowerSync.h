#pragma once
#include <windows.h>

/// Finds main by title, then for each follower window
///
enum class SyncTarget {
    MAIN,          ///< Follow the main window's position
    MIDDLE,        ///< Fixed point at (90,130)
    TOP_RIGHT,     ///< Fixed point at (60,200)
    TOP_LEFT,      ///< Fixed point at (15,60)
    BOTTOM_LEFT,   ///< Fixed point at (155,60)
    BOTTOM_RIGHT   ///< Fixed point at (155,200)
};

/// Moves follower windows toward the requested target.
void SyncFollowers(HWND hwndEdit, HWND hwnd, SyncTarget target = SyncTarget::MAIN);
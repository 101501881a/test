#pragma once
#include <windows.h>

/// Returns the client‐coords of the first white pixel found
/// inside [15,60]→[150,200], or { -1,-1 } if none.
POINT FindWhiteDotInMinimap(HWND hwnd);
/// Checks pixel (59,1024) == FDCC32?
bool ShouldSpawn(HWND hwnd);

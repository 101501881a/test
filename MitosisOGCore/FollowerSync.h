#pragma once
#include <windows.h>

/// Finds main by title, then for each follower window
/// clicks to move toward main’s dot with a 25px clamp.
void SyncFollowersWithMain(HWND hwndEdit, HWND hwnd);

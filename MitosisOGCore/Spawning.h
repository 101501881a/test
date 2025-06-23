#pragma once
#include <windows.h>

/// Spawns (patch → write → click → restore) for every window except mainWindow.
/// Press ` (backtick) while a window is active to toggle spawning on/off for that window.
void DoSpawn(HWND mainWindow);
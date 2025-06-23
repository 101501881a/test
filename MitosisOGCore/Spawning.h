#pragma once
#include <windows.h>

/// Spawns (patch→write→click→restore) for every window except mainWindow
void DoSpawn(HWND mainWindow);

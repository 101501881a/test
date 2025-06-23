#pragma once
#include <windows.h>
#include <vector>
#include <string>

// process & window helpers
std::vector<DWORD>   GetAllPids();
std::vector<HWND>    GetWindowsForPid(DWORD pid);
uintptr_t            GetModuleBaseAddress(DWORD pid, const std::wstring& moduleName);
void                 SendClick(HWND hwnd, int x, int y);
#pragma once

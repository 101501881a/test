#pragma once
#include <windows.h>
#include <vector>
#include <string>

// Patch bytes in another process memory
bool PatchBytes(DWORD pid, uintptr_t base, uintptr_t offset, const std::vector<BYTE>& bytes);

// Restore original bytes in another process memory
bool RestoreBytes(DWORD pid, uintptr_t base, uintptr_t offset, const std::vector<BYTE>& bytes);
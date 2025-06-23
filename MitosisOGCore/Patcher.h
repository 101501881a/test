#pragma once
#include <Windows.h>
#include <vector>
#include <cstdint>

bool PatchBytes(DWORD pid,
    uintptr_t moduleBase,
    uintptr_t offset,
    const std::vector<BYTE>& bytes);

bool RestoreBytes(DWORD pid,
    uintptr_t moduleBase,
    uintptr_t offset,
    const std::vector<BYTE>& original);

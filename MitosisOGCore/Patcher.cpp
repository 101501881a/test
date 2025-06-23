#include "Patcher.h"
#include <Windows.h>

bool PatchBytes(DWORD pid, uintptr_t base, uintptr_t offset, const std::vector<BYTE>& bytes) {
    if (pid == 0 || base == 0 || bytes.empty()) return false;

    HANDLE hProcess = OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!hProcess) return false;

    DWORD oldProtect;
    bool result = false;

    // Calculate the absolute address
    uintptr_t address = base + offset;

    // Change memory protection
    if (VirtualProtectEx(hProcess, (LPVOID)address, bytes.size(), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        SIZE_T written;
        // Write the bytes
        if (WriteProcessMemory(hProcess, (LPVOID)address, bytes.data(), bytes.size(), &written)) {
            result = (written == bytes.size());
        }

        // Restore protection
        VirtualProtectEx(hProcess, (LPVOID)address, bytes.size(), oldProtect, &oldProtect);
    }

    CloseHandle(hProcess);
    return result;
}

bool RestoreBytes(DWORD pid, uintptr_t base, uintptr_t offset, const std::vector<BYTE>& bytes) {
    return PatchBytes(pid, base, offset, bytes);
}
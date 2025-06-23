#include "Patcher.h"

static bool WriteBytes(HANDLE hProc, uintptr_t addr, const std::vector<BYTE>& data) {
    DWORD old;
    if (!VirtualProtectEx(hProc, (LPVOID)addr, data.size(),
        PAGE_EXECUTE_READWRITE, &old))
        return false;
    SIZE_T written;
    bool ok = WriteProcessMemory(hProc, (LPVOID)addr,
        data.data(), data.size(), &written)
        && written == data.size();
    VirtualProtectEx(hProc, (LPVOID)addr, data.size(), old, &old);
    return ok;
}

bool PatchBytes(DWORD pid,
    uintptr_t moduleBase,
    uintptr_t offset,
    const std::vector<BYTE>& bytes)
{
    HANDLE h = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!h) return false;
    bool ok = WriteBytes(h, moduleBase + offset, bytes);
    CloseHandle(h);
    return ok;
}

bool RestoreBytes(DWORD pid,
    uintptr_t moduleBase,
    uintptr_t offset,
    const std::vector<BYTE>& original)
{
    return PatchBytes(pid, moduleBase, offset, original);
}

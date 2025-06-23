#include "CommonHelpers.h"
#include <TlHelp32.h>

std::vector<DWORD> GetAllPids() {
    std::vector<DWORD> pids;
    PROCESSENTRY32W pe{ sizeof(pe) };
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        if (Process32FirstW(snap, &pe)) {
            do {
                if (std::wstring(pe.szExeFile) == L"MitosisOG.exe")
                    pids.push_back(pe.th32ProcessID);
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    return pids;
}

std::vector<HWND> GetWindowsForPid(DWORD pid) {
    std::vector<HWND> wins;
    struct Data { DWORD pid; std::vector<HWND>* out; };
    Data d{ pid, &wins };
    EnumWindows([](HWND hwnd, LPARAM lp)->BOOL {
        auto* pd = reinterpret_cast<Data*>(lp);
        DWORD wpid;
        GetWindowThreadProcessId(hwnd, &wpid);
        if (wpid == pd->pid) pd->out->push_back(hwnd);
        return TRUE;
        }, LPARAM(&d));
    return wins;
}

uintptr_t GetModuleBaseAddress(DWORD pid, const std::wstring& moduleName) {
    MODULEENTRY32W me{ sizeof(me) };
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    uintptr_t base = 0;
    if (Module32FirstW(snap, &me)) {
        do {
            if (me.szModule == moduleName) {
                base = reinterpret_cast<uintptr_t>(me.modBaseAddr);
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return base;
}

void SendClick(HWND hwnd, int x, int y) {
    LPARAM lParam = (y << 16) | (x & 0xFFFF);
    PostMessage(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lParam);
    PostMessage(hwnd, WM_LBUTTONUP, 0, lParam);
}

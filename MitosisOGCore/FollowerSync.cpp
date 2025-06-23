#include "FollowerSync.h"
#include "CommonHelpers.h"
#include "MinimapScanner.h"
#include "Patcher.h"
#include <cmath>
#include <thread>

static constexpr uintptr_t OFFX = 0x1866F10, OFFY = OFFX + 4;
static constexpr uintptr_t IOFFX = 0x110EDB, IOFFY = 0x110EE1;
static constexpr size_t SIZE_X = 6, SIZE_Y = 7;
static const std::vector<BYTE> ORIGX = { 0x89,0x1D,0x2F,0x60,0x75,0x01 };
static const std::vector<BYTE> ORIGY = { 0x44,0x89,0x3D,0x2C,0x60,0x75,0x01 };

void SyncFollowersWithMain(HWND hwndEdit, HWND hwnd) {
    wchar_t mainTitle[256] = { 0 };
    GetWindowTextW(hwndEdit, mainTitle, 255);

    HWND mainW = nullptr; POINT mainDot = { -1,-1 };
    for (auto pid : GetAllPids()) {
        for (auto w : GetWindowsForPid(pid)) {
            wchar_t t[256] = { 0 };
            GetWindowTextW(w, t, 256);
            if (wcsstr(t, mainTitle)) {
                mainW = w; mainDot = FindWhiteDotInMinimap(w);
                break;
            }
        }
        if (mainW) break;
    }
    if (!mainW || mainDot.x < 0) return;

    for (auto pid : GetAllPids()) {
        for (auto w : GetWindowsForPid(pid)) {
            if (w == mainW) continue;
            POINT fdot = FindWhiteDotInMinimap(w);
            if (fdot.x < 0) continue;
            int dx = mainDot.x - fdot.x, dy = mainDot.y - fdot.y;
            double d = std::sqrt(dx * dx + dy * dy);
            if (d < 1) continue;
            double m = 25.0, f = (d > m ? m / d : 1.0);
            int cx = int(960 + dx * f), cy = int(540 + dy * f);

            auto base = GetModuleBaseAddress(pid, L"MitosisOG.exe");
            PatchBytes(pid, base, IOFFX, std::vector<BYTE>(SIZE_X, 0x90));
            PatchBytes(pid, base, IOFFY, std::vector<BYTE>(SIZE_Y, 0x90));
            HANDLE h = OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_OPERATION, 0, pid);
            WriteProcessMemory(h, (LPVOID)(base + OFFX), &cx, sizeof(cx), nullptr);
            WriteProcessMemory(h, (LPVOID)(base + OFFY), &cy, sizeof(cy), nullptr);
            CloseHandle(h);
            SendClick(w, cx, cy);
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
            RestoreBytes(pid, base, IOFFX, ORIGX);
            RestoreBytes(pid, base, IOFFY, ORIGY);
        }
    }
}

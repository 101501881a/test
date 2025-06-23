#include "FollowerSync.h"
#include "CommonHelpers.h"
#include "MinimapScanner.h"
#include "Patcher.h"

#include <windows.h>
#include <cmath>
#include <thread>
#include <unordered_set>

static constexpr uintptr_t OFFX = 0x1866F10;
static constexpr uintptr_t OFFY = OFFX + 4;
static constexpr uintptr_t IOFFX = 0x110EDB;
static constexpr uintptr_t IOFFY = 0x110EE1;
static constexpr size_t      SIZE_X = 6;
static constexpr size_t      SIZE_Y = 7;
static const std::vector<BYTE> ORIGX = { 0x89, 0x1D, 0x2F, 0x60, 0x75, 0x01 };
static const std::vector<BYTE> ORIGY = { 0x44, 0x89, 0x3D, 0x2C, 0x60, 0x75, 0x01 };

// Keeps track of windows to ignore
static std::unordered_set<HWND> g_ignoredWindows;
// Previous state of the backtick key
static bool                     g_prevToggleKeyDown = false;

void SyncFollowersWithMain(HWND hwndEdit, HWND /*hwnd*/) {
    // 1) Toggle ignore on backtick press
    bool isToggleDown = (GetAsyncKeyState(VK_OEM_3) & 0x8000) != 0;
    if (isToggleDown && !g_prevToggleKeyDown) {
        HWND fg = GetForegroundWindow();
        if (fg && fg != hwndEdit) {
            if (!g_ignoredWindows.erase(fg))
                g_ignoredWindows.insert(fg);
        }
    }
    g_prevToggleKeyDown = isToggleDown;

    // 2) Find main window and its minimap dot
    wchar_t mainTitle[256] = {};
    GetWindowTextW(hwndEdit, mainTitle, _countof(mainTitle) - 1);

    HWND mainW = nullptr;
    POINT mainDot = { -1, -1 };
    for (auto pid : GetAllPids()) {
        for (auto w : GetWindowsForPid(pid)) {
            wchar_t t[256] = {};
            GetWindowTextW(w, t, _countof(t) - 1);
            if (wcsstr(t, mainTitle)) {
                mainW = w;
                mainDot = FindWhiteDotInMinimap(w);
                break;
            }
        }
        if (mainW) break;
    }
    if (!mainW || mainDot.x < 0) return;

    // 3) Sync followers, skipping ignored windows
    for (auto pid : GetAllPids()) {
        for (auto w : GetWindowsForPid(pid)) {
            if (w == mainW || g_ignoredWindows.count(w))
                continue;

            POINT fdot = FindWhiteDotInMinimap(w);
            if (fdot.x < 0) continue;

            int dx = mainDot.x - fdot.x;
            int dy = mainDot.y - fdot.y;
            double dist = std::sqrt(double(dx * dx + dy * dy));
            if (dist < 1.0) continue;

            // Always 500px from center
            constexpr double MAX_DIST = 500.0;
            double factor = (dist > MAX_DIST ? MAX_DIST / dist : 1.0);

            // Center of 1920×1080 screen
            int cx = int(960 + dx * factor);
            int cy = int(540 + dy * factor);

            // Patch in-game click offsets
            auto base = GetModuleBaseAddress(pid, L"MitosisOG.exe");
            PatchBytes(pid, base, IOFFX, std::vector<BYTE>(SIZE_X, 0x90));
            PatchBytes(pid, base, IOFFY, std::vector<BYTE>(SIZE_Y, 0x90));

            HANDLE h = OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, pid);
            WriteProcessMemory(h, (LPVOID)(base + OFFX), &cx, sizeof(cx), nullptr);
            WriteProcessMemory(h, (LPVOID)(base + OFFY), &cy, sizeof(cy), nullptr);
            CloseHandle(h);

            SendClick(w, cx, cy);
            std::this_thread::sleep_for(std::chrono::milliseconds(80));

            // Restore original bytes
            RestoreBytes(pid, base, IOFFX, ORIGX);
            RestoreBytes(pid, base, IOFFY, ORIGY);
        }
    }
}
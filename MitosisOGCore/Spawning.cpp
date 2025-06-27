#include "Spawning.h"
#include "CommonHelpers.h"
#include "MinimapScanner.h"
#include "Patcher.h"

#include <windows.h>
#include <thread>
#include <unordered_set>
#include <mutex>
#include <atomic>

static constexpr int        SX = 960;
static constexpr int        SY = 540;
static constexpr uintptr_t  OFFX = 0x1866F10;
static constexpr uintptr_t  OFFY = OFFX + 4;
static constexpr uintptr_t  IOFFX = 0x110EDB;
static constexpr uintptr_t  IOFFY = 0x110EE1;
static constexpr size_t     SIZE_X = 6;
static constexpr size_t     SIZE_Y = 7;
static const std::vector<BYTE> ORIGX = { 0x89, 0x1D, 0x2F, 0x60, 0x75, 0x01 };
static const std::vector<BYTE> ORIGY = { 0x44, 0x89, 0x3D, 0x2C, 0x60, 0x75, 0x01 };

/// Tracks windows that should be ignored by DoSpawn.
static std::unordered_set<HWND> g_ignoredWindows;
/// Synchronizes access to g_ignoredWindows and g_prevToggleKeyDown.
static std::mutex               g_spawnMutex;
/// Tracks the previous state of the backtick key so we only toggle on the edge.
static std::atomic<bool>        g_prevToggleKeyDown{ false };

void DoSpawn(HWND mainWindow) {
    // 1) On backtick press, toggle the active window in/out of the ignore set
    bool isToggleDown = (GetAsyncKeyState(VK_OEM_3) & 0x8000) != 0;
    bool wasDown = g_prevToggleKeyDown.exchange(isToggleDown);
    if (isToggleDown && !wasDown) {
        HWND fg = GetForegroundWindow();
        if (fg && fg != mainWindow) {
            std::lock_guard<std::mutex> lock(g_spawnMutex);
            // if already ignored, remove; otherwise add
            if (!g_ignoredWindows.erase(fg))
                g_ignoredWindows.insert(fg);
        }
    }

    // 2) Iterate all windows and perform spawn if not main, not ignored, and ShouldSpawn
    for (auto pid : GetAllPids()) {
        for (auto w : GetWindowsForPid(pid)) {
            if (w == mainWindow)
                continue;
            {
                std::lock_guard<std::mutex> lock(g_spawnMutex);
                if (g_ignoredWindows.count(w))
                    continue;
            }
            if (!ShouldSpawn(w))
                continue;

            // Patch game offsets to center click at (SX, SY)
            auto base = GetModuleBaseAddress(pid, L"MitosisOG.exe");
            PatchBytes(pid, base, IOFFX, std::vector<BYTE>(SIZE_X, 0x90));
            PatchBytes(pid, base, IOFFY, std::vector<BYTE>(SIZE_Y, 0x90));

            HANDLE h = OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, pid);
            SIZE_T written;
            WriteProcessMemory(h, (LPVOID)(base + OFFX), &SX, sizeof(SX), &written);
            WriteProcessMemory(h, (LPVOID)(base + OFFY), &SY, sizeof(SY), &written);
            CloseHandle(h);

            SendClick(w, SX, SY);

            std::this_thread::sleep_for(std::chrono::milliseconds(2));

            


            // Restore original instructions
            RestoreBytes(pid, base, IOFFX, ORIGX);
            RestoreBytes(pid, base, IOFFY, ORIGY);
        }
    }
}
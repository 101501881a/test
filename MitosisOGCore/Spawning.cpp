#include "Spawning.h"
#include "CommonHelpers.h"
#include "MinimapScanner.h"
#include "Patcher.h"
#include <thread>

static constexpr int    SX = 960, SY = 540;
static constexpr uintptr_t OFFX = 0x1866F10, OFFY = OFFX + 4;
static constexpr uintptr_t IOFFX = 0x110EDB, IOFFY = 0x110EE1;
static constexpr size_t SIZE_X = 6, SIZE_Y = 7;
static const std::vector<BYTE> ORIGX = { 0x89,0x1D,0x2F,0x60,0x75,0x01 };
static const std::vector<BYTE> ORIGY = { 0x44,0x89,0x3D,0x2C,0x60,0x75,0x01 };

void DoSpawn(HWND mainWindow) {
    for (auto pid : GetAllPids()) {
        for (auto w : GetWindowsForPid(pid)) {
            if (w == mainWindow) continue;
            if (!ShouldSpawn(w)) continue;
            auto base = GetModuleBaseAddress(pid, L"MitosisOG.exe");
            PatchBytes(pid, base, IOFFX, std::vector<BYTE>(SIZE_X, 0x90));
            PatchBytes(pid, base, IOFFY, std::vector<BYTE>(SIZE_Y, 0x90));
            HANDLE h = OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_OPERATION, 0, pid);
            SIZE_T dummy;
            WriteProcessMemory(h, (LPVOID)(base + OFFX), &SX, sizeof(SX), &dummy);
            WriteProcessMemory(h, (LPVOID)(base + OFFY), &SY, sizeof(SY), &dummy);
            CloseHandle(h);
            SendClick(w, SX, SY);
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            RestoreBytes(pid, base, IOFFX, ORIGX);
            RestoreBytes(pid, base, IOFFY, ORIGY);
        }
    }
}

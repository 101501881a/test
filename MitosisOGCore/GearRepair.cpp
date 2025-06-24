#include "GearRepair.h"
#include "CommonHelpers.h"
#include "Patcher.h"
#include <thread>
#include <atomic>
#include <chrono>
#include <string>

// Global variables for the detection thread
static std::thread detectionThread;
static std::atomic<bool> detectionRunning{ false };
static std::atomic<bool> stopDetectionRequested{ false };

// Memory patching offsets - same as used in Spawning.cpp
static constexpr uintptr_t OFFX = 0x1866F10;  // Memory offset for X coordinate
static constexpr uintptr_t OFFY = OFFX + 4;   // Memory offset for Y coordinate
static constexpr uintptr_t IOFFX = 0x110EDB;  // Instruction offset for X coordinate
static constexpr uintptr_t IOFFY = 0x110EE1;  // Instruction offset for Y coordinate
static constexpr size_t SIZE_X = 6;           // Size of X coordinate instruction
static constexpr size_t SIZE_Y = 7;           // Size of Y coordinate instruction
static const std::vector<BYTE> ORIGX = { 0x89, 0x1D, 0x2F, 0x60, 0x75, 0x01 };  // Original X instruction bytes
static const std::vector<BYTE> ORIGY = { 0x44, 0x89, 0x3D, 0x2C, 0x60, 0x75, 0x01 };  // Original Y instruction bytes

// For pixel color detection
COLORREF GetDebugPixelColor(HWND hwnd, int x, int y) {
    HDC hdc = GetDC(hwnd);
    if (!hdc) return RGB(0, 0, 0);

    COLORREF color = GetPixel(hdc, x, y);
    ReleaseDC(hwnd, hdc);
    return color;
}

// For checking if the color indicates broken gear (dark gray color)
static bool IsBrokenGear(COLORREF color) {
    BYTE r = GetRValue(color);
    BYTE g = GetGValue(color);
    BYTE b = GetBValue(color);

    // Check if it's a dark gray color (all channels have similar values)
    // Allow range between 10,10,10 and 37,37,37
    const int MAX_TOLERANCE = 10; // Max difference between RGB channels

    bool isSimilarChannels = (abs(r - g) <= MAX_TOLERANCE &&
        abs(r - b) <= MAX_TOLERANCE &&
        abs(g - b) <= MAX_TOLERANCE);

    // Check if it's in the gray range (between 10 and 37)
    bool isInGrayRange = (r >= 10 && r <= 37);

    return isSimilarChannels && isInGrayRange;
}

GearRepairCoords GetDefaultGearRepairCoords() {
    GearRepairCoords coords;

    coords.screenWidth = 1080;
    coords.screenHeight = 1920;

    // Exact coordinates provided by user for equipment detection
    coords.equipment1X = 875;
    coords.equipment1Y = 1023;
    coords.equipment2X = 929;
    coords.equipment2Y = 1021;
    coords.equipment3X = 993;
    coords.equipment3Y = 1025;

    // Repair sequence coordinates provided by user
    coords.repairButtonX = 1721;
    coords.repairButtonY = 46;
    coords.closeNotifX = 814;
    coords.closeNotifY = 204;
    coords.backButtonX = 137;
    coords.backButtonY = 34;
    
    return coords;
}

bool DetectBrokenGear(HWND hwnd, const GearRepairCoords& coords, bool& equip1Broken, bool& equip2Broken, bool& equip3Broken) {
    if (!hwnd || !IsWindow(hwnd)) {
        equip1Broken = equip2Broken = equip3Broken = false;
        return false;
    }

    // Get pixel colors at the equipment locations
    COLORREF equip1Color = GetDebugPixelColor(hwnd, coords.equipment1X, coords.equipment1Y);
    COLORREF equip2Color = GetDebugPixelColor(hwnd, coords.equipment2X, coords.equipment2Y);
    COLORREF equip3Color = GetDebugPixelColor(hwnd, coords.equipment3X, coords.equipment3Y);

    // Check if colors indicate broken gear (dark gray)
    equip1Broken = IsBrokenGear(equip1Color);
    equip2Broken = IsBrokenGear(equip2Color);
    equip3Broken = IsBrokenGear(equip3Color);

    return equip1Broken || equip2Broken || equip3Broken;
}

// Patched click function similar to how Spawning.cpp does it
void PatchedClick(HWND hwnd, int x, int y) {
    if (!hwnd || !IsWindow(hwnd)) return;

    DWORD pid;
    GetWindowThreadProcessId(hwnd, &pid);

    // Get the module base address for MitosisOG.exe
    auto base = GetModuleBaseAddress(pid, L"MitosisOG.exe");
    if (!base) return;

    // NOP out instructions using the same method as Spawning.cpp
    PatchBytes(pid, base, IOFFX, std::vector<BYTE>(SIZE_X, 0x90)); // NOP out X coordinate instructions
    PatchBytes(pid, base, IOFFY, std::vector<BYTE>(SIZE_Y, 0x90)); // NOP out Y coordinate instructions

    // Write the target coordinates to memory
    HANDLE h = OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, pid);
    if (h) {
        SIZE_T written;
        WriteProcessMemory(h, (LPVOID)(base + OFFX), &x, sizeof(x), &written);
        WriteProcessMemory(h, (LPVOID)(base + OFFY), &y, sizeof(y), &written);
        CloseHandle(h);
    }

    // Send the click event
    SendClick(hwnd, x, y);
    std::this_thread::sleep_for(std::chrono::milliseconds(120));

    // Restore the original instructions
    RestoreBytes(pid, base, IOFFX, ORIGX);
    RestoreBytes(pid, base, IOFFY, ORIGY);
}

void RepairEquipment(HWND hwnd, const GearRepairCoords& coords, int equipX, int equipY) {
    if (!hwnd || !IsWindow(hwnd)) return;

    // Click on equipment to bring up repair dialog
    PatchedClick(hwnd, equipX, equipY);
    Sleep(500);

    // Click repair button
    PatchedClick(hwnd, coords.repairButtonX, coords.repairButtonY);
    Sleep(2000);

    // Click close notification 
    PatchedClick(hwnd, coords.closeNotifX, coords.closeNotifY);
    PatchedClick(hwnd, coords.closeNotifX, coords.closeNotifY);
    Sleep(1000);

    // Click back button
    PatchedClick(hwnd, coords.backButtonX, coords.backButtonY);
}

void UpdateStatusLabel(HWND mainWindow, bool equip1Broken, bool equip2Broken, bool equip3Broken, COLORREF equip1Color, COLORREF equip2Color, COLORREF equip3Color) {
    if (!mainWindow || !IsWindow(mainWindow))
        return;

    // Get coordinates
    GearRepairCoords coords = GetDefaultGearRepairCoords();

    // Format status message with color values for debugging
    wchar_t statusMsg[256];
    swprintf_s(statusMsg,
        L"Equipment Status:\nEquip1[%d,%d]: %s (RGB:%d,%d,%d)\nEquip2[%d,%d]: %s (RGB:%d,%d,%d)\nEquip3[%d,%d]: %s (RGB:%d,%d,%d)",
        coords.equipment1X, coords.equipment1Y,
        equip1Broken ? L"BROKEN" : L"OK",
        GetRValue(equip1Color), GetGValue(equip1Color), GetBValue(equip1Color),
        coords.equipment2X, coords.equipment2Y,
        equip2Broken ? L"BROKEN" : L"OK",
        GetRValue(equip2Color), GetGValue(equip2Color), GetBValue(equip2Color),
        coords.equipment3X, coords.equipment3Y,
        equip3Broken ? L"BROKEN" : L"OK",
        GetRValue(equip3Color), GetGValue(equip3Color), GetBValue(equip3Color)
    );

    // Find status label and update it
    HWND hStatusLabel = GetDlgItem(mainWindow, 1007);
    if (hStatusLabel) {
        SetWindowTextW(hStatusLabel, statusMsg);
    }
}

void GearDetectionThread(HWND hwnd, HWND mainWindow) {
    GearRepairCoords coords = GetDefaultGearRepairCoords();

    // Track which items have been repaired to avoid continuous repairs
    bool equip1JustRepaired = false;
    bool equip2JustRepaired = false;
    bool equip3JustRepaired = false;
    int repairCooldown = 0;

    while (!stopDetectionRequested.load()) {
        if (hwnd && IsWindow(hwnd)) {
            bool equip1Broken = false;
            bool equip2Broken = false;
            bool equip3Broken = false;

            // Get the pixel colors for debugging
            COLORREF equip1Color = GetDebugPixelColor(hwnd, coords.equipment1X, coords.equipment1Y);
            COLORREF equip2Color = GetDebugPixelColor(hwnd, coords.equipment2X, coords.equipment2Y);
            COLORREF equip3Color = GetDebugPixelColor(hwnd, coords.equipment3X, coords.equipment3Y);

            // Detect if equipment is broken
            DetectBrokenGear(hwnd, coords, equip1Broken, equip2Broken, equip3Broken);

            // Update status on main window
            UpdateStatusLabel(mainWindow, equip1Broken, equip2Broken, equip3Broken,
                equip1Color, equip2Color, equip3Color);

            // If we're not in cooldown, check if any gear needs repair
            if (repairCooldown <= 0) {
                // Only repair items that weren't just repaired
                bool doEquip1 = equip1Broken && !equip1JustRepaired;
                bool doEquip2 = equip2Broken && !equip2JustRepaired;
                bool doEquip3 = equip3Broken && !equip3JustRepaired;

                if (doEquip1) {
                    RepairEquipment(hwnd, coords, coords.equipment1X, coords.equipment1Y);
                    equip1JustRepaired = true;
                    repairCooldown = 30; // 3 seconds cooldown
                }
                else if (doEquip2) {
                    RepairEquipment(hwnd, coords, coords.equipment2X, coords.equipment2Y);
                    equip2JustRepaired = true;
                    repairCooldown = 30; // 3 seconds cooldown
                }
                else if (doEquip3) {
                    RepairEquipment(hwnd, coords, coords.equipment3X, coords.equipment3Y);
                    equip3JustRepaired = true;
                    repairCooldown = 30; // 3 seconds cooldown
                }
            }
            else {
                // Decrease cooldown
                repairCooldown--;

                // Reset the "just repaired" flags if items are no longer broken
                if (!equip1Broken) equip1JustRepaired = false;
                if (!equip2Broken) equip2JustRepaired = false;
                if (!equip3Broken) equip3JustRepaired = false;
            }
        }

        // Check every 0.1 second
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    detectionRunning = false;
}

void StartGearDetection(HWND gameHwnd) {
    if (detectionRunning.load())
        return;

    stopDetectionRequested = false;
    detectionRunning = true;
    detectionThread = std::thread(GearDetectionThread, gameHwnd, GetActiveWindow());
    detectionThread.detach();
}

void StopGearDetection() {
    if (!detectionRunning.load())
        return;

    stopDetectionRequested = true;

    // Wait a bit for the thread to terminate
    for (int i = 0; i < 20 && detectionRunning.load(); i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

bool IsGearDetectionRunning() {
    return detectionRunning.load();
}
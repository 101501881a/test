#include "GearRepair.h"
#include "CommonHelpers.h"
#include "MinimapScanner.h"
#include "Patcher.h"
#include <thread>
#include <atomic>
#include <chrono>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <vector>
#include <memory>
#include "WorkerPool.h"
#include <cmath>


// Control ID used for the equipment status label in the main UI
#define ID_EQUIP_STATUS 1012

// Global variables for the detection thread
static std::thread mainDetectionThread;
static std::atomic<bool> detectionRunning{ false };
static std::atomic<bool> stopDetectionRequested{ false };
static HWND mainStatusWindow = nullptr;  // To update status label
static std::mutex statusMutex;  // For thread-safe status updates
static std::unique_ptr<WorkerPool> repairPool;


// Memory patching offsets - same as used in Spawning.cpp
static constexpr uintptr_t OFFX = 0x1866F10;  // Memory offset for X coordinate
static constexpr uintptr_t OFFY = OFFX + 4;   // Memory offset for Y coordinate
static constexpr uintptr_t IOFFX = 0x110EDB;  // Instruction offset for X coordinate
static constexpr uintptr_t IOFFY = 0x110EE1;  // Instruction offset for Y coordinate
static constexpr size_t SIZE_X = 6;           // Size of X coordinate instruction
static constexpr size_t SIZE_Y = 7;           // Size of Y coordinate instruction
static const std::vector<BYTE> ORIGX = { 0x89, 0x1D, 0x2F, 0x60, 0x75, 0x01 };  // Original X instruction bytes
static const std::vector<BYTE> ORIGY = { 0x44, 0x89, 0x3D, 0x2C, 0x60, 0x75, 0x01 };  // Original Y instruction bytes

// Radius for pixel sampling when detecting broken gear
static constexpr int PIXEL_RADIUS = 15;

// Store which windows we've just repaired to avoid continuous repair
static std::unordered_map<HWND, std::array<bool, 3>> justRepairedMap;
static std::mutex justRepairedMapMutex;
static int repairCooldown = 0;
static std::unordered_set<HWND> ignoredWindows;
static std::mutex ignoredWindowsMutex;
static bool prevToggleKeyDown = false;

// For pixel color detection
COLORREF GetDebugPixelColor(HWND hwnd, int x, int y) {
    HDC hdc = GetDC(hwnd);
    if (!hdc) return RGB(0, 0, 0);

    COLORREF color = GetPixel(hdc, x, y);
    ReleaseDC(hwnd, hdc);
    return color;
}

// Get the average color of a square region around(x, y)
COLORREF GetAveragePixelColor(HWND hwnd, int x, int y, int radius) {
    HDC hdc = GetDC(hwnd);
    if (!hdc) return RGB(0, 0, 0);

    long rSum = 0, gSum = 0, bSum = 0;
    int count = 0;
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            COLORREF c = GetPixel(hdc, x + dx, y + dy);
            rSum += GetRValue(c);
            gSum += GetGValue(c);
            bSum += GetBValue(c);
            ++count;
        }
    }

    ReleaseDC(hwnd, hdc);
    if (count == 0) return RGB(0, 0, 0);
    return RGB(static_cast<BYTE>(rSum / count),
        static_cast<BYTE>(gSum / count),
        static_cast<BYTE>(bSum / count));
}

// For checking if the color indicates broken gear (dark gray color)
static bool IsBrokenGear(COLORREF color) {
    BYTE r = GetRValue(color);
    BYTE g = GetGValue(color);
    BYTE b = GetBValue(color);

    // Check if it's a gray color (all channels have similar values)
    // Allow range from pure black up to a light gray (~220,220,220)
    const int MAX_TOLERANCE = 10; // Allow small deviation between channels
    const BYTE MIN_GRAY = 0x01;  // ignore pure black
    const BYTE MAX_GRAY = 0xE0;  // cap at light gray

    bool isSimilarChannels = (abs(r - g) <= MAX_TOLERANCE &&
        abs(r - b) <= MAX_TOLERANCE &&
        abs(g - b) <= MAX_TOLERANCE);

    // Check if it's in the gray range (>= MIN_GRAY and <= MAX_GRAY)
    bool isInGrayRange = (r >= MIN_GRAY && r <= MAX_GRAY);

    // Previously had a special check for #2C2C2C; with the expanded
    // range it's no longer necessary.
    return isSimilarChannels && isInGrayRange;
}



static bool IsUniformGrayArea(HWND hwnd, int x, int y, int radius) {
    HDC hdc = GetDC(hwnd);
    if (!hdc) return false;

    const int MAX_TOLERANCE = 10;
    const BYTE MIN_GRAY = 0x01; // ignore pure black
    const BYTE MAX_GRAY = 0xE0; // stop at light gray
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            COLORREF c = GetPixel(hdc, x + dx, y + dy);
            BYTE r = GetRValue(c);
            BYTE g = GetGValue(c);
            BYTE b = GetBValue(c);

            bool isSimilar = (abs(r - g) <= MAX_TOLERANCE &&
                abs(r - b) <= MAX_TOLERANCE &&
                abs(g - b) <= MAX_TOLERANCE);
            bool isInGrayRange = (r >= MIN_GRAY && r <= MAX_GRAY);

            if (!(isSimilar && isInGrayRange)) {
                ReleaseDC(hwnd, hdc);
                return false;
            }
        }
    }

    ReleaseDC(hwnd, hdc);
    return true;
}


static double GetBrokenGearMatchPercent(COLORREF color) {
    const int target = 0x2C; // 44 decimal
    int dr = GetRValue(color) - target;
    int dg = GetGValue(color) - target;
    int db = GetBValue(color) - target;
    double dist = sqrt(static_cast<double>(dr * dr + dg * dg + db * db));
    const double maxDist = sqrt(3.0 * 255.0 * 255.0);
    double match = 1.0 - dist / maxDist;
    if (match < 0.0) match = 0.0;
    return match * 100.0; // percentage
}


GearRepairCoords GetDefaultGearRepairCoords(HWND hwnd) {
    GearRepairCoords coords{ };

    // Base resolution used when coordinates were captured
    constexpr double BASE_WIDTH = 1920.0;
    constexpr double BASE_HEIGHT = 1080.0;

    // Determine the current client size of the window
    RECT rc{ 0 };
    if (hwnd && IsWindow(hwnd)) {
        GetClientRect(hwnd, &rc);
    }
    coords.screenWidth = rc.right - rc.left;
    coords.screenHeight = rc.bottom - rc.top;

    // Fallback to base resolution if window size is not available
    if (coords.screenWidth == 0 || coords.screenHeight == 0) {
        coords.screenWidth = static_cast<int>(BASE_WIDTH);
        coords.screenHeight = static_cast<int>(BASE_HEIGHT);
    }

    double scaleX = coords.screenWidth / BASE_WIDTH;
    double scaleY = coords.screenHeight / BASE_HEIGHT;

    // Updated detection coordinates
    coords.equipment1X = static_cast<int>(901 * scaleX);
    coords.equipment1Y = static_cast<int>(1036 * scaleY);
    coords.equipment2X = static_cast<int>(954 * scaleX);
    coords.equipment2Y = static_cast<int>(1039 * scaleY);
    coords.equipment3X = static_cast<int>(1014 * scaleX);
    coords.equipment3Y = static_cast<int>(1040 * scaleY);

    // Repair sequence coordinates
    coords.repairButtonX = static_cast<int>(1721 * scaleX);
    coords.repairButtonY = static_cast<int>(46 * scaleY);
    coords.closeNotifX = static_cast<int>(812 * scaleX);
    coords.closeNotifY = static_cast<int>(213 * scaleY);
    coords.backButtonX = static_cast<int>(137 * scaleX);
    coords.backButtonY = static_cast<int>(34 * scaleY);

    return coords;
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

void RepairEquipment(HWND hwnd, const GearRepairCoords& coords, int equipIndex) {
    if (!hwnd || !IsWindow(hwnd)) return;

    int equipX = 0, equipY = 0;

    // Select the right equipment coordinates
    switch (equipIndex) {
    case 0:
        equipX = coords.equipment1X;
        equipY = coords.equipment1Y;
        break;
    case 1:
        equipX = coords.equipment2X;
        equipY = coords.equipment2Y;
        break;
    case 2:
        equipX = coords.equipment3X;
        equipY = coords.equipment3Y;
        break;
    default:
        return; // Invalid equipment index
    }

    // Click on equipment to bring up repair dialog
    PatchedClick(hwnd, equipX, equipY);
    Sleep(500);

    // Click repair button
    PatchedClick(hwnd, coords.repairButtonX, coords.repairButtonY);
    Sleep(500);

    // Click close notification 
    PatchedClick(hwnd, coords.closeNotifX, coords.closeNotifY);
    Sleep(300);

    // Click back button
    PatchedClick(hwnd, coords.backButtonX, coords.backButtonY);

    // Mark this equipment as just repaired
    std::lock_guard<std::mutex> lock(justRepairedMapMutex);
    if (justRepairedMap.find(hwnd) == justRepairedMap.end()) {
        justRepairedMap[hwnd] = { false, false, false };
    }
    justRepairedMap[hwnd][equipIndex] = true;
}

void UpdateStatusLabel(HWND statusWindow, HWND gameWindow, const GearRepairCoords& coords,
    bool equip1Broken, bool equip2Broken, bool equip3Broken,
    COLORREF equip1Color, COLORREF equip2Color, COLORREF equip3Color,
    double match1, double match2, double match3) {
    if (!statusWindow || !IsWindow(statusWindow))
        return;

    // Get the window title for identification
    wchar_t windowTitle[256] = L"--";
    if (gameWindow && IsWindow(gameWindow)) {
        GetWindowTextW(gameWindow, windowTitle, 256);
    }

    // Format status message with color values for debugging
    wchar_t statusMsg[512];
    swprintf_s(statusMsg,
        L"Equipment Status for \"%s\":\n"
        L"Equip1[%d,%d]: %s (%.0f%%) RGB:%d,%d,%d\n"
        L"Equip2[%d,%d]: %s (%.0f%%) RGB:%d,%d,%d\n"
        L"Equip3[%d,%d]: %s (%.0f%%) RGB:%d,%d,%d",
        windowTitle,
        coords.equipment1X, coords.equipment1Y,
        equip1Broken ? L"BROKEN" : L"OK", match1,
        GetRValue(equip1Color), GetGValue(equip1Color), GetBValue(equip1Color),
        coords.equipment2X, coords.equipment2Y,
        equip2Broken ? L"BROKEN" : L"OK", match2,
        GetRValue(equip2Color), GetGValue(equip2Color), GetBValue(equip2Color),
        coords.equipment3X, coords.equipment3Y,
        equip3Broken ? L"BROKEN" : L"OK", match3,
        GetRValue(equip3Color), GetGValue(equip3Color), GetBValue(equip3Color)
    );

    // Thread-safe status update
    std::lock_guard<std::mutex> lock(statusMutex);

    // Find status label and update it
    HWND hStatusLabel = GetDlgItem(statusWindow, ID_EQUIP_STATUS);
    if (hStatusLabel) {
        SetWindowTextW(hStatusLabel, statusMsg);
    }
}

// Thread function to repair gear for a single game window
void RepairGearThread(HWND gameWindow, HWND mainWindow) {
    if (!gameWindow || !IsWindow(gameWindow)) return;

    // Scale default coordinates based on this window's size
    GearRepairCoords coords = GetDefaultGearRepairCoords(gameWindow);

    // Check if this window should be ignored
    {
        std::lock_guard<std::mutex> lock(ignoredWindowsMutex);
        if (ignoredWindows.count(gameWindow) > 0) return;
    }

    COLORREF equip1Color = GetAveragePixelColor(gameWindow,
        coords.equipment1X, coords.equipment1Y, PIXEL_RADIUS);
    COLORREF equip2Color = GetAveragePixelColor(gameWindow,
        coords.equipment2X, coords.equipment2Y, PIXEL_RADIUS);
    COLORREF equip3Color = GetAveragePixelColor(gameWindow,
        coords.equipment3X, coords.equipment3Y, PIXEL_RADIUS);

    // Get the pixel colors for debugging
    double match1 = GetBrokenGearMatchPercent(equip1Color);
    double match2 = GetBrokenGearMatchPercent(equip2Color);
    double match3 = GetBrokenGearMatchPercent(equip3Color);

    // Determine broken status by ensuring only gray pixels are present
    bool equip1Broken = IsUniformGrayArea(gameWindow,
        coords.equipment1X, coords.equipment1Y, PIXEL_RADIUS);
    bool equip2Broken = IsUniformGrayArea(gameWindow,
        coords.equipment2X, coords.equipment2Y, PIXEL_RADIUS);
    bool equip3Broken = IsUniformGrayArea(gameWindow,
        coords.equipment3X, coords.equipment3Y, PIXEL_RADIUS);

    
   // Update status label with match percentages
    UpdateStatusLabel(mainWindow, gameWindow, coords, equip1Broken, equip2Broken, equip3Broken,
        equip1Color, equip2Color, equip3Color,
        match1, match2, match3);
    // Check if repair is needed and not in cooldown
    bool needsRepair = false;
    int equipToRepair = -1;

    {
        std::lock_guard<std::mutex> lockCooldown(justRepairedMapMutex);

        // Get or create the "just repaired" status for this window
        auto& justRepaired = justRepairedMap[gameWindow];

        if (equip1Broken && !justRepaired[0]) {
            needsRepair = true;
            equipToRepair = 0;
            justRepaired[0] = true;
        }
        else if (equip2Broken && !justRepaired[1]) {
            needsRepair = true;
            equipToRepair = 1;
            justRepaired[1] = true;
        }
        else if (equip3Broken && !justRepaired[2]) {
            needsRepair = true;
            equipToRepair = 2;
            justRepaired[2] = true;
        }

        // Reset the "just repaired" flags if equipment is no longer broken
        if (!equip1Broken) justRepaired[0] = false;
        if (!equip2Broken) justRepaired[1] = false;
        if (!equip3Broken) justRepaired[2] = false;
    }

    // If repair is needed, do it
    if (needsRepair && equipToRepair >= 0) {
        RepairEquipment(gameWindow, coords, equipToRepair);
    }
}

void DoRepairAllGear(HWND mainWindow) {
    mainStatusWindow = mainWindow;

    // Allow toggling windows to ignore with backtick key
    bool isToggleDown = (GetAsyncKeyState(VK_OEM_3) & 0x8000) != 0;
    if (isToggleDown && !prevToggleKeyDown) {
        HWND fg = GetForegroundWindow();
        if (fg && fg != mainWindow) {
            std::lock_guard<std::mutex> lock(ignoredWindowsMutex);
            // if already ignored, remove; otherwise add
            if (!ignoredWindows.erase(fg))
                ignoredWindows.insert(fg);
        }
    }
    prevToggleKeyDown = isToggleDown;

  
    // Process all open game instances with individual threads
    for (auto pid : GetAllPids()) {
        for (auto hwnd : GetWindowsForPid(pid)) {
            // Skip main window
            if (hwnd == mainWindow) {
                continue;
            }
            if (!ShouldSpawn(hwnd))
                continue;
            if (repairPool)
                repairPool->Enqueue([hwnd, mainWindow] { RepairGearThread(hwnd, mainWindow); });
          
        }
    }
}

void GearDetectionThread(HWND mainWindow) {
    while (!stopDetectionRequested.load()) {
        DoRepairAllGear(mainWindow);

        // Sleep between checks
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }

    detectionRunning = false;
}

void StartGearDetection(HWND mainWindow) {
    if (detectionRunning.load())
        return;

    mainStatusWindow = mainWindow;
    stopDetectionRequested = false;
    detectionRunning = true;
    repairPool = std::make_unique<WorkerPool>(4);
    mainDetectionThread = std::thread(GearDetectionThread, mainWindow);
 
}

void StopGearDetection() {
    if (!detectionRunning.load())
        return;

    stopDetectionRequested = true;

    // Wait a bit for the thread to terminate
    if (mainDetectionThread.joinable()) {
        mainDetectionThread.join();
    }
    detectionRunning = false;

    if (repairPool) {
        repairPool->Stop();
        repairPool.reset();
    }
}

    bool IsGearDetectionRunning() {
        return detectionRunning.load();
    }
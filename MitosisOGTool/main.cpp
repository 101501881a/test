// main.cpp
#include <windows.h>
#include <TlHelp32.h>
#include <vector>
#include <string>
#include <thread>
#include <atomic>

// your existing modules:
#include "AccountManager.h"   // GetAccountDir, GetSolFiles, CopySolFile, WaitAndRenameWindows
#include "Launcher.h"         // LaunchMitosis
#include "Patcher.h"          // PatchBytes, RestoreBytes
#include "Spawning.h"         // void DoSpawn(HWND mainWindow);
#include "FollowerSync.h"     // void SyncFollowersWithMain(HWND hEditMain, HWND hwnd);
#include "Automation.h"       // StartAutomation, StopAutomation
#include "MinimapScanner.h"   // POINT FindWhiteDotInMinimap(HWND hwnd);
#include "GearRepair.h"       // Added gear repair module

enum ControlIDs {
    ID_LISTBOX = 1000,
    ID_START_SELECTED,
    ID_SPAWN,
    ID_FIND_DOT,
    ID_SYNC_FOLLOWER,
    ID_AUTOMATE,
    ID_GEAR_DETECTION,        // Added for gear detection
    ID_LABEL,
    ID_EQUIP_STATUS_LABEL = 1007, // Specific ID used in GearRepair.cpp
    ID_EDIT_MAINTITLE,
    IDT_POLL_TIMER
};

static std::wstring              accountDir;
static std::vector<std::wstring> sols;
static std::atomic<bool>         automationRunning{ false };

static std::vector<DWORD> GetAllPids() {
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

static std::vector<HWND> GetWindowsForPid(DWORD pid) {
    struct Data { DWORD pid; std::vector<HWND>* out; } d{ pid, nullptr };
    std::vector<HWND> wins;
    d.out = &wins;
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* pd = reinterpret_cast<Data*>(lp);
        DWORD wpid;
        GetWindowThreadProcessId(hwnd, &wpid);
        if (wpid == pd->pid) pd->out->push_back(hwnd);
        return TRUE;
        }, LPARAM(&d));
    return wins;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static HWND hList = nullptr;
    static HWND hLabel = nullptr;
    static HWND hEquipLabel = nullptr;  // Added for equipment status
    static HWND hEditMain = nullptr;
    static HWND hBtnAuto = nullptr;
    static HWND hBtnGearDetect = nullptr;  // Added for gear detection button

    switch (msg) {
    case WM_CREATE: {
        accountDir = GetAccountDir();
        sols = GetSolFiles();

        // ListBox
        hList = CreateWindowW(
            L"LISTBOX", nullptr,
            WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_HASSTRINGS,
            10, 10, 200, 200, hwnd, (HMENU)ID_LISTBOX,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr
        );
        for (auto& f : sols)
            SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)f.c_str());

        // Buttons
        CreateWindowW(L"BUTTON", L"Start Selected",
            WS_CHILD | WS_VISIBLE, 220, 10, 120, 30,
            hwnd, (HMENU)ID_START_SELECTED,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        CreateWindowW(L"BUTTON", L"Spawn",
            WS_CHILD | WS_VISIBLE, 220, 50, 120, 30,
            hwnd, (HMENU)ID_SPAWN,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        CreateWindowW(L"BUTTON", L"Find Dot",
            WS_CHILD | WS_VISIBLE, 220, 90, 120, 30,
            hwnd, (HMENU)ID_FIND_DOT,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        CreateWindowW(L"BUTTON", L"Sync Follower",
            WS_CHILD | WS_VISIBLE, 220, 130, 120, 30,
            hwnd, (HMENU)ID_SYNC_FOLLOWER,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        hBtnAuto = CreateWindowW(L"BUTTON", L"Automation: OFF",
            WS_CHILD | WS_VISIBLE, 220, 170, 120, 30,
            hwnd, (HMENU)ID_AUTOMATE,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        // Add Gear Detection button
        hBtnGearDetect = CreateWindowW(L"BUTTON", L"Auto Repair: OFF",
            WS_CHILD | WS_VISIBLE, 220, 210, 120, 30,
            hwnd, (HMENU)ID_GEAR_DETECTION,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        CreateWindowW(L"STATIC", L"Main Window Title:",
            WS_CHILD | WS_VISIBLE, 10, 215, 120, 20,
            hwnd, nullptr,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        hEditMain = CreateWindowW(L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            10, 235, 180, 24, hwnd, (HMENU)ID_EDIT_MAINTITLE,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        hLabel = CreateWindowW(L"STATIC", L"Dot: --,--",
            WS_CHILD | WS_VISIBLE, 10, 265, 200, 20,
            hwnd, (HMENU)ID_LABEL,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        // Add Equipment Status Label
        hEquipLabel = CreateWindowW(L"STATIC",
            L"Equipment Status:\nEquip1[875,1023]: --\nEquip2[929,1021]: --\nEquip3[993,1025]: --",
            WS_CHILD | WS_VISIBLE, 10, 290, 400, 90,
            hwnd, (HMENU)ID_EQUIP_STATUS_LABEL,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        SetTimer(hwnd, IDT_POLL_TIMER, 250, nullptr);
        break;
    }

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        DWORD pid = 0;

        switch (id) {
        case ID_START_SELECTED: {
            int idx = (int)SendMessageW(hList, LB_GETCURSEL, 0, 0);
            if (idx != LB_ERR) {
                wchar_t buf[MAX_PATH]{};
                SendMessageW(hList, LB_GETTEXT, idx, (LPARAM)buf);
                if (CopySolFile(accountDir, buf)) {
                    std::wstring gamePath = L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Mitos.is OG\\MitosisOG.exe";
                    if (GetFileAttributesW(gamePath.c_str()) != INVALID_FILE_ATTRIBUTES) {
                        if (!LaunchMitosis(gamePath, pid)) {
                            MessageBoxW(hwnd, L"Launch failed - Make sure the game path is correct", L"Error", MB_ICONERROR);
                        }
                        else {
                            WaitAndRenameWindows(pid, buf);
                        }
                    }
                    else {
                        MessageBoxW(hwnd, L"Could not find MitosisOG.exe at the specified path. Please check if the path is correct.", L"File Not Found", MB_ICONERROR);
                    }
                }
                else {
                    MessageBoxW(hwnd, L"Failed to copy account file", L"Error", MB_ICONERROR);
                }
            }
            else {
                MessageBoxW(hwnd, L"Please select an account first", L"Notice", MB_ICONINFORMATION);
            }
            break;
        }

        case ID_SPAWN:
            ::DoSpawn(hwnd);
            break;

        case ID_FIND_DOT:
            SyncFollowersWithMain(hEditMain, hwnd);
            break;

        case ID_SYNC_FOLLOWER:
            SyncFollowersWithMain(hEditMain, hwnd);
            break;

        case ID_AUTOMATE:
            if (!automationRunning.load()) {
                automationRunning = true;
                StartAutomation(hEditMain, hwnd);
                SetWindowTextW(hBtnAuto, L"Automation: ON");
            }
            else {
                automationRunning = false;
                StopAutomation();
                SetWindowTextW(hBtnAuto, L"Automation: OFF");
            }
            break;

            // Handle Gear Detection button
        case ID_GEAR_DETECTION:
            if (!IsGearDetectionRunning()) {
                // Get the main window or active game window
                HWND gameWindow = nullptr;
                wchar_t buf[256] = { 0 };
                GetWindowTextW(hEditMain, buf, 256);
                if (buf[0]) { // If a main window is specified
                    gameWindow = FindWindowW(NULL, buf);
                }
                else {
                    // Try to get the first MitosisOG window
                    auto pids = GetAllPids();
                    if (!pids.empty()) {
                        auto windows = GetWindowsForPid(pids[0]);
                        if (!windows.empty()) {
                            gameWindow = windows[0];
                        }
                    }
                }

                if (gameWindow) {
                    // Test pixel color directly
                    GearRepairCoords coords = GetDefaultGearRepairCoords();
                    COLORREF color1 = GetDebugPixelColor(gameWindow, coords.equipment1X, coords.equipment1Y);
                    COLORREF color2 = GetDebugPixelColor(gameWindow, coords.equipment2X, coords.equipment2Y);
                    COLORREF color3 = GetDebugPixelColor(gameWindow, coords.equipment3X, coords.equipment3Y);

                    wchar_t msg[256];
                    swprintf_s(msg, L"Current colors at detection points:\n"
                        L"Equip1: RGB(%d,%d,%d)\n"
                        L"Equip2: RGB(%d,%d,%d)\n"
                        L"Equip3: RGB(%d,%d,%d)\n"
                        L"Looking for dark gray (RGB 10-37)\n"
                        L"Starting auto repair...",
                        GetRValue(color1), GetGValue(color1), GetBValue(color1),
                        GetRValue(color2), GetGValue(color2), GetBValue(color2),
                        GetRValue(color3), GetGValue(color3), GetBValue(color3));

                    MessageBoxW(hwnd, msg, L"Auto Repair Starting", MB_OK);

                    StartGearDetection(gameWindow);
                    SetWindowTextW(hBtnGearDetect, L"Auto Repair: ON");
                }
                else {
                    MessageBoxW(hwnd, L"No game window found to detect gear", L"Notice", MB_ICONINFORMATION);
                }
            }
            else {
                StopGearDetection();
                SetWindowTextW(hBtnGearDetect, L"Auto Repair: OFF");
            }
            break;
        }
        break;
    }

    case WM_TIMER: {
        if (wParam == IDT_POLL_TIMER) {
            POINT found{ -1, -1 };
            for (auto pid : GetAllPids()) {
                for (auto w : GetWindowsForPid(pid)) {
                    found = FindWhiteDotInMinimap(w);
                    if (found.x >= 0) goto show;
                }
            }
        show:
            {
                wchar_t tmp[32];
                if (found.x >= 0)
                    swprintf_s(tmp, L"Dot: %d, %d", found.x, found.y);
                else
                    wcscpy_s(tmp, L"Dot: --,--");
                SetWindowTextW(hLabel, tmp);
            }
        }
        break;
    }

    case WM_DESTROY:
        automationRunning = false;
        StopAutomation();
        StopGearDetection();
        KillTimer(hwnd, IDT_POLL_TIMER);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR pCmdLine, int nCmdShow) {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"MitosisOGPatcher";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"MitosisOG Patcher",
        WS_OVERLAPPEDWINDOW & ~WS_SIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 420, 400,
        nullptr, nullptr, hInstance, nullptr
    );
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
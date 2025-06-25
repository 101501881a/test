// main.cpp
#include <windows.h>
#include <TlHelp32.h>
#include <vector>
#include <string>
#include <thread>
#include <atomic>
#include <mutex>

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
    ID_START_ALL_ACCOUNTS,    // Added for starting all accounts
    ID_SYNC_MODE,
    ID_LABEL,
    ID_EDIT_MAINTITLE,
    IDT_POLL_TIMER,
    ID_EQUIP_STATUS
};

static std::wstring              accountDir;
static std::vector<std::wstring> sols;
static std::atomic<bool>         automationRunning{ false };
static std::atomic<bool>         startAllAccountsRunning{ false };
static std::thread               startAllAccountsThread;
static std::mutex                accountsMutex;

// Handles for child controls
static HWND hList = nullptr;
static HWND hLabel = nullptr;
static HWND hEquipLabel = nullptr;
static HWND hEditMain = nullptr;
static HWND hBtnAuto = nullptr;
static HWND hBtnGearDetect = nullptr;
static HWND hBtnStartAll = nullptr;
static HWND hMainTitleLabel = nullptr;
static HWND hComboMode = nullptr;
static SyncTarget currentMode = SyncTarget::MAIN;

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

// Function to start a single account
bool StartAccount(const std::wstring& accountName, HWND hwnd) {
    DWORD pid = 0;
    if (CopySolFile(accountDir, accountName)) {
        std::wstring gamePath = L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Mitos.is OG\\MitosisOG.exe";
        if (GetFileAttributesW(gamePath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            if (LaunchMitosis(gamePath, pid)) {
                WaitAndRenameWindows(pid, accountName);
                return true;
            }
            else {
                if (hwnd) MessageBoxW(hwnd, L"Launch failed - Make sure the game path is correct", L"Error", MB_ICONERROR);
            }
        }
        else {
            if (hwnd) MessageBoxW(hwnd, L"Could not find MitosisOG.exe at the specified path.", L"File Not Found", MB_ICONERROR);
        }
    }
    else {
        if (hwnd) MessageBoxW(hwnd, L"Failed to copy account file", L"Error", MB_ICONERROR);
    }
    return false;
}

// Thread function to start all accounts with a 3-second delay
void LaunchAllAccountsThread(HWND hwnd, const std::vector<std::wstring>& accountList) {
    for (const auto& account : accountList) {
        if (StartAccount(account, nullptr)) {
            // Sleep for 3 seconds between account launches
            Sleep(3000);
        }
        
        // Check if we should stop the thread
        if (!startAllAccountsRunning.load()) {
            break;
        }
    }
    
    startAllAccountsRunning = false;
    
    // Update the button text on the main UI thread
    if (hwnd && IsWindow(hwnd)) {
        HWND startAllButton = GetDlgItem(hwnd, ID_START_ALL_ACCOUNTS);
        if (startAllButton) {
            SendMessageW(startAllButton, WM_SETTEXT, 0, (LPARAM)L"Start All Accounts");
        }
    }
}

void StartAllAccounts(HWND hwnd) {
    if (startAllAccountsRunning.load())
        return;
    
    // Thread-safe access to sols vector
    std::vector<std::wstring> accountsToLaunch;
    {
        std::lock_guard<std::mutex> lock(accountsMutex);
        accountsToLaunch = sols;
    }
    
    if (!accountsToLaunch.empty()) {
        startAllAccountsRunning = true;
        if (startAllAccountsThread.joinable()) {
            startAllAccountsThread.join();
        }
        startAllAccountsThread = std::thread(LaunchAllAccountsThread, hwnd, accountsToLaunch);
        startAllAccountsThread.detach();
    }
    else {
        MessageBoxW(hwnd, L"No accounts found to start", L"Notice", MB_ICONINFORMATION);
    }
}

void StopAllAccounts() {
    startAllAccountsRunning = false;
    if (startAllAccountsThread.joinable()) {
        startAllAccountsThread.join();
    }
}

// Helper used to reposition controls when the window size changes
static void LayoutChildWindows(HWND hwnd, int cx, int cy) {
    const int margin = 10;
    const int spacing = 10;
    const int leftWidth = 200;
    const int buttonWidth = 120;
    const int startAllWidth = 150;
    const int buttonHeight = 30;
    const int labelHeight = 20;
    const int editHeight = 24;
    const int equipHeight = 90;

    int rightX = leftWidth + 2 * margin;

    int bottomSectionHeight = labelHeight + spacing + editHeight + spacing + labelHeight + spacing + equipHeight + margin;
    int listHeight = cy - bottomSectionHeight - margin;
    if (listHeight < 50) listHeight = 50;

    MoveWindow(hList, margin, margin, leftWidth, listHeight, TRUE);

    int y = margin;
    MoveWindow(GetDlgItem(hwnd, ID_START_SELECTED), rightX, y, buttonWidth, buttonHeight, TRUE);
    MoveWindow(hBtnStartAll, rightX + buttonWidth + spacing, y, startAllWidth, buttonHeight, TRUE);

    y += buttonHeight + spacing;
    MoveWindow(GetDlgItem(hwnd, ID_SPAWN), rightX, y, buttonWidth, buttonHeight, TRUE);
    y += buttonHeight + spacing;
    MoveWindow(GetDlgItem(hwnd, ID_FIND_DOT), rightX, y, buttonWidth, buttonHeight, TRUE);
    y += buttonHeight + spacing;
    MoveWindow(GetDlgItem(hwnd, ID_SYNC_FOLLOWER), rightX, y, buttonWidth, buttonHeight, TRUE);
    y += buttonHeight + spacing;
    MoveWindow(hBtnAuto, rightX, y, buttonWidth, buttonHeight, TRUE);
    y += buttonHeight + spacing;
    MoveWindow(hBtnGearDetect, rightX, y, buttonWidth, buttonHeight, TRUE);

    int bottomY = margin + listHeight + spacing;
    MoveWindow(hMainTitleLabel, margin, bottomY, leftWidth, labelHeight, TRUE);
    bottomY += labelHeight + spacing;
    MoveWindow(hEditMain, margin, bottomY, leftWidth - 2 * margin, editHeight, TRUE);
    bottomY += editHeight + spacing;
    MoveWindow(hLabel, margin, bottomY, leftWidth, labelHeight, TRUE);
    bottomY += labelHeight + spacing;
    MoveWindow(hEquipLabel, margin, bottomY, cx - 2 * margin, equipHeight, TRUE);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    

    switch (msg) {
    case WM_CREATE: {
        accountDir = GetAccountDir();
        
        {
            std::lock_guard<std::mutex> lock(accountsMutex);
            sols = GetSolFiles();
        }

        // ListBox
        hList = CreateWindowW(
            L"LISTBOX", nullptr,
            WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_HASSTRINGS,
            0, 0, 0, 0, hwnd, (HMENU)ID_LISTBOX,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr
        );
        
        {
            std::lock_guard<std::mutex> lock(accountsMutex);
            for (auto& f : sols)
                SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)f.c_str());
        }

        // Buttons
        CreateWindowW(L"BUTTON", L"Start Selected",
            WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
            hwnd, (HMENU)ID_START_SELECTED,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);
            
        // Add Start All Accounts button
        hBtnStartAll = CreateWindowW(L"BUTTON", L"Start All Accounts",
            WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
            hwnd, (HMENU)ID_START_ALL_ACCOUNTS,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        CreateWindowW(L"BUTTON", L"Spawn",
            WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
            hwnd, (HMENU)ID_SPAWN,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        CreateWindowW(L"BUTTON", L"Find Dot",
            WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
            hwnd, (HMENU)ID_FIND_DOT,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        CreateWindowW(L"BUTTON", L"Sync Follower",
            WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
            hwnd, (HMENU)ID_SYNC_FOLLOWER,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        hComboMode = CreateWindowW(L"COMBOBOX", nullptr,
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
            350, 130, 150, 150,
            hwnd, (HMENU)ID_SYNC_MODE,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);
        SendMessageW(hComboMode, CB_ADDSTRING, 0, (LPARAM)L"Follow Main");
        SendMessageW(hComboMode, CB_ADDSTRING, 0, (LPARAM)L"Middle");
        SendMessageW(hComboMode, CB_ADDSTRING, 0, (LPARAM)L"Top Right");
        SendMessageW(hComboMode, CB_ADDSTRING, 0, (LPARAM)L"Top Left");
        SendMessageW(hComboMode, CB_ADDSTRING, 0, (LPARAM)L"Bottom Left");
        SendMessageW(hComboMode, CB_ADDSTRING, 0, (LPARAM)L"Bottom Right");
        SendMessageW(hComboMode, CB_SETCURSEL, 0, 0);


        hBtnAuto = CreateWindowW(L"BUTTON", L"Automation: OFF",
            WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
            hwnd, (HMENU)ID_AUTOMATE,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);
            
        // Add Gear Detection button
        hBtnGearDetect = CreateWindowW(L"BUTTON", L"Auto Repair: OFF",
            WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
            hwnd, (HMENU)ID_GEAR_DETECTION,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        hMainTitleLabel = CreateWindowW(L"STATIC", L"Main Window Title:",
            WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
            hwnd, nullptr,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        hEditMain = CreateWindowW(L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            0, 0, 0, 0, hwnd, (HMENU)ID_EDIT_MAINTITLE,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        hLabel = CreateWindowW(L"STATIC", L"Dot: --,--",
            WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
            hwnd, (HMENU)ID_LABEL,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);

        // Label for equipment repair status
        hEquipLabel = CreateWindowW(L"STATIC", L"Equip Status: N/A",
            WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 0, 0,
            hwnd, (HMENU)ID_EQUIP_STATUS,
            ((LPCREATESTRUCT)lParam)->hInstance, nullptr);
            
        

        SetTimer(hwnd, IDT_POLL_TIMER, 250, nullptr);

        RECT rc;
        GetClientRect(hwnd, &rc);
        LayoutChildWindows(hwnd, rc.right - rc.left, rc.bottom - rc.top);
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
                StartAccount(buf, hwnd);
            }
            else {
                MessageBoxW(hwnd, L"Please select an account first", L"Notice", MB_ICONINFORMATION);
            }
            break;
        }
        
        case ID_START_ALL_ACCOUNTS:
            if (!startAllAccountsRunning.load()) {
                StartAllAccounts(hwnd);
                SetWindowTextW(hBtnStartAll, L"Starting... (Wait)");
            }
            else {
                StopAllAccounts();
                SetWindowTextW(hBtnStartAll, L"Start All Accounts");
            }
            break;

            case ID_SYNC_MODE :
            if (HIWORD(wParam) == CBN_SELCHANGE && hComboMode) {
                int sel = (int)SendMessageW(hComboMode, CB_GETCURSEL, 0, 0);
                currentMode = static_cast<SyncTarget>(sel);
            }
            break;

        case ID_SPAWN:
            ::DoSpawn(hwnd);
            break;

        case ID_FIND_DOT:
            SyncFollowers(hEditMain, hwnd, currentMode);
            break;

        case ID_SYNC_FOLLOWER:
            SyncFollowers(hEditMain, hwnd, currentMode);
            break;

        case ID_AUTOMATE:
            if (!automationRunning.load()) {
                automationRunning = true;
                StartAutomation(hEditMain, hwnd, currentMode);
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
                // Just start detection on all windows
                StartGearDetection(hwnd);
                SetWindowTextW(hBtnGearDetect, L"Auto Repair: ON");
            }
            else {
                StopGearDetection();
                SetWindowTextW(hBtnGearDetect, L"Auto Repair: OFF");
            }
            break;
        }
        break;
    }
    case WM_SIZE: {
        LayoutChildWindows(hwnd, LOWORD(lParam), HIWORD(lParam));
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
            
            // If gear detection is not already running, don't do any repair
            // This is different from the original code which checked for gear repair
            // even when auto repair wasn't on
        }
        break;
    }

    case WM_DESTROY:
        automationRunning = false;
        startAllAccountsRunning = false;
        StopAutomation();
        StopGearDetection();
        StopAllAccounts();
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
        WS_OVERLAPPEDWINDOW | WS_SIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 520, 400,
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
#include "Automation.h"
#include "Spawning.h"
#include "FollowerSync.h"
#include "CommonHelpers.h"
#include <thread>
#include <atomic>

static std::atomic<bool> running{ false };
static std::thread       thr;

void AutomationThread(HWND hwndEdit, HWND hwnd, SyncTarget mode) {
    while (running) {
        // find main
        wchar_t mainTitle[256];
        GetWindowTextW(hwndEdit, mainTitle, 255);

        HWND mainW = nullptr;
        for (auto pid : GetAllPids()) {
            for (auto w : GetWindowsForPid(pid)) {
                wchar_t t[256];
                GetWindowTextW(w, t, 256);
                if (wcsstr(t, mainTitle)) {
                    mainW = w;
                    break;
                }
            }
            if (mainW) break;
        }

        if (mainW)
            DoSpawn(mainW);

        SyncFollowers(hwndEdit, hwnd, mode);

        // small delay in 10 chunks of 100ms = 1s
        for (int i = 0; i < 10 && running; ++i)
        {

            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
}

void StartAutomation(HWND hwndEdit, HWND hwnd, SyncTarget mode) {
    if (running)
        return;

    if (thr.joinable())
        thr.join();

    running = true;
    thr = std::thread(AutomationThread, hwndEdit, hwnd, mode);
}

void StopAutomation() {
    if (!running)
        return;

    running = false;
    if (thr.joinable())
        thr.join();
    thr = std::thread();
}

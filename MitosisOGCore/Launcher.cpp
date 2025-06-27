#include "Launcher.h"
#include <TlHelp32.h>

bool LaunchMitosis(const std::wstring& exePath, DWORD& outPid) {
    if (!exePath.empty()) {
        STARTUPINFOW si{ sizeof(si) };
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_SHOWNOACTIVATE; // show window without bringing it to the foreground
        PROCESS_INFORMATION pi;
        if (CreateProcessW(
            exePath.c_str(), nullptr,
            nullptr, nullptr,
            FALSE, 0, nullptr, nullptr,
            &si, &pi))
        {
            outPid = pi.dwProcessId;
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            return true;
        }
        return false;
    }
    else {
        PROCESSENTRY32W pe{ sizeof(pe) };
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return false;
        bool found = false;
        while (Process32NextW(snap, &pe)) {
            if (pe.szExeFile == std::wstring(L"MitosisOG.exe")) {
                outPid = pe.th32ProcessID;
                found = true;
                break;
            }
        }
        CloseHandle(snap);
        return found;
    }
}

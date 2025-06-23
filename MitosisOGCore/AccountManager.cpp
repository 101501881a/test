#include "AccountManager.h"
#include <shlobj.h>
#include <TlHelp32.h>

std::wstring GetAccountDir() {
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, NULL, &path))) {
        std::wstring dir(path);
        CoTaskMemFree(path);
        return dir + L"\\Freakinware\\MitosisOG";
    }
    return {};
}

std::vector<std::wstring> GetSolFiles() {
    std::vector<std::wstring> out;
    std::wstring pattern = GetAccountDir() + L"\\*.sol";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            && wcscmp(fd.cFileName, L"qw.sol") != 0)
        {
            out.push_back(fd.cFileName);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

bool CopySolFile(const std::wstring& accountDir, const std::wstring& solFile) {
    std::wstring src = accountDir + L"\\" + solFile;
    std::wstring dest = accountDir + L"\\qw.sol";
    DeleteFileW(dest.c_str());
    return CopyFileW(src.c_str(), dest.c_str(), FALSE) != 0;
}

static BOOL CALLBACK _EnumRename(HWND hwnd, LPARAM lp) {
    auto data = reinterpret_cast<std::pair<DWORD, std::wstring>*>(lp);
    DWORD pid;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == data->first) {
        SetWindowTextW(hwnd, data->second.c_str());
    }
    return TRUE;
}

void WaitAndRenameWindows(DWORD pid, const std::wstring& baseName, DWORD timeoutMs) {
    ULONGLONG start = GetTickCount64();
    while (GetTickCount64() - start < timeoutMs) {
        Sleep(100);
    }
    std::pair<DWORD, std::wstring> data{ pid, baseName };
    EnumWindows(_EnumRename, LPARAM(&data));
}

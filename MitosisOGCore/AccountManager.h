#pragma once
#include <string>
#include <vector>
#include <Windows.h>

std::wstring GetAccountDir();
std::vector<std::wstring> GetSolFiles();
bool CopySolFile(const std::wstring& accountDir, const std::wstring& solFile);
void WaitAndRenameWindows(DWORD pid, const std::wstring& baseName, DWORD timeoutMs = 5000);

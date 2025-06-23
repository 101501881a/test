#pragma once
#include <string>
#include <Windows.h>

bool LaunchMitosis(const std::wstring& exePath, DWORD& outPid);

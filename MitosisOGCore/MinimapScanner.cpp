#include "MinimapScanner.h"
#include <vector>

POINT FindWhiteDotInMinimap(HWND hwnd) {
    constexpr int X0 = 15, Y0 = 60, X1 = 150, Y1 = 200;
    HDC hdcWin = GetDC(hwnd);
    HDC hdcMem = CreateCompatibleDC(hdcWin);
    HBITMAP hbm = CreateCompatibleBitmap(hdcWin, X1 - X0, Y1 - Y0);
    HBITMAP old = (HBITMAP)SelectObject(hdcMem, hbm);
    BitBlt(hdcMem, 0, 0, X1 - X0, Y1 - Y0, hdcWin, X0, Y0, SRCCOPY);

    BITMAPINFO bmi = {}; bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
    bmi.bmiHeader.biWidth = X1 - X0;
    bmi.bmiHeader.biHeight = -(Y1 - Y0);
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    std::vector<uint32_t> px((X1 - X0) * (Y1 - Y0));
    GetDIBits(hdcMem, hbm, 0, Y1 - Y0, px.data(), &bmi, DIB_RGB_COLORS);

    POINT found = { -1,-1 };
    for (int y = 0; y < Y1 - Y0; ++y) {
        for (int x = 0; x < X1 - X0; ++x) {
            auto p = px[y * (X1 - X0) + x];
            if (((p >> 16) & 0xFF) > 250 && ((p >> 8) & 0xFF) > 250 && (p & 0xFF) > 250) {
                found.x = x + X0; found.y = y + Y0;
                goto done;
            }
        }
    }
done:
    SelectObject(hdcMem, old); DeleteObject(hbm);
    DeleteDC(hdcMem); ReleaseDC(hwnd, hdcWin);
    return found;
}

bool ShouldSpawn(HWND hwnd) {
    const int X = 59;
    const int Y = 1024;
    
    const int CHECK_X = 1321;
    const int CHECK_Y = 1013;
    RECT rc{};
    if (!GetClientRect(hwnd, &rc))
        return false;

    HDC hdc = GetDC(hwnd);
    
    int sumR = 0, sumG = 0, sumB = 0;
    int count = 0;
    bool checkColorMatch = false;

    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int px = X + dx;
            int py = Y + dy;
            if (px >= rc.left && px < rc.right && py >= rc.top && py < rc.bottom) {
                COLORREF c = GetPixel(hdc, px, py);
                sumR += GetRValue(c);
                sumG += GetGValue(c);
                sumB += GetBValue(c);
                ++count;
            }
        }
    }

    if (CHECK_X >= rc.left && CHECK_X < rc.right && CHECK_Y >= rc.top && CHECK_Y < rc.bottom) {
        COLORREF c2 = GetPixel(hdc, CHECK_X, CHECK_Y);
        checkColorMatch = (GetRValue(c2) == 0xFE && GetGValue(c2) == 0xB5 && GetBValue(c2) == 0x00);
    }

    ReleaseDC(hwnd, hdc);
   

    if (count == 0 || !checkColorMatch)
        return false;

    COLORREF avg = RGB(sumR / count, sumG / count, sumB / count);
    bool baseMatch = GetRValue(avg) == 0xFD && GetGValue(avg) == 0xCC && GetBValue(avg) == 0x32;
    return baseMatch && checkColorMatch;
}
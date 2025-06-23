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
    HDC hdc = GetDC(hwnd);
    COLORREF c = GetPixel(hdc, 59, 1024);
    ReleaseDC(hwnd, hdc);
    return GetRValue(c) == 0xFD && GetGValue(c) == 0xCC && GetBValue(c) == 0x32;
}

#include <windows.h>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")

using namespace Gdiplus;

const float DOT_DIAMETER = 5.0f;

DWORD WINAPI DrawThread(LPVOID lpParam) {
    GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken;
    GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

    while (true) {
        HWND hwnd = FindWindowA("grcWindow", NULL);
        if (hwnd != NULL && GetForegroundWindow() == hwnd) {
            RECT rect;
            GetClientRect(hwnd, &rect);
            float centerX = (rect.right - rect.left) / 2.0f;
            float centerY = (rect.bottom - rect.top) / 2.0f;
            float x = centerX - (DOT_DIAMETER / 2.0f);
            float y = centerY - (DOT_DIAMETER / 2.0f);

            HDC hdc = GetDC(hwnd);
            Graphics graphics(hdc);
            graphics.SetSmoothingMode(SmoothingModeAntiAlias);

            SolidBrush redBrush(Color(255, 255, 0, 0));
            graphics.FillEllipse(&redBrush, x, y, DOT_DIAMETER, DOT_DIAMETER);

            Pen blackPen(Color(255, 0, 0, 0), 1.2f);
            graphics.DrawEllipse(&blackPen, x, y, DOT_DIAMETER, DOT_DIAMETER);

            ReleaseDC(hwnd, hdc);
        }
        Sleep(5);
    }

    GdiplusShutdown(gdiplusToken);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        CreateThread(NULL, 0, DrawThread, NULL, 0, NULL);
    }
    return TRUE;
}

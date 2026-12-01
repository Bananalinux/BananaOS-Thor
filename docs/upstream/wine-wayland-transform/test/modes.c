/*
 * modes.exe: what a Windows program sees of the display.
 *
 * Prints the primary monitor's size (GetSystemMetrics), the current display
 * mode and every mode EnumDisplaySettings lists, then (with "fullscreen")
 * sets the current mode again with ChangeDisplaySettings(CDS_FULLSCREEN), as a
 * game does, and shows a borderless window covering the monitor for a few
 * seconds so the compositor's view of it can be checked from outside.
 * "wait <ms>" only keeps the process (and so Wine's desktop) running.
 *
 * Build: x86_64-w64-mingw32-gcc -O2 -o modes.exe modes.c -luser32 -lgdi32
 * Licence: LGPL-2.1-or-later, like Wine.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static LRESULT CALLBACK wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        HBRUSH red = CreateSolidBrush(RGB(255, 0, 0));
        FillRect(dc, &ps.rcPaint, red);
        DeleteObject(red);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    MSG msg;
    while ((LONG)(end - GetTickCount()) > 0)
    {
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        Sleep(10);
    }
}

int main(int argc, char **argv)
{
    DEVMODEA dm;
    DWORD i;

    SetProcessDPIAware();

    printf("screen %dx%d\n", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));

    memset(&dm, 0, sizeof(dm));
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &dm))
    {
        printf("current FAILED\n");
        return 1;
    }
    printf("current %lux%lu @ %lu\n", dm.dmPelsWidth, dm.dmPelsHeight, dm.dmDisplayFrequency);

    for (i = 0;; i++)
    {
        DEVMODEA m;
        memset(&m, 0, sizeof(m));
        m.dmSize = sizeof(m);
        if (!EnumDisplaySettingsA(NULL, i, &m)) break;
        if (m.dmBitsPerPel != 32) continue;
        printf("mode %lux%lu @ %lu\n", m.dmPelsWidth, m.dmPelsHeight, m.dmDisplayFrequency);
    }

    if (argc > 2 && !strcmp(argv[1], "wait"))
    {
        /* Only keep Wine's desktop process up (no mode change). */
        fflush(stdout);
        pump(atoi(argv[2]));
    }
    else if (argc > 1 && !strcmp(argv[1], "fullscreen"))
    {
        WNDCLASSA wc = {0};
        LONG ret;
        HWND hwnd;
        RECT rc;
        int w, h;

        /* A game asking for the mode it was offered as the current one. */
        dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
        ret = ChangeDisplaySettingsA(&dm, CDS_FULLSCREEN);
        w = GetSystemMetrics(SM_CXSCREEN);
        h = GetSystemMetrics(SM_CYSCREEN);
        printf("set %lux%lu ret=%ld screen %dx%d\n", dm.dmPelsWidth, dm.dmPelsHeight, ret, w, h);

        wc.lpfnWndProc = wndproc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.lpszClassName = "modes";
        RegisterClassA(&wc);
        hwnd = CreateWindowExA(0, "modes", "modes-fullscreen", WS_POPUP | WS_VISIBLE,
                               0, 0, w, h, NULL, NULL, wc.hInstance, NULL);
        pump(500);
        GetWindowRect(hwnd, &rc);
        printf("window %ldx%ld\n", rc.right - rc.left, rc.bottom - rc.top);
        fflush(stdout);
        /* The harness reads the compositor's tree while the window is up. */
        pump(argc > 2 ? atoi(argv[2]) : 4000);
        DestroyWindow(hwnd);
        ChangeDisplaySettingsA(NULL, 0);
    }
    return 0;
}

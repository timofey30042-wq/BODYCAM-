// BODYCAM ULTRA — платформенный слой Windows: окно (Win32), сырой ввод
// (WM_INPUT), время, запуск игры. Компилируется в самостоятельный .exe.
#include "game.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

namespace bv {

static LARGE_INTEGER s_qpcFreq;
static HWND s_hwnd = nullptr;
static bool s_running = true;
static int s_w = 1280, s_h = 720;

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Game& g = g_game;
    static InputState input;
    switch (msg) {
        case WM_DESTROY: s_running = false; PostQuitMessage(0); return 0;
        case WM_SIZE:
            s_w = LOWORD(lp); s_h = HIWORD(lp);
            if (s_w > 0 && s_h > 0) g_vk.recreateSwapchain(s_w, s_h);
            return 0;
        case WM_INPUT: {
            UINT sz = sizeof(RAWINPUT);
            RAWINPUT ri;
            if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, &ri, &sz, sizeof(RAWINPUTHEADER)) != (UINT)-1) {
                if (ri.header.dwType == RIM_TYPEMOUSE) {
                    if (ri.data.mouse.usFlags == MOUSE_MOVE_RELATIVE) {
                        input.mouseDx += (float)ri.data.mouse.lLastX;
                        input.mouseDy += (float)ri.data.mouse.lLastY;
                    }
                    USHORT btn = ri.data.mouse.usButtonFlags;
                    if (btn & RI_MOUSE_LEFT_BUTTON_DOWN) input.mouse[0] = true;
                    if (btn & RI_MOUSE_LEFT_BUTTON_UP) input.mouse[0] = false;
                    if (btn & RI_MOUSE_RIGHT_BUTTON_DOWN) input.mouse[1] = true;
                    if (btn & RI_MOUSE_RIGHT_BUTTON_UP) input.mouse[1] = false;
                    if (btn & RI_MOUSE_WHEEL) input.wheel += (short)ri.data.mouse.usButtonData / (float)WHEEL_DELTA;
                }
            }
            return 0;
        }
        case WM_KEYDOWN: {
            if (!(lp & (1 << 30))) input.keyPressed[wp & 0xFF] = true;
            input.keys[wp & 0xFF] = true;
            if (wp == VK_ESCAPE) { if (g_game.state == GameState::PLAYING) g_game.state = GameState::PAUSED; else if (g_game.state == GameState::MENU) g_game.settings.save(appDir() + "/settings.ini"); }
            return 0;
        }
        case WM_KEYUP: input.keys[wp & 0xFF] = false; return 0;
        case WM_SYSKEYDOWN:
            if (wp == VK_RETURN && (lp & (1 << 29))) {   // Alt+Enter — полноэкранный режим
                static bool fs = false;
                fs = !fs;
                if (fs) SetWindowLongPtr(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE), SetWindowPos(hwnd, HWND_TOP, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), SWP_FRAMECHANGED);
                else SetWindowLongPtr(hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE), SetWindowPos(hwnd, HWND_TOP, 100, 100, 1280, 720, SWP_FRAMECHANGED);
            }
            return 0;
        case WM_LBUTTONDOWN: input.uiMouseClick = true; return 0;
        case WM_MOUSEMOVE: {
            RECT r; GetClientRect(hwnd, &r);
            input.uiMouse = { (float)(LOWORD(lp)) / std::max(1, (int)(r.right - r.left)), (float)(HIWORD(lp)) / std::max(1, (int)(r.bottom - r.top)) };
            input.uiMouse.x *= (float)s_w; input.uiMouse.y *= (float)s_h;
            return 0;
        }
        case WM_SETCURSOR:
            if (g_game.state == GameState::PLAYING && LOWORD(lp) == HTCLIENT) { SetCursor(nullptr); return TRUE; }
            break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

}  // namespace bv

int APIENTRY WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    using namespace bv;
    // рабочая папка рядом с exe
    char exePath[MAX_PATH]; GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::string dir(exePath); size_t sl = dir.find_last_of("\\/");
    g_appDir = dir.substr(0, sl);
    QueryPerformanceFrequency(&s_qpcFreq);
    // настройки
    Game& g = g_game;
    g.settings.load(g_appDir + "/settings.ini");
    s_w = g.settings.width; s_h = g.settings.height;
    // окно
    WNDCLASSA wc{ 0 };
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = bv::WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "BodycamUltraWnd";
    RegisterClassA(&wc);
    RECT r{ 0, 0, (LONG)s_w, (LONG)s_h };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    bv::s_hwnd = CreateWindowA("BodycamUltraWnd", "BODYCAM ULTRA", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        100, 60, r.right - r.left, r.bottom - r.top, nullptr, nullptr, hInst, nullptr);
    // сырой ввод мыши и клавиатуры
    RAWINPUTDEVICE rid[2] = {};
    rid[0].usUsagePage = 0x01; rid[0].usUsage = 0x02; rid[0].dwFlags = RIDEV_NOLEGACY; rid[0].hwndTarget = bv::s_hwnd;
    rid[1].usUsagePage = 0x01; rid[1].usUsage = 0x06; rid[1].hwndTarget = nullptr;
    RegisterRawInputDevices(rid, 2, sizeof(RAWINPUTDEVICE));
    if (!g.init(false, g.settings)) {
        MessageBoxA(nullptr, "Не удалось запустить: нужен GPU с Vulkan 1.3 и рядом с exe должен лежать assets.pak", "BODYCAM ULTRA", MB_ICONERROR);
        return 1;
    }
    // игровой цикл: фиксированный dt
    LARGE_INTEGER prev; QueryPerformanceCounter(&prev);
    double acc = 0;
    static bv::InputState input;
    MSG m;
    while (bv::s_running && !g.wantsQuit()) {
        while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) bv::s_running = false;
            TranslateMessage(&m); DispatchMessageA(&m);
        }
        LARGE_INTEGER now; QueryPerformanceCounter(&now);
        float dt = (float)((now.QuadPart - prev.QuadPart) / (double)s_qpcFreq.QuadPart);
        prev = now;
        dt = dt > 0.1f ? 0.1f : dt;
        bv::InputState copy = input;
        input.mouseDx = 0; input.mouseDy = 0; input.wheel = 0;
        memset(input.keyPressed, 0, sizeof input.keyPressed);
        memset(input.mousePressed, 0, sizeof input.mousePressed);
        input.uiMouseClick = false;
        copy.uiMouseClick = false;
        g.frame(copy, dt);
        Sleep(1);
    }
    g.settings.save(bv::appDir() + "/settings.ini");
    g.shutdown();
    return 0;
}

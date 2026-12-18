#include "gl_loader.h"
#include "assets.h"
#include "game.h"
#include <string>

static Game gGame;
static bool gRunning = true;
static bool gMouseLocked = false;
static HWND gHwnd = nullptr;

typedef HGLRC (WINAPI *PFNWGLCREATECONTEXTATTRIBSARBPROC)(HDC, HGLRC, const int*);
#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB  0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001

static std::string detectExeDir() {
    char buf[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string s = buf;
    size_t p = s.find_last_of("\\/");
    if (p != std::string::npos) s = s.substr(0, p);
    return s;
}

static void setMouseLock(bool lock) {
    if (lock == gMouseLocked) return;
    gMouseLocked = lock;
    ShowCursor(!lock);
    if (lock && gHwnd) {
        RECT r;
        GetClientRect(gHwnd, &r);
        POINT c = { (r.right - r.left) / 2, (r.bottom - r.top) / 2 };
        ClientToScreen(gHwnd, &c);
        SetCursorPos(c.x, c.y);
    }
}

static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CLOSE:
    case WM_DESTROY:
        gRunning = false;
        PostQuitMessage(0);
        return 0;
    case WM_SIZE: {
        int w = LOWORD(lp), ht = HIWORD(lp);
        if (w > 0 && ht > 0) gGame.resize(w, ht);
        return 0;
    }
    case WM_KEYDOWN:
        gGame.onKeyDown((int)wp);
        return 0;
    case WM_KEYUP:
        gGame.onKeyUp((int)wp);
        return 0;
    case WM_MOUSEMOVE: {
        int mx = (short)LOWORD(lp), my = (short)HIWORD(lp);
        gGame.onMousePos((float)mx, (float)my);
        if (gMouseLocked) {
            RECT r;
            GetClientRect(h, &r);
            int cx = (r.right - r.left) / 2, cy = (r.bottom - r.top) / 2;
            float dx = (float)(mx - cx), dy = (float)(my - cy);
            if (dx != 0 || dy != 0) {
                gGame.onMouseMoveDelta(dx, dy);
                POINT c = { cx, cy };
                ClientToScreen(h, &c);
                SetCursorPos(c.x, c.y);
            }
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
        gGame.mouseClicked = true;
        return 0;
    case WM_RBUTTONDOWN:
        gGame.rightClicked = true;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    gBasePath = detectExeDir();
    if (GetFileAttributesA((gBasePath + "/gamedata").c_str()) == INVALID_FILE_ATTRIBUTES) {
        size_t p = gBasePath.find_last_of("\\/");
        if (p != std::string::npos) gBasePath = gBasePath.substr(0, p);
    }

    WNDCLASSW wc = {};
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"ChernobylSoC_Class";
    RegisterClassW(&wc);

    int initW = 1280, initH = 720;
    RECT rc = { 0, 0, initW, initH };
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    gHwnd = CreateWindowExW(0, wc.lpszClassName, L"S.T.A.L.K.E.R.: Тень Чернобыля [No SSE 4.2]",
                            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                            CW_USEDEFAULT, CW_USEDEFAULT,
                            rc.right - rc.left, rc.bottom - rc.top,
                            nullptr, nullptr, hInst, nullptr);
    if (!gHwnd) return 1;

    HDC hdc = GetDC(gHwnd);
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    int pf = ChoosePixelFormat(hdc, &pfd);
    SetPixelFormat(hdc, pf, &pfd);

    HGLRC tmpRC = wglCreateContext(hdc);
    wglMakeCurrent(hdc, tmpRC);
    auto wglCreateContextAttribsARB = (PFNWGLCREATECONTEXTATTRIBSARBPROC)wglGetProcAddress("wglCreateContextAttribsARB");
    HGLRC rc33 = tmpRC;
    if (wglCreateContextAttribsARB) {
        int attribs[] = {
            WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
            WGL_CONTEXT_MINOR_VERSION_ARB, 3,
            WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
            0
        };
        HGLRC tryRC = wglCreateContextAttribsARB(hdc, nullptr, attribs);
        if (tryRC) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(tmpRC);
            rc33 = tryRC;
            wglMakeCurrent(hdc, rc33);
        }
    }

    if (!loadOpenGLFunctions()) {
        MessageBoxW(gHwnd, L"OpenGL 3.3 Core не поддерживается видеодрайвером.", L"X-Ray Error", MB_ICONERROR);
        return 1;
    }

    gGame.init(initW, initH);

    LARGE_INTEGER freq, last, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);

    while (gRunning && !gGame.wantQuit) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        QueryPerformanceCounter(&now);
        float dt = (float)(now.QuadPart - last.QuadPart) / (float)freq.QuadPart;
        last = now;

        setMouseLock(gGame.needsMouseLock());
        gGame.update(dt);
        gGame.render();
        SwapBuffers(hdc);
    }

    setMouseLock(false);
    gGame.shutdown();
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(rc33);
    ReleaseDC(gHwnd, hdc);
    return 0;
}
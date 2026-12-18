#include "gl_loader.h"
#include "assets.h"
#include "game.h"
#include <string>
#include <cstdio>

// Force switchable-graphics laptops (Intel HD + AMD Radeon R5 M200 / NVIDIA) to use the dedicated GPU!
extern "C" {
    __declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

static Game gGame;
static bool gRunning = true;
static bool gGLReady = false;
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

static LONG WINAPI crashHandler(EXCEPTION_POINTERS* ep) {
    char msg[256] = {};
    unsigned long code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
    std::snprintf(msg, sizeof(msg), "Fatal crash code: 0x%08lX (see xray_error.log)", code);
    logDiag(msg);
    MessageBoxA(nullptr, msg, "X-Ray Crash", MB_ICONERROR);
    return EXCEPTION_EXECUTE_HANDLER;
}

static void setMouseLock(bool lock) {
    if (lock && GetForegroundWindow() != gHwnd) lock = false;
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
        // FIX: Never touch OpenGL before context & function pointers are initialized!
        if (!gGLReady) return 0;
        int w = LOWORD(lp), ht = HIWORD(lp);
        if (w >= 64 && ht >= 64) gGame.resize(w, ht);
        return 0;
    }
    case WM_KEYDOWN:
        if (gGLReady) gGame.onKeyDown((int)wp);
        return 0;
    case WM_KEYUP:
        if (gGLReady) gGame.onKeyUp((int)wp);
        return 0;
    case WM_MOUSEMOVE: {
        if (!gGLReady) return 0;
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
        if (gGLReady) gGame.mouseClicked = true;
        return 0;
    case WM_RBUTTONDOWN:
        if (gGLReady) gGame.rightClicked = true;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    gBasePath = detectExeDir();
    SetUnhandledExceptionFilter(crashHandler);
    initEmbeddedAssets();

    WNDCLASSW wc = {};
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"ChernobylSoC_Class";
    RegisterClassW(&wc);

    int initW = 1280, initH = 720;
    RECT rc = { 0, 0, initW, initH };
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    gHwnd = CreateWindowExW(0, wc.lpszClassName, L"S.T.A.L.K.E.R.: Тень Чернобыля [HD • SSE 4.2]",
                            WS_OVERLAPPEDWINDOW,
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
    if (!pf || !SetPixelFormat(hdc, pf, &pfd)) {
        MessageBoxW(gHwnd, L"Не удалось настроить формат пикселей OpenGL.", L"X-Ray Error", MB_ICONERROR);
        return 1;
    }

    HGLRC tmpRC = wglCreateContext(hdc);
    if (!tmpRC || !wglMakeCurrent(hdc, tmpRC)) {
        MessageBoxW(gHwnd, L"Не удалось создать контекст OpenGL.", L"X-Ray Error", MB_ICONERROR);
        return 1;
    }
    auto wglCreateContextAttribsARB = (PFNWGLCREATECONTEXTATTRIBSARBPROC)wglGetProcAddress("wglCreateContextAttribsARB");
    HGLRC rc33 = tmpRC;
    if (wglCreateContextAttribsARB) {
        const int versions[][2] = { {3, 3}, {3, 2}, {3, 1} };
        for (int i = 0; i < 3; ++i) {
            int attribs[] = {
                WGL_CONTEXT_MAJOR_VERSION_ARB, versions[i][0],
                WGL_CONTEXT_MINOR_VERSION_ARB, versions[i][1],
                WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
                0
            };
            HGLRC tryRC = wglCreateContextAttribsARB(hdc, nullptr, attribs);
            if (tryRC) {
                wglMakeCurrent(nullptr, nullptr);
                wglDeleteContext(tmpRC);
                rc33 = tryRC;
                wglMakeCurrent(hdc, rc33);
                break;
            }
        }
    }

    if (!loadOpenGLFunctions()) {
        MessageBoxW(gHwnd, L"OpenGL 3.3 Core не поддерживается видеодрайвером. Обновите драйвер AMD/Intel.", L"X-Ray Error", MB_ICONERROR);
        return 1;
    }

    const char* ren = (const char*)glGetString(GL_RENDERER);
    const char* ver = (const char*)glGetString(GL_VERSION);
    if (ren && ver) logDiag(std::string("GPU: ") + ren + " | OpenGL: " + ver);

    if (!gGame.init(initW, initH)) {
        MessageBoxW(gHwnd, L"Ошибка инициализации шейдеров/сцены. Проверьте xray_error.log", L"X-Ray Error", MB_ICONERROR);
        return 1;
    }
    gGLReady = true;
    ShowWindow(gHwnd, SW_SHOW);
    UpdateWindow(gHwnd);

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
        if (!IsIconic(gHwnd)) {
            gGame.render();
            SwapBuffers(hdc);
        } else {
            Sleep(16);
        }
    }

    gGLReady = false;
    setMouseLock(false);
    gGame.shutdown();
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(rc33);
    ReleaseDC(gHwnd, hdc);
    return 0;
}
// Prueba local en Windows: una ventana que se comporta como Minecraft 1.8.9 (LWJGL 2).
// Uso: fake_minecraft_win [flick]     flick = giros rapidos de camara
// Fases: 0-1 s calentar, 1-5 jugando, 5-6.5 menu, 6.5-8 menu con cursor propio, 8-10 jugando.
// Imita el bloqueo de 1.8.9: un clic al aire bloquea los golpes 10 ticks o hasta que
// un tick ve el boton suelto. Apunta al rival el 80% del tiempo.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <vector>

static LARGE_INTEGER F;
static double Now() { LARGE_INTEGER c; QueryPerformanceCounter(&c); return double(c.QuadPart) / F.QuadPart; }
static double t0;
static bool isDown = false;
static int pending = 0;
static std::vector<double> presses;
static HCURSOR current;

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_LBUTTONDOWN) { isDown = true; pending++; presses.push_back(Now() - t0); return 0; }
    if (m == WM_LBUTTONUP) { isDown = false; return 0; }
    if (m == WM_SETCURSOR) { SetCursor(current); return TRUE; }
    return DefWindowProcW(h, m, w, l);
}

int main(int argc, char** argv) {
    const bool flick = argc > 1 && !strcmp(argv[1], "flick");
    QueryPerformanceFrequency(&F);
    timeBeginPeriod(1);
    WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"LWJGL";
    RegisterClassW(&wc);
    BYTE andM[128], xorM[128]{}; memset(andM, 0xFF, sizeof(andM));
    HCURSOR blank = CreateCursor(wc.hInstance, 0, 0, 32, 32, andM, xorM);
    BYTE xorVisible[128]{}; memset(xorVisible, 0xFF, 40);
    BYTE andVisible[128]; memset(andVisible, 0xFF, sizeof(andVisible)); memset(andVisible, 0, 40);
    HCURSOR custom = CreateCursor(wc.hInstance, 0, 0, 32, 32, andVisible, xorVisible);
    HCURSOR arrow = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    current = blank;
    HWND w = CreateWindowExW(WS_EX_TOPMOST, L"LWJGL", L"Minecraft (prueba)", WS_POPUP | WS_VISIBLE, 200, 150, 640, 480, nullptr, nullptr, wc.hInstance, nullptr);
    // Permite traer la ventana de prueba al frente.
    DWORD other = GetWindowThreadProcessId(GetForegroundWindow(), nullptr), me = GetCurrentThreadId();
    AttachThreadInput(me, other, TRUE); SetForegroundWindow(w); AttachThreadInput(me, other, FALSE);
    if (GetForegroundWindow() != w) { printf("SIN FOCO: prueba no valida\n"); return 2; }
    POINT saved; GetCursorPos(&saved);

    t0 = Now();
    double nextFrame = 0, nextTick = 1.0, downTime = 0, last = 0;
    int counter = 0, landed = 0, missed = 0, cancelled = 0, lost = 0;
    const int cx = 520, cy = 390;
    for (;;) {
        const double t = Now() - t0;
        if (t >= 10) break;
        if (GetForegroundWindow() != w) { lost++; break; }
        const bool menu = t >= 5 && t < 8;
        HCURSOR want = !menu ? blank : t < 6.5 ? arrow : custom;
        if (want != current) { current = want; SetCursor(current); }
        if (menu) SetCursorPos(cx - 150, cy - 100);
        else if (t >= nextFrame) { SetCursorPos(cx, cy); if (flick) SetCursorPos(cx + 40, cy); nextFrame = t + 1.0 / 60; }
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        if (isDown && t >= 1 && t < 5) downTime += t - last;
        last = t;
        while (t >= nextTick) {
            const bool game = nextTick < 5 || nextTick >= 8;
            const bool onTarget = int(nextTick * 1000) % 500 < 400;
            if (counter > 0) counter--;
            for (; pending > 0; --pending) {
                if (!game) continue;
                if (counter > 0) { cancelled++; continue; }
                if (onTarget) landed++; else { counter = 10; missed++; }
            }
            if (!isDown) counter = 0;
            nextTick += 0.05;
        }
        Sleep(1);
    }
    SetCursorPos(saved.x, saved.y);
    int play = 0, menuClicks = 0, again = 0, peak = 0;
    for (size_t i = 0; i < presses.size(); ++i) {
        const double p = presses[i];
        if (p >= 1 && p < 5) play++;
        if (p >= 5.1 && p < 8) menuClicks++;
        if (p >= 8) again++;
        int c = 0; for (size_t j = i; j < presses.size() && presses[j] - p < 1.0; ++j) c++;
        if (c > peak) peak = c;
    }
    printf("CPS %.1f | golpes dados %d, al aire %d, cancelados %d | boton pulsado %.0f%% | en menu %d | al volver %.1f CPS | max/s %d%s\n",
           play / 4.0, landed, missed, cancelled, 100 * downTime / 4, menuClicks, again / 2.0, peak, lost ? " | PERDIO FOCO" : "");
    return 0;
}

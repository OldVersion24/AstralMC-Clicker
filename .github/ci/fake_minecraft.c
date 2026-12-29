// Prueba automatica: una ventana que se comporta como Minecraft para el clicker.
//  - clase de ventana "Minecraft" y es la ventana activa (_NET_ACTIVE_WINDOW)
//  - "jugando": cursor oculto y recolocado en el centro, como hace el juego
//  - "menu abierto": cursor normal y libre
//  - mantiene el boton izquierdo pulsado todo el tiempo, como un jugador
//  - imita el bloqueo de golpes de 1.8.9: un clic al aire bloquea los golpes 10 ticks
//    (0.5 s), y el bloqueo se borra en cada tick en que el boton esta suelto
// Uso: fake_minecraft click | mine
//   click: se espera que autoclique (pelea)
//   mine:  se espera que autoclique y ademas deje el boton pulsado (romper bloques)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/cursorfont.h>
#include <X11/extensions/XTest.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <poll.h>

static double now(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

int main(int argc, char** argv) {
    const int mineMode = argc > 1 && strcmp(argv[1], "mine") == 0;
    Display* d = XOpenDisplay(NULL);
    if (!d) { fprintf(stderr, "sin display\n"); return 2; }
    Window root = DefaultRootWindow(d);
    const int W = 400, H = 300;
    Window w = XCreateSimpleWindow(d, root, 600, 50, W, H, 0, 0, 0x335533);
    XClassHint ch = { "minecraft", "Minecraft" };
    XSetClassHint(d, w, &ch);
    XSelectInput(d, w, ButtonPressMask | ButtonReleaseMask);
    XMapRaised(d, w);
    XChangeProperty(d, root, XInternAtom(d, "_NET_ACTIVE_WINDOW", False), XA_WINDOW, 32,
                    PropModeReplace, (unsigned char*)&w, 1);

    char zero = 0;
    Pixmap pm = XCreateBitmapFromData(d, w, &zero, 1, 1);
    XColor black = { 0 };
    Cursor blank = XCreatePixmapCursor(d, pm, pm, &black, &black, 0, 0);
    Cursor arrow = XCreateFontCursor(d, XC_left_ptr);
    XWarpPointer(d, None, w, 0, 0, 0, 0, W / 2, H / 2);
    XSync(d, False);

    // El "jugador" pulsa y mantiene el boton izquierdo (otro dispositivo, como un raton real).
    XTestFakeButtonEvent(d, 1, True, CurrentTime);
    XSync(d, False);

    // Fases: 0-1 s calentar, 1-5 s jugando, 5-7 s menu abierto, 7-9 s jugando otra vez
    const double t0 = now();
    int phaseClicks[4] = { 0 }, maxPerSecond = 0;
    double times[4096]; int n = 0;
    int lastPhase = -1;
    int isDown = 0; double downSince = 0, downTime1 = 0;   // tiempo con el boton pulsado en la fase 1
    // Simulacion de ticks de Minecraft 1.8.9 (20 por segundo)
    double nextTick = 1.0;
    int pendingPresses = 0, leftClickCounter = 0;
    int landed = 0, missed = 0, cancelled = 0;
    struct pollfd pfd = { ConnectionNumber(d), POLLIN, 0 };

    for (;;) {
        const double t = now() - t0;
        if (t > 9.0) break;
        const int phase = t < 1 ? 0 : t < 5 ? 1 : t < 7 ? 2 : 3;
        const int inGame = phase != 2;
        if (phase != lastPhase) {
            XDefineCursor(d, w, inGame ? blank : arrow);
            if (!inGame) XWarpPointer(d, None, w, 0, 0, 0, 0, 40, 40);
            if (phase == 1 && isDown) downSince = t;
            if (lastPhase == 1 && isDown) downTime1 += t - (downSince > 1.0 ? downSince : 1.0);
            lastPhase = phase;
            printf("t=%.1fs fase %d (%s)\n", t, phase, inGame ? "jugando" : "menu abierto");
        }
        if (inGame) XWarpPointer(d, None, w, 0, 0, 0, 0, W / 2, H / 2);
        XFlush(d);

        // Tick: como Minecraft.runTick() de 1.8.9. Apunta al rival el 80% del tiempo
        // (400 ms de cada 500 ms) y el resto al aire.
        while (t >= nextTick) {
            const int counting = (nextTick >= 1.0 && nextTick < 5.0) || nextTick >= 7.0;
            const int onTarget = ((int)(nextTick * 1000) % 500) < 400;
            if (leftClickCounter > 0) leftClickCounter--;
            for (; pendingPresses > 0; --pendingPresses) {
                if (leftClickCounter > 0) { if (counting) cancelled++; continue; }   // golpe cancelado
                if (onTarget) { if (counting) landed++; }
                else { leftClickCounter = 10; if (counting) missed++; }              // clic al aire
            }
            if (!isDown) leftClickCounter = 0;   // boton suelto: se borra el bloqueo
            nextTick += 0.05;
        }

        while (XPending(d)) {
            XEvent e; XNextEvent(d, &e);
            if (e.xbutton.button != Button1) continue;
            const double tc = now() - t0;
            const int p = tc < 1 ? 0 : tc < 5 ? 1 : tc < 7 ? 2 : 3;
            if (e.type == ButtonPress) {
                phaseClicks[p]++;
                pendingPresses++;
                if (n < 4096) times[n++] = tc;
                if (!isDown) { isDown = 1; downSince = tc; }
            } else if (e.type == ButtonRelease) {
                if (isDown && p == 1) downTime1 += tc - (downSince > 1.0 ? downSince : 1.0);
                isDown = 0;
            }
        }
        poll(&pfd, 1, 2);
    }
    XTestFakeButtonEvent(d, 1, False, CurrentTime);
    XSync(d, False);

    for (int i = 0; i < n; ++i) {
        if (times[i] < 0.5) continue;   // la pulsacion inicial del "jugador" no cuenta
        int c = 0;
        for (int j = i; j < n && times[j] - times[i] < 1.0; ++j) c++;
        if (c > maxPerSecond) maxPerSecond = c;
    }
    int menuLate = 0;
    for (int i = 0; i < n; ++i) if (times[i] >= 5.1 && times[i] < 7.0) menuLate++;
    const double downPct = 100.0 * downTime1 / 4.0;

    const int attacks = landed + missed + cancelled;
    const double cancelPct = attacks ? 100.0 * cancelled / attacks : 0;
    printf("modo esperado: %s\n", mineMode ? "romper bloques (autoclicar con el boton pulsado)" : "pelea (autoclicar)");
    printf("golpes: %d dados, %d al aire, %d cancelados por el bloqueo de 1.8.9 (%.0f%%)\n", landed, missed, cancelled, cancelPct);
    printf("clics jugando (1-5 s): %d  -> %.1f CPS\n", phaseClicks[1], phaseClicks[1] / 4.0);
    printf("boton pulsado jugando: %.0f%% del tiempo\n", downPct);
    printf("clics con menu abierto (5.1-7 s): %d\n", menuLate);
    printf("clics jugando otra vez (7-9 s): %d\n", phaseClicks[3]);
    printf("maximo en cualquier segundo: %d\n", maxPerSecond);

    int ok = 1;
    if (maxPerSecond > 16) { printf("FALLO: mas de 16 clics en un segundo\n"); ok = 0; }
    if (menuLate > 0)      { printf("FALLO: clica con el menu abierto\n"); ok = 0; }
    if (mineMode) {
        if (phaseClicks[1] < 4 * 12 || phaseClicks[3] < 2 * 12) { printf("FALLO: deja de clicar con la camara quieta\n"); ok = 0; }
        if (downPct < 95) { printf("FALLO: no deja el boton pulsado para romper el bloque\n"); ok = 0; }
    } else {
        if (phaseClicks[1] < 4 * 12) { printf("FALLO: muy pocos clics jugando\n"); ok = 0; }
        if (phaseClicks[3] < 2 * 12) { printf("FALLO: no vuelve a clicar al cerrar el menu\n"); ok = 0; }
        if (downPct > 50)            { printf("FALLO: deja el boton pulsado entre clics\n"); ok = 0; }
        if (cancelPct > 10)          { printf("FALLO: demasiados golpes cancelados\n"); ok = 0; }
    }
    printf(ok ? "PRUEBA OK\n" : "PRUEBA FALLIDA\n");
    return ok ? 0 : 1;
}

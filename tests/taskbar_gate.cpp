// taskbar_gate — ETT SYNLIGT FÖNSTER UTAN POST I AKTIVITETSFÄLTET, på X11.
//
// Kör:  ./build/tests/taskbar_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll · 77 = ingen X-server, eller
//       en fönsterhanterare utan `_NET_WM_STATE_SKIP_TASKBAR`
//
// Grinden läser `_NET_WM_STATE` med en EGEN X-förbindelse, alltså det
// aktivitetsfältet ser. KDE:s Wayland-väg kan den inte nå (doc/os/linux).
//
//   T1  setShowInTaskbar(false) ger tillståndet vid första visningen
//   T2  …och efter hide() + show(), också utan pumpvarv emellan (WM:en tar
//       bort tillståndet när fönstret döljs)
//   T3  ett fönster bredvid, utan flaggan, har det inte
//   T4  AppWindow::isHideFromTaskbarSupported() svarar ja
//   T5  "alltid överst" och maximeringen överlever också hide() + show(), och
//       restore() ger storleken från före maximeringen — synligt och dolt

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <glaze/glaze.h>

#include <X11/Xatom.h>
#include <X11/Xlib.h>

namespace {

int  g_fails   = 0;
int  g_cases   = 0;
bool g_verbose = false;

void check(bool ok, const char* what)
{
    ++g_cases;
    if (!ok)
        ++g_fails;
    if (!ok || g_verbose)
        std::printf("  %s  %s\n", ok ? "ok  " : "FEL ", what);
}

struct Fonster : glaze::AppWindow {
    using AppWindow::AppWindow;
};

::Window sök(Display* d, ::Window w, const char* titel)
{
    char* namn = nullptr;
    bool  den  = XFetchName(d, w, &namn) && namn && std::strcmp(namn, titel) == 0;
    if (namn)
        XFree(namn);
    if (den)
        return w;
    ::Window     rot = 0, förälder = 0, *barn = nullptr, ut = 0;
    unsigned int n = 0;
    if (XQueryTree(d, w, &rot, &förälder, &barn, &n)) {
        for (unsigned int i = 0; i < n && !ut; ++i)
            ut = sök(d, barn[i], titel);
        if (barn)
            XFree(barn);
    }
    return ut;
}

bool harAtom(Display* d, ::Window w, const char* egenskap, const char* atom)
{
    const Atom     mål = XInternAtom(d, atom, False);
    Atom           typ = 0;
    int            fmt = 0;
    unsigned long  n = 0, efter = 0;
    unsigned char* data = nullptr;
    bool           har  = false;
    if (w && XGetWindowProperty(d, w, XInternAtom(d, egenskap, False), 0, 4096, False,
                                XA_ATOM, &typ, &fmt, &n, &efter, &data) == Success &&
        data && typ == XA_ATOM && fmt == 32)
        for (unsigned long i = 0; i < n; ++i)
            har = har || reinterpret_cast<const Atom*>(data)[i] == mål;
    if (data)
        XFree(data);
    return har;
}

constexpr const char* kSkip  = "_NET_WM_STATE_SKIP_TASKBAR";
constexpr const char* kAbove = "_NET_WM_STATE_ABOVE";
constexpr const char* kMax   = "_NET_WM_STATE_MAXIMIZED_VERT";

} // namespace

int main(int argc, char** argv)
{
    g_verbose = argc > 1 && std::strcmp(argv[1], "-v") == 0;
    std::printf("taskbar_gate — utan post i aktivitetsfältet (X11)\n");
    Display* d = XOpenDisplay(nullptr);
    if (!d || !harAtom(d, DefaultRootWindow(d), "_NET_SUPPORTED", kSkip)) {
        std::printf("  --   ingen X-server eller fönsterhanterare med stödet — hoppas över\n");
        return 77;
    }
    ::setenv("GLAZE_LINUX_DRIVER", "x11", 1);
    // Ett främmande fönster kan stängas mitt i vandringen; Xlibs förval avslutar.
    XSetErrorHandler([](Display*, XErrorEvent*) { return 0; });

    Fonster w("taskbar-grind-huvud", 300, 200), v("taskbar-grind-verktyg", 260, 160);
    v.setShowInTaskbar(false);
    const auto har = [&](const char* titel, const char* atom = kSkip) {
        return harAtom(d, sök(d, DefaultRootWindow(d), titel), "_NET_WM_STATE", atom);
    };
    const auto synlig = [&] {
        XWindowAttributes a{};
        const ::Window x = sök(d, DefaultRootWindow(d), "taskbar-grind-verktyg");
        return x && XGetWindowAttributes(d, x, &a) && a.map_state != IsUnmapped;
    };
    const auto normal = [&] {
        const auto k  = v.clientSize();
        const bool ok = int(k.w) == 260 && int(k.h) == 160;
        if (!ok)
            std::printf("  --   storleken är %dx%d\n", int(k.w), int(k.h));
        return ok;
    };
    glaze::Timer t;
    int          steg = 0;
    t.setInterval(400);
    t.onTick = [&] {
        switch (steg++) {
        case 0:
            v.show();
            break;
        case 1:
            check(har("taskbar-grind-verktyg"), "T1: tillståndet vid första visningen");
            check(!har("taskbar-grind-huvud"), "T3: inte på fönstret utan flaggan");
            v.hide();
            break;
        case 2:
            v.show();
            break;
        case 3:
            check(har("taskbar-grind-verktyg"), "T2: …efter hide() + show()");
            v.hide();
            v.show();
            break;
        case 4:
            check(har("taskbar-grind-verktyg"), "T2: …också utan pumpvarv emellan");
            check(glaze::AppWindow::isHideFromTaskbarSupported(), "T4: stödet är läsbart");
            v.setTopmost(true);
            v.maximize();
            break;
        case 6:
            check(v.isMaximized() && v.topmost(), "T5: maximerat och överst");
            v.hide();
            break;
        case 7:
            v.show();
            break;
        case 9:
            check(v.isMaximized() && har("taskbar-grind-verktyg", kMax),
                  "T5: maximerat efter hide() + show()");
            check(v.topmost() && har("taskbar-grind-verktyg", kAbove),
                  "T5: överst efter hide() + show()");
            check(har("taskbar-grind-verktyg", kSkip), "T5: …och fortfarande utan post");
            v.restore();
            break;
        case 11:
            check(!v.isMaximized() && normal(), "T5: restore() ger storleken från före");
            v.maximize();
            break;
        case 13:
            v.hide();
            v.restore();
            break;
        case 14:
            check(!v.isMaximized() && !synlig(),
                  "T5: restore() dolt visar inte fönstret");
            v.show();
            break;
        case 16:
            check(!v.isMaximized() && normal(), "T5: …och det visas i sin normala storlek");
            v.close();
            w.close();
            break;
        }
    };
    t.start();
    w.run();
    XCloseDisplay(d);
    std::printf("%s  %d fall, %d fel\n", g_fails ? "FEL " : "OK  ", g_cases, g_fails);
    return g_fails || g_cases != 12 ? 1 : 0;
}

// fullscreen_gate — HELSKÄRMEN (`AppWindow::setFullscreen`).
//
// Kör:  ./build/tests/fullscreen_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll · 77 = ingen skärm, eller en
//       fönsterhanterare utan helskärm (ctest räknar den som SKIPPED)
//
// Fönstren SYNS, för helskärm finns bara på riktiga ytor. På Linux kör grinden
// sig själv en gång per drivrutin.
//
//   F1   in: hela skärmen, namnlist och programikon borta, och `geometry()`
//        är normalrutan
//   F2   ut: samma storlek (och plats, där fönster har en), namnlisten
//        tillbaka — tre rundor utan drift
//   F3   ur maximerat och tillbaka till maximerat, sedan normalstorleken
//   F4   maximize()/restore() i helskärm byter läget under
//   F5   start: före show(), i onLoad, dold — utgången ger den begärda storleken
//   F6   hide() + show(), och ett byte medan fönstret är dolt
//   F7   statusraden dold i helskärm ändrar inte innehållsstorleken efteråt,
//        och setContentSize i helskärm gäller när den lämnas
//   F8   ett fönster med fast storlek, och ett som följer innehållet
//   F9   en menyrad i namnlisten får en egen rad och går tillbaka
//   F10  stängt i helskärm: kortet, och nästa öppning är normal
//   F11  användarskalan byts i helskärm
//   F12  en meny och en modal dialog ovanpå
//   F13  X11: en annan klient växlar läget
//   F14  en händelse per byte, också när event() äter den
//   F15  en popup och ett offscreen-fönster blir aldrig helskärm
//
// SABOTAGE som ska fälla: `fullscreenHold_` borta (F7), gränserna inte lyfta
// (F8), skärmens storlek sparad som normalruta (F2), en tappad vidarebefordran
// i fönsterproxyn (F1).

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <gfx/platform.h>
#include <glaze/glaze.h>

#if defined(__linux__)
#include <sys/wait.h>

#include <X11/Xlib.h>
#undef None
#endif

namespace {

int         g_fails   = 0;
int         g_cases   = 0;
bool        g_verbose = false;
std::string g_drv;

void check(bool ok, const std::string& what, const std::string& fick = "")
{
    ++g_cases;
    if (!ok)
        ++g_fails;
    if (!ok || g_verbose)
        std::printf("  %s  %s%s%s%s\n", ok ? "ok " : "FEL", g_drv.c_str(),
                    what.c_str(), fick.empty() ? "" : " — fick ", fick.c_str());
}

struct Fonster : glaze::AppWindow {
    Fonster(const char* titel, int b, int h,
            gfx::Chrome c = gfx::Chrome::Custom)
        : AppWindow(titel, b, h, c)
    {
    }
    int  byten = 0;
    bool äter  = false;
    bool event(const gfx::Event& e) override
    {
        if (e.type != gfx::EventType::WindowFullscreenChanged)
            return false;
        ++byten;
        return äter;
    }
    std::string mått()
    {
        const auto k = clientSize();
        const auto g = geometry();
        char       b[160];
        std::snprintf(b, sizeof b, "%dx%d, ruta %d,%d %dx%d %s%s", int(k.w),
                      int(k.h), g.x, g.y, g.width, g.height,
                      isMaximized() ? "max " : "", isFullscreen() ? "hel" : "");
        return b;
    }
    bool är(int b, int h)
    {
        const auto k = clientSize();
        return std::abs(int(k.w) - b) <= 1 && std::abs(int(k.h) - h) <= 1;
    }
    bool ruta(int b, int h)
    {
        const auto g = geometry();
        return std::abs(g.width - b) <= 1 && std::abs(g.height - h) <= 1;
    }
    bool stor() { return clientSize().w > 800 && isFullscreen(); }
    bool normal(int b, int h) { return !isFullscreen() && är(b, h); }
};

// STEGEN: gör något, vänta tills villkoret håller, låt läget sätta sig och
// kontrollera. En skymd yta på Linux presenterar ned till en bild i sekunden.
constexpr std::uint64_t kTak  = 6000;
constexpr std::uint64_t kLugn = 150;

struct Steg {
    std::function<void()> gör;
    std::function<bool()> klart;
    std::function<void()> kolla;
};

class Kedja {
public:
    std::vector<Steg> steg;
    void kör(std::function<void()> slut)
    {
        slut_ = std::move(slut);
        nästa();
    }

private:
    void nästa()
    {
        if (i_ >= steg.size()) {
            slut_();
            return;
        }
        steg[i_].gör();
        tak_ = gfx::ticksMs() + kTak;
        vänta(0);
    }
    void vänta(std::uint64_t sedan)
    {
        const std::uint64_t nu = gfx::ticksMs();
        if (!steg[i_].klart())
            sedan = 0;
        else if (!sedan)
            sedan = nu;
        if ((sedan && nu - sedan >= kLugn) || nu >= tak_) {
            steg[i_++].kolla();
            nästa();
            return;
        }
        glaze::app().post([this, sedan] { vänta(sedan); });
    }
    std::function<void()> slut_;
    std::size_t           i_   = 0;
    std::uint64_t         tak_ = 0;
};

#if defined(__linux__)
::Window sök(Display* d, ::Window w, const char* titel)
{
    char*      namn = nullptr;
    const bool den  = XFetchName(d, w, &namn) && namn && !std::strcmp(namn, titel);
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

// Ett fönsterhanterarprogram (wmctrl) växlar läget åt användaren.
void växlaUtifrån(const char* titel)
{
    Display* d = XOpenDisplay(nullptr);
    if (!d)
        return;
    XSetErrorHandler([](Display*, XErrorEvent*) { return 0; });
    if (const ::Window w = sök(d, DefaultRootWindow(d), titel)) {
        XEvent e{};
        e.xclient.type         = ClientMessage;
        e.xclient.window       = w;
        e.xclient.message_type = XInternAtom(d, "_NET_WM_STATE", False);
        e.xclient.format       = 32;
        e.xclient.data.l[0]    = 2;   // växla
        e.xclient.data.l[1]    =
            long(XInternAtom(d, "_NET_WM_STATE_FULLSCREEN", False));
        e.xclient.data.l[3] = 2;      // ett verktyg, inte appen själv
        XSendEvent(d, DefaultRootWindow(d), False,
                   SubstructureRedirectMask | SubstructureNotifyMask, &e);
    }
    XCloseDisplay(d);
}
#endif

int prov()
{
    Fonster w("helskarm-grind", 420, 300);
    w.statusBar.show();
    Kedja      k;
    const auto till = [&k](std::function<void()> g, std::function<bool()> v,
                           std::function<void()> c) {
        k.steg.push_back({std::move(g), std::move(v), std::move(c)});
    };
    const auto gäller = [&w] { return w.normal(420, 300); };
    bool       finns  = true;
    int        x0 = 0, y0 = 0;

    for (int runda = 0; runda < 3; ++runda) {
        till(
            [&, runda] {
                if (!runda) {
                    x0 = w.geometry().x;
                    y0 = w.geometry().y;
                }
                w.setFullscreen(true);
            },
            [&] { return w.stor(); },
            [&, runda] {
                if (!runda && !w.isFullscreen()) {
                    finns = false;
                    return;
                }
                check(w.stor() && !w.topBar.isVisible() &&
                          w.appIcon.actualSize().h <= 0.0f &&
                          w.contentSize().h > 0 && w.ruta(420, 300),
                      "F1 hela skärmen, utan namnlist och ikon, rutan under kvar",
                      w.mått());
                const auto s = gfx::screens();
                if (s.size() == 1)
                    check(std::abs(w.clientSize().w * s[0].scale -
                                   s[0].bounds.w) < 2.0f &&
                              std::abs(w.clientSize().h * s[0].scale -
                                       s[0].bounds.h) < 2.0f,
                          "F1 ytan är skärmens", w.mått());
                check(w.byten == runda * 2 + 1, "F14 en händelse vid ingången",
                      std::to_string(w.byten));
            });
        till([&] { w.setFullscreen(false); }, gäller,
             [&, runda] {
                 const auto g = w.geometry();
                 check(w.normal(420, 300) && w.topBar.isVisible() &&
                           w.ruta(420, 300) &&
                           (!g.hasPosition || (std::abs(g.x - x0) <= 1 &&
                                               std::abs(g.y - y0) <= 1)),
                       "F2 tillbaka: storleken, platsen och namnlisten", w.mått());
                 check(w.byten == runda * 2 + 2, "F14 en händelse vid utgången",
                       std::to_string(w.byten));
             });
    }
    // F3 — ur maximerat.
    till([&] { w.maximize(); }, [&] { return w.isMaximized() && !w.är(420, 300); },
         [&] { check(w.isMaximized(), "F3 (fixturen) maximerat", w.mått()); });
    till([&] { w.setFullscreen(true); }, [&] { return w.stor(); },
         [&] {
             check(w.stor() && w.isMaximized() && w.ruta(420, 300),
                   "F3 maximerat ligger kvar under", w.mått());
         });
    till([&] { w.setFullscreen(false); }, [&] { return !w.isFullscreen(); },
         [&] {
             check(!w.isFullscreen() && w.isMaximized() && w.topBar.isVisible(),
                   "F3 tillbaka till maximerat", w.mått());
         });
    till([&] { w.restore(); }, gäller,
         [&] {
             check(w.normal(420, 300) && !w.isMaximized(),
                   "F3 …och till normalstorleken", w.mått());
         });
    // F4 — läget under bytt i helskärm.
    till([&] { w.setFullscreen(true); }, [&] { return w.stor(); }, [] {});
    till([&] { w.maximize(); }, [&] { return w.isMaximized(); },
         [&] {
             check(w.stor() && w.isMaximized(),
                   "F4 maximize() i helskärm lämnar den inte", w.mått());
         });
    till([&] { w.restore(); }, [&] { return !w.isMaximized(); },
         [&] {
             check(w.stor() && !w.isMaximized(), "F4 restore() inte heller",
                   w.mått());
         });
    till([&] { w.setFullscreen(false); }, gäller,
         [&] { check(w.normal(420, 300), "F4 ut till det sista läget", w.mått()); });
    // F6 — dolt.
    till([&] { w.setFullscreen(true); }, [&] { return w.stor(); }, [] {});
    till([&] { w.hide(); }, [&] { return w.isHidden(); }, [] {});
    till([&] { w.show(); }, [&] { return w.stor(); },
         [&] { check(w.stor(), "F6 helskärmen består genom hide()", w.mått()); });
    till([&] { w.hide(); }, [&] { return w.isHidden(); },
         [&] { w.setFullscreen(false); });
    till([&] { w.show(); }, gäller,
         [&] {
             check(w.normal(420, 300) && w.topBar.isVisible(),
                   "F6 av medan det var dolt", w.mått());
         });
    till([&] { w.hide(); }, [&] { return w.isHidden(); },
         [&] { w.setFullscreen(true); });
    till([&] { w.show(); }, [&] { return w.stor(); },
         [&] {
             check(w.stor() && !w.topBar.isVisible(), "F6 på medan det var dolt",
                   w.mått());
         });
    till([&] { w.setFullscreen(false); }, gäller, [] {});
    // F7 — innehållsstorleken.
    till([&] { w.setContentSize(400, 260); }, [&] { return w.contentSize().h == 260; },
         [&] { w.setFullscreen(true); });
    till([] {}, [&] { return w.stor(); }, [&] { w.statusBar.hide(); });
    till([&] { w.setFullscreen(false); },
         [&] { return !w.isFullscreen() && w.contentSize().h == 260; },
         [&] {
             check(w.contentSize().w == 400 && w.contentSize().h == 260,
                   "F7 statusraden dold i helskärm — innehållsytan står still",
                   std::to_string(w.contentSize().w) + "x" +
                       std::to_string(w.contentSize().h));
             w.setFullscreen(true);
         });
    till([] {}, [&] { return w.stor(); }, [&] { w.setContentSize(500, 320); });
    till([&] { w.setFullscreen(false); },
         [&] { return !w.isFullscreen() && w.contentSize().w == 500; },
         [&] {
             check(w.contentSize().w == 500 && w.contentSize().h == 320,
                   "F7 setContentSize i helskärm gäller när den lämnas",
                   std::to_string(w.contentSize().w) + "x" +
                       std::to_string(w.contentSize().h));
             w.setClientSize(420, 300);
         });
    // F9 — menyraden.
    till([&] {
        w.menuBar.addMenu("Arkiv").addItem("Ny");
        w.menuBar.setInTitleBar(true);
        w.menuBar.show();
    }, [&] { return w.menuBar.parent() == &w.topBar && gäller(); },
         [&] { check(w.menuBar.parent() == &w.topBar, "F9 (fixturen) i namnlisten"); });
    till([&] { w.setFullscreen(true); },
         [&] { return w.stor() && w.menuBar.parent() == &w.root(); },
         [&] {
             check(w.menuBar.parent() == &w.root() && w.menuBar.isVisible() &&
                       w.menuBar.actualSize().h > 0.0f,
                   "F9 en egen rad i helskärm");
         });
    till([&] { w.setFullscreen(false); },
         [&] { return gäller() && w.menuBar.parent() == &w.topBar; },
         [&] { check(w.menuBar.parent() == &w.topBar, "F9 …och tillbaka"); });
    // F11 — användarskalan.
    till([&] { w.setFullscreen(true); }, [&] { return w.stor(); },
         [&] { glaze::app().setUserScale(1.25f); });
    till([&] { w.setFullscreen(false); }, gäller,
         [&] {
             check(w.normal(420, 300), "F11 den logiska storleken består",
                   w.mått());
             glaze::app().setUserScale(1.0f);
         });
    till([] {}, gäller,
         [&] { check(w.normal(420, 300), "F11 …och skalan tillbaka", w.mått()); });
    // F12 — ovanpå.
    glaze::Menu meny;
    meny.addItem("Ett");
    Fonster dialog("helskarm-dialog", 200, 120);
    dialog.setModal(true);
    till([&] { w.setFullscreen(true); }, [&] { return w.stor(); },
         [&] { meny.popupAt(w.root(), 200, 200); });
    till([] {}, [&] { return meny.isOpen(); },
         [&] {
             check(meny.isOpen() && w.stor(), "F12 en meny öppnas i helskärm");
             meny.close();
         });
    till([] {}, [&] { return !meny.isOpen(); },
         [&] {
             dialog.onShow = [&dialog] {
                 glaze::app().post([&dialog] {
                     dialog.closeWithResult(glaze::DialogResult::OK);
                 });
             };
             const glaze::DialogResult r = dialog.run(w);
             check(r == glaze::DialogResult::OK && w.isFullscreen(),
                   "F12 en modal dialog ovanpå, och fönstret är kvar i helskärm",
                   w.mått());
         });
    // F14 — kroken äter händelsen.
    till([&] {
        w.äter = true;
        w.setFullscreen(false);
    }, gäller,
         [&] {
             check(w.normal(420, 300) && w.topBar.isVisible(),
                   "F14 en krok som äter händelsen lämnar inget halvvägs",
                   w.mått());
             w.äter = false;
         });
#if defined(__linux__)
    if (std::getenv("GLAZE_LINUX_DRIVER") &&
        !std::strcmp(std::getenv("GLAZE_LINUX_DRIVER"), "x11")) {
        till([] { växlaUtifrån("helskarm-grind"); }, [&] { return w.stor(); },
             [&] {
                 check(w.stor() && !w.topBar.isVisible(),
                       "F13 en annan klient slår på helskärmen", w.mått());
             });
        till([] { växlaUtifrån("helskarm-grind"); }, gäller,
             [&] {
                 check(w.normal(420, 300) && w.topBar.isVisible(),
                       "F13 …och av", w.mått());
             });
    }
#endif
    // F5 — starterna, i egna fönster.
    Fonster före("helskarm-fore", 380, 240), ladd("helskarm-load", 380, 240),
        dold("helskarm-dold", 380, 240);
    före.setFullscreen(true);
    ladd.onLoad = [&ladd] { ladd.setFullscreen(true); };
    dold.setFullscreen(true);
    dold.hide();
    struct Start {
        Fonster*    f;
        const char* namn;
    };
    for (const Start s : {Start{&före, "före show()"}, Start{&ladd, "i onLoad"},
                          Start{&dold, "med dold start"}}) {
        till([s] {
            s.f->show();
            if (s.f->isHidden())
                s.f->show();
        }, [s] { return s.f->stor(); },
             [s] {
                 check(s.f->stor() && !s.f->topBar.isVisible(),
                       std::string("F5 start ") + s.namn, s.f->mått());
             });
        till([s] { s.f->setFullscreen(false); }, [s] { return s.f->normal(380, 240); },
             [s] {
                 check(s.f->normal(380, 240) && s.f->topBar.isVisible(),
                       std::string("F5 …och ut till den begärda storleken, ") +
                           s.namn,
                       s.f->mått());
                 s.f->setFullscreen(true);
             });
    }
    // F10 — stängt i helskärm.
    till([] {}, [&] { return dold.stor(); }, [&] { dold.close(); });
    till([] {}, [&] { return !dold.isOpen(); },
         [&] {
             check(dold.isFullscreen() && dold.ruta(380, 240),
                   "F10 kortet: helskärm, och rutan under", dold.mått());
             dold.setFullscreen(false);
         });
    till([&] { dold.show(); }, [&] { return dold.normal(380, 240); },
         [&] {
             check(dold.normal(380, 240) && dold.topBar.isVisible(),
                   "F10 nästa öppning är normal", dold.mått());
             dold.close();
             före.close();
             ladd.close();
         });
    // F8 — fast storlek och ett fönster som följer innehållet.
    Fonster      fast("helskarm-fast", 360, 220), följer("helskarm-foljer", 0, 0);
    glaze::Panel yta;
    fast.setMinimumSize(360, 220);
    fast.setMaximumSize(360, 220);
    yta.width  = 300;
    yta.height = 180;
    följer.root().adopt(yta);
    följer.setSizeToContent(glaze::SizeToContent::WidthAndHeight);
    int fb = 0, fh = 0;
    for (Fonster* f : {&fast, &följer}) {
        till([f] { f->show(); }, [f] { return f->clientSize().w >= 300; },
             [&fb, &fh, f] {
                 fb = int(f->clientSize().w);
                 fh = int(f->clientSize().h);
             });
        till([f] { f->setFullscreen(true); }, [f] { return f->stor(); },
             [f] {
                 check(f->stor(), "F8 gränserna håller inte emot: " + f->title(),
                       f->mått());
             });
        till([f] { f->setFullscreen(false); },
             [&fb, &fh, f] { return f->normal(fb, fh); },
             [&fb, &fh, f] {
                 check(f->normal(fb, fh), "F8 …och gäller igen: " + f->title(),
                       f->mått());
                 f->close();
             });
    }
    // F15 — aldrig.
    Fonster popup("helskarm-popup", 120, 80, gfx::Chrome::None),
        utanför("helskarm-offscreen", 300, 200);
    popup.setPopup(true);
    popup.setFullscreen(true);
    utanför.setOffscreen(true);
    utanför.setFullscreen(true);
    till([&] {
        popup.setPopupAnchor({50, 50, 1, 1});
        popup.show(w);
        utanför.show();
    }, [&] { return popup.isOpen() && utanför.isOpen(); },
         [&] {
             check(!popup.isFullscreen() && popup.är(120, 80),
                   "F15 en popup blir aldrig helskärm", popup.mått());
             check(!utanför.isFullscreen() && utanför.är(300, 200) &&
                       utanför.topBar.isVisible(),
                   "F15 ett offscreen-fönster inte heller", utanför.mått());
             popup.close();
             utanför.close();
         });

    bool kördes = false;
    till([] {}, [&] { return w.isOpen(); }, [] {});
    // Första steget väntar in fönstret.
    k.steg.insert(k.steg.begin(), k.steg.back());
    k.steg.pop_back();
    glaze::app().post([&] {
        kördes = true;
        k.kör([&] { w.close(); });
    });
    w.run();
    if (!kördes || !finns) {
        std::printf("  --   %singen skärm med helskärm — hoppas över\n",
                    g_drv.c_str());
        return 77;
    }
    std::printf("%s  %s%d fall, %d fel\n", g_fails ? "FEL " : "OK  ",
                g_drv.c_str(), g_cases, g_fails);
    return g_fails ? 1 : 0;
}

} // namespace

int main(int argc, char** argv)
{
    g_verbose = argc > 1 && std::strcmp(argv[1], "-v") == 0;
#if defined(__linux__)
    if (const char* d = std::getenv("GLAZE_FULLSCREEN_BARN")) {
        g_drv = std::string(d) + ": ";
        return prov();
    }
    std::printf("fullscreen_gate — helskärmen\n");
    std::fflush(stdout);
    const struct {
        const char *drv, *session;
    } alla[] = {{"wayland", "WAYLAND_DISPLAY"}, {"x11", "DISPLAY"}};
    int körda = 0, fel = 0;
    for (const auto& a : alla) {
        if (!std::getenv(a.session))
            continue;
        ::setenv("GLAZE_LINUX_DRIVER", a.drv, 1);
        ::setenv("GLAZE_FULLSCREEN_BARN", a.drv, 1);
        const std::string kmd =
            "'" + std::string(argv[0]) + "'" + (g_verbose ? " -v" : "");
        const int svar = std::system(kmd.c_str());
        const int kod  = WIFEXITED(svar) ? WEXITSTATUS(svar) : 1;
        körda += kod != 77;
        fel += kod != 77 && kod != 0;
    }
    return fel ? 1 : körda ? 0 : 77;
#else
    std::printf("fullscreen_gate — helskärmen\n");
    return prov();
#endif
}

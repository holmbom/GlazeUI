// remap_gate — ÅTER-VISNINGEN på Wayland: hide() + show() ger SAMMA fönster.
//
// Kör:  ./build/tests/remap_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll · 77 = ingen Wayland-session
//       (ctest räknar den som SKIPPED, aldrig grön)
//
// Ett dolt fönster har INGEN xdg_toplevel, och en ny bär ingenting. Grinden
// kör sig själv som barn med WAYLAND_DEBUG=1 och läser det kompositören
// faktiskt fick — skrivbordets syn på fönstret går inte att fråga om.
//
//   R1  storleken är densamma efter tre rundor, både den appen får och
//       geometrin kompositören får (den växte 2 × storleksmarginalen per runda)
//   R2  titeln och app_id skickas om efter varje omappning
//   R3  ett ägt fönster får tillbaka sin förälder — när det självt visas igen,
//       och när bara ÄGAREN varit dold
//   R4  ett maximerat fönster kommer tillbaka maximerat, och ett läge ändrat
//       medan fönstret var dolt gäller när det visas
//   R5  40 hide() + show() i samma pumpvarv — alltså gömt innan det ritats:
//       ingen tidsgräns (1 s frysning per runda), inget protokollfel
//   R6  ett dolt fönster har ingen levande xdg_toplevel (skrivbordet räknar
//       fönstret från den) — efter hide() och vid en dold start
//   R7  hide() med en öppen meny: menyn stängs, inget protokollfel (R0)
//   R8  maximerad start (före show()) och maximize() i onLoad: maximerat när
//       det visas, och redan den FÖRSTA onResize har den storleken
//   R9  en meny som öppnas medan fönstret är dolt visas med det
//
// Fönstren SYNS i någon sekund: en omappning finns bara på riktiga ytor.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <glaze/glaze.h>

namespace {

int  g_fails   = 0;
int  g_cases   = 0;
bool g_verbose = false;

void check(bool ok, const char* what, const std::string& fick = "")
{
    ++g_cases;
    if (!ok)
        ++g_fails;
    if (!ok || g_verbose)
        std::printf("  %s  %s%s%s\n", ok ? "ok  " : "FEL ", what,
                    fick.empty() ? "" : " — fick ", fick.c_str());
}

struct Fonster : glaze::AppWindow {
    using AppWindow::AppWindow;
};

// BARNET: skriver sitt läge på stderr, mellan protokollraderna.
int barn()
{
    glaze::setAppId("se.glazeui.remap");
    Fonster      w("huvud", 300, 200), b("dialog", 260, 160), d("dold", 260, 160);
    Fonster    maxStart("max-start", 280, 180), maxLoad("max-load", 280, 180);
    const auto följ = [](Fonster& f, const char* namn) {
        f.root().onResize = [namn](glaze::Widget* s, glaze::ResizeArgs& e) {
            if (e.first)
                std::fprintf(stderr, "GRIND %s %s\n", namn,
                             s->actualSize().w > 600.0f ? "stor" : "liten");
        };
    };
    glaze::Button knapp;
    w.root().adopt(knapp);
    glaze::Menu meny;
    meny.addItem("Ett");
    glaze::Timer t;
    int          steg = 0;
    const auto   läge = [&](const char* s) {
        const auto k = w.clientSize();
        std::fprintf(stderr, "GRIND %s %dx%d %s\n", s, int(k.w), int(k.h),
                     w.isMaximized() ? "max" : "normal");
    };
    t.setInterval(150);
    t.onTick = [&] {
        const int s = steg++;
        if (s == 0) {
            d.hide();
            d.show();
            std::fprintf(stderr, "GRIND dold-start\n");
            b.show(w);
        } else if (s <= 6) {   // tre rundor med båda fönstren
            if (s % 2) {
                b.hide();
                w.hide();
                std::fprintf(stderr, "GRIND dolda-%d\n", s);
            } else {
                w.show();
                b.show(w);
            }
        } else if (s == 7) {
            läge("rundor");
            std::fprintf(stderr, "GRIND agaren\n");
            w.hide();
        } else if (s == 8) {
            w.show();
        } else if (s == 9) {
            std::fprintf(stderr, "GRIND max\n");
            w.maximize();
        } else if (s == 11) {
            w.hide();
        } else if (s == 12) {
            w.show();
        } else if (s == 14) {
            läge("max-igen");
            w.hide();
            w.restore();
        } else if (s == 15) {
            w.show();
        } else if (s == 17) {
            läge("dolt-normal");
            for (int i = 0; i < 40; ++i) {
                w.hide();
                w.show();
            }
        } else if (s == 19) {
            läge("snabb");
            meny.popupAt(knapp, 20, 60);
        } else if (s == 20) {
            std::fprintf(stderr, "GRIND meny-fore %d\n", meny.isOpen());
            w.hide();
        } else if (s == 21) {
            std::fprintf(stderr, "GRIND meny-efter %d\n", meny.isOpen());
            meny.popupAt(knapp, 20, 60);
            std::fprintf(stderr, "GRIND meny-dold %d\n", meny.isOpen());
            w.show();
        } else if (s == 22) {
            std::fprintf(stderr, "GRIND meny-visad %d\n", meny.isOpen());
            meny.close();
            maxStart.setWindowState(gfx::WindowState::Maximized);
            följ(maxStart, "max-start");
            maxStart.show();
            maxLoad.onLoad = [&] { maxLoad.maximize(); };
            följ(maxLoad, "max-load");
            maxLoad.show();
        } else if (s == 24) {
            std::fprintf(stderr, "GRIND max-lage %d%d\n", maxStart.isMaximized(),
                         maxLoad.isMaximized());
            maxStart.close();
            maxLoad.close();
            d.close();
            w.close();
        }
    };
    t.start();
    return w.run();
}

int antal(const std::string& s, const std::string& vad)
{
    int n = 0;
    for (std::size_t p = s.find(vad); p != std::string::npos;
         p = s.find(vad, p + vad.size()))
        ++n;
    return n;
}

// Levande xdg_toplevel vid en GRIND-rad: skapade minus förstörda. Objektets
// nummer följer på '#' eller '@' beroende på libwaylands version.
int levande(const std::string& s, const std::string& vid)
{
    const std::size_t slut = s.find("GRIND " + vid);
    if (slut == std::string::npos)
        return -1;
    const std::string före = s.substr(0, slut);
    int               n    = antal(före, ".get_toplevel(");
    for (const std::string& namn : {std::string(" xdg_toplevel#"), std::string(" xdg_toplevel@")})
        for (std::size_t p = före.find(namn); p != std::string::npos;
             p = före.find(namn, p + namn.size())) {
            const std::size_t q = före.find_first_not_of("0123456789", p + namn.size());
            if (q != std::string::npos && före.compare(q, 10, ".destroy()") == 0)
                --n;
        }
    return n;
}

// Texten mellan två GRIND-rader.
std::string mellan(const std::string& s, const std::string& a, const std::string& b)
{
    const std::size_t i = s.find("GRIND " + a);
    const std::size_t j = s.find("GRIND " + b);
    return i == std::string::npos || j == std::string::npos || j < i
               ? std::string()
               : s.substr(i, j - i);
}

std::string raden(const std::string& s, const std::string& nyckel)
{
    const std::size_t i = s.find("GRIND " + nyckel + " ");
    return i == std::string::npos ? "(saknas)" : s.substr(i + 6, s.find('\n', i) - i - 6);
}

} // namespace

int main(int argc, char** argv)
{
    if (argc > 1 && std::strcmp(argv[1], "--barn") == 0)
        return barn();
    g_verbose = argc > 1 && std::strcmp(argv[1], "-v") == 0;
    std::printf("remap_gate — åter-visningen på Wayland\n");
    if (!std::getenv("WAYLAND_DISPLAY")) {
        std::printf("  --   ingen Wayland-session — hoppas över\n");
        return 77;
    }
    const std::string cmd = "GLAZE_LINUX_DRIVER=wayland WAYLAND_DEBUG=1 timeout 40 '" +
                            std::string(argv[0]) + "' --barn 2>&1";
    FILE* p = popen(cmd.c_str(), "r");
    if (!p)
        return 1;
    std::string ut;
    char        buf[65536];
    for (std::size_t n; (n = std::fread(buf, 1, sizeof buf, p)) > 0;)
        ut.append(buf, n);
    const int kod = pclose(p);
    // Slutkoden räcker inte: ett protokollfel avslutar appen med 0.
    check(kod == 0 && ut.find("display-fel") == std::string::npos,
          "R0: barnet körde klart utan protokollfel", std::to_string(kod));

    const std::string start = ut.substr(0, ut.find("GRIND rundor"));
    check(raden(ut, "rundor") == "rundor 300x200 normal",
          "R1: storleken appen får efter tre rundor", raden(ut, "rundor"));
    check(antal(start, "set_window_geometry(") > 3 &&
              antal(start, ", 300, 200)") + antal(start, ", 260, 160)") ==
                  antal(start, "set_window_geometry("),
          "R1: …och varje geometri kompositören fick är fönstrets egen");
    int utan = 0, tidig = 0;   // per roll: geometrin saknas, eller före configuren
    for (std::size_t p = start.find(".get_toplevel("); p != std::string::npos;) {
        const std::size_t nästa = start.find(".get_toplevel(", p + 1);
        const std::string roll  = start.substr(p, nästa == std::string::npos
                                                      ? nästa : nästa - p);
        const std::size_t g = roll.find("set_window_geometry(");
        utan += g == std::string::npos;
        tidig += g != std::string::npos && g < roll.find("ack_configure(");
        p = nästa;
    }
    check(utan == 0 && tidig == 0,
          "R1: …skickad på varje roll, efter configuren (förr ignoreras den)",
          std::to_string(utan) + " utan, " + std::to_string(tidig) + " för tidiga");
    check(antal(start, ".set_app_id(\"se.glazeui.remap\")") == 11 &&
              antal(start, ".set_title(\"huvud\")") == 5 &&
              antal(start, ".set_title(\"dialog\")") == 5,
          "R2: titeln och app_id på varje roll — init, första visningen och en "
          "per runda",
          std::to_string(antal(start, ".set_app_id(\"se.glazeui.remap\")")));
    check(antal(start, ".set_parent(xdg_toplevel") >= 4,
          "R3: föräldern skickas om när dialogen visas igen",
          std::to_string(antal(start, ".set_parent(xdg_toplevel")));
    const std::string agaren = mellan(ut, "agaren", "max\n");
    check(antal(agaren, ".set_parent(xdg_toplevel") >= 1,
          "R3: …och när bara ägaren varit dold");
    const std::string maxat = mellan(ut, "max\n", "max-igen");
    check(antal(maxat, ".set_maximized()") == 2 &&
              raden(ut, "max-igen").find(" max") != std::string::npos,
          "R4: maximerat kommer tillbaka maximerat", raden(ut, "max-igen"));
    check(raden(ut, "dolt-normal") == "dolt-normal 300x200 normal",
          "R4: ett läge ändrat medan fönstret var dolt gäller, och appen får "
          "storleken", raden(ut, "dolt-normal"));
    check(raden(ut, "snabb") == "snabb 300x200 normal" &&
              ut.find("ingen configure") == std::string::npos,
          "R5: 40 hide() + show() i följd — ingen tidsgräns", raden(ut, "snabb"));
    check(levande(ut, "dold-start") == 1,
          "R6: en dold start har ingen toplevel (bara huvudfönstrets lever)",
          std::to_string(levande(ut, "dold-start")));
    for (const char* vid : {"dolda-1", "dolda-3", "dolda-5"})
        check(levande(ut, vid) == 0, "R6: …och ingen efter hide()",
              std::to_string(levande(ut, vid)));
    check(raden(ut, "meny-fore") == "meny-fore 1" &&
              raden(ut, "meny-efter") == "meny-efter 0",
          "R7: hide() stänger en öppen meny", raden(ut, "meny-efter"));
    const std::string visad = mellan(ut, "meny-dold", "meny-visad");
    check(raden(ut, "meny-dold") == "meny-dold 1" && antal(visad, ".get_popup(") == 1,
          "R9: en meny öppnad under det dolda fönstret får sin roll när det visas",
          std::to_string(antal(visad, ".get_popup(")));
    check(raden(ut, "max-lage") == "max-lage 11", "R8: båda är maximerade",
          raden(ut, "max-lage"));
    for (const char* namn : {"max-start", "max-load"})
        check(raden(ut, namn) == std::string(namn) + " stor",
              "R8: …och den första onResize har den storleken", raden(ut, namn));

    std::printf("%s  %d fall, %d fel\n", g_fails ? "FEL " : "OK  ", g_cases, g_fails);
    return g_fails ? 1 : 0;
}

// remap_gate — ÅTER-VISNINGEN på Wayland: hide() + show() ger SAMMA fönster.
//
// Kör:  ./build/tests/remap_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll · 77 = ingen Wayland-session
//       (ctest räknar den som SKIPPED, aldrig grön)
//
// En dold toplevel är OMAPPAD, och xdg-shell kastar då allt den bar. Grinden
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
    Fonster      w("huvud", 300, 200), b("dialog", 260, 160);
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
            b.show(w);
        } else if (s <= 6) {   // tre rundor med båda fönstren
            if (s % 2) {
                b.hide();
                w.hide();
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
    check(kod == 0, "R0: barnet körde klart utan protokollfel",
          std::to_string(kod));

    const std::string start = ut.substr(0, ut.find("GRIND rundor"));
    check(raden(ut, "rundor") == "rundor 300x200 normal",
          "R1: storleken appen får efter tre rundor", raden(ut, "rundor"));
    check(antal(start, "set_window_geometry(") > 3 &&
              antal(start, ", 300, 200)") + antal(start, ", 260, 160)") ==
                  antal(start, "set_window_geometry("),
          "R1: …och varje geometri kompositören fick är fönstrets egen");
    check(antal(start, ".set_app_id(\"se.glazeui.remap\")") == 8 &&
              antal(start, ".set_title(\"huvud\")") == 4 &&
              antal(start, ".set_title(\"dialog\")") == 4,
          "R2: titeln och app_id, en gång vid starten och en per runda",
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

    std::printf("%s  %d fall, %d fel\n", g_fails ? "FEL " : "OK  ", g_cases, g_fails);
    return g_fails ? 1 : 0;
}

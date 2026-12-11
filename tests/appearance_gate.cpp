// appearance_gate — UTSEENDET PER FÖNSTER, ÄRVT SOM FÖRVAL.
//
// Kör:  ./build-test/tests/appearance_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll · 77 = fönsterdelen kunde
//       inte köras (ingen display)
//
// Varje axel (ritning, tema, stil, läge) slås upp i en kedja: fönstrets eget
// val, annars ägarens, annars appens. Appens utseende sätts tillbaka efter
// varje fall.
//
// UTAN FÖNSTER:
//   U1 förvalet är appens — samma objekt som `glaze::App::theme()`/`style()`
//   U2 ett eget val går före; appen och ett annat fönster är orörda
//   U3 `setWindowUI` återställer fönstrets tema och stil till familjens
//      förval; `std::nullopt` släpper alla tre, läget står kvar
//   U4 den platta formen (UI + namn) ger samma tillstånd som aggregatet, och
//      ett okänt namn ändrar ingenting
//   U7 de gamla sättarna på fönstret är APPENS — de når ett annat fönster
// I DOLDA FÖNSTER (offscreen, `renderFrame`):
//   U5 ägarkedjan O → P → Q ärver, Q:s egna val går före, ett ägarlöst R har
//      appens; ägarbyte — P stängd och öppnad över R ärver R
//   U6 en ändring hos ägaren slår igenom i de ägda: läsarna, omritningen och
//      måtten (en större font hos ägaren ger en högre etikett i det ägda)
//   U8 bara de berörda ritas om: appens temabyte når R men inte O och P, som
//      har ett eget tema (O) eller ärver det (P)
//   U9 ett ägt fönster mäts i ägarens stil redan i första bilden: chromets
//      höjd (statusraden i Cad), knappens höjd (`controlH`) och etikettens
//      (Cads täta font)
//   U10 mätcachen: en ny egen stil i samma fönster mäts om (epoken), också
//      när stilen byts på samma adress
//   U14 fönstrets eget läge: mörka varianten i `Ctx` och gradientens mörka
//      hörn i `windowBackgroundAt`, med appen i ljust läge
//   U15 namnlistens kantluft följer fönstrets egen stil
//   U16 i bild: bakgrunden är fönstrets `windowBg` — Cads hos O, Slates hos R
//   U17 `onAppearanceChanged` körs i ett ägt fönster när ägarens stil byts,
//       med den nya stilen läsbar, och inte när bytet inte når det
// GENOM PUMPEN (ett dolt fönster som körs):
//   U11 en popup över O står kvar när O:s tema byts och stängs när O:s stil
//       byts (den mättes i den gamla stilen)
//   U12 dialogerna ärver ägaren: filväljarens mått i ägarens stil, och
//      meddelanderutan i ägarens ritning
//   U13 det flytande dockningsfönstret ärver värdens fönster och mäts i dess
//      stil (`dockDefaultSize`)
//   U18 ett fönster vars `onClose` körs (det väntar på stängning) ritas om
//       när appens läge byts i handlern
//   (U5 och U11 har fall här också: ägarbytet och det stängda ägda fönstrets
//   chrome; appens stilbyte och popupens eget val)
//
// SABOTAGEN den ska fälla: läsarna som läser appens (U2, U5), `owner_` satt
// efter mätningen i `showOwned` (U9), `refreshAppearance` utan epoken (U10),
// rundan som ritar om alla fönster (U8), kantluften som ett fast tal ur appens
// stil (U15), `setWindowUI` utan familjens tema och stil (U3), filväljaren och
// det flytande fönstret mätta i appens stil (U12, U13), `windowBackgroundAt`
// som jämför med appens mörka variant (U14), popupen som står kvar efter ett
// stilbyte eller stängs av ett temabyte (U11), en popup som stängs av sitt
// eget val (U11), kroken före fontomladdningen eller för varje fönster (U17),
// rundan som hoppar över ett fönster som väntar på stängning (U18), chromet
// för ett stängt fönster ur appens stil (U5).
//
// MÄTER INTE: Metal och Linux (doc/os), `.glazeui`-formen (preview_gate,
// roundtrip_gate).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <glaze/glaze.h>

#include "file_dialog_window.h"

namespace {

int  g_fel     = 0;
int  g_fall    = 0;
bool g_verbose = false;

void check(bool ok, const std::string& vad, const std::string& detalj = {})
{
    ++g_fall;
    if (!ok) {
        ++g_fel;
        std::printf("  FEL  %s%s%s\n", vad.c_str(), detalj.empty() ? "" : " — ",
                    detalj.c_str());
    } else if (g_verbose) {
        std::printf("  OK   %s\n", vad.c_str());
    }
}

bool nära(float a, float b, float tol = 0.01f)
{
    return std::fabs(a - b) <= tol;
}

std::string tal(float v)
{
    char b[32];
    std::snprintf(b, sizeof b, "%.2f", double(v));
    return b;
}

std::string text(gfx::Color c)
{
    return std::to_string(c.r) + "," + std::to_string(c.g) + "," +
           std::to_string(c.b);
}

// Appens utseende som grinden utgår från — och sätter tillbaka.
void återställApp()
{
    glaze::App::setUI(glaze::UI::Slate);
    glaze::App::setThemeMode(glaze::ThemeMode::Light);
}

// En widget vars skadestämpel syns (skyddad i widget.h).
struct Märke final : glaze::Spacer {
    Märke() : glaze::Spacer(0.0f) {}
    std::uint64_t stämpel() const { return damageStamp(); }
};

struct Fönster : glaze::AppWindow {
    glaze::Button knapp{"Knapp"};
    glaze::Label  etikett{"Etikett"};
    Märke         märke;
    explicit Fönster(const char* titel = "appearance_gate")
        : glaze::AppWindow(titel, 320, 240)
    {
        knapp.name   = "knapp";
        knapp.x      = 10;
        knapp.y      = 10;
        etikett.name = "etikett";
        etikett.x    = 10;
        etikett.y    = 60;
        märke.name   = "märke";
        märke.x      = 10;
        märke.y      = 100;
        märke.width  = 4;
        märke.height = 4;
        root().adopt(knapp);
        root().adopt(etikett);
        root().adopt(märke);
    }
    glaze::Ctx ctx() { return makeCtx(); }
};

// ============================================================ utan fönster

void fallFörval()
{
    återställApp();
    Fönster w;
    check(w.ui() == glaze::App::ui() && &w.theme() == &glaze::App::theme() &&
              &w.style() == &glaze::App::style() &&
              w.themeMode() == glaze::App::themeMode(),
          "U1 förvalet är appens — samma objekt");
}

void fallEget()
{
    återställApp();
    Fönster w, annat;
    w.setWindowUI(glaze::UI::Cad);
    check(w.ui() == glaze::UI::Cad, "U2 fönstrets egna ritning gäller");
    check(glaze::App::ui() == glaze::UI::Slate && annat.ui() == glaze::UI::Slate,
          "U2 appen och ett annat fönster är orörda");
    w.setWindowThemeMode(glaze::ThemeMode::Dark);
    check(w.themeMode() == glaze::ThemeMode::Dark &&
              annat.themeMode() == glaze::ThemeMode::Light,
          "U2 läget är fönstrets egen axel");
}

void fallFamilj()
{
    återställApp();
    Fönster w;
    w.setWindowUI(glaze::UI::Cad);
    check(w.theme().name == glaze::defaultTheme(glaze::UI::Cad).name &&
              w.style().controlH == glaze::defaultStyle(glaze::UI::Cad).controlH &&
              w.style().uiFontSize == glaze::defaultStyle(glaze::UI::Cad).uiFontSize,
          "U3 setWindowUI ger familjens tema och stil", w.theme().name);
    w.setWindowTheme(*glaze::findTheme(glaze::UI::Slate, "Teal"));
    w.setWindowUI(glaze::UI::Cad);
    check(w.theme().name == glaze::defaultTheme(glaze::UI::Cad).name,
          "U3 ett nytt setWindowUI återställer ett blandat tema", w.theme().name);
    w.setWindowThemeMode(glaze::ThemeMode::Dark);
    w.setWindowUI(std::nullopt);
    check(w.ui() == glaze::App::ui() && &w.theme() == &glaze::App::theme() &&
              &w.style() == &glaze::App::style(),
          "U3 nullopt släpper ritningen, temat och stilen");
    check(w.themeMode() == glaze::ThemeMode::Dark,
          "U3 läget står kvar — en egen axel");
    w.setWindowThemeMode(std::nullopt);
    check(w.themeMode() == glaze::App::themeMode(), "U3 läget släpps för sig");
}

void fallPlatt()
{
    återställApp();
    const glaze::Theme* teal = glaze::findTheme(glaze::UI::Slate, "Teal");
    check(teal != nullptr, "U4 (riggen) Slate har temat Teal");
    if (!teal)
        return;
    Fönster a, b;
    a.setWindowTheme(glaze::UI::Slate, "Teal");
    b.setWindowTheme(*teal);
    check(a.theme().name == b.theme().name &&
              a.theme().light.colors.accent == b.theme().light.colors.accent &&
              a.theme().dark.colors.windowBg == b.theme().dark.colors.windowBg,
          "U4 den platta formen ger aggregatets tema", a.theme().name);
    a.setWindowTheme(glaze::UI::Slate, "Finns inte");
    check(a.theme().name == "Teal", "U4 ett okänt temanamn ändrar ingenting",
          a.theme().name);
    check(glaze::findTheme(glaze::UI::Cad, "Teal") == nullptr,
          "U4 namnet slås upp i ritningens familj");

    const glaze::Style& cad = glaze::defaultStyle(glaze::UI::Cad);
    a.setWindowStyle(glaze::UI::Cad, cad.name);
    b.setWindowStyle(cad);
    check(a.style().controlH == b.style().controlH &&
              a.style().statusBarH == b.style().statusBarH &&
              a.style().uiFontSize == cad.uiFontSize,
          "U4 den platta formen ger aggregatets stil");
    a.setWindowStyle(glaze::UI::Cad, "Finns inte");
    check(a.style().controlH == cad.controlH,
          "U4 ett okänt stilnamn ändrar ingenting");
}

void fallGamlaSättare()
{
    återställApp();
    Fönster w, annat;
    w.setTheme(*glaze::findTheme(glaze::UI::Slate, "Teal"));
    check(glaze::App::theme().name == "Teal" && annat.theme().name == "Teal" &&
              w.theme().name == "Teal",
          "U7 AppWindow::setTheme sätter appens tema");
    w.setWindowTheme(glaze::defaultTheme(glaze::UI::Slate));
    w.setTheme(*glaze::findTheme(glaze::UI::Slate, "Amber"));
    check(glaze::App::theme().name == "Amber" &&
              w.theme().name == glaze::defaultTheme(glaze::UI::Slate).name,
          "U7 med ett eget tema svarar läsaren med fönstrets, sättaren når appen",
          w.theme().name);
    w.setStyle(glaze::defaultStyle(glaze::UI::Cad));
    check(glaze::App::style().controlH ==
                  glaze::defaultStyle(glaze::UI::Cad).controlH &&
              annat.style().controlH == glaze::App::style().controlH,
          "U7 AppWindow::setStyle sätter appens stil");
    w.setUI(glaze::UI::Glaze);
    check(glaze::App::ui() == glaze::UI::Glaze && annat.ui() == glaze::UI::Glaze,
          "U7 AppWindow::setUI sätter appens ritning");
    återställApp();
}

// =========================================================== dolda fönster

bool öppna(glaze::AppWindow& w, glaze::AppWindow* ägare = nullptr)
{
    w.setOffscreen(true);
    if (ägare)
        w.show(*ägare);
    else
        w.show();
    if (w.isOpen())
        w.window().renderFrame();
    return w.isOpen();
}

float höjd(glaze::Widget& w)
{
    return w.actualSize().h;
}

// Fönstren U5–U16 delar: O (egen Cad), P ägd av O, Q ägd av P, R ägarlöst.
struct Kedja {
    Fönster O{"O"}, P{"P"}, Q{"Q"}, R{"R"}, W{"W"};
};

int fallFönster(Kedja& k)
{
    återställApp();
    k.O.setWindowUI(glaze::UI::Cad);
    k.P.statusBar.show();
    k.P.setContentSize(300, 200);
    k.R.statusBar.show();
    k.R.setContentSize(300, 200);
    if (!öppna(k.O)) {
        std::printf("  SKIP fönsterdelen: fönstret kunde inte skapas\n");
        return 77;
    }
    öppna(k.P, &k.O);
    öppna(k.Q, &k.P);
    öppna(k.R);
    const glaze::Style& cad   = glaze::defaultStyle(glaze::UI::Cad);
    const glaze::Style& slate = glaze::defaultStyle(glaze::UI::Slate);

    // ---- U5 ägarkedjan
    check(k.P.ui() == glaze::UI::Cad && k.Q.ui() == glaze::UI::Cad &&
              &k.P.theme() == &k.O.theme() && &k.Q.style() == &k.O.style(),
          "U5 P och Q ärver O:s ritning, tema och stil genom kedjan");
    check(k.R.ui() == glaze::UI::Slate && &k.R.style() == &glaze::App::style(),
          "U5 det ägarlösa R har appens");
    k.Q.setWindowUI(glaze::UI::Glaze);
    check(k.Q.ui() == glaze::UI::Glaze && k.P.ui() == glaze::UI::Cad,
          "U5 Q:s eget val går före, P är orört");
    k.Q.setWindowUI(std::nullopt);

    // ---- U9 första bilden i ägarens stil
    const float chromeCad =
        (k.P.chrome() == gfx::Chrome::Custom ? cad.barHeight : 0.0f) +
        cad.statusBarH;
    const float chromeSlate =
        (k.R.chrome() == gfx::Chrome::Custom ? slate.barHeight : 0.0f) +
        slate.statusBarH;
    check(nära(k.P.clientSize().h, 200.0f + chromeCad, 1.0f),
          "U9 det ägda fönstrets chrome räknat i ägarens stil",
          tal(k.P.clientSize().h) + " väntat " + tal(200.0f + chromeCad));
    check(nära(k.R.clientSize().h, 200.0f + chromeSlate, 1.0f),
          "U9 (kontroll) det ägarlösa i appens stil", tal(k.R.clientSize().h));
    k.W.setWindowUI(glaze::UI::Cad);
    öppna(k.W);
    check(nära(höjd(k.P.knapp), höjd(k.W.knapp)) &&
              nära(höjd(k.P.knapp), cad.controlH),
          "U9 knappen i det ägda fönstret har Cads höjd",
          tal(höjd(k.P.knapp)) + " / " + tal(höjd(k.W.knapp)));
    check(nära(höjd(k.P.etikett), höjd(k.W.etikett)) &&
              !nära(höjd(k.P.etikett), höjd(k.R.etikett)),
          "U9 etiketten mäts med Cads täta font",
          tal(höjd(k.P.etikett)) + " / " + tal(höjd(k.R.etikett)));

    // ---- U8 bara de berörda ritas om
    const auto o0 = k.O.märke.stämpel(), p0 = k.P.märke.stämpel(),
               r0 = k.R.märke.stämpel();
    glaze::App::setTheme(*glaze::findTheme(glaze::UI::Slate, "Teal"));
    check(k.O.märke.stämpel() == o0 && k.P.märke.stämpel() == p0,
          "U8 appens temabyte ritar inte om O (eget) och P (ärver O)");
    check(k.R.märke.stämpel() > r0, "U8 appens temabyte ritar om R");
    check(k.O.theme().name == glaze::defaultTheme(glaze::UI::Cad).name &&
              k.R.theme().name == "Teal",
          "U8 läsarna efter bytet");
    återställApp();

    // ---- U6 ändringen hos ägaren slår igenom
    const auto p1 = k.P.märke.stämpel(), q1 = k.Q.märke.stämpel();
    k.O.setWindowTheme(glaze::UI::Slate, "Teal");
    check(k.P.theme().name == "Teal" && k.Q.theme().name == "Teal",
          "U6 ägarens nya tema når de ägda");
    check(k.P.märke.stämpel() > p1 && k.Q.märke.stämpel() > q1,
          "U6 de ägda ritas om");
    const float före = höjd(k.P.etikett);
    glaze::Style stor = cad;
    stor.uiFontSize   = cad.uiFontSize * 2.0f;
    k.O.setWindowStyle(stor);
    k.P.window().renderFrame();
    check(höjd(k.P.etikett) > före + 4.0f,
          "U6 en större font hos ägaren ger en högre etikett i det ägda",
          tal(före) + " → " + tal(höjd(k.P.etikett)));
    k.O.setWindowUI(glaze::UI::Cad);

    // ---- U10 mätcachen: samma adress, nytt värde
    k.W.setWindowStyle(slate);
    k.W.window().renderFrame();
    const float knappFöre = höjd(k.W.knapp);
    glaze::Style luftig   = slate;
    luftig.buttonPadY     = slate.buttonPadY + 10.0f;
    k.W.setWindowStyle(luftig);
    k.W.window().renderFrame();
    check(nära(höjd(k.W.knapp), knappFöre + 20.0f, 0.5f),
          "U10 en ny egen stil på samma adress mäts om",
          tal(knappFöre) + " → " + tal(höjd(k.W.knapp)));
    k.W.setWindowStyle(std::nullopt);

    // ---- U14 fönstrets eget läge — på O, som har ett EGET tema: dess mörka
    // variant är en annan än appens.
    k.O.setWindowThemeMode(glaze::ThemeMode::Dark);
    glaze::WindowGradient g;
    const gfx::Color grön{0, 255, 0, 255};
    g.bottomLeftDark = glaze::tint(grön);
    k.O.setWindowGradient(g);
    const glaze::Ctx c = k.O.ctx();
    check(c.theme == &k.O.theme().dark && c.theme != &glaze::App::theme().dark,
          "U14 Ctx bär fönstrets mörka variant, inte appens");
    const gfx::Sizef sz = k.O.clientSize();
    const gfx::Color hörn =
        k.O.windowBackgroundAt(c, 0.0f, sz.h * c.scale);
    check(hörn.r <= 1 && hörn.g >= 254 && hörn.b <= 1,
          "U14 gradientens mörka hörn i fönstrets mörka läge", text(hörn));
    k.O.setWindowGradient(std::nullopt);
    k.O.setWindowThemeMode(std::nullopt);

    // ---- U15 kantluften
    glaze::Style hög = slate;
    hög.barHeight    = slate.barHeight + 8.0f;
    k.W.setWindowStyle(hög);
    k.W.window().renderFrame();
    check(k.W.chrome() == gfx::Chrome::Custom && !k.W.topBar.children().empty(),
          "U15 (riggen) fönstret har en egen namnlist");
    if (k.W.chrome() == gfx::Chrome::Custom &&
        !k.W.topBar.children().empty()) {
#ifdef __APPLE__
        glaze::Widget* lucka = k.W.topBar.children().front();
#else
        glaze::Widget* lucka = k.W.topBar.children().back();
#endif
        check(nära(lucka->actualSize().w, 0.5f * (hög.barHeight - hög.capsuleH)),
              "U15 kantluften följer fönstrets egen stil",
              tal(lucka->actualSize().w));
    }
    k.W.setWindowStyle(std::nullopt);

    // ---- U16 i bild
    std::vector<std::uint8_t> px;
    int                       bw = 0, bh = 0;
    auto mitt = [&](glaze::AppWindow& f) {
        f.invalidate();
        f.window().renderFrame();
        if (!f.window().captureFrame(px, bw, bh) || bw < 300 || bh < 200)
            return gfx::Color{};
        // Mitt i fönstret: ingen widget står där, och inte statusraden.
        const std::size_t i =
            (std::size_t(bh / 2) * std::size_t(bw) + std::size_t(bw / 2)) * 4;
        return gfx::Color{px[i], px[i + 1], px[i + 2], px[i + 3]};
    };
    const gfx::Color o  = mitt(k.O);
    const gfx::Color r  = mitt(k.R);
    const gfx::Color ob = k.O.theme().light.colors.windowBg;
    const gfx::Color rb = k.R.theme().light.colors.windowBg;
    check(o.r == ob.r && o.g == ob.g && o.b == ob.b,
          "U16 O ritas med Cads bakgrund", text(o) + " väntat " + text(ob));
    check(r.r == rb.r && r.g == rb.g && r.b == rb.b,
          "U16 R ritas med Slates bakgrund", text(r) + " väntat " + text(rb));

    // ---- U17 kroken — mäter en etikett, så fonten måste vara omladdad
    struct Krok final : Fönster {
        int   n = 0;
        float h = 0.0f;
        Krok() : Fönster("U17") {}
        void onAppearanceChanged() override
        {
            ++n;
            h = etikett.actualSize().h;
        }
    } krok;
    öppna(krok, &k.O);
    const int   n0     = krok.n;
    const float hFöre  = höjd(krok.etikett);
    glaze::Style större = cad;
    större.uiFontSize   = cad.uiFontSize * 2.0f;
    k.O.setWindowStyle(större);
    check(krok.n == n0 + 1 && krok.h > hFöre + 4.0f,
          "U17 onAppearanceChanged i det ägda, med den nya fonten redan mätbar",
          std::to_string(krok.n - n0) + " anrop, " + tal(hFöre) + " → " +
              tal(krok.h));
    glaze::App::setTheme(*glaze::findTheme(glaze::UI::Slate, "Teal"));
    check(krok.n == n0 + 1, "U17 inget anrop när bytet inte når fönstret");
    återställApp();
    k.O.setWindowUI(glaze::UI::Cad);
    return 0;
}

// ============================================================ genom pumpen

struct Värd : glaze::AppWindow {
    glaze::DockHost  host;
    glaze::DockPanel palett{"Palett"};
    glaze::Panel     mitten;
    Värd() : glaze::AppWindow("appearance_gate värd", 640, 420)
    {
        host.name   = "host";
        host.dock   = glaze::Dock::Fill;
        palett.name = "palett";
        palett.dock = glaze::Dock::Right;
        palett.setFloating(true);
        mitten.dock = glaze::Dock::Fill;
        root().adopt(host);
        host.adopt(palett);
        host.adopt(mitten);
    }
};

struct Steg {
    std::vector<std::function<void()>> lista;
    std::size_t                        nr = 0;
    void nästa()
    {
        if (nr < lista.size())
            glaze::app().post(lista[nr++]);
    }
};

// Postar `sedan` när `klart` svarar ja, högst `varv` pumpvarv fram.
void vänta(std::function<bool()> klart, int varv, std::function<void(bool)> sedan)
{
    if (klart()) {
        sedan(true);
        return;
    }
    if (varv <= 0) {
        sedan(false);
        return;
    }
    glaze::app().post([klart = std::move(klart), varv,
                       sedan = std::move(sedan)]() mutable {
        vänta(std::move(klart), varv - 1, std::move(sedan));
    });
}

void fallPump(Kedja& k)
{
    återställApp();
    Värd v;
    glaze::Style egen    = glaze::defaultStyle(glaze::UI::Slate);
    egen.dockDefaultSize = 321.0f;
    egen.fileDlgW        = 700.0f;
    v.setWindowStyle(egen);
    v.hide();              // DOLD START — de flytande fönstren likaså

    Steg steg;
    bool kördes = false;

    // ---- U13 det flytande dockningsfönstret
    steg.lista.push_back([&] {
        kördes = true;
        vänta([&] { return v.palett.appWindow() != &v; }, 200, [&](bool ok) {
            glaze::AppWindow* f = v.palett.appWindow();
            check(ok && f && f->owner() == &v,
                  "U13 (riggen) paletten flyter i ett fönster ägt av värden");
            if (f) {
                check(&f->style() == &v.style(),
                      "U13 det flytande fönstret ärver värdens stil");
                check(nära(f->contentSize().w, egen.dockDefaultSize),
                      "U13 och mäts i den (dockDefaultSize)",
                      tal(f->contentSize().w));
            }
            steg.nästa();
        });
    });

    // ---- U12 dialogerna
    steg.lista.push_back([&] {
        glaze::FileDialog      cfg;
        glaze::FileDialogWindow fd(cfg, &v);
        check(nära(fd.contentSize().w, egen.fileDlgW),
              "U12 filväljaren mäts i ägarens stil", tal(fd.contentSize().w));
        steg.nästa();
    });
    steg.lista.push_back([&] {
        k.O.setWindowUI(glaze::UI::Cad);
        bool sett = false;
        glaze::app().post([&] {
            for (glaze::AppWindow* w : glaze::app().windows())
                if (w->owner() == &k.O && w != &k.P && w->isModal()) {
                    sett = true;
                    check(w->ui() == glaze::UI::Cad,
                          "U12 meddelanderutan ärver ägarens ritning");
                    w->close();
                }
        });
        glaze::messageBox(k.O, "appearance_gate", "U12");
        check(sett, "U12 (riggen) meddelanderutan öppnades över O");
        steg.nästa();
    });

    // ---- U11 popuperna: ett temabyte ritar bara om, ett stilbyte stänger
    struct Popup final : glaze::AppWindow {
        Popup() : glaze::AppWindow("U11", 120, 80) { setPopup(true); }
    };
    auto pop = std::make_shared<Popup>();
    steg.lista.push_back([&, pop] {
        öppna(*pop, &k.O);
        k.O.setWindowTheme(glaze::UI::Slate, "Teal");
        vänta([] { return false; }, 2, [&, pop](bool) {
            check(pop->isOpen(), "U11 ägarens temabyte lämnar popupen öppen");
            k.O.setWindowStyle(glaze::defaultStyle(glaze::UI::Slate));
            vänta([pop] { return !pop->isOpen(); }, 20, [&](bool ok) {
                check(ok, "U11 ägarens stilbyte stänger popupen");
                k.O.setWindowUI(glaze::UI::Cad);
                steg.nästa();
            });
        });
    });
    // …appens stilbyte stänger en popup i ett ÄRVANDE fönster, och en popup
    // som själv väljer ritning står kvar.
    auto pop2 = std::make_shared<Popup>();
    auto pop3 = std::make_shared<Popup>();
    steg.lista.push_back([&, pop2, pop3] {
        öppna(*pop2, &k.R);
        pop2->setWindowUI(glaze::UI::Glaze);
        vänta([] { return false; }, 2, [&, pop2, pop3](bool) {
            check(pop2->isOpen(), "U11 en popups eget setWindowUI stänger den inte");
            pop2->close();
            vänta([pop2] { return !pop2->isOpen(); }, 20, [&, pop3](bool) {
                öppna(*pop3, &k.R);
                glaze::App::setStyle(glaze::defaultStyle(glaze::UI::Slate));
                vänta([pop3] { return !pop3->isOpen(); }, 20, [&](bool ok) {
                    check(ok, "U11 appens stilbyte stänger popupen i ett ärvande fönster");
                    steg.nästa();
                });
            });
        });
    });

    // ---- U5 ägarbyte: P stängs och öppnas över R
    steg.lista.push_back([&] {
        k.P.close();
        vänta([&] { return !k.P.isOpen(); }, 20, [&](bool) {
            check(nära(k.P.contentSize().h, 200.0f, 1.0f),
                  "U5 ett stängt ägt fönster räknar sitt chrome i stilen det hade",
                  tal(k.P.contentSize().h));
            k.P.show(k.R);
            check(k.P.owner() == &k.R && k.P.ui() == glaze::UI::Slate &&
                      &k.P.style() == &glaze::App::style(),
                  "U5 ägarbyte — P över R ärver R (appens)");
            steg.nästa();
        });
    });

    // ---- U18 ett fönster som VÄNTAR på stängning ritas om vid appens byte
    // (dess `onClose` kan visa en dialog eller veta stängningen)
    Fönster       vetar("U18");
    std::uint64_t före = 0, efter = 0;
    bool          körd = false;
    steg.lista.push_back([&] {
        öppna(vetar);
        vetar.onClose = [&](glaze::Widget*, glaze::CloseArgs& e) {
            körd  = true;
            före  = vetar.märke.stämpel();
            glaze::App::setThemeMode(glaze::ThemeMode::Dark);
            efter = vetar.märke.stämpel();
            e.cancel = true;
        };
        vetar.close();
        vänta([&] { return körd; }, 20, [&](bool ok) {
            check(ok && efter > före,
                  "U18 appens byte ritar om ett fönster som väntar på stängning");
            återställApp();
            vetar.onClose = nullptr;
            steg.nästa();
        });
    });

    steg.lista.push_back([&] {
        k.O.close();
        k.R.close();
        k.W.close();
        vetar.close();
        v.close();
    });

    steg.nästa();
    v.run();
    check(kördes, "(riggen) pumpstegen kördes");
    återställApp();
}

} // namespace

int main(int argc, char** argv)
{
    g_verbose = argc > 1 && std::strcmp(argv[1], "-v") == 0;
    std::printf("=== appearance_gate — utseendet per fönster ===\n");
    fallFörval();
    fallEget();
    fallFamilj();
    fallPlatt();
    fallGamlaSättare();
    int skip = 0;
    {
        Kedja k;
        skip = fallFönster(k);
        if (skip == 0)
            fallPump(k);
    }
    std::printf("=== appearance_gate: %d FEL av %d ===\n", g_fel, g_fall);
    if (g_fel != 0)
        return 1;
    return skip;
}

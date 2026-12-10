// measure_gate — MÄTVÄGENS ENHETSGRIND.
//
// Kör:  ./build/tests/measure_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll
//
// VAD DEN BEVISAR, exakt och inte mer: att `Widget::contentSize()` svarar i
// samma ENHET för alla typer som ligger i widget-REGISTRET. Den mäter
// DIREKT på `contentSize` via den statiska `Widget::measure`, alltså inte
// via `resolve()` — och det är hela poängen. `resolve`-utdata är ∝ skala
// både före och efter enhetsbytet, så `layout_gate` kan omöjligt skilja
// enheterna åt; den grinden fångar HALVKONVERTERING (en glömd widget ger
// `L·scale²`), den här fångar ENHETEN.
//
// AVSNITT 3 gör samma sak för `Widget::heightForWidth`, höjden
// för en bredd layouten ger: logiska px in och ut, samma svar i båda
// skalorna. SABOTAGEN den fäller: `× c.scale` i Labels krok, och en krok som
// alltid svarar `nullopt` (då svarar ingen typ). Radräkningen mäter den INTE
// — fonten här bryter aldrig; det gör layout_gate fall 20.
//
// AVSNITT 4 mäter MÄTCACHEN (`Widget::measure`/`measureHeightForWidth`): en
// räknande widget visar att ett oförändrat delträd mäts EN gång, och att varje
// del av nyckeln — generationen, miljön, de råa layoutfälten och handler-epoken
// — ger en ny mätning när den ändras. SABOTAGENA den fäller: en `measure` som
// anropar `contentSize` rakt av (K1–K10 räknar fel), en nyckel utan miljön
// (K6), utan `width`/`height`/`dock` (K4), med placeringsfälten (K4 — en
// mätning för mycket), utan `epoch` (K5), `Handler::operator()` utan
// `HandlerCall` (K5 — barnets flytt syns inte), en epok i den tomma grenen
// eller i `callWithoutEpoch` (K5 — en mätning för mycket), en `invalidate()` som inte stegar
// förfäderna eller som stegar syskonens delträd (K2), ett cachat svar som
// glömmer `nullopt` (K3), och en adoption eller lossning som inte stegar
// kedjan (K8, K9). K11 mäter gruppramens `heightForWidth` genom cachen: barnet
// frågas med innerbredden en gång per bredd, och en ändring i barnet når ramens
// cachade svar. SABOTAGENA den fäller: en gruppram som frågar barnet utan
// bredd (höjden blir bandet och luften, K11 första kontrollen), en
// `invalidate()` som inte når ramen (K11: gammalt svar kvar) och en satt
// `height` som inte vinner (K11: ett svar i stället för nullopt).
//
// AVSNITT 6 mäter DEN TÄTA RITNINGENS GOLV: fokusringen ryms i `overdraw`,
// `Style::controlH` golvar kontrollhöjden och `Style::pixelSnap` fäster
// Draws kanter på hela fysiska px (detaljerna vid avsnittet).
//
// VAD DEN INTE TÄCKER — skrivet så anspråket inte överdrivs:
//   - TU-lokala implementationer registrerar sig inte: `DropdownRows`
//     (dropdown.cpp) och `MenuRows` (menu.cpp) returnerar båda `{0,0}` och
//     är statiskt granskade undantag; kontraktet är att de FÖRBLIR `{0,0}`.
//     Popupgeometri (dropdown_gate/menu_gate) är INTE täckning för dem —
//     popupstorleken räknas förbi deras `contentSize`.
//   - `StatusBadge` (message_box.cpp) mäts av `msgbox_gate` via den interna
//     `status_badge.h`.
//   - `StandInWidget` (GlazeBuilder) mäts av `preview_gate`.
//
// ANTALSKRAVET är en del av grinden: länkas `glaze_impl` direkt i stället
// för targetet `glaze` strippas widgetarnas självregistreringar, registret
// blir tomt och loopen hade varit "grön" på noll typer.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gfx/null_renderer.h>

#include <glaze/glaze.h>

namespace {

int  g_fel     = 0;
int  g_fall    = 0;
bool g_verbose = false;

void ok(bool cond, const std::string& vad)
{
    ++g_fall;
    if (cond) {
        if (g_verbose)
            std::printf("  ok   %s\n", vad.c_str());
        return;
    }
    std::printf("  FEL  %s\n", vad.c_str());
    ++g_fel;
}

bool nära(float a, float b) { return (a > b ? a - b : b - a) < 0.01f; }

// ------------------------------------------------------------ falsk font
//
// Fast teckensteg per kodpunkt (samma som i layout_gate/msgbox_gate).
// Fonten talar FYSISKA px — den skapas per skala med `adv × scale` precis
// som `AppWindow::reloadFont()` gör. Det är det som gör grinden ärlig: en
// widget som multiplicerar sitt fontmått med skalan EN gång för mycket
// syns bara om fonten faktiskt växer med skalan.
class FalskFont final : public gfx::NullFont {
public:
    FalskFont(float adv, float h) : adv_(adv), h_(h) {}

    gfx::Sizef measure(const std::string& s) const override
    {
        return gfx::Sizef{adv_ * static_cast<float>(kodpunkter(s)), h_};
    }
    float height() const override { return h_; }
    bool  valid() const override { return true; }
    float prefixWidth(const std::string&, std::size_t bytes) const override
    {
        return adv_ * static_cast<float>(bytes);
    }
    std::size_t byteIndexAtX(const std::string& s, float) const override
    {
        return s.size();
    }
    std::size_t fitWidth(const std::string& s, float) const override
    {
        return s.size();
    }

private:
    static std::size_t kodpunkter(const std::string& s)
    {
        std::size_t n = 0;
        for (char ch : s)
            if ((static_cast<unsigned char>(ch) & 0xC0) != 0x80)
                ++n;
        return n;
    }
    float adv_;
    float h_;
};

// MÄTAREN. `contentSize` är protected — rätt för API:t, opraktiskt för en
// grind. `Widget::measure` är en statisk protected basmedlem som tar en
// godtycklig `const Widget&`, så en `using`-deklaration i en subklass av
// BASEN når varje widget, oavsett om typen är `final` (`StatusBadge` är
// det, så `MättLabel`-mönstret med arv från widgetklassen bär inte här).
// Meter instansieras aldrig — `draw()` förblir ren virtuell.
struct Meter : glaze::Widget {
    using glaze::Widget::measure;
    using glaze::Widget::measureHeightForWidth;
};

// Ctx utan renderer. Varken `contentSize` eller `Draw::measure` rör `c.r`
// eller `c.box` — mätvägen körs INNE i `resolve()` och får per kontrakt
// inte läsa boxen. `c.images` är null, så `Draw::imageSize` svarar {0,0}.
glaze::Ctx ctxFör(const glaze::Style& st, gfx::Font& f, float scale)
{
    glaze::Ctx c{};
    c.font        = &f;
    c.headingFont = nullptr;
    c.scale       = scale;
    c.ui          = glaze::UI::Slate;
    c.style       = &st;
    c.theme       = &glaze::Theme::slateDefault().light;
    c.area        = gfx::Rectf{0.0f, 0.0f, 600.0f * scale, 400.0f * scale};
    return c;
}

// ------------------------------------------------------- enhetskontrollen
//
// KONTRAKTET SOM MÄTS STÅR HÄR, på ETT ställe.
//
// `contentSize()` svarar i LOGISKA px ⇒ svaret är SKALOBEROENDE.
//
// Grinden mäter ENHETEN och inte någon egenskap som råkar hålla: svaret ska
// vara DETSAMMA i skala 1 och 2. Ett halvkonverterat läge kompilerar och
// ljuger.
void krävEnhet(const gfx::Sizef& s1, const gfx::Sizef& s2,
               const std::string& vad)
{
    ok(nära(s2.w, s1.w) && nära(s2.h, s1.h),
       vad + " (skala 1: " + std::to_string(s1.w) + "×" +
           std::to_string(s1.h) + " · skala 2: " + std::to_string(s2.w) +
           "×" + std::to_string(s2.h) + ")");
}

// Mäter EN registrerad typ i EN uppsättning egenskaper, vid skala 1 och 2.
gfx::Sizef mät(const std::string& typ, float scale, bool explicitMått)
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f * scale, st.uiFontSize * scale);
    const glaze::Ctx    c = ctxFör(st, f, scale);

    std::unique_ptr<glaze::Widget> w = glaze::makeWidget(typ);
    if (!w)
        return gfx::Sizef{-1.0f, -1.0f};
    if (explicitMått) {
        // PASSTHROUGH-VÄGEN: satt storlek vinner i varje implementation, så
        // den här uppsättningen når de containers vars auto-svar är {0,0}
        // (Panel, ListBox, och PropertyGrid utan rader — med rader är dess
        // auto-höjd de synliga raderna) — utan den vore de fallen tomma i
        // båda enheterna och grinden hade "bevisat" något om dem den inte
        // mätt.
        w->width  = 120.0f;
        w->height = 44.0f;
    } else {
        // AUTO-VÄGEN: texten når fontmätningen i Label/Button/Checkbox/
        // Radio/Link, och osatta mått låter stilmåtten falla ut.
        w->setProp("text", "Mät mig");
    }
    return Meter::measure(*w, c);
}

// ------------------------------------------------------- 1. registerloopen

void registerLoopen()
{
    std::printf("\n=== 1. registrets alla typer — enheten ===\n");

    const std::vector<std::string> typer = glaze::registeredWidgetTypes();

    // WHOLE_ARCHIVE-vakten: en tom eller nästan tom lista betyder att
    // registreringarna strippats i länken, och då mäter loopen ingenting.
    ok(typer.size() >= 19,
       "registret bär minst 19 typer (fick " + std::to_string(typer.size()) +
           ")");
    if (g_verbose)
        for (const std::string& t : typer)
            std::printf("       registrerad: %s\n", t.c_str());

    for (const std::string& t : typer) {
        const gfx::Sizef auto1 = mät(t, 1.0f, false);
        const gfx::Sizef auto2 = mät(t, 2.0f, false);
        ok(auto1.w >= 0.0f, t + ": makeWidget gav en widget");
        krävEnhet(auto1, auto2, t + ": AUTO-måttet är skaloberoende");

        const gfx::Sizef fast1 = mät(t, 1.0f, true);
        const gfx::Sizef fast2 = mät(t, 2.0f, true);
        krävEnhet(fast1, fast2, t + ": SATT mått är skaloberoende");
    }
}

// ------------------------------------------------- 2. basens egen default
//
// `Spacer` använder basens implementation och `TopBar` använder `Bar`s —
// de 21 registrerade typerna är alltså inte 21 implementationer. Basen
// mäts ändå direkt här, för den är den mall varje EGEN widget ärver när
// den inte överrider något alls.

void basensDefault()
{
    std::printf("\n=== 2. Widget::contentSize (basens default) ===\n");

    struct Naken final : glaze::Widget {
        void draw(const glaze::Ctx&) override {}
    };

    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    Naken               n;
    n.width  = 90.0f;
    n.height = 30.0f;

    gfx::Sizef s[2];
    for (int i = 0; i < 2; ++i) {
        const float scale = i == 0 ? 1.0f : 2.0f;
        FalskFont   f(7.0f * scale, st.uiFontSize * scale);
        s[i] = Meter::measure(n, ctxFör(st, f, scale));
    }
    ok(nära(s[0].w, 90.0f) && nära(s[0].h, 30.0f),
       "basen svarar med de LOGISKA fälten rakt av");
    krävEnhet(s[0], s[1], "basen: skaloberoende");
}

// ------------------------------------------- 3. höjd för bredd
//
// `Widget::heightForWidth` talar samma enhet som `contentSize`: LOGISKA px in
// (bredden) och ut (höjden), alltså SAMMA svar i skala 1 och 2 — eller
// `nullopt` i båda. Varje registrerad typ får en text och `wrap` (de typer
// som inte känner nyckeln ignorerar den), och minst en typ — etiketten —
// måste SVARA, annars mäter loopen ingenting. Fonten här bryter aldrig, så
// svaret är en radhöjd: det är ENHETEN som mäts, radräkningen mäter
// layout_gate fall 20.
void hojdForBredd()
{
    std::printf("\n=== 3. heightForWidth — enheten ===\n");

    const glaze::Style& st     = glaze::defaultStyle(glaze::UI::Slate);
    int                 svarar = 0;
    for (const std::string& t : glaze::registeredWidgetTypes()) {
        std::optional<float> svar[2];
        for (int i = 0; i < 2; ++i) {
            const float scale = i == 0 ? 1.0f : 2.0f;
            FalskFont   f(7.0f * scale, st.uiFontSize * scale);
            std::unique_ptr<glaze::Widget> w = glaze::makeWidget(t);
            if (!w)
                break;
            w->setProp("text", "Mät mig, gärna på flera rader");
            w->setProp("wrap", "true");
            svar[i] = Meter::measureHeightForWidth(*w, ctxFör(st, f, scale),
                                                   160.0f);
        }
        if (svar[0].has_value() != svar[1].has_value()) {
            ok(false, t + ": heightForWidth svarar i en skala men inte i den "
                          "andra");
            continue;
        }
        if (!svar[0])
            continue;
        ++svarar;
        ok(nära(*svar[0], *svar[1]),
           t + ": heightForWidth är skaloberoende (skala 1: " +
               std::to_string(*svar[0]) + " · skala 2: " +
               std::to_string(*svar[1]) + ")");
    }
    ok(svarar >= 1, "minst en registrerad typ svarar på heightForWidth (fick " +
                        std::to_string(svarar) + ")");

    // Etiketten SJÄLV: svarar med wrap, tiger utan, och tiger med en satt
    // höjd (axelregeln — den satta vinner).
    FalskFont f(7.0f, st.uiFontSize);
    const glaze::Ctx c = ctxFör(st, f, 1.0f);
    glaze::Label l("Mät mig");
    ok(!Meter::measureHeightForWidth(l, c, 160.0f),
       "label utan wrap: ingen höjd för bredd");
    l.setWrap(true);
    ok(Meter::measureHeightForWidth(l, c, 160.0f).has_value(),
       "label med wrap: svarar");
    l.height = 40.0f;
    ok(!Meter::measureHeightForWidth(l, c, 160.0f),
       "label med satt height: ingen höjd för bredd (den satta vinner)");
}

// ------------------------------------------------------- 4. mätcachen
//
// RÄKNANDE WIDGETS. `Räknande` är ett löv med ett fast mått och en räknare per
// fråga; `Behållare` är en komposit vars mått är barnens utsträckning
// (`childrenExtent`, den form en komposit-författare skriver). Räknarna är
// FACIT: en cache som fungerar syns som ETT anrop per nyckel.
struct Räknande final : glaze::Widget {
    Räknande(float w, float h) : bw(w), bh(h) {}
    void draw(const glaze::Ctx&) override {}

    float                bw, bh;
    std::optional<float> hojd;   // svaret på heightForWidth; nullopt = tiger
    mutable int          mätningar  = 0;
    mutable int          höjdfrågor = 0;

protected:
    gfx::Sizef contentSize(const glaze::Ctx&) const override
    {
        ++mätningar;
        return gfx::Sizef{bw, bh};
    }
    std::optional<float> heightForWidth(const glaze::Ctx&,
                                        float) const override
    {
        ++höjdfrågor;
        return hojd;
    }
};

struct Behållare final : glaze::Widget {
    void        draw(const glaze::Ctx&) override {}
    mutable int mätningar = 0;

protected:
    gfx::Sizef contentSize(const glaze::Ctx& c) const override
    {
        ++mätningar;
        return childrenExtent(c);
    }
};

void mätcachen()
{
    std::printf("\n=== 4. mätcachen ===\n");

    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f, st.uiFontSize);
    const glaze::Ctx    c = ctxFör(st, f, 1.0f);

    // ---- K1. Ett oförändrat widget mäts EN gång, per nyckel.
    {
        Räknande r(30.0f, 20.0f);
        for (int i = 0; i < 3; ++i) {
            const gfx::Sizef s = Meter::measure(r, c);
            ok(nära(s.w, 30.0f) && nära(s.h, 20.0f),
               "K1: cachat svar är samma svar (varv " + std::to_string(i) + ")");
        }
        ok(r.mätningar == 1,
           "K1: tre frågor ger EN contentSize (fick " +
               std::to_string(r.mätningar) + ")");

        // Ytan är INTE med i nyckeln — kontraktet för contentSize är att den
        // inte läser den.
        glaze::Ctx annan = c;
        annan.area       = gfx::Rectf{0.0f, 0.0f, 50.0f, 50.0f};
        Meter::measure(r, annan);
        ok(r.mätningar == 1, "K1: en annan c.area är samma nyckel");
    }

    // ---- K2. invalidate() ommäter kedjan uppåt men inte syskonens delträd.
    {
        Behållare p, a, b;
        Räknande  a1(10.0f, 10.0f), b1(20.0f, 20.0f);
        p.adopt(a);
        p.adopt(b);
        a.adopt(a1);
        b.adopt(b1);

        Meter::measure(p, c);
        Meter::measure(p, c);
        ok(p.mätningar == 1 && a.mätningar == 1 && b.mätningar == 1 &&
               a1.mätningar == 1 && b1.mätningar == 1,
           "K2: ett träd mäts en gång per widget, två frågor till roten");

        a1.invalidate();
        Meter::measure(p, c);
        ok(a1.mätningar == 2 && a.mätningar == 2 && p.mätningar == 2,
           "K2: invalidate() på ett löv ommäter lövet och förfäderna (" +
               std::to_string(a1.mätningar) + "," + std::to_string(a.mätningar) +
               "," + std::to_string(p.mätningar) + ")");
        ok(b.mätningar == 1 && b1.mätningar == 1,
           "K2: …men inte syskonets delträd (" + std::to_string(b.mätningar) +
               "," + std::to_string(b1.mätningar) + ")");
    }

    // ---- K3. Höjd för bredd: en post per bredd, nullopt cachas, ringen tar
    // de fyra senaste.
    {
        Räknande r(10.0f, 10.0f);
        r.hojd = 33.0f;
        for (float w : {160.0f, 200.0f, 160.0f, 200.0f}) {
            const auto h = Meter::measureHeightForWidth(r, c, w);
            ok(h && nära(*h, 33.0f), "K3: svaret är krokens svar");
        }
        ok(r.höjdfrågor == 2,
           "K3: två bredder återanvänds (fick " + std::to_string(r.höjdfrågor) +
               " frågor)");
        Meter::measureHeightForWidth(r, c, 240.0f);
        Meter::measureHeightForWidth(r, c, 280.0f);
        Meter::measureHeightForWidth(r, c, 160.0f);   // fortfarande kvar
        ok(r.höjdfrågor == 4, "K3: fyra bredder ryms (fick " +
                                  std::to_string(r.höjdfrågor) + ")");
        Meter::measureHeightForWidth(r, c, 320.0f);   // knuffar ut den äldsta
        Meter::measureHeightForWidth(r, c, 160.0f);
        ok(r.höjdfrågor == 6,
           "K3: den femte bredden knuffar ut den äldsta (fick " +
               std::to_string(r.höjdfrågor) + ")");

        Räknande tyst(10.0f, 10.0f);   // hojd = nullopt
        ok(!Meter::measureHeightForWidth(tyst, c, 160.0f) &&
               !Meter::measureHeightForWidth(tyst, c, 160.0f),
           "K3: tiger båda gångerna");
        ok(tyst.höjdfrågor == 1, "K3: nullopt cachas (fick " +
                                     std::to_string(tyst.höjdfrågor) + ")");
        tyst.invalidate();
        Meter::measureHeightForWidth(tyst, c, 160.0f);
        ok(tyst.höjdfrågor == 2, "K3: invalidate() gäller höjdposterna också");
    }

    // ---- K4. De egna råa måtten (`width`, `height`, `dock`) är med i
    // nyckeln; placeringsfälten läser ingen `contentSize` och är det inte.
    {
        Räknande r(10.0f, 10.0f);
        Meter::measure(r, c);
        int väntat = 1;
        const auto ändrad = [&](const char* vad) {
            Meter::measure(r, c);
            ++väntat;
            ok(r.mätningar == väntat,
               std::string("K4: ändrad ") + vad + " ger en ny mätning (fick " +
                   std::to_string(r.mätningar) + ", väntat " +
                   std::to_string(väntat) + ")");
        };
        r.width = 50.0f;
        ändrad("width");
        r.height = 20.0f;
        ändrad("height");
        r.dock = glaze::Dock::Top;
        ändrad("dock");
        r.x             = 3.0f;
        r.y             = 4.0f;
        r.right         = 5.0f;
        r.bottom        = 6.0f;
        r.anchors.right = true;
        r.anchorLeft    = {"granne", 8.0f};
        r.anchorBottom  = {"x", 2.0f};
        Meter::measure(r, c);
        ok(r.mätningar == väntat,
           "K4: placeringsfälten och oförändrade mått ger ingen ny mätning (fick " +
               std::to_string(r.mätningar) + ")");
    }

    // ---- K5. Handler-epoken: en KÖRD handler som rör ett barns råa fält
    // ger föräldern en ny mätning; en tom handler och ett anrop utan epok
    // (ritytans tick och målare) gör det inte.
    {
        Behållare p;
        Räknande  barn(10.0f, 10.0f);
        p.adopt(barn);
        Meter::measure(p, c);
        glaze::ClickArgs                 e;
        glaze::Handler<glaze::ClickArgs> tom;
        tom(&p, e);
        Meter::measure(p, c);
        ok(p.mätningar == 1, "K5: en tom handler behåller cachen (fick " +
                                 std::to_string(p.mätningar) + ")");
        glaze::Handler<glaze::ClickArgs> tyst;
        tyst = [] {};
        glaze::detail::callWithoutEpoch(tyst, &p, e);
        Meter::measure(p, c);
        ok(p.mätningar == 1, "K5: ett anrop utan epok behåller cachen (fick " +
                                 std::to_string(p.mätningar) + ")");
        glaze::Handler<glaze::ClickArgs> flytta;
        flytta = [&barn] { barn.x = 40.0f; };
        flytta(&p, e);
        const gfx::Sizef s = Meter::measure(p, c);
        ok(p.mätningar == 2 && nära(s.w, 50.0f),
           "K5: en körd handler som flyttar barnet ger en ny mätning (fick " +
               std::to_string(p.mätningar) + ", bredd " + std::to_string(s.w) +
               ")");
        Meter::measure(p, c);
        ok(p.mätningar == 2, "K5: …som sedan cachas");
    }

    // ---- K6. Miljön: UI, stil, tema, skala, mm-täthet och fonter.
    {
        glaze::Style annanStil = st;
        FalskFont    annanFont(7.0f, st.uiFontSize);
        const auto   prova = [&](const char* vad, auto&& ändra) {
            Räknande r(10.0f, 10.0f);
            Meter::measure(r, c);
            glaze::Ctx c2 = c;
            ändra(c2);
            Meter::measure(r, c2);
            ok(r.mätningar == 2, std::string("K6: ") + vad +
                                     " ger en ny mätning (fick " +
                                     std::to_string(r.mätningar) + ")");
            Meter::measure(r, c2);
            ok(r.mätningar == 2, std::string("K6: ") + vad + " cachas igen");
        };
        prova("annat UI", [](glaze::Ctx& x) { x.ui = glaze::UI::Glaze; });
        prova("annan stil", [&](glaze::Ctx& x) { x.style = &annanStil; });
        prova("annat tema", [](glaze::Ctx& x) {
            x.theme = &glaze::Theme::slateDefault().dark;
        });
        prova("annan skala", [](glaze::Ctx& x) { x.scale = 2.0f; });
        prova("annan mm-täthet", [](glaze::Ctx& x) { x.pxPerMm += 1.0f; });
        prova("annan font", [&](glaze::Ctx& x) { x.font = &annanFont; });
    }

    // ---- K7. Text och synlighet når ett cachat svar.
    {
        glaze::Label l("ab");
        const float  smal = Meter::measure(l, c).w;
        l.setText("abcdefgh");
        const float bred = Meter::measure(l, c).w;
        ok(nära(bred, smal * 4.0f), "K7: ändrad text mäts om (" +
                                        std::to_string(smal) + " → " +
                                        std::to_string(bred) + ")");

        Behållare p;
        Räknande  a(10.0f, 10.0f), b(30.0f, 5.0f);
        a.dock = glaze::Dock::Top;
        b.dock = glaze::Dock::Top;
        p.adopt(a);
        p.adopt(b);
        const gfx::Sizef alla = Meter::measure(p, c);
        b.hide();
        const gfx::Sizef utan = Meter::measure(p, c);
        b.show();
        const gfx::Sizef igen = Meter::measure(p, c);
        ok(nära(alla.w, 30.0f) && nära(alla.h, 15.0f),
           "K7: två Top-remsor — 30×15");
        ok(nära(utan.w, 10.0f) && nära(utan.h, 10.0f),
           "K7: den dolda remsan räknas inte — 10×10");
        ok(nära(igen.w, 30.0f) && nära(igen.h, 15.0f),
           "K7: visad igen — 30×15");
    }

    // ---- K8. Barnordningen: Top före Left och Left före Top ger olika mått.
    {
        Behållare p;
        Räknande  topp(20.0f, 10.0f), vänster(5.0f, 30.0f);
        topp.dock    = glaze::Dock::Top;
        vänster.dock = glaze::Dock::Left;
        p.adopt(topp);
        p.adopt(vänster);
        const gfx::Sizef a = Meter::measure(p, c);
        ok(nära(a.w, 20.0f) && nära(a.h, 40.0f),
           "K8: Top, Left — 20×40 (" + std::to_string(a.w) + "×" +
               std::to_string(a.h) + ")");
        ok(p.unadopt(topp), "K8: unadopt(topp)");
        p.adopt(topp);   // nu sist: Left, Top
        const gfx::Sizef b = Meter::measure(p, c);
        ok(nära(b.w, 25.0f) && nära(b.h, 30.0f),
           "K8: Left, Top — 25×30 (" + std::to_string(b.w) + "×" +
               std::to_string(b.h) + ")");
    }

    // ---- K9. Adoption och lossning når både den gamla och den nya kedjan.
    {
        Behållare k1, k2;
        Räknande  barn(12.0f, 8.0f);
        k1.adopt(barn);
        const gfx::Sizef före1 = Meter::measure(k1, c);
        const gfx::Sizef före2 = Meter::measure(k2, c);
        ok(nära(före1.w, 12.0f) && nära(före2.w, 0.0f),
           "K9: barnet i k1, k2 tom");
        ok(k1.unadopt(barn), "K9: unadopt");
        k2.adopt(barn);
        const gfx::Sizef efter1 = Meter::measure(k1, c);
        const gfx::Sizef efter2 = Meter::measure(k2, c);
        ok(nära(efter1.w, 0.0f) && nära(efter1.h, 0.0f),
           "K9: gamla kedjan ommäts — k1 är tom (" + std::to_string(efter1.w) +
               ")");
        ok(nära(efter2.w, 12.0f) && nära(efter2.h, 8.0f),
           "K9: nya kedjan ommäts — k2 bär barnet (" +
               std::to_string(efter2.w) + ")");
    }

    // ---- K10. En fristående widget (inget fönster) cachar också.
    {
        Räknande r(10.0f, 10.0f);
        ok(!r.appWindow(), "K10: fristående, utan fönster");
        Meter::measure(r, c);
        Meter::measure(r, c);
        ok(r.mätningar == 1, "K10: fristående widget cachar (fick " +
                                 std::to_string(r.mätningar) + ")");
    }

    // ---- K11. Gruppramens höjd för bredd: ramen frågar barnet med
    // innerbredden, svaret återanvänds per bredd, och en ändring i barnet når
    // ramens cachade svar. Ramens höjd är barnets 33 + rubrikbandet (FalskFonts
    // höjd, `uiFontSize`) + luften två gånger.
    {
        glaze::GroupBox g;
        Räknande        barn(0.0f, 0.0f);
        barn.hojd    = 33.0f;
        barn.anchors = {true, true, true, false};
        g.adopt(barn);
        const float band   = st.uiFontSize;
        const float väntat = 33.0f + band + 2.0f * st.groupPad;

        for (int i = 0; i < 3; ++i) {
            const auto h = Meter::measureHeightForWidth(g, c, 200.0f);
            ok(h && nära(*h, väntat),
               "K11: gruppramens höjd för bredd är barnets plus bandet och luften");
        }
        ok(barn.höjdfrågor == 1,
           "K11: tre frågor vid samma bredd frågar barnet EN gång (fick " +
               std::to_string(barn.höjdfrågor) + ")");
        Meter::measureHeightForWidth(g, c, 300.0f);
        ok(barn.höjdfrågor == 2,
           "K11: en annan bredd frågar barnet igen (fick " +
               std::to_string(barn.höjdfrågor) + ")");
        Meter::measureHeightForWidth(g, c, 200.0f);
        ok(barn.höjdfrågor == 2,
           "K11: den första bredden ligger kvar (fick " +
               std::to_string(barn.höjdfrågor) + ")");

        barn.hojd = 50.0f;
        barn.invalidate();
        const auto ny = Meter::measureHeightForWidth(g, c, 200.0f);
        ok(ny && nära(*ny, 50.0f + band + 2.0f * st.groupPad) &&
               barn.höjdfrågor == 3,
           "K11: invalidate() på barnet når ramens cachade höjd (fick " +
               std::to_string(barn.höjdfrågor) + " frågor)");

        g.height = 40.0f;
        ok(!Meter::measureHeightForWidth(g, c, 200.0f),
           "K11: satt height ger ingen höjd för bredd (den satta vinner)");
        ok(barn.höjdfrågor == 3, "K11: …och barnet frågas inte");
    }
}

// ------------------------------------------- 5. tabellens höjd ur raderna
//
// En tabell utan satt höjd mäts ur RADERNA: huvudet + de synliga platserna ×
// radhöjden + ramens indrag — i LOGISKA px, samma svar i skala 1 och 2 — och
// `heightForWidth` lägger till listens tjocklek när kolumnerna inte ryms i
// bredden. Facit räknas ur stilens mått, aldrig ur tabellens geometri.
// SABOTAGEN den fäller: en höjd som multipliceras med skalan (T1 i skala 2),
// höjden ur `rowCount` och inte ur platserna (T2 — den ihopfällda kategorin),
// en fällning som inte invaliderar (T2 — mätcachen står kvar på gamla höjden)
// och listens tjocklek glömd (T3).
void tabellensHojd()
{
    std::printf("\n=== 5. tabellens höjd ur raderna ===\n");

    const glaze::Style& st  = glaze::defaultStyle(glaze::UI::Slate);
    const float         ram = 2.0f * st.panelInset;
    for (const float scale : {1.0f, 2.0f}) {
        const std::string skala = " (skala " + std::to_string(int(scale)) + ")";
        FalskFont         f(7.0f * scale, st.uiFontSize * scale);
        const glaze::Ctx  c = ctxFör(st, f, scale);

        glaze::ListView l;
        l.width = 300.0f;
        l.addColumn("A", 100.0f);
        l.addColumn("B", 100.0f);
        l.setRows({{{"a"}},
                   {.cells = {"K"}, .kind = glaze::Table::RowKind::Category},
                   {{"b"}}, {{"c"}}});
        const gfx::Sizef s = Meter::measure(l, c);
        ok(nära(s.h, st.tableHeaderH + 4.0f * st.listRowH + ram) &&
               nära(s.w, 300.0f),
           "T1: höjden är huvudet + platserna × radhöjden + ramen, logiskt" +
               skala + " — fick " + std::to_string(s.h));

        l.setExpanded(1, false);
        ok(nära(Meter::measure(l, c).h,
                st.tableHeaderH + 2.0f * st.listRowH + ram),
           "T2: en ihopfälld kategori når mätcachen" + skala);
        l.setExpanded(1, true);

        const auto smal = Meter::measureHeightForWidth(l, c, 150.0f);
        const auto bred = Meter::measureHeightForWidth(l, c, 400.0f);
        const float bas = st.tableHeaderH + 4.0f * st.listRowH + ram;
        ok(smal && bred && nära(*smal, bas + st.scrollThick) && nära(*bred, bas),
           "T3: heightForWidth — listens tjocklek när kolumnerna inte ryms" +
               skala);

        l.height = 90.0f;
        ok(nära(Meter::measure(l, c).h, 90.0f) &&
               !Meter::measureHeightForWidth(l, c, 300.0f),
           "T4: en satt höjd vinner" + skala);
    }
}


// ------------------------------------------- 6. DEN TÄTA RITNINGENS GOLV
//
// Tre förmågor en tät ritning (Cad) bygger på, mätta oberoende av vilka tal
// en stil väljer:
//   G1  FOKUSRINGEN ryms i skadans marginal: `Widget::drawFocusRing` sticker
//       ut `focusOffset` px (pennan ritas innanför ringens rekt), och
//       `overdraw` är det `paintBounds` ritar om — i varje inbyggd stil.
//   G2  KONTROLLHÖJDEN: `Style::controlH` är ett GOLV för knappen, fältet,
//       rullgardinen och färgväljaren (`controlHeight`), i LOGISKA px i båda
//       skalorna; ett golv under det naturliga måttet ändrar ingenting, och
//       en satt höjd vinner.
//   G3  PIXELFÄSTNINGEN: med `Style::pixelSnap` når rektanglarnas kanter,
//       pennorna och hårlinjernas ändar renderaren som HELA fysiska px —
//       utan den rakt igenom, så Slate och Glaze ritar som förut.
// SABOTAGEN den fäller: en ring som läser `focusOffset` med fel tecken
// eller en stil vars ring sticker ut förbi `overdraw` (G1); en kontroll som
// räknar höjden förbi `controlHeight` (G2); en `fäst` som glömts i
// `Draw::rect`, `frame` eller `line`, eller som fäster också utan flaggan (G3).

// Fångar det Draw lämnar renderaren.
struct Inspelning final : gfx::NullRenderer {
    std::vector<gfx::Rectf> rektar;
    std::vector<float>      pennor;
    std::vector<float>      linjeTal;
    void fillRoundedRect(const gfx::Rectf& r, float, gfx::Color) override
    {
        rektar.push_back(r);
    }
    void fillRect(const gfx::Rectf& r, gfx::Color) override { rektar.push_back(r); }
    void strokeRoundedRect(const gfx::Rectf& r, float, gfx::Color,
                           float w) override
    {
        rektar.push_back(r);
        pennor.push_back(w);
    }
    void line(float x1, float y1, float x2, float y2, gfx::Color) override
    {
        linjeTal.insert(linjeTal.end(), {x1, y1, x2, y2});
    }
};

bool heltal(float v) { return std::floor(v) == v; }

bool alltHelt(const Inspelning& in)
{
    for (const gfx::Rectf& r : in.rektar)
        if (!heltal(r.x) || !heltal(r.y) || !heltal(r.w) || !heltal(r.h))
            return false;
    for (float v : in.pennor)
        if (!heltal(v))
            return false;
    for (float v : in.linjeTal)
        if (!heltal(v))
            return false;
    return !in.rektar.empty() && !in.linjeTal.empty();
}

void tätaGolvet()
{
    std::printf("\n=== 6. den täta ritningens golv ===\n");

    // ---- G1: ringen ryms i overdraw.
    const std::pair<glaze::UI, const char*> uin[] = {
        {glaze::UI::Glaze, "Glaze"}, {glaze::UI::Slate, "Slate"},
        {glaze::UI::Cad, "Cad"}};
    for (const auto& [u, namn] : uin)
        for (int i = 0; i < glaze::styleCount(u); ++i) {
            const glaze::Style& st = glaze::styleAt(u, i);
            ok(st.focusOffset <= st.overdraw,
               std::string("G1: fokusringen ryms i overdraw — ") + namn + "/" +
                   st.name +
                   " (" + std::to_string(st.focusOffset) + " ≤ " +
                   std::to_string(st.overdraw) + ")");
        }

    // ---- G2: kontrollhöjdens golv.
    const glaze::Style& bas  = glaze::defaultStyle(glaze::UI::Slate);
    glaze::Style        golv = bas;   // egna adresser: mätcachens miljö
    golv.controlH            = 40.0f;
    glaze::Style lågt        = bas;
    lågt.controlH            = 1.0f;   // under det naturliga måttet
    for (const float scale : {1.0f, 2.0f}) {
        const std::string skala = " (skala " + std::to_string(int(scale)) + ")";
        FalskFont         f(7.0f * scale, bas.uiFontSize * scale);
        auto höjd = [&](const char* typ, const glaze::Style& st) {
            std::unique_ptr<glaze::Widget> w = glaze::makeWidget(typ);
            if (auto* b = dynamic_cast<glaze::Button*>(w.get()))
                b->setText("OK");
            return w ? Meter::measure(*w, ctxFör(st, f, scale)).h : -1.0f;
        };
        for (const char* typ : {"button", "textinput", "dropdown", "colorpicker"}) {
            const float natur = höjd(typ, bas);
            ok(natur > 0.0f && natur < 40.0f && nära(höjd(typ, golv), 40.0f),
               std::string("G2: golvet 40 lyfter ") + typ + skala +
                   " — naturligt " + std::to_string(natur));
            ok(nära(höjd(typ, lågt), natur),
               std::string("G2: ett golv under det naturliga ändrar inte ") +
                   typ + skala);
        }
        glaze::Button satt;
        satt.setText("OK");
        satt.height = 12.0f;
        ok(nära(Meter::measure(satt, ctxFör(golv, f, scale)).h, 12.0f),
           "G2: en satt höjd vinner över golvet" + skala);
    }

    // ---- G3: pixelfästningen.
    glaze::Style fäst   = bas;
    fäst.pixelSnap      = true;
    FalskFont      f(7.0f, bas.uiFontSize);
    const gfx::Color fg{10, 20, 30, 255};
    auto rita = [&](const glaze::Style& st, Inspelning& in) {
        glaze::Ctx c = ctxFör(st, f, 1.25f);
        c.r          = &in;
        c.box        = gfx::Rectf{10.3f, 20.6f, 100.0f, 50.0f};
        glaze::Draw::rect(c, gfx::Rectf{0.3f, 0.7f, 10.1f, 5.2f}, 0.0f, fg);
        glaze::Draw::frame(c, gfx::Rectf{1.1f, 2.2f, 30.3f, 9.9f}, 2.0f,
                           glaze::Pen{fg, 1.3f});
        glaze::Draw::frame(c, gfx::Rectf{1.1f, 2.2f, 30.3f, 9.9f}, 0.0f,
                           glaze::Pen{fg, 0.0f});
        glaze::Draw::line(c, 0.2f, 3.3f, 20.4f, 3.3f, glaze::Pen{fg, 0.0f});
        glaze::Draw::line(c, 0.2f, 3.3f, 20.4f, 3.3f, glaze::Pen{fg, 2.3f});
        glaze::Draw::line(c, 4.3f, 0.1f, 4.3f, 9.7f, glaze::Pen{fg, 2.3f});
    };
    Inspelning med, utan;
    rita(fäst, med);
    rita(bas, utan);
    ok(alltHelt(med), "G3: med pixelSnap når kanterna, pennorna och "
                      "hårlinjernas ändar renderaren som hela px");
    ok(!utan.rektar.empty() && !heltal(utan.rektar.front().x),
       "G3: utan pixelSnap går flyttalen rakt igenom (Slate ritar som förut)");
    ok(med.rektar.size() == utan.rektar.size() &&
           med.linjeTal.size() == utan.linjeTal.size(),
       "G3: fästningen ritar samma former, bara på hela px");
}

} // namespace

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "-v") == 0)
            g_verbose = true;

    std::printf("measure_gate — mätvägens enhet (headless)\n");

    registerLoopen();
    basensDefault();
    hojdForBredd();
    mätcachen();
    tabellensHojd();
    tätaGolvet();

    std::printf("\n%d fall, %d fel\n", g_fall, g_fel);
    return g_fel == 0 ? 0 : 1;
}

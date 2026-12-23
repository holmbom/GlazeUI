// dock_fill_gate — DOCKNINGEN UTAN HUVUDYTA och de DELADE RUTORNA.
//
// Kör:  ./build/tests/dock_fill_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll · 77 = ingen display
//       (ctest räknar den som SKIPPED, aldrig grön)
//
// Headless, mot HANDRÄKNADE ytor (skala 1 och 2):
//   G1–G3  fyllaren, hälften var, ett satt mått mot en andel i två
//          fönsterbredder
//   G4     1 över 5: en rad som halveras för varje panel
//   G5–G6  `splitPanel`: grannarna BITVIS oförändrade, delad igen åt andra
//          hållet, minimimåttet genom en delning
//   G7     den innersta stängs — nästa fyller; ingen kvar — huvudytan visas
//   G8     det innanför behåller sitt golv, handtaget ytterst
//   R1–R3  en stängd del ger grannen platsen och kommer tillbaka på sin, en
//          borttagen slår ihop delningen, en ägd panel förstörs
//   O1–O2  ordningen: `setShowCenter` före och efter adoptionen, och en ny
//          panel efter en gammal andel
//   S1–S4  strängen: tur och retur med `d=` och andelen, en trasig form per
//          regel, ett okänt namn i en delning
// I ett offscreen-fönster genom den riktiga ingången:
//   D1–D3  1/5 och 3/2 med flikar dragna ur en grupp, samma ytor var den
//          första panelen än stod, och platshållaren i pixlar
//   D4–D6  kantzonen, den ensamma panelen, en ryckning i rubriken
//   D7     skikten: andelen, magneten, golvet och ett skikt i en delad ruta
//   K1–K3  Ctrl+Tab i layoutens ordning, fokus när en panel stängs, Tab når
//          inte det dolda i huvudytan
//   T1–T2  `removePanel` ur `onChange` när ✕ stängde panelen
//
// SABOTAGE som ska fälla: `fyller` alltid falskt (G1), andelen räknad av hela
// ytan (G2), `splitOn` som delar hela cellen (G5), `showsChild` alltid sant
// (G7, K3), `prune` utan ihopslagning (R2), `dockEdgeZone` 0 (D4).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <gfx/null_renderer.h>
#include <glaze/glaze.h>

namespace {

int  g_fails   = 0;
int  g_cases   = 0;
bool g_skip    = false;
bool g_verbose = false;

void check(bool ok, const std::string& what, const std::string& fick = "")
{
    ++g_cases;
    if (!ok)
        ++g_fails;
    if (!ok || g_verbose)
        std::printf("  %s  %s%s%s\n", ok ? "ok " : "FEL", what.c_str(),
                    fick.empty() ? "" : " — fick ", fick.c_str());
}

bool lika(const gfx::Rectf& a, const gfx::Rectf& b)
{
    const auto n = [](float x, float y) { return std::abs(x - y) < 0.05f; };
    return n(a.x, b.x) && n(a.y, b.y) && n(a.w, b.w) && n(a.h, b.h);
}

bool exakt(const gfx::Rectf& a, const gfx::Rectf& b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

std::string text(const gfx::Rectf& r)
{
    char b[96];
    std::snprintf(b, sizeof b, "{%.2f %.2f %.2f %.2f}", double(r.x), double(r.y),
                  double(r.w), double(r.h));
    return b;
}

class StegFont final : public gfx::NullFont {
public:
    gfx::Sizef measure(const std::string& s) const override
    {
        return {8.0f * float(s.size()), 16.0f};
    }
    float height() const override { return 16.0f; }
    bool  valid() const override { return true; }
};

StegFont g_font;

struct Yta final : glaze::Widget {
    void draw(const glaze::Ctx&) override {}
};

// Värden i en yta, med panelerna a–f som BARN i den ordning ett fall adopterar
// dem, och ett barn i huvudytan.
struct Rigg {
    Yta              rot;
    glaze::DockHost  host;
    glaze::DockPanel p[6];
    glaze::Panel     mitt;
    glaze::Ctx       c{};

    explicit Rigg(float b = 600, float h = 400, float skala = 1)
    {
        const char* namn[] = {"a", "b", "c", "d", "e", "f"};
        for (int i = 0; i < 6; ++i)
            p[i].name = namn[i];
        host.anchors = {true, true, true, true};
        host.setShowCenter(false);
        rot.anchors = {true, true, true, true};
        rot.adopt(host);
        host.adopt(mitt);
        c.font  = &g_font;
        c.scale = skala;
        c.ui    = glaze::UI::Slate;
        c.style = &glaze::defaultStyle(glaze::UI::Slate);
        c.theme = &glaze::Theme::slateDefault().light;
        c.area  = {0, 0, b * skala, h * skala};
    }
    float      t() const { return c.style->splitterThick; }
    void       in(int i, glaze::Dock d = glaze::Dock::Left)
    {
        p[i].dock = d;
        host.adopt(p[i]);
    }
    gfx::Rectf r(const glaze::Widget& w)   // i LOGISKA px
    {
        glaze::Ctx hc  = c;
        hc.area        = rot.childArea(c);
        glaze::Ctx bc  = hc;
        bc.area        = host.childArea(hc);
        gfx::Rectf ut  = w.resolve(bc);
        for (float* v : {&ut.x, &ut.y, &ut.w, &ut.h})
            *v /= c.scale;
        return ut;
    }
    void är(const char* fall, int i, const gfx::Rectf& facit)
    {
        const gfx::Rectf f = r(p[i]);
        check(lika(f, facit), std::string(fall) + ": " + p[i].name + " " +
                                  text(facit), text(f));
    }
};

using glaze::Dock;

void fallGeometri(float skala)
{
    std::printf("\n=== GEOMETRIN, skala %g ===\n", double(skala));
    {
        Rigg r(600, 400, skala);
        r.in(0);
        r.är("G1 en ensam panel fyller värden", 0, {0, 0, 600, 400});
        r.in(1);
        r.är("G2 hälften var", 0, {0, 0, 297, 400});
        r.är("G2 hälften var", 1, {303, 0, 297, 400});
        r.p[2].dock = Dock::Fill;
        r.host.adopt(r.p[2]);
        r.är("G2 utan kant — innerst", 2, {454.5f, 0, 145.5f, 400});
    }
    for (const float b : {600.0f, 1200.0f}) {
        Rigg r(b, 400, skala);
        r.p[0].width = 150;
        r.in(0);
        r.in(1);
        r.är("G3 ett satt mått står still", 0, {0, 0, 150, 400});
        r.är("G3 …och resten följer fönstret", 1, {156, 0, b - 156, 400});
    }
    {
        Rigg r(600, 400, skala);
        r.in(0, Dock::Top);
        r.in(1, Dock::Top);
        for (int i = 2; i < 6; ++i) {
            r.host.adopt(r.p[i]);
            r.host.dockPanel(r.p[i], r.p[i - 1], Dock::Right);
        }
        const float y = 203, h = 197;
        r.är("G4 1 över 5", 0, {0, 0, 600, 197});
        r.är("G4 1 över 5", 1, {0, y, 288, h});
        r.är("G4 1 över 5", 2, {294, y, 144, h});
        r.är("G4 1 över 5", 3, {444, y, 72, h});
        r.är("G4 1 över 5", 4, {522, y, 36, h});
        r.är("G4 1 över 5", 5, {564, y, 36, h});
    }
    {
        Rigg r(612, 406, skala);
        r.in(0, Dock::Top);
        for (int i : {1, 2}) {
            r.host.adopt(r.p[i]);
            r.host.dockPanel(r.p[i], r.p[0], Dock::Right);
        }
        // a | c | b, vikterna 1/4 · 1/4 · 1/2
        r.är("G5 raden före", 0, {0, 0, 150, 406});
        const gfx::Rectf a = r.r(r.p[0]), b = r.r(r.p[1]);
        r.host.adopt(r.p[3]);
        r.host.splitPanel(r.p[3], r.p[2], Dock::Bottom);
        check(exakt(a, r.r(r.p[0])) && exakt(b, r.r(r.p[1])),
              "G5 grannarna är bitvis oförändrade");
        r.är("G5 rutan delad på höjden", 2, {156, 0, 150, 200});
        r.är("G5 rutan delad på höjden", 3, {156, 206, 150, 200});
        r.host.adopt(r.p[4]);
        r.host.splitPanel(r.p[4], r.p[3], Dock::Left);
        r.är("G5 den delade delad igen", 4, {156, 206, 72, 200});
        r.är("G5 den delade delad igen", 3, {234, 206, 72, 200});
        check(exakt(a, r.r(r.p[0])) && lika({156, 0, 150, 200}, r.r(r.p[2])),
              "G5 …och ingen annan ruta rör sig");
        r.p[4].setMinimumSize(200, 0);
        check(std::abs(r.r(r.p[4]).w - 200.0f) < 0.05f &&
                  r.r(r.p[2]).w >= 200.0f + r.t(),
              "G6 ett minimimått i en del vidgar hela kolumnen",
              text(r.r(r.p[4])) + text(r.r(r.p[2])));
        const gfx::Rectf sist = r.r(r.p[1]);
        check(std::abs(sist.x + sist.w - 612.0f) < 0.05f,
              "G6 …och raden slutar vid kanten", text(sist));
    }
    {
        Rigg r(600, 400, skala);
        r.in(0);
        r.in(1);
        check(!r.host.showsChild(r.mitt) && r.r(r.mitt).w <= 0.0f,
              "G7 huvudytan finns inte medan en panel visas");
        r.p[1].hide();
        r.är("G7 den innersta stängd — nästa fyller", 0, {0, 0, 600, 400});
        r.p[0].hide();
        check(r.host.showsChild(r.mitt) && lika(r.r(r.mitt), {0, 0, 600, 400}),
              "G7 ingen panel kvar — huvudytan får allt", text(r.r(r.mitt)));
        r.p[1].show();
        check(!r.host.showsChild(r.mitt), "G7 en panel visas igen — den är borta");
        r.är("G7 …och panelen fyller", 1, {0, 0, 600, 400});
    }
    {
        Rigg r(600, 400, skala);
        r.p[0].width = 5000;
        r.in(0);
        r.in(1);
        const float golv = r.c.style->dockHeaderH;
        r.är("G8 det innanför behåller sitt golv", 1, {600 - golv, 0, golv, 400});
        r.p[0].width = 0;
        r.p[0].setCollapsed(true);
        const float hh = r.c.style->dockHandleH;
        r.är("G8 handtaget ytterst, resten fylls", 1, {hh, 0, 600 - hh, 400});
        r.host.setShowCenter(true);
        r.är("G8 med huvudyta gäller det förvalda måttet", 1,
             {hh, 0, r.c.style->dockDefaultSize, 400});
        check(r.host.showsChild(r.mitt), "G8 …och huvudytan visas");
    }
}

void fallBorttagning()
{
    std::printf("\n=== BORTTAGNINGEN ===\n");
    Rigg r;
    r.in(0);
    r.in(1);
    const std::string före = r.host.layout();
    const gfx::Rectf  hel  = r.r(r.p[1]);
    r.host.adopt(r.p[2]);
    r.host.splitPanel(r.p[2], r.p[1], Dock::Right);
    const gfx::Rectf del = r.r(r.p[1]);
    r.p[2].hide();
    check(exakt(r.r(r.p[1]), hel), "R1 en stängd del ger grannen hela rutan",
          text(r.r(r.p[1])));
    r.p[2].show();
    check(exakt(r.r(r.p[1]), del), "R1 …och kommer tillbaka på sin plats",
          text(r.r(r.p[1])));
    r.host.removePanel(r.p[2]);
    check(r.host.layout() == före && r.p[2].parent() == nullptr,
          "R2 en borttagen del slår ihop delningen", r.host.layout());
    auto*                     ägd = r.host.add<glaze::DockPanel>("Ägd");
    const std::weak_ptr<char> liv = ägd->lifeToken();
    r.host.removePanel(*ägd);
    check(liv.expired() && r.host.layout() == före,
          "R3 en ägd panel förstörs", r.host.layout());
}

// ORDNINGEN: värden utan huvudyta före och efter adoptionen, och en ny panel
// efter en gammal andel.
void fallOrdning()
{
    std::printf("\n=== ORDNINGEN ===\n");
    Rigg före, efter;
    efter.host.setShowCenter(true);
    for (Rigg* r : {&före, &efter}) {
        r->in(0, Dock::Left);
        r->in(1, Dock::Top);
        r->in(2, Dock::Left);
    }
    efter.host.setShowCenter(false);
    check(före.host.layout() == efter.host.layout() &&
              lika(före.r(före.p[1]), {303, 0, 297, 197}) &&
              exakt(före.r(före.p[2]), efter.r(efter.p[2])),
          "O1 setShowCenter före och efter adoptionen ger samma layout",
          efter.host.layout());
    Rigg r;
    for (int i = 0; i < 3; ++i)
        r.in(i);
    r.host.setLayout("v2;s=left;c=1;p=a,1,0,1,0,0,0;s=left,0.25;c=1;"
                     "p=b,1,0,1,0,0,0;s=left;c=1;p=c,1,0,1,0,0,0");
    r.host.removePanel(r.p[2]);
    r.in(3);
    r.är("O2 en ny panel delar lika, också efter en gammal andel", 1,
         {303, 0, 145.5f, 400});
}

void fallStrang()
{
    std::printf("\n=== STRÄNGEN ===\n");
    Rigg r;
    for (int i = 0; i < 4; ++i)
        r.in(i);
    const std::string hel =
        "v2;s=left,0.25;c=1;p=a,1,0,1,0,0,0;s=top;c=1;p=b,1,0,1,0,0,0;"
        "d=0.5,2;c=1;p=c,1,0,1,0,0,0;c=1;p=d,1,0,1,0,0,0";
    check(r.host.setLayout(hel) && r.host.layout() == hel,
          "S1 tur och retur", r.host.layout());
    r.är("S2 en fjärdedel av det som återstår", 0, {0, 0, 148.5f, 400});
    r.är("S2 delningen ur strängen", 2, {453.5f, 0, 146.5f, 197});
    r.är("S2 delningen ur strängen", 3, {453.5f, 203, 146.5f, 197});

    const std::string p = "p=a,1,0,1,0,0,0";
    std::string       djup = "v2;s=left";
    for (int i = 0; i < 40; ++i)
        djup += ";d=1,2;c=1;p=x" + std::to_string(i) + ",1,0,1,0,0,0";
    djup += ";c=1;" + p;
    const std::pair<const char*, std::string> trasiga[] = {
        {"en del", "v2;s=left;d=1,1;c=1;" + p},
        {"för få delar", "v2;s=left;d=1,2;c=1;" + p},
        {"för få före nästa remsa", "v2;s=left;d=1,2;c=1;" + p +
                                        ";s=top;c=1;p=b,1,0,1,0,0,0"},
        {"antalet inget heltal", "v2;s=left;d=1,x;c=1;" + p},
        {"vikten noll", "v2;s=left;d=0,2;c=1;" + p + ";c=1;p=b,1,0,1,0,0,0"},
        {"utan remsa", "v2;d=1,2;c=1;" + p + ";c=1;p=b,1,0,1,0,0,0"},
        {"andelen noll", "v2;s=left,0;c=1;" + p},
        {"andelen ett", "v2;s=left,1;c=1;" + p},
        {"andelen NaN", "v2;s=left,nan;c=1;" + p},
        {"för djupt", djup},
        {"jätteantal", "v2;s=left;d=1,2147483647;c=1;" + p},
    };
    for (const auto& [vad, s] : trasiga)
        check(!r.host.setLayout(s) && r.host.layout() == hel,
              std::string("S3 avvisas helt: ") + vad, r.host.layout());

    check(r.host.setLayout("v2;s=left;d=1,2;c=1;" + p +
                           ";c=1;p=borta,1,0,1,0,0,0"),
          "S4 ett okänt namn i en delning hoppas över");
    check(r.host.layout().find("d=") == std::string::npos,
          "S4 …och delningen slås ihop", r.host.layout());
}

// ------------------------------------------------------------ fönstret

struct Vard : glaze::AppWindow {
    using glaze::AppWindow::handleEvent;
    glaze::DockHost  host;
    glaze::DockPanel p[6];
    glaze::TextInput f[6];
    glaze::Button    ny{"Ny"};

    explicit Vard(Dock första)
        : glaze::AppWindow("dock_fill_gate", 600, 400, gfx::Chrome::None)
    {
        setOffscreen(true);
        host.dock = Dock::Fill;
        host.setShowCenter(false);
        root().adopt(host);
        host.adopt(ny);
        const char* namn[] = {"a", "b", "c", "d", "e", "f"};
        for (int i = 0; i < 6; ++i) {
            p[i].name = namn[i];
            p[i].setText(namn[i]);
            p[i].dock = första;
            f[i].dock = Dock::Top;
            p[i].adopt(f[i]);
            host.adopt(p[i]);
            if (i)
                host.dockPanel(p[i], p[0], Dock::Fill);
        }
    }
    float       s() { return window().uiScale(); }
    gfx::Rectf  r(glaze::Widget& w)
    {
        gfx::Rectf ut = w.resolve(w.behaviorCtx());
        for (float* v : {&ut.x, &ut.y, &ut.w, &ut.h})
            *v /= s();
        return ut;
    }
    void mus(gfx::EventType t, float x, float y)
    {
        gfx::Event e;
        e.type     = t;
        e.windowId = window().id();
        e.mouseX   = x * s();
        e.mouseY   = y * s();
        e.button   = gfx::MouseButton::Left;
        handleEvent(e);
    }
    void tangent(gfx::Key k, std::uint32_t mods = 0)
    {
        gfx::Event e;
        e.type     = gfx::EventType::KeyDown;
        e.windowId = window().id();
        e.key      = k;
        e.mods     = mods;
        handleEvent(e);
    }
    void dra(gfx::Pointf från, gfx::Pointf till, bool släpp = true)
    {
        mus(gfx::EventType::MouseButtonDown, från.x, från.y);
        mus(gfx::EventType::MouseMotion, till.x, till.y);
        if (släpp)
            mus(gfx::EventType::MouseButtonUp, till.x, till.y);
    }
    // Fliken för den `nr`:te av `antal` i raden under rutan `g`.
    gfx::Pointf flik(const gfx::Rectf& g, int nr, int antal)
    {
        const float b = (g.w - float(antal - 1) * style().tabGap) / float(antal);
        return {g.x + float(nr) * (b + style().tabGap) + b / 2.0f,
                g.y + g.h + style().tabHeaderH / 2.0f};
    }
    // `in` skiljer två tryck åt: samma punkt två gånger är ett dubbelklick.
    gfx::Pointf rubrik(int i, float in = 30.0f)
    {
        const gfx::Rectf q = r(p[i]);
        return {q.x + in, q.y + style().dockHeaderH / 2.0f};
    }
    std::uint32_t pixel(float x, float y)
    {
        window().renderFrame();
        std::vector<std::uint8_t> b;
        int                       w = 0, h = 0;
        if (!window().captureFrame(b, w, h))
            return 0;
        const std::size_t i =
            (std::size_t(y * s()) * std::size_t(w) + std::size_t(x * s())) * 4u;
        return std::uint32_t(b[i]) << 16 | std::uint32_t(b[i + 1]) << 8 | b[i + 2];
    }
    // Fokus står i panelen `i`:s fält?
    int fokus()
    {
        for (int i = 0; i < 6; ++i)
            if (f[i].focused())
                return i;
        return -1;
    }
};

std::string ytor(Vard& w)
{
    std::string s;
    for (glaze::DockPanel& q : w.p)
        s += q.name + text(w.r(q));
    return s;
}

// Fliken `i` dras till en punkt i panelen `mål`: andelen (fx, fy) av dess yta.
void draFlik(Vard& w, int synlig, int nr, int antal, int mål, float fx, float fy)
{
    const gfx::Rectf g = w.r(w.p[synlig]);
    const gfx::Rectf m = w.r(w.p[mål]);
    w.dra(w.flik(g, nr, antal), {m.x + m.w * fx, m.y + m.h * fy});
}

bool öppna(Vard& w)
{
    glaze::Style st = w.style();
    st.dockAnimMs   = 0;
    w.setWindowStyle(st);
    w.show();
    if (w.isOpen())
        return true;
    g_skip = true;
    return false;
}

void fallDrag()
{
    std::printf("\n=== DRAGET ===\n");
    std::string förra;
    for (const Dock första : {Dock::Left, Dock::Top, Dock::Right, Dock::Bottom}) {
        Vard w(första);
        if (!öppna(w))
            return;
        // 1 ÖVER 5: b ut under gruppen, sedan resten i raden till höger. Den
        // översta fliken är f (dockad sist), och raden är a b c d e f.
        w.p[1].activate();
        const float in = w.pixel(300, 300), ut = w.pixel(300, 60);
        const gfx::Rectf g = w.r(w.p[1]);
        w.dra(w.flik(g, 1, 6), {300, g.y + g.h * 0.85f}, false);
        if (första == Dock::Left)
            check(in != w.pixel(300, 300) && ut == w.pixel(300, 60),
                  "D2 platshållaren är rutans nedre halva");
        w.mus(gfx::EventType::MouseButtonUp, 300, g.y + g.h * 0.85f);
        check(lika(w.r(w.p[1]), {0, 203, 600, 197}),
              "D1 en flik dragen till rutans nederkant tar nedre halvan",
              text(w.r(w.p[1])));
        for (int i = 2; i < 6; ++i) {
            w.p[i].activate();
            draFlik(w, i, 1, 7 - i, i - 1, 0.72f, 0.5f);
        }
        check(lika(w.r(w.p[0]), {0, 0, 600, 197}) &&
                  lika(w.r(w.p[2]), {294, 203, 144, 197}) &&
                  lika(w.r(w.p[5]), {564, 203, 36, 197}),
              "D1 1 över 5 med musen", ytor(w));
        if (!förra.empty())
            check(ytor(w) == förra,
                  "D1 samma ytor var den första panelen än stod", ytor(w));
        förra = ytor(w);
    }
    {
        // 3 ÖVER 2: b och c till höger i raden, d mot värdens nederkant (hela
        // bredden) och e till höger om den.
        Vard w(Dock::Left);
        if (!öppna(w))
            return;
        w.p[5].hide();
        w.p[1].activate();
        draFlik(w, 1, 1, 5, 1, 0.85f, 0.5f);
        w.p[2].activate();
        draFlik(w, 2, 1, 4, 1, 0.85f, 0.5f);
        w.p[3].activate();
        const gfx::Rectf g = w.r(w.p[3]);
        w.dra(w.flik(g, 1, 3), {300, 395});
        w.p[4].activate();
        draFlik(w, 4, 1, 2, 3, 0.85f, 0.5f);
        check(lika(w.r(w.p[0]), {0, 0, 294, 197}) &&
                  lika(w.r(w.p[1]), {300, 0, 147, 197}) &&
                  lika(w.r(w.p[2]), {453, 0, 147, 197}) &&
                  lika(w.r(w.p[3]), {0, 203, 297, 197}) &&
                  lika(w.r(w.p[4]), {303, 203, 297, 197}),
              "D3 3 över 2 med musen", ytor(w));
        // KANTZONEN: precis innanför delas rutan, inne i den hela kanten.
        const std::string läge = w.host.layout();
        w.dra(w.rubrik(4), {600 - w.style().dockEdgeZone - 2, 100});
        check(lika(w.r(w.p[4]), {527.25f, 0, 72.75f, 197}),
              "D4 utanför kantzonen delas rutan", text(w.r(w.p[4])));
        w.host.setLayout(läge);
        w.dra(w.rubrik(4, 70), {600 - w.style().dockEdgeZone + 2, 100});
        check(lika(w.r(w.p[4]), {303, 0, 297, 400}),
              "D4 i kantzonen tar panelen hela kanten", text(w.r(w.p[4])));
        // EN RYCKNING i rubriken ändrar ingenting.
        const std::string nu = w.host.layout();
        const gfx::Pointf rb = w.rubrik(1);
        w.dra(rb, {rb.x + 20, rb.y + 1});
        check(w.host.layout() == nu, "D6 en ryckning i rubriken dockar inget",
              w.host.layout());
        // SKIKTEN: mellan två celler, och mellan två remsor — andelen följer
        // sedan fönstret, magneten är hälften, och det innanför har sitt golv.
        for (int i = 2; i < 5; ++i)
            w.p[i].hide();
        w.host.setLayout("v2;s=left;c=1;p=a,1,0,1,0,0,0;s=top;c=1;p=b,1,0,1,0,0,0");
        w.dra({300, 200}, {150, 200});
        check(lika(w.r(w.p[0]), {0, 0, 147, 400}) &&
                  lika(w.r(w.p[1]), {153, 0, 447, 400}) &&
                  w.host.layout().find("s=left,0.24") != std::string::npos,
              "D7 skiktet mellan två remsor skriver andelen", w.host.layout() + ytor(w));
        w.dra({150, 200}, {305, 200});
        check(lika(w.r(w.p[0]), {0, 0, 297, 400}), "D7 magneten är hälften",
              text(w.r(w.p[0])));
        w.dra({300, 200}, {590, 200});
        check(w.r(w.p[1]).w >= w.style().dockHeaderH - 0.05f,
              "D7 det innanför behåller sitt golv", text(w.r(w.p[1])));
        w.host.setLayout("v2;s=left;d=1,2;c=1;p=a,1,0,1,0,0,0;d=1,2;c=1;"
                         "p=b,1,0,1,0,0,0;c=1;p=c,1,0,1,0,0,0");
        const gfx::Rectf a0 = w.r(w.p[0]);
        w.dra({450, 200}, {450, 103});
        check(lika(w.r(w.p[1]), {303, 0, 297, 100}) &&
                  lika(w.r(w.p[2]), {303, 106, 297, 294}) && exakt(a0, w.r(w.p[0])),
              "D7 skiktet i en delad ruta rör bara dess två delar", ytor(w));
        w.host.setLayout(läge);
        for (int i = 1; i < 5; ++i)
            w.p[i].hide();
        const std::string ensam = w.host.layout();
        w.dra(w.rubrik(0), {4, 200});
        w.dra(w.rubrik(0, 70), {300, 380});
        check(w.host.layout() == ensam && lika(w.r(w.p[0]), {0, 0, 600, 400}),
              "D5 en ensam panel har ingenstans att ta vägen", w.host.layout());
    }
}

void fallFokus()
{
    std::printf("\n=== FOKUS ===\n");
    Vard w(Dock::Left);
    if (!öppna(w))
        return;
    // Skärmen: c | (a, b som flikar) — och layoutens ordning a b c.
    w.host.splitPanel(w.p[2], w.p[0], Dock::Right);
    for (int i : {3, 4, 5})
        w.p[i].hide();
    w.p[0].activate();
    w.f[0].focus();
    std::string väg;
    for (int i = 0; i < 3; ++i) {
        w.tangent(gfx::Key::Tab, gfx::kModCtrl);
        väg += std::to_string(w.fokus());
    }
    check(väg == "120", "K1 Ctrl+Tab går a, b (en inaktiv flik), c och runt", väg);
    w.tangent(gfx::Key::Tab, gfx::kModCtrl | gfx::kModShift);
    check(w.fokus() == 2, "K1 Ctrl+Shift+Tab går åt andra hållet",
          std::to_string(w.fokus()));
    w.p[2].hide();
    check(w.fokus() == 0 || w.fokus() == 1,
          "K2 en stängd panel lämnar fokus till en som syns",
          std::to_string(w.fokus()));
    const auto når = [&w](const glaze::Widget& x) {
        const std::vector<glaze::Widget*> o = w.focusOrder();
        return std::find(o.begin(), o.end(), &x) != o.end();
    };
    check(!når(w.ny), "K3 Tab når inte det i huvudytan medan en panel visas");
    w.p[0].hide();
    w.p[1].hide();
    check(når(w.ny), "K3 …men när ingen visas");
}

void fallStangning()
{
    std::printf("\n=== STÄNGNINGEN ===\n");
    bool kördes = false;
    Vard w(Dock::Left);
    auto ägd = std::make_unique<glaze::DockPanel>("ägd");
    ägd->name = "ägd";
    glaze::DockPanel*         q   = ägd.get();
    const std::weak_ptr<char> liv = q->lifeToken();
    w.host.adopt(std::move(ägd));
    w.host.dockPanel(*q, Dock::Right);
    w.host.onChange = [&] {
        if (!liv.expired() && !q->isVisible())
            w.host.removePanel(*q);
    };
    glaze::app().post([&] {
        kördes             = true;
        const gfx::Rectf r = w.r(*q);
        const float      h = w.style().dockHeaderH / 2.0f;
        w.mus(gfx::EventType::MouseButtonDown, r.x + r.w - h, r.y + h);
        w.mus(gfx::EventType::MouseButtonUp, r.x + r.w - h, r.y + h);
        check(!liv.expired() &&
                  w.host.layout().find("ägd") == std::string::npos,
              "T1 borttagen ur sin egen händelse: ute ur layouten, inte död",
              w.host.layout());
        glaze::app().post([&] {
            check(liv.expired(), "T1 …och förstörd i svansen");
            // Med en öppen meny i panelen VÄNTAR den tills menyn stängts.
            auto*                     m    = w.host.add<glaze::DockPanel>("m");
            const std::weak_ptr<char> mliv = m->lifeToken();
            auto meny = std::make_shared<glaze::Menu>();
            meny->addItem("Ett");
            meny->popupAt(*m, 10, 10);
            w.host.removePanel(*m);
            const int tak = 400;
            auto      steg = std::make_shared<std::function<void(int)>>();
            *steg = [&w, mliv, meny, steg, tak](int n) {
                if (n == 3)
                    check(!mliv.expired(), "T2 en öppen meny håller den kvar");
                if (n == 4)
                    meny->close();
                if (n > 4 && (mliv.expired() || n > tak)) {
                    check(mliv.expired(), "T2 …och den går när menyn stängts");
                    w.close();
                    glaze::app().post([steg] { *steg = nullptr; });
                    return;
                }
                w.window().renderFrame();
                glaze::app().post([steg, n] { (*steg)(n + 1); });
            };
            (*steg)(0);
        });
    });
    w.run();
    g_skip = g_skip || !kördes;
}

} // namespace

int main(int argc, char** argv)
{
    g_verbose = argc > 1 && std::strcmp(argv[1], "-v") == 0;
    std::printf("dock_fill_gate\n");
    fallGeometri(1);
    fallGeometri(2);
    fallBorttagning();
    fallOrdning();
    fallStrang();
    fallDrag();
    fallFokus();
    fallStangning();
    std::printf("%s  %d fall, %d fel\n", g_fails ? "FEL " : "OK  ", g_cases,
                g_fails);
    if (g_fails)
        return 1;
    return g_skip ? 77 : 0;
}

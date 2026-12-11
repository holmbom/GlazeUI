// tabstrip_gate — FLIKREMSANS grind (CAD_UI steg 5).
//
// Kör:  ./build/tests/tabstrip_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll
//
// Headless: inga fönster, ingen pump, ingen `gfx::init`. Mäter mot HANDRÄKNADE
// värden ur Slates `tab*`-mått (rad 28, luft 12, minst 48, lucka 2) och en font
// med teckensteget 7:
//
//   T1  registret och setProp-nycklarna.
//   T2  KOLLEKTIONSVOKABULÄREN: addTab/setTab/setTabs/removeTab, index utanför
//       är no-op, valet lagras som det sätts och läses klampat, och en
//       borttagen flik flyttar valet som flikkontrollen gör.
//   T3  GEOMETRIN — flikradens (delad med TabControl): naturalbredden, AUTO-
//       bredden med luckorna och `+`, och en full rad som krymper lika långt
//       och förskjuts så att den valda syns hel.
//   T4  MUSEN: ett tryck väljer (ett `onChange`, inget för den valda), stäng-
//       och `+`-knappen fyrar vid ett släpp över SAMMA knapp och aldrig annars,
//       och remsan tar varken bort eller lägger till en flik själv.
//   T5  TANGENTERNA: pilarna stannar i kanten, Ctrl-varianterna går runt om.
//   T6  RITNINGEN i Cad, inspelad: baslinjen och den valda flikens accentstreck
//       står mot INNEHÅLLET — nederkanten för `Top`, överkanten för `Bottom`.
//   T7  STÅENDE FLIKAR (CAD_UI steg 8): `Left`/`Right` är T3–T6 med axlarna
//       bytta — måttet, flikarna och knapparna längs höjden, Upp/Ner byter
//       flik (och är inte en liggande remsas), strecket och baslinjen i
//       höger- respektive vänsterkanten.
//
// SABOTAGE: en `removeTab` som inte flyttar valet (T2: "C" i stället för "B"),
// `+` på fel plats (T4: inget onAdd), ett klick som fyrar för den valda (T4:
// två onChange), strecket i fel kant (T6), en stående rad som läggs ut
// liggande (T7) och stängknappen i högerkanten på en stående flik (T7).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <gfx/null_renderer.h>

#include <glaze/glaze.h>

namespace {

int  g_fails   = 0;
int  g_cases   = 0;
bool g_verbose = false;

void check(bool ok, const std::string& what, const std::string& fick = "")
{
    ++g_cases;
    if (ok) {
        if (g_verbose)
            std::printf("  ok   %s\n", what.c_str());
        return;
    }
    std::printf("  FEL  %s%s\n", what.c_str(),
                fick.empty() ? "" : (" — fick " + fick).c_str());
    ++g_fails;
}

bool nära(float a, float b) { return std::fabs(a - b) < 0.01f; }

std::string tal(float v)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", v);
    return buf;
}

class FalskFont final : public gfx::NullFont {
public:
    gfx::Sizef measure(const std::string& s) const override
    {
        std::size_t n = 0;
        for (char ch : s)
            if ((static_cast<unsigned char>(ch) & 0xC0) != 0x80)
                ++n;
        return gfx::Sizef{7.0f * static_cast<float>(n), 13.0f};
    }
    float height() const override { return 13.0f; }
    bool  valid() const override { return true; }
    float prefixWidth(const std::string&, std::size_t bytes) const override
    {
        return 7.0f * static_cast<float>(bytes);
    }
    std::size_t byteIndexAtX(const std::string& s, float) const override
    {
        return s.size();
    }
    std::size_t fitWidth(const std::string& s, float) const override
    {
        return s.size();
    }
};

// Ytorna ritningen fyller — färg och rekt.
struct Inspelning final : gfx::NullRenderer {
    struct Yta {
        gfx::Rectf r;
        gfx::Color c;
    };
    std::vector<Yta> ytor;
    void fillRect(const gfx::Rectf& r, gfx::Color c) override
    {
        ytor.push_back({r, c});
    }
    void fillRoundedRect(const gfx::Rectf& r, float, gfx::Color c) override
    {
        ytor.push_back({r, c});
    }
};

struct Meter : glaze::Widget {
    using glaze::Widget::measure;
};

struct ProvRemsa : glaze::TabStrip {
    using glaze::TabStrip::draw;
    using glaze::TabStrip::keyDown;
    using glaze::TabStrip::mouseDown;
    using glaze::TabStrip::mouseUp;
    using glaze::TabStrip::mouseMove;
};

glaze::Ctx ctxFör(glaze::UI ui, gfx::Font& f, gfx::Renderer* r = nullptr)
{
    glaze::Ctx c{};
    c.r           = r;
    c.font        = &f;
    c.headingFont = nullptr;
    c.scale       = 1.0f;
    c.ui          = ui;
    c.style       = &glaze::defaultStyle(ui);
    c.theme       = &glaze::defaultTheme(ui).light;
    c.area        = {0.0f, 0.0f, 600.0f, 400.0f};
    return c;
}

// ------------------------------------------------------------ T1 registret

void fallRegistret()
{
    auto w = glaze::makeWidget("tabstrip");
    check(w && dynamic_cast<glaze::TabStrip*>(w.get()) != nullptr,
          "T1 registret: \"tabstrip\" ger en riktig glaze::TabStrip");
    check(w && w->focusable(), "T1 remsan är ett tabbstopp");

    glaze::TabStrip t;
    check(t.setProp("closable", "true") && t.isClosable() &&
              t.setProp("showAddButton", "true") && t.showsAddButton(),
          "T1 setProp: closable och showAddButton");
    check(t.setProp("alignment", "bottom") &&
              t.alignment() == glaze::TabStrip::Alignment::Bottom &&
              t.setProp("alignment", "left") &&
              t.alignment() == glaze::TabStrip::Alignment::Left &&
              t.setProp("alignment", "right") &&
              t.alignment() == glaze::TabStrip::Alignment::Right &&
              !t.setProp("alignment", "middle"),
          "T1 setProp: alignment (fyra sidor), och en okänd sida är false");
    check(t.setProp("selectedIndex", "2") && !t.setProp("selectedIndex", "x"),
          "T1 setProp: selectedIndex, och skräp är false");
}

// ---------------------------------------------- T2 kollektionsvokabulären

void fallVokabularen()
{
    glaze::TabStrip t;
    check(t.selectedIndex() == -1, "T2 utan flikar är valet −1");
    t.setSelectedIndex(2);
    t.addTab("A");
    t.addTab("B");
    check(t.selectedIndex() == 1, "T2 valet lagras och läses klampat",
          std::to_string(t.selectedIndex()));
    t.addTab("C");
    check(t.selectedIndex() == 2,
          "T2 ett val satt före flikarna gäller när de kommer");

    t.setTab(5, "X");
    t.setSelectedIndex(-1);
    check(t.tabCount() == 3 && t.selectedIndex() == 2,
          "T2 setTab utanför och ett negativt val är no-op");

    t.setTab(1, "Bee");
    check(t.tabText(1) == "Bee", "T2 setTab ersätter fliken");

    t.setSelectedIndex(1);
    t.removeTab(0);   // före den valda: valet följer fliken
    check(t.tabCount() == 2 && t.selectedIndex() == 0 && t.tabText(0) == "Bee",
          "T2 en borttagen flik FÖRE den valda flyttar valet med",
          std::to_string(t.selectedIndex()));
    t.addTab("D");
    t.setSelectedIndex(1);   // "C"
    t.removeTab(1);
    check(t.selectedIndex() == 1 && t.tabText(1) == "D",
          "T2 en borttagen VALD flik lämnar valet åt grannen till höger",
          t.tabText(t.selectedIndex()));
    t.removeTab(1);
    check(t.selectedIndex() == 0, "T2 … och den sista åt vänster");
    t.removeTab(9);
    check(t.tabCount() == 1, "T2 removeTab utanför är no-op");

    t.setTabs({{"Modell"}, {"Layout1"}, {"Layout2"}});
    check(t.tabCount() == 3 && t.tabText(2) == "Layout2" &&
              t.tabText(7).empty() && !t.tabImg(7).valid(),
          "T2 setTabs fyller om; läsvägarna utanför är tomma");
}

// ---------------------------------------------------------- T3 geometrin

void fallGeometrin()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    check(nära(st.tabHeaderH, 28) && nära(st.tabPadX, 12) &&
              nära(st.tabMinW, 48) && nära(st.tabGap, 2),
          "T3 facit: Slates flikmått är de facit räknats för");
    FalskFont        f;
    const glaze::Ctx c = ctxFör(glaze::UI::Slate, f);

    glaze::TabStrip t;
    t.setTabs({{"Modell"}, {"Layout1"}, {"Layout2"}});
    // Naturalbredderna 2·12 + 7·tecken: 66, 73, 73; luckorna 2 före varje och
    // först; `+` lika bred som raden är hög (28).
    gfx::Sizef m = Meter::measure(t, c);
    check(nära(m.w, 2 + 68 + 75 + 75) && nära(m.h, 28),
          "T3 autostorleken: flikarna med luckorna × radens höjd",
          tal(m.w) + " × " + tal(m.h));
    t.setShowAddButton(true);
    m = Meter::measure(t, c);
    check(nära(m.w, 220 + 28), "T3 `+` lägger radens höjd till bredden",
          tal(m.w));
    t.setClosable(true);
    m = Meter::measure(t, c);
    check(nära(m.w, 248 + 3 * 16),
          "T3 stängknappens kvadrat ersätter högerluften (+16 per flik)",
          tal(m.w));
}

// ---------------------------------------------------------- T4 musen

void fallMusen()
{
    FalskFont  f;
    glaze::Ctx c = ctxFör(glaze::UI::Slate, f);

    ProvRemsa t;
    t.width = 400;
    t.setTabs({{"Modell"}, {"Layout1"}, {"Layout2"}});
    t.setClosable(true);
    t.setShowAddButton(true);
    int byten = 0, stängda = -1, nya = 0;
    t.onChange   = [&] { ++byten; };
    t.onTabClose = [&](glaze::Widget*, glaze::TabCloseArgs& e) { stängda = e.index; };
    t.onAdd      = [&] { ++nya; };

    // Flikarna (stängbara): 82, 89, 89 från x = 2 med luckan 2 — 2..84,
    // 86..175, 177..266. Stängknappen är den sista kvadraten minus 5.
    t.mouseDown(c, 20, 14);   // flik 0, den valda
    check(byten == 0 && t.selectedIndex() == 0,
          "T4 ett tryck på den valda fliken fyrar inget");
    t.mouseDown(c, 100, 14);  // flik 1
    check(byten == 1 && t.selectedIndex() == 1,
          "T4 ett tryck väljer fliken och fyrar onChange EN gång");

    // Flik 2:s stängknapp: {177 + 89 − 28 + 5, 5, 18, 18} = 243..261.
    t.mouseDown(c, 252, 14);
    check(t.selectedIndex() == 1, "T4 ett tryck på stängknappen väljer inte");
    check(!t.mouseUp(c, 20, 14) && stängda == -1,
          "T4 släppt UTANFÖR knappen: inget onTabClose");
    t.mouseDown(c, 252, 14);
    check(t.mouseUp(c, 252, 14) && stängda == 2 && t.tabCount() == 3,
          "T4 släppt över samma knapp: onTabClose med index, och fliken står kvar",
          std::to_string(stängda));

    // `+`: direkt efter den sista fliken — 266 + 2 = 268, en 28-kvadrat.
    t.mouseDown(c, 282, 14);
    check(t.mouseUp(c, 282, 14) && nya == 1 && t.tabCount() == 3 &&
              t.selectedIndex() == 1,
          "T4 `+` fyrar onAdd och lägger inte till någon flik själv");

    // En full rad: 150 bred, flikarna krymper lika (144 / 3 → golvet 64 med
    // kvadraten) och raden förskjuts så att den VALDA (2) syns hel.
    ProvRemsa smal;
    smal.width = 150;
    smal.setTabs({{"Modell"}, {"Layout1"}, {"Layout2"}});
    smal.setClosable(true);
    smal.setSelectedIndex(2);
    int smalByten = 0;
    smal.onChange = [&] { ++smalByten; };
    smal.mouseDown(c, 100, 14);   // 86 … 150 (förskjuten 48): den valda
    check(smalByten == 0 && smal.selectedIndex() == 2,
          "T4 full rad: den valda står i ytans högerkant");
    smal.mouseDown(c, 60, 14);   // 2 + 64 + 2 − 48 = 20 … 84: flik 1
    check(smal.selectedIndex() == 1,
          "T4 full rad: flikarna krymper lika och förskjuts med den valda");
}

// ---------------------------------------------------------- T5 tangenterna

void fallTangenterna()
{
    ProvRemsa t;
    t.setTabs({{"A"}, {"B"}, {"C"}});
    int byten = 0;
    t.onChange = [&] { ++byten; };
    check(t.keyDown(gfx::Key::Left, 0) && byten == 0 && t.selectedIndex() == 0,
          "T5 Vänster i kanten: tangenten tas, inget byte");
    check(t.keyDown(gfx::Key::End, 0) && t.selectedIndex() == 2 && byten == 1,
          "T5 End går till den sista");
    check(t.keyDown(gfx::Key::Right, 0) && t.selectedIndex() == 2 && byten == 1,
          "T5 Höger stannar i kanten");
    check(t.keyDown(gfx::Key::Tab, gfx::kModCtrl) && t.selectedIndex() == 0,
          "T5 Ctrl+Tab går runt om");
    check(t.keyDown(gfx::Key::Tab, gfx::kModCtrl | gfx::kModShift) &&
              t.selectedIndex() == 2,
          "T5 Ctrl+Shift+Tab går runt om bakåt");
    check(!t.keyDown(gfx::Key::Tab, 0) && !t.keyDown(gfx::Key::Return, 0),
          "T5 en vanlig Tab och Enter är inte remsans");
}

// ---------------------------------------------------------- T6 ritningen

void fallRitningen()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Cad);
    FalskFont           f;
    Inspelning          rec;
    glaze::Ctx          c   = ctxFör(glaze::UI::Cad, f, &rec);
    const auto&         col = c.theme->colors;

    ProvRemsa t;
    t.width = 400;
    t.setTabs({{"Modell"}, {"Layout1"}});
    ProvRemsa& w = t;
    c.box            = w.resolve(c);
    const float h    = st.tabHeaderH;   // 24

    // LIGGANDE är Cads flikar dokumentflikar i den sneda formen: remsan fylld
    // med `titlebar`, ingen baslinje och inget accentstreck — i båda lägena.
    // SABOTAGE: baslinjen kvar, raden utan yta, den gamla flikformen.
    auto streck = [&] {
        for (const auto& y2 : rec.ytor)
            if (y2.c == col.accent && nära(y2.r.h, st.tabMarkerW))
                return true;
        return false;
    };
    auto baslinje = [&] {
        for (const auto& y2 : rec.ytor)
            if (y2.c == col.buttonBorder && nära(y2.r.w, 400.0f))
                return true;
        return false;
    };
    auto yta = [&] {
        for (const auto& y2 : rec.ytor)
            if (y2.c == col.titlebar && nära(y2.r.w, 400.0f) && nära(y2.r.h, h))
                return true;
        return false;
    };

    w.draw(c);
    check(yta() && !baslinje() && !streck(),
          "T6 Top: dokumentflikarna — raden fylld med titlebar, ingen baslinje "
          "och inget streck");
    rec.ytor.clear();
    t.setAlignment(glaze::TabStrip::Alignment::Bottom);
    w.draw(c);
    check(yta() && !baslinje() && !streck(),
          "T6 Bottom: samma form under innehållet");
}

// ---------------------------------------------------------- T7 stående

void fallStaende()
{
    FalskFont        f;
    glaze::Ctx       c = ctxFör(glaze::UI::Slate, f);
    using A            = glaze::TabStrip::Alignment;

    // Måttet: T3:s tal med axlarna bytta.
    glaze::TabStrip m0;
    m0.setTabs({{"Modell"}, {"Layout1"}, {"Layout2"}});
    m0.setAlignment(A::Left);
    gfx::Sizef m = Meter::measure(m0, c);
    check(nära(m.w, 28) && nära(m.h, 220),
          "T7 autostorleken stående: radens tjocklek × flikarnas längd",
          tal(m.w) + " × " + tal(m.h));
    m0.setShowAddButton(true);
    m0.setClosable(true);
    m = Meter::measure(m0, c);
    check(nära(m.w, 28) && nära(m.h, 220 + 28 + 3 * 16),
          "T7 `+` och stängknapparna lägger till längden", tal(m.h));

    // Musen: T4 längs höjden. Flikarna (stängbara) 2..84, 86..175, 177..266.
    ProvRemsa t;
    t.height = 400;
    t.setTabs({{"Modell"}, {"Layout1"}, {"Layout2"}});
    t.setClosable(true);
    t.setShowAddButton(true);
    t.setAlignment(A::Left);
    int byten = 0, stängda = -1, nya = 0;
    t.onChange   = [&] { ++byten; };
    t.onTabClose = [&](glaze::Widget*, glaze::TabCloseArgs& e) { stängda = e.index; };
    t.onAdd      = [&] { ++nya; };
    t.mouseDown(c, 14, 100);   // flik 1
    check(byten == 1 && t.selectedIndex() == 1,
          "T7 ett tryck väljer fliken längs höjden");
    // Flik 2:s stängknapp står NEDERST: {5, 266 − 28 + 5, 18, 18}.
    t.mouseDown(c, 14, 252);
    check(t.selectedIndex() == 1 && t.mouseUp(c, 14, 252) && stängda == 2,
          "T7 stängknappen står i flikens nederkant", std::to_string(stängda));
    t.mouseDown(c, 14, 220);   // samma flik, ovanför knappen
    check(t.selectedIndex() == 2 && byten == 2,
          "T7 ovanför stängknappen är fliken");
    // `+` direkt under den sista: 266 + 2 = 268, en 28-kvadrat.
    t.mouseDown(c, 14, 282);
    check(t.mouseUp(c, 14, 282) && nya == 1, "T7 `+` står under den sista fliken");

    // Tangenterna: Upp/Ner som Vänster/Höger — bara stående.
    ProvRemsa k;
    k.setTabs({{"A"}, {"B"}, {"C"}});
    check(!k.keyDown(gfx::Key::Down, 0) && k.selectedIndex() == 0,
          "T7 Ner är inte en liggande remsas");
    k.setAlignment(A::Right);
    check(k.keyDown(gfx::Key::Down, 0) && k.selectedIndex() == 1 &&
              k.keyDown(gfx::Key::Up, 0) && k.selectedIndex() == 0 &&
              k.keyDown(gfx::Key::Up, 0) && k.selectedIndex() == 0,
          "T7 stående: Ner och Upp byter flik och stannar i kanten");

    // Ritningen i Cad: strecket och baslinjen mot innehållet.
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Cad);
    Inspelning          rec;
    glaze::Ctx          cc  = ctxFör(glaze::UI::Cad, f, &rec);
    const auto&         col = cc.theme->colors;
    ProvRemsa           d;
    d.height = 300;
    d.setTabs({{"Rita"}, {"Ändra"}});
    d.setAlignment(A::Left);
    cc.box        = d.resolve(cc);
    const float b = st.tabHeaderH;
    auto streck = [&](float x) {
        for (const auto& y2 : rec.ytor)
            if (y2.c == col.accent && nära(y2.r.x, x) &&
                nära(y2.r.w, st.tabMarkerW) && y2.r.h > y2.r.w)
                return true;
        return false;
    };
    auto baslinje = [&](float x) {
        for (const auto& y2 : rec.ytor)
            if (y2.c == col.buttonBorder && nära(y2.r.x, x) &&
                nära(y2.r.h, 300.0f))
                return true;
        return false;
    };
    d.draw(cc);
    check(streck(b - st.tabMarkerW) && baslinje(b - 1.0f),
          "T7 Left: strecket och baslinjen mot innehållet TILL HÖGER");
    rec.ytor.clear();
    d.setAlignment(A::Right);
    d.draw(cc);
    check(streck(0.0f) && baslinje(0.0f),
          "T7 Right: strecket och baslinjen mot innehållet TILL VÄNSTER");
}

// ------------------------------------------------------- T8 alla flikar (☰)
//
// ☰ står FÖRST i raden, en kvadrat lika hög som raden: autobredden växer med
// den, flikarna flyttar en kvadrat åt höger, och ett tryck på den väljer ingen
// flik (utan fönster öppnas ingen meny). Tooltipen är ramverkets.
// SABOTAGE: `rowRect` utan ☰, autobredden utan den, ☰ som väljer flik 0.
void fallAllaFlikar()
{
    FalskFont        f;
    const glaze::Ctx c = ctxFör(glaze::UI::Slate, f);

    ProvRemsa t;
    t.setTabs({{"Modell"}, {"Layout1"}, {"Layout2"}});
    t.setShowListButton(true);
    const gfx::Sizef m = Meter::measure(t, c);
    check(nära(m.w, 220 + 28), "T8 ☰ lägger radens höjd till bredden", tal(m.w));

    t.width     = 400;
    int byten   = 0;
    t.onChange  = [&] { ++byten; };
    t.setSelectedIndex(1);
    t.mouseDown(c, 14, 14);   // ☰
    check(byten == 0 && t.selectedIndex() == 1, "T8 ett tryck på ☰ väljer ingen flik");
    // Flik 0: 2 + 28 … 96 (66 bred).
    t.mouseDown(c, 40, 14);
    check(byten == 1 && t.selectedIndex() == 0,
          "T8 flikarna står en kvadrat efter ☰");
    const glaze::TrText tip  = t.toolTipAt(c, 14, 14);
    const glaze::TrText alla = glaze::tr(glaze::str::AllTabs);
    check(tip == alla, "T8 ☰ har tooltipen \"Alla flikar\"", tip.str());
    check(t.setProp("showListButton", "false") && !t.showsListButton(),
          "T8 setProp: showListButton");

    // UTAN FLIKAR står `+` efter ☰ och tar trycket (en remsa där alla
    // dokument stängts måste kunna skapa ett nytt).
    // SABOTAGE: `addRect` utan ☰-flaggan — `+` hamnar på ☰ och nås aldrig.
    ProvRemsa tom;
    tom.width = 400;
    tom.setShowListButton(true);
    tom.setShowAddButton(true);
    int nya   = 0;
    tom.onAdd = [&] { ++nya; };
    tom.mouseDown(c, 42, 14);   // ☰ 0..28, `+` 28..56
    check(tom.mouseUp(c, 42, 14) && nya == 1,
          "T8 utan flikar: `+` står efter ☰ och fyrar onAdd");
}

} // namespace

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "-v") == 0)
            g_verbose = true;

    std::printf("tabstrip_gate — flikremsan (headless)\n");

    fallRegistret();
    fallVokabularen();
    fallGeometrin();
    fallMusen();
    fallTangenterna();
    fallRitningen();
    fallStaende();
    fallAllaFlikar();

    std::printf("\n%s — %d fall, %d fel\n",
                g_fails == 0 ? "TABSTRIP_GATE GRÖN" : "TABSTRIP_GATE FÄLLD",
                g_cases, g_fails);
    return g_fails == 0 ? 0 : 1;
}

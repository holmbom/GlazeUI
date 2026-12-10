// ribbon_gate — MENYFLIKSFÄLTETS grind (CAD_UI steg 6).
//
// Kör:  ./build/tests/ribbon_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll
//
// Headless: inga fönster, ingen pump, ingen `gfx::init`. Mäter mot Slates
// `ribbon*`-mått och en font med teckensteget 7; de förväntade värdena räknas
// ur stilens fält (formeln är kontraktet) och ur gruppens egna bredder:
//
//   G1–G4  GRUPPEN. Ett Large-verktyg tar en kolumn i full höjd och avslutar
//          kolumnen före sig, Medium/Small står i kolumner om tre rader; nivån
//          läses ur bredden (1 = Large blir Medium, 2 = allt Small), och
//          verktygets form är gruppens (`itemSizeFor`); en satt bredd kollapsar
//          aldrig; dialogstartaren fyrar `onLaunch` vid ett släpp över den.
//   T1–T2  FLIKEN. Grupperna i en rad, och kollapsen tas FRÅN HÖGER, ett steg
//          i taget, bara när det gör gruppen smalare.
//   B1–B5  FÄLTET. Valet är effektivt (en dold flik lämnar valet åt den första
//          synliga), bara den valda fliken får innehållet, minimerat är fältet
//          bara flikraden, användarens byte fyrar `onChange` en gång, och
//          dubbelklicket och knappen växlar minimeringen — utom när följdens
//          första tryck fällde ut fältet.
//
// SABOTAGE: en kollaps från vänster (T2), en grupp som läser nivån ur ett
// sparat tillstånd i stället för bredden (G2), ett minimerat fält som behåller
// höjden (B3), en dold vald flik som ändå visas (B1).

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

std::string rekt(const gfx::Rectf& r)
{
    char buf[96];
    std::snprintf(buf, sizeof buf, "{%g, %g, %g, %g}", r.x, r.y, r.w, r.h);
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

struct Meter : glaze::Widget {
    using glaze::Widget::measure;
};

struct ProvGrupp : glaze::RibbonGroup {
    using glaze::RibbonGroup::RibbonGroup;
    using glaze::RibbonGroup::mouseDown;
    using glaze::RibbonGroup::mouseUp;
};

struct ProvBand : glaze::Ribbon {
    using glaze::Ribbon::keyDown;
    using glaze::Ribbon::mouseDown;
    using glaze::Ribbon::mouseUp;
    using glaze::Ribbon::mouseDoubleClick;
};

glaze::Ctx ctxFör(gfx::Font& f, gfx::Rectf area = {0.0f, 0.0f, 1200.0f, 400.0f})
{
    glaze::Ctx c{};
    c.font        = &f;
    c.headingFont = nullptr;
    c.scale       = 1.0f;
    c.ui          = glaze::UI::Slate;
    c.style       = &glaze::defaultStyle(glaze::UI::Slate);
    c.theme       = &glaze::Theme::slateDefault().light;
    c.area        = area;
    return c;
}

// Ett verktyg med ikon och text.
glaze::ToolButton* verktyg(glaze::Widget& förälder, const char* text)
{
    auto* t = förälder.add<glaze::ToolButton>();
    t->setText(text);
    t->setImg(glaze::stockIcon(glaze::StockIcon::Line, 16, glaze::IconStyle::Auto));
    return t;
}

// Barnets rekt som ritvandringen räknar den: förälderns innehållsyta som area.
gfx::Rectf plats(const glaze::Widget& förälder, const glaze::Widget& barn,
                 const glaze::Ctx& c)
{
    glaze::Ctx cc = c;
    cc.area       = förälder.childArea(c);
    return barn.resolve(cc);
}

// ------------------------------------------------------------ G gruppen

void fallGruppen()
{
    FalskFont           f;
    glaze::Ctx          c  = ctxFör(f);
    const glaze::Style& st = *c.style;

    ProvGrupp g("Rita");
    auto*     linje = verktyg(g, "Linje");
    auto*     a     = verktyg(g, "Flytta");
    auto*     b     = verktyg(g, "Kopiera");
    auto*     d     = verktyg(g, "Rotera");
    auto*     e     = verktyg(g, "Skala");
    g.setItemSize(*linje, glaze::RibbonSize::Large);
    check(g.itemSize(*linje) == glaze::RibbonSize::Large &&
              g.itemSize(*a) == glaze::RibbonSize::Medium,
          "G1 storleken sätts med barnet; förvalet är Medium");

    // Nivå 0 i naturlig bredd: Linje en kolumn i full höjd, sedan Flytta,
    // Kopiera, Rotera i en kolumn och Skala i nästa.
    const float hela = 3.0f * st.ribbonRowH;
    g.width          = 0;
    const gfx::Sizef m = Meter::measure(g, c);
    check(nära(m.h, 2.0f * st.ribbonGroupPadY + hela + st.ribbonTitleH),
          "G1 höjden: luften, tre rader och rubrikraden", tal(m.h));
    check(nära(m.w, g.widthAt(c, 0)), "G1 auto-bredden är nivå 0:s", tal(m.w));

    glaze::Widget& w = g;
    const gfx::Rectf rL = plats(g, *linje, c), rA = plats(g, *a, c),
                     rB = plats(g, *b, c), rD = plats(g, *d, c),
                     rE = plats(g, *e, c);
    check(nära(rL.h, hela) && nära(rL.y, w.childArea(c).y),
          "G1 ett Large-verktyg är en kolumn i full höjd", rekt(rL));
    check(nära(rA.x, rB.x) && nära(rB.x, rD.x) && nära(rA.h, st.ribbonRowH) &&
              nära(rB.y, rA.y + st.ribbonRowH) && nära(rD.y, rB.y + st.ribbonRowH),
          "G1 Medium-verktygen står i en kolumn om tre rader",
          rekt(rA) + rekt(rB) + rekt(rD));
    check(rA.x >= rL.x + rL.w && rE.x > rA.x && nära(rE.y, rA.y),
          "G1 det fjärde Medium-verktyget börjar nästa kolumn", rekt(rE));

    // G2 — NIVÅN UR BREDDEN: grupp-bredden på nivå 1 och 2 ger de formerna.
    check(g.widthAt(c, 1) < g.widthAt(c, 0) && g.widthAt(c, 2) < g.widthAt(c, 1),
          "G2 varje nivå är smalare", tal(g.widthAt(c, 0)) + " " +
                                          tal(g.widthAt(c, 1)) + " " +
                                          tal(g.widthAt(c, 2)));
    // Bredderna räknas FÖRE varje sättning — en satt bredd vinner i widthAt.
    const float b0 = g.widthAt(c, 0), b1 = g.widthAt(c, 1), b2 = g.widthAt(c, 2);
    auto formVid = [&](float bredd, const glaze::Widget& barn) {
        g.width = bredd;
        glaze::Ctx cc = c;
        cc.area       = w.childArea(c);
        return g.itemSizeFor(barn, cc);
    };
    check(formVid(b0, *linje) == glaze::RibbonSize::Large,
          "G2 i nivå 0:s bredd är Linje Large");
    check(formVid(b1, *linje) == glaze::RibbonSize::Medium &&
              formVid(b1, *a) == glaze::RibbonSize::Medium,
          "G2 i nivå 1:s bredd blir Large Medium");
    check(formVid(b2, *linje) == glaze::RibbonSize::Small &&
              formVid(b2, *a) == glaze::RibbonSize::Small,
          "G2 i nivå 2:s bredd är allt Small");

    // G3 — en SATT bredd vinner på varje nivå (axelregeln).
    g.width = 500;
    check(nära(g.widthAt(c, 0), 500) && nära(g.widthAt(c, 2), 500),
          "G3 en satt bredd vinner och kollapsar inte");
    g.width = 0;

    // G4 — dialogstartaren: ett släpp över den fyrar onLaunch, utanför inte.
    g.setDialogLauncher(true);
    int start   = 0;
    g.onLaunch  = [&] { ++start; };
    const gfx::Rectf r = w.resolve(c);
    const float      kx = r.x + r.w - st.ribbonTitleH / 2.0f;
    const float      ky = r.y + r.h - st.ribbonTitleH / 2.0f;
    g.mouseDown(c, kx, ky);
    check(!g.mouseUp(c, r.x + 2, r.y + 2) && start == 0,
          "G4 släppt utanför startaren: inget onLaunch");
    g.mouseDown(c, kx, ky);
    check(g.mouseUp(c, kx, ky) && start == 1,
          "G4 släppt över startaren: onLaunch en gång");
}

// ------------------------------------------------------------ T fliken

void fallFliken()
{
    FalskFont  f;
    glaze::Ctx c = ctxFör(f);

    glaze::RibbonTab t("Start");
    auto*            g1 = t.add<glaze::RibbonGroup>("Rita");
    auto*            g2 = t.add<glaze::RibbonGroup>("Ändra");
    for (auto* g : {g1, g2}) {
        auto* stor = verktyg(*g, "Stort verktyg");
        g->setItemSize(*stor, glaze::RibbonSize::Large);
        verktyg(*g, "Mellan");
        verktyg(*g, "Mellan två");
    }
    const float w10 = g1->widthAt(c, 0), w11 = g1->widthAt(c, 1),
                w12 = g1->widthAt(c, 2);
    const float w20 = g2->widthAt(c, 0), w21 = g2->widthAt(c, 1);

    auto nivåer = [&](float w) { return t.levels(c, w); };
    check(nivåer(w10 + w20) == std::vector<int>{0, 0},
          "T1 ryms grupperna står båda på nivå 0");
    check(nivåer(w10 + w20 - 1.0f) == std::vector<int>{0, 1},
          "T2 den HÖGRA gruppen kollapsar först");
    check(nivåer(w10 + w21 - 1.0f) == std::vector<int>{1, 1},
          "T2 sedan den vänstra, samma steg");
    check(nivåer(w11 + w21 - 1.0f) == std::vector<int>{1, 2},
          "T2 nästa steg tas också från höger");
    check(nivåer(1.0f) == std::vector<int>{2, 2},
          "T2 för smalt: allt på nivå 2");

    // Placeringen följer nivåerna: grupperna i rad med nivåns bredd.
    glaze::Ctx tc = c;
    tc.area       = {0.0f, 30.0f, w10 + w21, 100.0f};
    const gfx::Rectf p1 = static_cast<const glaze::Widget&>(t).placeChild(*g1, tc);
    const gfx::Rectf p2 = static_cast<const glaze::Widget&>(t).placeChild(*g2, tc);
    check(nära(p1.x, 0) && nära(p1.w, w10) && nära(p2.x, w10) && nära(p2.w, w21) &&
              nära(p1.h, 100),
          "T1 grupperna i rad, var och en med sin nivås bredd i flikens höjd",
          rekt(p1) + rekt(p2));
    (void)w12;
}

// ------------------------------------------------------------ B fältet

void fallFaltet()
{
    FalskFont           f;
    glaze::Ctx          c  = ctxFör(f);
    const glaze::Style& st = *c.style;

    ProvBand b;
    auto*    start = b.add<glaze::RibbonTab>("Start");
    auto*    vy    = b.add<glaze::RibbonTab>("Vy");
    auto*    kont  = b.add<glaze::RibbonTab>("Text");
    kont->setContextual(true);
    kont->hide();
    b.width = 800;
    glaze::Widget& w = b;

    check(b.tabCount() == 3 && b.tab(2) == kont && b.selectedIndex() == 0,
          "B1 flikarna i adopt-ordning, den första vald");
    b.setSelectedIndex(2);
    check(b.selectedIndex() == 0, "B1 en DOLD vald flik lämnar valet åt den första");
    kont->show();
    check(b.selectedIndex() == 2 && b.showsTab(*kont) && !b.showsTab(*start),
          "B1 visas den blir den vald igen — bara den valda visas");

    // B2 — bara den valda fliken får innehållet.
    b.setSelectedIndex(1);
    const float rad  = st.tabHeaderH;
    const float inne = 2.0f * st.ribbonGroupPadY + 3.0f * st.ribbonRowH +
                       st.ribbonTitleH;
    check(nära(Meter::measure(b, c).h, rad + inne),
          "B2 höjden: flikraden och gruppernas höjd", tal(Meter::measure(b, c).h));
    const gfx::Rectf rv = plats(b, *vy, c), rs = plats(b, *start, c);
    check(nära(rv.y, w.resolve(c).y + rad) && nära(rv.h, inne) && nära(rs.w, 0),
          "B2 den valda fliken under raden, de andra tomma", rekt(rv) + rekt(rs));

    // B3 — minimerat: bara raden, och ingen flik visas.
    b.setMinimized(true);
    check(nära(Meter::measure(b, c).h, rad) && !b.showsTab(*vy),
          "B3 minimerat är fältet bara flikraden",
          tal(Meter::measure(b, c).h));
    b.setMinimized(false);

    // B4 — användaren: ett tryck på en flik väljer och fyrar EN gång; pilarna
    // bland de synliga, i kanten tagna utan byte.
    int byten  = 0;
    b.onChange = [&] { ++byten; };
    const gfx::Rectf r  = w.resolve(c);
    const float      y  = r.y + rad / 2.0f;
    // Flikarna från x = tabGap: Start 2·12 + 35 = 59, Vy 48 (minst), Text 52.
    const float xStart = r.x + st.tabGap + 10.0f;
    b.mouseDown(c, xStart, y);
    check(b.selectedIndex() == 0 && byten == 1,
          "B4 ett tryck på en flik väljer den och fyrar onChange");
    b.mouseDown(c, xStart, y);
    check(byten == 1, "B4 ett tryck på den valda fyrar inget");
    check(b.keyDown(gfx::Key::Left, 0) && byten == 1,
          "B4 Vänster i kanten: tagen, inget byte");
    check(b.keyDown(gfx::Key::End, 0) && b.selectedIndex() == 2 && byten == 2,
          "B4 End går till den sista synliga");

    // B5 — minimeringen: knappen längst till höger växlar vid släppet,
    // dubbelklicket på en flik växlar — utom i följden som fällde ut.
    const float kx = r.x + r.w - rad / 2.0f;
    b.mouseDown(c, kx, y);
    b.mouseUp(c, kx, y);
    check(b.isMinimized(), "B5 knappen minimerar fältet");
    b.mouseDown(c, xStart, y);   // fäller ut och väljer
    check(!b.isMinimized() && b.selectedIndex() == 0,
          "B5 ett tryck på en flik i det minimerade fältet fäller ut det");
    b.mouseDown(c, xStart, y);
    b.mouseDoubleClick(c, xStart, y);
    check(!b.isMinimized(),
          "B5 dubbelklicket i följden som fällde ut minimerar inte igen");
    b.mouseDown(c, xStart, y);
    b.mouseDown(c, xStart, y);
    b.mouseDoubleClick(c, xStart, y);
    check(b.isMinimized(), "B5 ett dubbelklick på en flik minimerar");
}

} // namespace

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "-v") == 0)
            g_verbose = true;

    std::printf("ribbon_gate — menyfliksfältet (headless)\n");

    auto reg = [](const char* typ) { return glaze::makeWidget(typ) != nullptr; };
    check(reg("ribbon") && reg("ribbontab") && reg("ribbongroup"),
          "registret: ribbon, ribbontab och ribbongroup");

    fallGruppen();
    fallFliken();
    fallFaltet();

    std::printf("\n%s — %d fall, %d fel\n",
                g_fails == 0 ? "RIBBON_GATE GRÖN" : "RIBBON_GATE FÄLLD", g_cases,
                g_fails);
    return g_fails == 0 ? 0 : 1;
}

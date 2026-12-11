// ribbon_gate — MENYFLIKSFÄLTETS grind (CAD_UI steg 6).
//
// Kör:  ./build/tests/ribbon_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll
//
// G, T och B headless: inga fönster, ingen pump. U i ett dolt fönster (clip_gate-
// beslutet: ingen SKIP_RETURN_CODE). Mäter mot Slates
// `ribbon*`-mått och en font med teckensteget 7; de förväntade värdena räknas
// ur stilens fält (formeln är kontraktet) och ur gruppens egna bredder:
//
//   G1–G4  GRUPPEN. Ett Large-verktyg tar en kolumn i full höjd och avslutar
//          kolumnen före sig, Medium/Small står i kolumner om tre rader; nivån
//          läses ur bredden (1 = Large blir Medium, 2 = allt Small), och
//          verktygets form är gruppens (`itemSizeFor`); en satt bredd kollapsar
//          aldrig; dialogstartaren fyrar `onLaunch` vid ett släpp över den.
//   T1–T3  FLIKEN. Grupperna i en rad, och kollapsen tas FRÅN HÖGER, ett steg
//          i taget, bara när det gör gruppen smalare — sist till en KNAPP, som
//          inte visar sina verktyg och aldrig gäller en satt bredd.
//   B1–B5  FÄLTET. Valet är effektivt (en dold flik lämnar valet åt den första
//          synliga), bara den valda fliken får innehållet, minimerat är fältet
//          bara flikraden, användarens byte fyrar `onChange` en gång,
//          dubbelklicket och knappen växlar minimeringen, och i det minimerade
//          fältet fäller ett tryck på en flik ut den utan att fältet växer.
//   B6     MINIMERINGENS FORMER: rubriker och knappar är en rad under
//          flikarna med grupperna som knappar, och växlingen stegar helt →
//          flikar → rubriker → knappar → helt.
//   U1–U4  UTFÄLLNINGEN, i ett dolt fönster: fliken lyfts ovanpå ytan under
//          fältet utan att ytan flyttar, verktyget i utfällningen träffas och
//          den tomma ytan tar trycket, en annan flik byter, Escape fäller in,
//          och ett fält som fälls ut sänker fliken — utan spöken.
//   U5     DEN HOPFÄLLDA GRUPPEN i ett smalt fält: knappen fäller ut verktygen
//          under sig (lyft), verktyget träffas, ett tryck till fäller in.
//   G6     TEXT PÅ TVÅ RADER: den stora formen bryter vid `\n` och mäts efter
//          den bredaste raden; Medium läser `\n` som ett blanksteg.
//   G5/U6  FLER VERKTYG (▾): verktygen från startbarnet räknas inte i gruppen;
//          utfällda börjar de vid ramens rubrikrad, knapparna små och
//          vänsterställda bredvid varandra (klippet når dem), ▾ står i
//          utfällningens rubrikrad nederst och fäller ut och in, knappnålen
//          till vänster i den fäster.
//
// SABOTAGE: en kollaps från vänster (T2), en grupp som läser nivån ur ett
// sparat tillstånd i stället för bredden (G2), ett minimerat fält som behåller
// höjden (B3), en dold vald flik som ändå visas (B1), en utfällning som
// fäller ut fältet (B5 — `relayoutSiblings`), `syncLift` utan valet (U3).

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

    // G5 — FLER VERKTYG: verktygen från startbarnet står inte i gruppen;
    // utfällda börjar de en luft in i ramens rubrikrad, som knappar i
    // Small-form vänsterställda i följd — bredvid den förra eller först på
    // nästa rad.
    {
        ProvGrupp gm("Ändra");
        auto*     m1 = verktyg(gm, "Flytta");
        auto*     m2 = verktyg(gm, "Kopiera");
        auto*     m3 = verktyg(gm, "Sträck");
        gm.setItemSize(*m3, glaze::RibbonSize::Large);
        const float före = gm.widthAt(c, 0);
        gm.setExpanderStart(*m2);
        check(gm.hasExpander() && gm.widthAt(c, 0) < före,
              "G5 verktygen i utfällningen räknas inte i gruppens bredd",
              tal(före) + " → " + tal(gm.widthAt(c, 0)));
        glaze::Widget& wm = gm;
        check(plats(gm, *m2, c).w == 0.0f && plats(gm, *m3, c).w == 0.0f &&
                  plats(gm, *m1, c).w > 0.0f,
              "G5 infällt: verktygen från startbarnet har ingen yta");
        gm.openExpander();
        const gfx::Rectf rg = wm.resolve(c);
        const gfx::Rectf r2 = plats(gm, *m2, c), r3 = plats(gm, *m3, c);
        const bool bredvid  = nära(r3.y, r2.y) && nära(r3.x, r2.x + r2.w + st.toolGap);
        const bool nästaRad = nära(r3.y, r2.y + st.ribbonRowH) && nära(r3.x, r2.x);
        check(nära(r2.y, rg.y + rg.h - st.ribbonTitleH + st.ribbonGroupPadY) &&
                  nära(r2.h, st.ribbonRowH) && (bredvid || nästaRad),
              "G5 utfällt: från rubrikraden, vänsterställda i följd",
              rekt(rg) + rekt(r2) + rekt(r3));
        check(gm.itemSizeFor(*m2, c) == glaze::RibbonSize::Small &&
                  gm.itemSizeFor(*m3, c) == glaze::RibbonSize::Small,
              "G5 i utfällningen är en knapp liten, också ett Large-verktyg");
        check(wm.clipRect(c).y + wm.clipRect(c).h >= r3.y + r3.h - 0.5f,
              "G5 klippet når utfällningens rader", rekt(wm.clipRect(c)));
        gm.setExpanderPinned(true);
        check(gm.isExpanderOpen() && gm.isExpanderPinned(), "G5 knappnålen fäster");
        gm.closeExpander();
        check(!gm.isExpanderOpen() && plats(gm, *m2, c).w == 0.0f,
              "G5 infälld: knappnålen släpper och raderna försvinner");
    }
    // G5 — KNAPPNÅLEN FÖRE STARTBARNET (`.glazeui`s ordning: settern,
    // trädbygget, startbarnet) och före adoptionen: gruppen lyfts när
    // utfällningen finns. SABOTAGE: `setExpanderStart`/`childAdded` utan
    // `syncLift` — gruppen står kvar olyft och utfällningen klipps bort.
    {
        ProvGrupp gf("Fäst");
        gf.setExpanderPinned(true);
        verktyg(gf, "A");
        auto* b = verktyg(gf, "B");
        gf.setExpanderStart(*b);
        check(gf.isLifted() && gf.isExpanderOpen(),
              "G5 en knappnål satt före startbarnet lyfter gruppen");
        ProvGrupp         ga("Fäst");
        glaze::ToolButton sen;
        sen.setText("C");
        ga.setExpanderPinned(true);
        ga.setExpanderStart(sen);
        check(!ga.isLifted(), "G5 startbarnet utan adoption: ingen utfällning");
        ga.adopt(sen);
        check(ga.isLifted(), "G5 adoptionen av startbarnet lyfter den fästa gruppen");
        ga.unadopt(sen);
        check(!ga.isLifted() && !ga.isExpanderPinned(),
              "G5 startbarnet borttaget: knappnålen släpper och gruppen sänks");
    }

    // G6 — TEXT PÅ TVÅ RADER: i den stora formen bryter `\n` raden, och
    // bredden är den bredaste raden; i Medium är `\n` ett blanksteg.
    {
        glaze::ToolButton två;
        två.setText("Lager-\negenskaper");
        två.setImg(glaze::stockIcon(glaze::StockIcon::Line, 16, glaze::IconStyle::Auto));
        glaze::ToolButton en;
        en.setText("Lager- egenskaper");
        en.setImg(glaze::stockIcon(glaze::StockIcon::Line, 16, glaze::IconStyle::Auto));
        const float stor = två.ribbonExtent(c, glaze::RibbonSize::Large).w;
        const float väntad =
            std::max(st.ribbonLargeMinW, 10.0f * 7.0f + 2.0f * st.toolButtonPadX);
        check(nära(stor, väntad), "G6 stor form: bredden är den bredaste raden",
              tal(stor) + " mot " + tal(väntad));
        check(nära(två.ribbonExtent(c, glaze::RibbonSize::Medium).w,
                   en.ribbonExtent(c, glaze::RibbonSize::Medium).w),
              "G6 mellanform: `\\n` är ett blanksteg");
    }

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
          "T2 för smalt: allt på nivå 2 (en knapp hade inte varit smalare)");

    // T3 — DEN HOPFÄLLDA GRUPPEN: en grupp med många verktyg och kort rubrik är
    // smalare som en knapp än på nivå 2, och tas dit sist, från höger.
    glaze::RibbonTab t3("Ändra");
    auto*            g3 = t3.add<glaze::RibbonGroup>("Ä");
    for (int i = 0; i < 9; ++i)
        verktyg(*g3, "Verktyg");
    const float k3 = g3->widthAt(c, glaze::RibbonGroup::kCollapsed);
    check(k3 < g3->widthAt(c, 2), "T3 knappen är smalare än nivå 2",
          tal(k3) + " mot " + tal(g3->widthAt(c, 2)));
    check(t3.levels(c, k3) == std::vector<int>{glaze::RibbonGroup::kCollapsed},
          "T3 för smalt för nivå 2: gruppen blir en knapp");
    // Gruppens Ctx är flikens yta (`tc3`); gruppen resolvar genom flikens
    // placering.
    glaze::Ctx tc3 = c;
    tc3.area       = {0.0f, 30.0f, k3, 100.0f};
    const gfx::Rectf rg3 =
        static_cast<const glaze::Widget&>(t3).placeChild(*g3, tc3);
    check(nära(rg3.w, k3), "T3 fliken ger gruppen knappens bredd", rekt(rg3));
    check(g3->isCollapsed(tc3), "T3 gruppen läser sig själv som hopfälld");
    const glaze::Widget* första = g3->children().front();
    check(plats(*g3, *första, tc3).w == 0.0f,
          "T3 hopfälld och inne: verktygen har ingen yta");
    g3->width = 500;
    check(!g3->isCollapsed(tc3), "T3 en satt bredd kollapsar aldrig");
    g3->width = 0;

    // T3 — SMALA VERKTYG OCH EN BRED RUBRIK (med startare): nivåerna är
    // rubrikens bredd, knappen är smalare, och gruppen som fliken gjort till en
    // knapp läser sig också som en. SABOTAGE: `levelFor` med bara verktygens
    // bredd — gruppen ritas hel i knappens bredd.
    glaze::RibbonTab t4("Egenskaper");
    auto*            g4 = t4.add<glaze::RibbonGroup>("Egenskaper och mer text");
    g4->setDialogLauncher(true);
    verktyg(*g4, "A");
    const float k4 = g4->widthAt(c, glaze::RibbonGroup::kCollapsed);
    glaze::Ctx  tc4 = c;
    tc4.area        = {0.0f, 30.0f, k4, 100.0f};
    check(k4 < g4->widthAt(c, 2) &&
              t4.levels(c, k4) == std::vector<int>{glaze::RibbonGroup::kCollapsed} &&
              g4->isCollapsed(tc4),
          "T3 en bred rubrik: fliken och gruppen är överens om knappen",
          tal(k4) + " mot " + tal(g4->widthAt(c, 2)));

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

    // B5 — minimeringen: knappen längst till höger växlar vid släppet; i det
    // minimerade fältet fäller ett tryck på en flik ut den OVANPÅ innehållet
    // (fältet förblir minimerat), ett tryck på den utfällda fäller in den, och
    // dubbelklicket växlar minimeringen.
    const float kx = r.x + r.w - rad / 2.0f;
    b.mouseDown(c, kx, y);
    b.mouseUp(c, kx, y);
    check(b.isMinimized(), "B5 knappen minimerar fältet");
    b.mouseDown(c, xStart, y);
    check(b.isMinimized() && b.isFlyoutOpen() && b.selectedIndex() == 0 &&
              b.showsTab(*start),
          "B5 ett tryck på en flik i det minimerade fältet fäller ut den ovanpå");
    check(nära(Meter::measure(b, c).h, rad),
          "B5 utfällt är fältet fortfarande bara flikraden — inget flyttar",
          tal(Meter::measure(b, c).h));
    b.mouseDown(c, xStart, y);
    check(b.isMinimized() && !b.isFlyoutOpen() && !b.showsTab(*start),
          "B5 ett tryck på den utfällda fliken fäller in den");
    b.mouseDown(c, xStart, y);
    b.mouseDown(c, xStart, y);
    b.mouseDoubleClick(c, xStart, y);
    check(!b.isMinimized() && !b.isFlyoutOpen(),
          "B5 dubbelklicket på en flik i det minimerade fältet fäller ut fältet");
    b.mouseDown(c, xStart, y);
    b.mouseDown(c, xStart, y);
    b.mouseDoubleClick(c, xStart, y);
    check(b.isMinimized(), "B5 ett dubbelklick på en flik minimerar");
    b.openFlyout();
    b.setMinimized(false);
    check(!b.isFlyoutOpen(), "B5 ett fält som fälls ut stänger utfällningen");

    // B5 — DEN UTFÄLLDA FLIKEN TAS BORT: utfällningen fälls in i stället för
    // att följa valet till en flik som visas utan att lyftas.
    // SABOTAGE: `childRemoved` utan `setFlyout(false, …)`.
    {
        ProvBand b7;
        auto*    f1 = b7.add<glaze::RibbonTab>("Start");
        b7.add<glaze::RibbonTab>("Vy");
        b7.width = 800;
        b7.setMinimized(true);
        b7.setSelectedIndex(0);
        b7.openFlyout();
        check(b7.isFlyoutOpen() && f1->isLifted(), "B5 den första fliken är utfälld");
        const auto borta = b7.releaseOwned(*f1);
        check(borta && !b7.isFlyoutOpen() && b7.tab(0) && !b7.tab(0)->isLifted(),
              "B5 den utfällda fliken borttagen: utfällningen fälls in");
    }

    // B6 — MINIMERINGENS FORMER: rubriker och knappar är en rad under
    // flikarna, och grupperna står där som knappar; växlingen stegar genom alla.
    auto* g  = start->add<glaze::RibbonGroup>("Rita");
    verktyg(*g, "Linje");
    b.setSelectedIndex(0);
    b.setMinimizeForm(glaze::RibbonMinimizeForm::Titles);
    b.setMinimized(true);
    const float rubrikRad = st.ribbonTitleH + 2.0f * st.ribbonGroupPadY;
    check(b.isCompact() && nära(Meter::measure(b, c).h, rad + rubrikRad) &&
              b.showsTab(*start),
          "B6 rubrikerna: en rad under flikarna, fliken visas",
          tal(Meter::measure(b, c).h));
    // Gruppens Ctx: flikens yta (fliken placeras av fältet).
    glaze::Ctx gc6 = c;
    gc6.area       = plats(b, *start, c);
    check(g->isCollapsed(gc6) && start->levels(c, 1000.0f) ==
                                     std::vector<int>{glaze::RibbonGroup::kCollapsed},
          "B6 i det kompakta fältet är gruppen en knapp, hur brett det än är");
    b.setMinimizeForm(glaze::RibbonMinimizeForm::Buttons);
    check(nära(Meter::measure(b, c).h, rad + st.ribbonRowH + 2.0f * st.ribbonGroupPadY),
          "B6 knapparna: en rad knappar under flikarna", tal(Meter::measure(b, c).h));
    b.setMinimized(false);
    b.setMinimizeCycle(true);
    const float kx6 = r.x + r.w - rad / 2.0f;
    std::vector<std::string> steg;
    for (int i = 0; i < 4; ++i) {
        b.mouseDown(c, kx6, y);
        b.mouseUp(c, kx6, y);
        steg.push_back(!b.isMinimized() ? "helt"
                       : b.minimizeForm() == glaze::RibbonMinimizeForm::Tabs   ? "flikar"
                       : b.minimizeForm() == glaze::RibbonMinimizeForm::Titles ? "rubriker"
                                                                               : "knappar");
    }
    check(steg == std::vector<std::string>{"flikar", "rubriker", "knappar", "helt"},
          "B6 växlingen: helt → flikar → rubriker → knappar → helt");
    b.setMinimizeCycle(false);
}

// ------------------------------------------------------------ U utfällningen
//
// I ett DOLT fönster (glaze-renders väg), med glidningen avslagen i stilen så
// att utfällningen är ute direkt: fältet minimerat överst, en yta under det.

struct Yta : glaze::Widget {
    int tryck = 0;

protected:
    void draw(const glaze::Ctx& c) override { c.r->fillRect(c.box, {0, 0, 200, 255}); }
    void mouseDown(const glaze::Ctx&, float, float) override { ++tryck; }
};

class BandFönster : public glaze::AppWindow {
public:
    BandFönster() : glaze::AppWindow("ribbon_gate", 600, 400, gfx::Chrome::None)
    {
        band.name = "band";
        start.setText("Start");
        vy.setText("Vy");
        rita.setText("Rita");
        linje.setText("Linje");
        linje.name = "linje";
        rita.adopt(linje);
        start.adopt(rita);
        band.adopt(start);
        band.adopt(vy);
        yta.name = "yta";
        yta.dock = glaze::Dock::Fill;
        root().adopt(band);
        root().adopt(yta);
    }

    void klicka(gfx::Pointf p)
    {
        for (gfx::EventType t :
             {gfx::EventType::MouseButtonDown, gfx::EventType::MouseButtonUp}) {
            gfx::Event e;
            e.type     = t;
            e.windowId = window().id();
            e.mouseX   = p.x;
            e.mouseY   = p.y;
            e.button   = gfx::MouseButton::Left;
            handleEvent(e);
        }
    }
    void tangent(gfx::Key k)
    {
        gfx::Event e;
        e.type     = gfx::EventType::KeyDown;
        e.windowId = window().id();
        e.key      = k;
        handleEvent(e);
    }

    glaze::Ribbon      band;
    glaze::RibbonTab   start;
    glaze::RibbonTab   vy;
    glaze::RibbonGroup rita;
    glaze::ToolButton  linje;
    Yta                yta;
};

struct Bild {
    std::vector<std::uint8_t> px;
    int                       w = 0, h = 0;
};

Bild ta(BandFönster& w)
{
    Bild b;
    w.window().captureFrame(b.px, b.w, b.h);
    return b;
}

// Den partiella bilden mot en full: samma bytes — inga spöken.
void somFull(BandFönster& w, const Bild& partiell, const std::string& fall)
{
    w.invalidate();
    w.window().renderFrame();
    const Bild full  = ta(w);
    int        olika = 0;
    for (std::size_t i = 0; i < full.px.size() && i < partiell.px.size(); ++i)
        olika += partiell.px[i] != full.px[i] ? 1 : 0;
    check(!full.px.empty() && full.px.size() == partiell.px.size() && olika == 0,
          fall + ": den partiella bilden är den fulla", std::to_string(olika) + " bytes");
}

void fallUtfallningen()
{
    glaze::Style st = glaze::defaultStyle(glaze::UI::Slate);
    st.ribbonAnimMs = 0;
    BandFönster w;
    w.setUI(glaze::UI::Slate);
    w.setStyle(st);
    w.band.setMinimized(true);
    w.setOffscreen(true);
    w.show();
    if (!w.isOpen()) {
        check(false, "U: fönstret kunde inte öppnas");
        return;
    }
    w.window().renderFrame();
    const gfx::Rectf ytaFöre = w.yta.resolve(w.yta.behaviorCtx());
    const gfx::Rectf rb      = w.band.resolve(w.band.behaviorCtx());
    const float      s       = w.window().uiScale();
    const gfx::Pointf iStart{rb.x + (st.tabGap + 10.0f) * s, rb.y + rb.h / 2.0f};

    // U1 — ett tryck på fliken fäller ut den ovanpå ytan; ingenting flyttar.
    w.klicka(iStart);
    w.window().renderFrame();
    check(w.band.isFlyoutOpen() && w.start.isLifted() && !w.vy.isLifted(),
          "U1 den valda fliken är utfälld och LYFT");
    const gfx::Rectf ytaEfter = w.yta.resolve(w.yta.behaviorCtx());
    check(ytaEfter.y == ytaFöre.y && ytaEfter.h == ytaFöre.h,
          "U1 ytan under fältet flyttar inte", rekt(ytaFöre) + " → " + rekt(ytaEfter));
    const gfx::Rectf rt = w.start.resolve(w.start.behaviorCtx());
    check(rt.y >= rb.y + rb.h - 0.5f && rt.h > 0.0f && rt.y < ytaEfter.y + ytaEfter.h,
          "U1 utfällningen står under raden, över ytan", rekt(rt));

    // U2 — träffen: verktyget i utfällningen, inte ytan under.
    int klick           = 0;
    w.linje.onClick     = [&] { ++klick; };
    const gfx::Rectf rl = w.linje.resolve(w.linje.behaviorCtx());
    w.klicka({rl.x + rl.w / 2.0f, rl.y + rl.h / 2.0f});
    check(klick == 1 && w.yta.tryck == 0, "U2 verktyget i utfällningen träffas",
          std::to_string(klick) + "/" + std::to_string(w.yta.tryck));
    const gfx::Pointf tomt{rt.x + rt.w - 4.0f * s, rt.y + rt.h - 4.0f * s};
    w.klicka(tomt);
    check(w.yta.tryck == 0, "U2 utfällningens tomma yta tar trycket från ytan");

    // U3 — en annan flik byter utfällningen; Escape fäller in.
    w.window().renderFrame();
    const gfx::Pointf iVy{iStart.x + 70.0f * s, iStart.y};
    w.klicka(iVy);
    w.window().renderFrame();
    check(w.band.isFlyoutOpen() && w.band.selectedIndex() == 1 && w.vy.isLifted() &&
              !w.start.isLifted(),
          "U3 en annan flik byter utfällningen");
    w.band.focus();
    w.tangent(gfx::Key::Escape);
    w.window().renderFrame();
    check(!w.band.isFlyoutOpen() && !w.vy.isLifted(), "U3 Escape fäller in");
    somFull(w, ta(w), "U3");

    // U4 — en utfälld flik och ett fält som fälls ut: lyftet släpps, och fliken
    // står i fältet.
    w.band.setSelectedIndex(0);
    w.band.openFlyout();
    w.window().renderFrame();
    w.band.setMinimized(false);
    w.window().renderFrame();
    check(!w.start.isLifted() && w.band.showsTab(w.start),
          "U4 utfällt fält: fliken sänkt och i fältet");
    somFull(w, ta(w), "U4");

    // U5 — DEN HOPFÄLLDA GRUPPEN: ett smalt fält gör gruppen till en knapp;
    // ett tryck fäller ut verktygen under den, ovanpå ytan, och ett tryck till
    // fäller in dem.
    for (int i = 0; i < 8; ++i)
        verktyg(w.rita, "Verktyg");
    // Fältet smalt och ytan UNDER det (ett Fill-syskon hade tagit hela
    // fönstret när fältet inte längre är en remsa).
    w.band.dock   = glaze::Dock::None;
    w.band.width  = 60;
    w.yta.dock    = glaze::Dock::None;
    w.yta.y       = 180;
    w.yta.width   = 600;
    w.yta.height  = 200;
    w.invalidate();
    w.window().renderFrame();
    const glaze::Ctx gc = w.rita.behaviorCtx();
    check(w.rita.isCollapsed(gc), "U5 i ett smalt fält är gruppen en knapp");
    const gfx::Rectf rl0 = w.linje.resolve(w.linje.behaviorCtx());
    check(rl0.w == 0.0f, "U5 inne har verktygen ingen yta", rekt(rl0));
    const gfx::Rectf rg = w.rita.resolve(gc);
    w.klicka({rg.x + rg.w / 2.0f, rg.y + rg.h / 2.0f});
    w.window().renderFrame();
    check(w.rita.isFlyoutOpen() && w.rita.isLifted(), "U5 knappen fäller ut gruppen");
    const gfx::Rectf ru = w.linje.resolve(w.linje.behaviorCtx());
    check(ru.w > 0.0f && ru.y >= rg.y + rg.h - 0.5f,
          "U5 verktygen står under knappen", rekt(ru));
    klick = 0;
    w.klicka({ru.x + ru.w / 2.0f, ru.y + ru.h / 2.0f});
    check(klick == 1 && w.yta.tryck == 0, "U5 verktyget i utfällningen träffas",
          std::to_string(klick));
    w.window().renderFrame();
    w.klicka({rg.x + rg.w / 2.0f, rg.y + rg.h / 2.0f});
    w.window().renderFrame();
    check(!w.rita.isFlyoutOpen() && !w.rita.isLifted(), "U5 ett tryck till fäller in");
    somFull(w, ta(w), "U5");

    // U6 — FLER VERKTYG: fältet brett igen; rubrikradens ▾ fäller ut verktygen
    // från startbarnet under gruppens rader, ovanpå ytan; utfällningens
    // rubrikrad nederst bär ▾ och knappnålen — nålen fäster, och ▾ fäller in
    // också en fäst utfällning.
    w.band.dock = glaze::Dock::Top;
    w.band.width = 0;
    w.rita.setExpanderStart(*w.rita.children()[3]);
    w.invalidate();
    w.window().renderFrame();
    const glaze::Ctx  gc6 = w.rita.behaviorCtx();
    const gfx::Rectf  rg6 = w.rita.resolve(gc6);
    check(!w.rita.isCollapsed(gc6), "U6 i ett brett fält är gruppen hel");
    const gfx::Pointf rubrik{rg6.x + rg6.w / 2.0f,
                             rg6.y + rg6.h - st.ribbonTitleH * s / 2.0f};
    w.klicka(rubrik);
    w.window().renderFrame();
    check(w.rita.isExpanderOpen() && w.rita.isLifted(), "U6 ▾ fäller ut fler verktyg");
    glaze::Widget&   mer = *w.rita.children()[3];
    const gfx::Rectf rm  = mer.resolve(mer.behaviorCtx());
    check(rm.w > 0.0f && rm.y >= rg6.y + rg6.h - st.ribbonTitleH * s - 0.5f,
          "U6 verktygen står i rader under gruppens rader", rekt(rm));
    const int före6 = w.yta.tryck;
    w.klicka({rm.x + rm.w / 2.0f, rm.y + rm.h / 2.0f});
    check(w.yta.tryck == före6, "U6 en rad i utfällningen tar trycket från ytan");
    // Knappnålen: nederst till vänster i utfällningen.
    const gfx::Rectf  rsl = w.rita.liftedRect(gc6);
    const gfx::Pointf nål{rsl.x + st.ribbonTitleH * s / 2.0f,
                          rsl.y + rsl.h - st.ribbonTitleH * s / 2.0f};
    w.klicka(nål);
    check(w.rita.isExpanderPinned(), "U6 knappnålen fäster utfällningen");
    // Utfälld står ▾ i utfällningens rubrikrad, till höger om nålen.
    w.klicka({rsl.x + rsl.w / 2.0f, rsl.y + rsl.h - st.ribbonTitleH * s / 2.0f});
    w.window().renderFrame();
    check(!w.rita.isExpanderOpen() && !w.rita.isLifted(),
          "U6 ▾ fäller in också en fäst utfällning");
    somFull(w, ta(w), "U6");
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
    fallUtfallningen();

    std::printf("\n%s — %d fall, %d fel\n",
                g_fails == 0 ? "RIBBON_GATE GRÖN" : "RIBBON_GATE FÄLLD", g_cases,
                g_fails);
    return g_fails == 0 ? 0 : 1;
}

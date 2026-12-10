// stack_gate — STAPELNS och DET HOPFÄLLBARA AVSNITTETS grind.
//
// Kör:  ./build/tests/stack_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll
//
// Headless: inga fönster, ingen pump, ingen `gfx::init`. Mäter mot
// HANDRÄKNADE förväntade värden ur stilens tal (Slate: gapS 8, gapM 12,
// expanderHeaderH 24; Cad: gapS 4):
//
//   S1–S8  STAPELN. Barnen i barnordning med `spacing` MELLAN två synliga och
//          `padding` runt om; tvärs SPÄNDA utom med satt tvärmått; ett dolt
//          barn tar varken plats eller lucka; längs höjden för barnets bredd
//          (`heightForWidth`); en Spacer delar det som blir över; vågrät
//          likadant med axlarna bytta; autostorleken och höjden för en bredd;
//          utsträckningen som Panels remsor rullar; och luften ur Cads skala.
//          SABOTAGE: luckan före det första barnet (S2: 8 i stället för 0),
//          ett dolt barn som tar lucka (S2: 46 i stället för 38), ett satt
//          tvärmått som sträcks (S2: 200 i stället för 100), `measure` i
//          stället för `heightForWidth` (S3: 10 i stället för 30), en Spacer
//          som inte växer (S4), en utsträckning utan luften (S7) och ett
//          hårdkodat 8 (S8).
//   E1–E6  AVSNITTET. Innehållsytan under rubriken med luften, TOM när det är
//          fällt (också med satt höjd), autostorleken (minst rubrikens bredd,
//          fällt rubrikens höjd), användarens fällning (Space, Vänster,
//          Höger, ett tryck på rubriken — inte på innehållet; Enter är inte
//          avsnittets) med `onExpand`/`onCollapse` en gång var, sättaren som
//          aldrig fyrar, och två avsnitt i en stapel som flyttar varandra.
//          SABOTAGE: en innehållsyta som inte töms (E2), en fälld höjd som
//          följer `height` (E2), en `heightForWidth` som glömmer det fällda
//          (E6: hela höjden i stället för rubrikens 24), ett klick på innehållet som fäller (E4).
//
// VAD DEN INTE MÄTER: fokusflytten ur ett fällt avsnitt (kräver ett öppet
// fönster — ett skrivet beteende i expander.cpp) och hur det SER UT
// (pixel_gate: varje registrerad widget ritar; ögat via glaze-render).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <string>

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

std::string rekt(const gfx::Rectf& r)
{
    char buf[96];
    std::snprintf(buf, sizeof buf, "{%g, %g, %g, %g}", r.x, r.y, r.w, r.h);
    return buf;
}

std::string tal(float v)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", v);
    return buf;
}

bool lika(const gfx::Rectf& a, const gfx::Rectf& b)
{
    return nära(a.x, b.x) && nära(a.y, b.y) && nära(a.w, b.w) &&
           nära(a.h, b.h);
}

// Fast teckensteg och fast radhöjd — de förväntade värdena i hela tal.
class FalskFont final : public gfx::NullFont {
public:
    FalskFont(float adv, float h) : adv_(adv), h_(h) {}
    gfx::Sizef measure(const std::string& s) const override
    {
        std::size_t n = 0;
        for (char ch : s)
            if ((static_cast<unsigned char>(ch) & 0xC0) != 0x80)
                ++n;
        return gfx::Sizef{adv_ * static_cast<float>(n), h_};
    }
    float height() const override { return h_; }
    bool  valid() const override { return true; }

private:
    float adv_;
    float h_;
};

// Mätningen genom cachen, som en förälder ser den.
struct Meter : glaze::Widget {
    using glaze::Widget::measure;
    using glaze::Widget::measureHeightForWidth;
};

// Ett barn vars höjd BEROR på bredden: 6000 / bredd (200 → 30, 100 → 60).
struct HöjdFörBredd : glaze::Widget {
protected:
    std::optional<float> heightForWidth(const glaze::Ctx&, float w) const override
    {
        return w > 0.0f ? 6000.0f / w : 0.0f;
    }
    gfx::Sizef contentSize(const glaze::Ctx&) const override
    {
        return {width > 0.0f ? width : 50.0f, 10.0f};   // en rad: 10
    }
    void draw(const glaze::Ctx&) override {}
};

struct ProvStapel : glaze::StackPanel {
    using glaze::Panel::scrollRange;
};

struct ProvAvsnitt : glaze::Expander {
    using glaze::Expander::clicked;
    using glaze::Expander::keyDown;
    using glaze::Expander::mouseDown;
};

glaze::Ctx ctxFör(const glaze::Style& st, gfx::Font& f,
                  gfx::Rectf area = {0.0f, 0.0f, 600.0f, 400.0f})
{
    glaze::Ctx c{};
    c.font        = &f;
    c.headingFont = nullptr;
    c.scale       = 1.0f;
    c.ui          = glaze::UI::Slate;
    c.style       = &st;
    c.theme       = &glaze::Theme::slateDefault().light;
    c.area        = area;
    return c;
}

// Barnets placering i stapeln — som ritvandringen räknar den: stapelns
// innehållsyta som barnens area, och barnets `resolve` mot den.
gfx::Rectf plats(const glaze::Widget& stapel, const glaze::Widget& barn,
                 const glaze::Ctx& c)
{
    glaze::Ctx cc = c;
    cc.area       = stapel.childArea(c);
    return barn.resolve(cc);
}

// En platshållare med satta mått (Panel autosizar inte: {width, height}).
std::unique_ptr<glaze::Panel> ruta(float w, float h)
{
    auto p    = std::make_unique<glaze::Panel>();
    p->width  = w;
    p->height = h;
    return p;
}

// ------------------------------------------------------------ S1 registret

void fallStapelRegistret()
{
    auto w = glaze::makeWidget("stackpanel");
    check(w && dynamic_cast<glaze::StackPanel*>(w.get()) != nullptr,
          "S1 registret: \"stackpanel\" ger en riktig glaze::StackPanel");
    check(w && w->placesChildren(), "S1 stapeln placerar sina barn");

    glaze::StackPanel s;
    check(s.orientation() == glaze::StackPanel::Orientation::Vertical &&
              s.spacing() == glaze::Gap::S && s.padding() == glaze::Gap::None,
          "S1 förvalen: lodrät, luckan S, ingen luft runt om");
    check(s.setProp("orientation", "horizontal") &&
              s.orientation() == glaze::StackPanel::Orientation::Horizontal,
          "S1 setProp: orientation");
    check(s.setProp("spacing", "xl") && s.spacing() == glaze::Gap::XL &&
              s.setProp("padding", "xs") && s.padding() == glaze::Gap::XS,
          "S1 setProp: spacing och padding (enum-svansen gement)");
    check(!s.setProp("spacing", "huge") && s.spacing() == glaze::Gap::XL,
          "S1 setProp: ett okänt steg är false och lämnar luften");
    check(!s.setProp("orientation", "diagonal"),
          "S1 setProp: en okänd riktning är false");
    check(s.setProp("border", "true") && s.isBorder(),
          "S1 setProp: Panels nycklar nås");
}

// --------------------------------------------------- S2 lodrät placering

void fallStapelLodrat()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    check(nära(st.gapS, 8.0f) && nära(st.gapM, 12.0f),
          "S2 facit: Slates skala är 4 · 8 · 12 …");
    FalskFont        f(7.0f, 13.0f);
    const glaze::Ctx c = ctxFör(st, f);

    glaze::StackPanel s;
    s.width  = 200;
    s.height = 300;
    auto* a  = s.add<glaze::Panel>();
    a->height = 30;
    auto* b  = s.add<glaze::Panel>();
    b->height = 50;
    b->hide();
    auto* d  = s.add<glaze::Panel>();
    d->width  = 100;
    d->height = 40;

    check(lika(plats(s, *a, c), {0, 0, 200, 30}),
          "S2 första barnet överst, spänt över bredden", rekt(plats(s, *a, c)));
    check(lika(plats(s, *d, c), {0, 38, 100, 40}),
          "S2 nästa efter luckan 8 — det dolda tar varken plats eller lucka, "
          "och den satta bredden står mot början",
          rekt(plats(s, *d, c)));
    check(nära(plats(s, *b, c).w * plats(s, *b, c).h, 0.0f),
          "S2 det dolda barnet får en tom yta", rekt(plats(s, *b, c)));

    s.setPadding(glaze::Gap::M);
    check(lika(plats(s, *a, c), {12, 12, 176, 30}) &&
              lika(plats(s, *d, c), {12, 50, 100, 40}),
          "S2 luften M (12) runt om flyttar in barnen och smalnar dem",
          rekt(plats(s, *a, c)) + " " + rekt(plats(s, *d, c)));

    s.setBorder(true);   // panelInset 1 — innehållsytan dras in
    check(lika(plats(s, *a, c), {13, 13, 174, 30}),
          "S2 med ram ligger luften innanför ramen", rekt(plats(s, *a, c)));
}

// ------------------------------------------- S3 höjden för barnets bredd

void fallStapelHojdForBredd()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f, 13.0f);
    const glaze::Ctx    c = ctxFör(st, f);

    glaze::StackPanel s;
    s.width   = 200;
    s.height  = 300;
    auto* h   = s.add<HöjdFörBredd>();
    auto* sm  = s.add<HöjdFörBredd>();
    sm->width = 100;
    check(lika(plats(s, *h, c), {0, 0, 200, 30}),
          "S3 ett spänt barn får höjden för stapelns bredd (6000/200)",
          rekt(plats(s, *h, c)));
    check(lika(plats(s, *sm, c), {0, 38, 100, 60}),
          "S3 ett barn med satt bredd får höjden för SIN bredd (6000/100)",
          rekt(plats(s, *sm, c)));
}

// ------------------------------------------------------- S4 Spacern växer

void fallStapelSpacer()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f, 13.0f);
    const glaze::Ctx    c = ctxFör(st, f);

    glaze::StackPanel s;
    s.width  = 200;
    s.height = 300;
    auto* a  = s.add<glaze::Panel>();
    a->height = 30;
    auto* sp = s.add<glaze::Spacer>();
    auto* d  = s.add<glaze::Panel>();
    d->height = 40;
    // Fast: 30 + 0 + 40 + två luckor (16) = 86; över 300 − 86 = 214.
    check(lika(plats(s, *sp, c), {0, 38, 200, 214}),
          "S4 Spacern tar det som blir över", rekt(plats(s, *sp, c)));
    check(lika(plats(s, *d, c), {0, 260, 200, 40}),
          "S4 barnet efter Spacern står mot slutet", rekt(plats(s, *d, c)));

    s.height = 50;   // kortare än stapeln: ingen växer
    s.invalidate();
    check(lika(plats(s, *d, c), {0, 46, 200, 40}),
          "S4 en stapel längre än ytan växer inte — den rullar",
          rekt(plats(s, *d, c)));
}

// --------------------------------------------------------- S5 vågrät

void fallStapelVagrat()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f, 13.0f);
    const glaze::Ctx    c = ctxFör(st, f);

    glaze::StackPanel s;
    s.setOrientation(glaze::StackPanel::Orientation::Horizontal);
    s.width  = 300;
    s.height = 50;
    auto* a  = s.adopt(ruta(40, 0));
    auto* b  = s.adopt(ruta(60, 20));
    check(lika(plats(s, *a, c), {0, 0, 40, 50}),
          "S5 vågrät: den mätta bredden, spänd över höjden",
          rekt(plats(s, *a, c)));
    check(lika(plats(s, *b, c), {48, 0, 60, 20}),
          "S5 vågrät: luckan efter, och en satt höjd står mot början",
          rekt(plats(s, *b, c)));
}

// ------------------------------------------- S6 autostorleken och höjden

void fallStapelAutostorlek()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f, 13.0f);
    const glaze::Ctx    c = ctxFör(st, f);

    glaze::StackPanel s;
    s.adopt(ruta(50, 30));
    s.adopt(ruta(100, 40));
    gfx::Sizef m = Meter::measure(s, c);
    check(nära(m.w, 100) && nära(m.h, 78),
          "S6 autostorleken: det bredaste barnet × summan med luckan (30+8+40)",
          tal(m.w) + " × " + tal(m.h));

    s.setBorder(true);
    m = Meter::measure(s, c);
    check(nära(m.w, 102) && nära(m.h, 80), "S6 ramen läggs till runt om",
          tal(m.w) + " × " + tal(m.h));

    glaze::StackPanel t;
    t.add<HöjdFörBredd>();
    const std::optional<float> h = Meter::measureHeightForWidth(t, c, 200.0f);
    check(h && nära(*h, 30.0f),
          "S6 heightForWidth: barnens höjd för den givna bredden",
          h ? tal(*h) : "nullopt");
    t.height = 99;
    check(!Meter::measureHeightForWidth(t, c, 200.0f),
          "S6 heightForWidth: en satt höjd vinner (nullopt)");
}

// ------------------------------------------------ S7 utsträckningen rullar

void fallStapelRullning()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f, 13.0f);
    const glaze::Ctx    c = ctxFör(st, f);

    ProvStapel s;
    s.setPadding(glaze::Gap::XS);   // 4
    s.width  = 200;
    s.height = 50;
    auto* a  = s.adopt(ruta(0, 30));
    s.adopt(ruta(0, 40));
    // Längd: 4 + 30 + 8 + 40 + 4 = 86; ytan 50 ⇒ spelrum 36.
    check(nära(s.scrollRange(c).h, 36.0f) && nära(s.scrollRange(c).w, 0.0f),
          "S7 utsträckningen är stapelns längd med luften",
          tal(s.scrollRange(c).w) + " × " + tal(s.scrollRange(c).h));
    s.setScroll(0, 10);
    check(lika(plats(s, *a, c), {4, -6, 192, 30}),
          "S7 rullad flyttar barnen med scrollen", rekt(plats(s, *a, c)));
}

// ------------------------------------------------------- S8 Cads skala

void fallStapelCad()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Cad);
    check(nära(st.gapS, 4.0f) && nära(st.gapXL, 12.0f),
          "S8 facit: Cads skala är hälften (2 · 4 · 6 · 8 · 12)");
    FalskFont  f(7.0f, 13.0f);
    glaze::Ctx c = ctxFör(st, f);
    c.ui         = glaze::UI::Cad;

    glaze::StackPanel s;
    s.width  = 200;
    s.height = 300;
    s.adopt(ruta(0, 30));
    auto* d = s.adopt(ruta(0, 40));
    check(lika(plats(s, *d, c), {0, 34, 200, 40}),
          "S8 samma stapel i Cad: luckan 4", rekt(plats(s, *d, c)));
}

// ------------------------------------------------------------ E1 registret

void fallAvsnittRegistret()
{
    auto w = glaze::makeWidget("expander");
    check(w && dynamic_cast<glaze::Expander*>(w.get()) != nullptr,
          "E1 registret: \"expander\" ger en riktig glaze::Expander");
    check(w && w->focusable() && w->clipsChildren() && w->showsChildren(),
          "E1 ett tabbstopp som klipper sina barn och visar dem utfällt");

    glaze::Expander e;
    check(e.isExpanded() && e.padding() == glaze::Gap::S,
          "E1 förvalen: utfälld, luften S");
    check(e.setProp("text", "Ritverktyg") && e.text() == "Ritverktyg",
          "E1 setProp: text");
    check(e.setProp("expanded", "false") && !e.isExpanded() &&
              !e.showsChildren(),
          "E1 setProp: expanded — fällt visar det inte sina barn");
    check(e.setProp("padding", "none") && e.padding() == glaze::Gap::None,
          "E1 setProp: padding");
    check(!e.setProp("img", "utanSnedstreck"),
          "E1 setProp: img utan listan är false");
    check(!e.setProp("title", "x"), "E1 setProp: inget title-alias");
    check(!e.setProp("border", "true"),
          "E1 setProp: Panels border finns INTE — avsnittet är ingen Panel");
    glaze::setLanguage("sv");
    check(e.setTextToken("text", glaze::tr(glaze::str::Cancel)) &&
              e.text() == "Avbryt",
          "E1 setTextToken: rubriken bär TOKENET", e.text());
}

// ------------------------------------------------------ E2 innehållsytan

void fallAvsnittInneryta()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    check(nära(st.expanderHeaderH, 24.0f),
          "E2 facit: Slates rubrik är 24 hög");
    FalskFont        f(7.0f, 13.0f);
    const glaze::Ctx c = ctxFör(st, f);

    glaze::Expander e("Rubrik");
    e.width  = 200;
    e.height = 150;
    const glaze::Widget& w = e;
    // Rubriken 24, luften 8 runt om: 8, 32, 184, 150 − 32 − 8 = 110.
    check(lika(w.childArea(c), {8, 32, 184, 110}),
          "E2 innehållsytan: under rubriken, luften runt om",
          rekt(w.childArea(c)));
    check(lika(w.clipRect(c), w.childArea(c)), "E2 klippet ÄR innehållsytan");

    e.setExpanded(false);
    check(nära(w.childArea(c).h, 0.0f) && nära(w.clipRect(c).h, 0.0f),
          "E2 fällt: innehållsytan och klippet är TOMMA",
          rekt(w.childArea(c)));
    check(nära(Meter::measure(e, c).h, 24.0f),
          "E2 fällt: höjden är rubrikens, också med en satt höjd",
          tal(Meter::measure(e, c).h));
    check(nära(Meter::measure(e, c).w, 200.0f), "E2 fällt: bredden står kvar");

    // STRÄCKT av layouten (ankrat upptill och nedtill) får det fällda
    // avsnittet hela höjden — innehållsytan ska ändå vara tom.
    e.anchors.top    = true;
    e.anchors.bottom = true;
    check(nära(w.resolve(c).h, 400.0f), "E2 facit: sträckt över ytan",
          rekt(w.resolve(c)));
    check(nära(w.childArea(c).h, 0.0f) && nära(w.clipRect(c).h, 0.0f),
          "E2 fällt och sträckt: innehållsytan är ÄNDÅ tom",
          rekt(w.childArea(c)));
}

// ---------------------------------------------------- E3 autostorleken

void fallAvsnittAutostorlek()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f, 13.0f);
    const glaze::Ctx    c = ctxFör(st, f);

    glaze::Expander e("Ab");
    e.adopt(ruta(100, 50));
    gfx::Sizef m = Meter::measure(e, c);
    // Höjden: rubriken 24 + luften 8 + barnet 50 + luften 8 = 90.
    check(nära(m.w, 116) && nära(m.h, 90),
          "E3 utfälld: barnet och luften under rubriken",
          tal(m.w) + " × " + tal(m.h));

    // En lång rubrik: kategoriradens bredd — pilens indrag, pilens kolumn,
    // luften efter den, texten (40 tecken × 7) och indraget efter.
    glaze::Expander lång(std::string(40, 'x'));
    lång.adopt(ruta(100, 50));
    const float rubrik = st.expanderPadX + st.treeExpanderW + st.gridPadX +
                         280.0f + st.expanderPadX;
    check(nära(Meter::measure(lång, c).w, rubrik),
          "E3 en auto-bredd är minst rubrikens", tal(Meter::measure(lång, c).w));

    // Med en BRED bild (64 × 16 px, höjden stilens reservsida) räknas bildens
    // bredd i sitt förhållande före texten.
    // Sabotage: `categoryRowWidth` med en kvadratisk bild — fallet fäller.
    lång.setImg(glaze::Bitmap(64, 16));
    const float medBild =
        rubrik + st.iconFallback * 64.0f / 16.0f + st.iconGap;
    check(nära(Meter::measure(lång, c).w, medBild),
          "E3 en bred bild i rubriken räknas i sitt förhållande",
          tal(Meter::measure(lång, c).w));

    e.setExpanded(false);
    m = Meter::measure(e, c);
    check(nära(m.w, 116) && nära(m.h, 24),
          "E3 fällt: rubrikens höjd, samma bredd", tal(m.w) + " × " + tal(m.h));
}

// --------------------------------------------- E4 användarens fällning

void fallAvsnittAnvandaren()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f, 13.0f);
    const glaze::Ctx    c = ctxFör(st, f);

    ProvAvsnitt e;
    e.width  = 200;
    e.height = 150;
    int ut = 0, ihop = 0;
    e.onExpand   = [&] { ++ut; };
    e.onCollapse = [&] { ++ihop; };

    e.setExpanded(false);
    e.setExpanded(true);
    check(ut == 0 && ihop == 0, "E4 sättaren fyrar aldrig");

    check(e.keyDown(gfx::Key::Space, 0) && !e.isExpanded() && ihop == 1,
          "E4 Space fäller ihop och fyrar onCollapse");
    check(e.keyDown(gfx::Key::Space, 0) && e.isExpanded() && ut == 1,
          "E4 Space fäller ut och fyrar onExpand");
    check(e.keyDown(gfx::Key::Left, 0) && !e.isExpanded() && ihop == 2,
          "E4 Vänster fäller ihop");
    check(!e.keyDown(gfx::Key::Left, 0) && ihop == 2,
          "E4 Vänster på ett fällt avsnitt är inte avsnittets");
    check(e.keyDown(gfx::Key::Right, 0) && e.isExpanded() && ut == 2,
          "E4 Höger fäller ut");
    check(!e.keyDown(gfx::Key::Return, 0) && e.isExpanded(),
          "E4 Enter går vidare (standardknappen), som kryssrutans");

    // Musen: ett tryck på rubriken fäller, ett på innehållet inte.
    const gfx::Rectf r = e.resolve(c);
    e.mouseDown(c, r.x + 50, r.y + 10);   // i rubriken (24)
    e.clicked();
    check(!e.isExpanded() && ihop == 3, "E4 ett klick på rubriken fäller");
    e.mouseDown(c, r.x + 50, r.y + 10);
    e.clicked();
    e.mouseDown(c, r.x + 50, r.y + 80);   // i innehållet
    e.clicked();
    check(e.isExpanded() && ut == 3 && ihop == 3,
          "E4 ett klick på innehållet fäller inte");

    e.disable();
    check(e.keyDown(gfx::Key::Space, 0) && e.isExpanded() && ihop == 3,
          "E4 inaktiverat fälls det inte av användaren");
}

// --------------------------------------- E5 avsnitt i en stapel (staplas)

void fallAvsnittIStapel()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f, 13.0f);
    const glaze::Ctx    c = ctxFör(st, f);

    glaze::StackPanel s;
    s.width   = 200;
    s.height  = 400;
    auto& ett = *s.add<glaze::Expander>("Ett");
    ett.adopt(ruta(0, 50));
    auto& två = *s.add<glaze::Expander>("Två");
    två.adopt(ruta(0, 20));

    // Ett: 24 + 8 + 50 + 8 = 90, luckan 8 ⇒ Två på 98.
    check(lika(plats(s, ett, c), {0, 0, 200, 90}),
          "E5 utfällt avsnitt: rubriken, barnet och luften",
          rekt(plats(s, ett, c)));
    check(lika(plats(s, två, c), {0, 98, 200, 60}),
          "E5 nästa avsnitt efter luckan", rekt(plats(s, två, c)));

    ett.setExpanded(false);
    check(lika(plats(s, ett, c), {0, 0, 200, 24}),
          "E5 fällt avsnitt: bara rubriken", rekt(plats(s, ett, c)));
    check(lika(plats(s, två, c), {0, 32, 200, 60}),
          "E5 syskonet flyttar upp när avsnittet fälls",
          rekt(plats(s, två, c)));
}

// ------------------------------------------ E6 höjden för en bredd, fällt

void fallAvsnittHojdForBredd()
{
    const glaze::Style& st = glaze::defaultStyle(glaze::UI::Slate);
    FalskFont           f(7.0f, 13.0f);
    const glaze::Ctx    c = ctxFör(st, f);

    glaze::Expander e("Rubrik");
    e.add<HöjdFörBredd>()->dock = glaze::Dock::Top;
    // Utfälld med bredden 200: innerbredden 184 ⇒ barnet 6000/184; plus
    // rubriken, luften upptill och nedtill.
    const std::optional<float> h = Meter::measureHeightForWidth(e, c, 200.0f);
    check(h && nära(*h, 24.0f + 8.0f + 6000.0f / 184.0f + 8.0f),
          "E6 utfälld: barnens höjd i innerbredden plus rubriken och luften",
          h ? tal(*h) : "nullopt");
    e.setExpanded(false);
    const std::optional<float> f2 = Meter::measureHeightForWidth(e, c, 200.0f);
    check(f2 && nära(*f2, 24.0f), "E6 fällt: rubrikens höjd vid varje bredd",
          f2 ? tal(*f2) : "nullopt");
}

} // namespace

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "-v") == 0)
            g_verbose = true;

    std::printf("stack_gate — stapeln och det hopfällbara avsnittet "
                "(headless)\n");

    fallStapelRegistret();
    fallStapelLodrat();
    fallStapelHojdForBredd();
    fallStapelSpacer();
    fallStapelVagrat();
    fallStapelAutostorlek();
    fallStapelRullning();
    fallStapelCad();
    fallAvsnittRegistret();
    fallAvsnittInneryta();
    fallAvsnittAutostorlek();
    fallAvsnittAnvandaren();
    fallAvsnittIStapel();
    fallAvsnittHojdForBredd();

    std::printf("\n%s — %d fall, %d fel\n",
                g_fails == 0 ? "STACK_GATE GRÖN" : "STACK_GATE FÄLLD", g_cases,
                g_fails);
    return g_fails == 0 ? 0 : 1;
}

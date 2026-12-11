// lift_gate — DET LYFTA LAGRETS grind (`Widget::setLifted`/`liftedRect`).
//
// Kör:  ./build/tests/lift_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll
//
// ANSPRÅKET: en LYFT widget ritas ovanpå hela fönstrets innehåll, klipps bara
// till sin lyfta yta (inte till förfädernas klipp), träffas först — också i
// den lyfta ytans tomma delar — och lämnar inga spöken när den sänks, döljs
// eller lämnar fönstret. Grinden bygger ett dolt fönster (glaze-renders väg:
// setOffscreen → show → renderFrame → captureFrame):
//
//   remsan  en klippande remsa överst (dock Top)
//   mellan  en ODOCKAD mellanförälder i remsan, förälder till den lyfta —
//           att dölja den ger ingen full omritning (L6)
//   lyft    en widget i mellan med en UTFÄLLNING rakt ned över syskonet —
//           grön, och ett magenta barn i utfällningen
//   under   syskonet under remsan (dock Fill), blått, ADOPTERAT EFTER remsan
//           (ritas alltså ovanpå den lyftas förälder) med ett gult overlay-lager
//
//   L1  full ritning: utfällningen är grön ovanpå `under`, `under` blått bredvid
//   L2  partiell ritning (`under` invaliderad): bilden är den fulla, pixel för
//       pixel — den lyfta ritas om ovanpå skaderekten
//   L3  träffen: utfällningens tomma yta → den lyfta, barnet → barnet, bredvid
//       → `under`
//   L4  overlay-lagret: `under`s gula lager syns bredvid men inte genom
//       utfällningen
//   L5  sänkt (`setLifted(false)`): den partiella bilden är den fulla, och
//       utfällningen är borta (remsan klipper den)
//   L6  en DOLD förälder (den odockade): utfällningen är borta och den
//       partiella bilden är den fulla
//   L7  den lyfta LÄMNAR fönstret (`unadopt`): den partiella bilden är den fulla
//
// SABOTAGEN den fäller (skrivna, inte körda under arbetet): de vanliga
// vandringarna som inte hoppar över de lyfta (L1 — utfällningen under
// `under`), `drawLifted` borttaget ur den partiella vägen (L2), `widgetAt`
// utan de lyftas pass (L3), `täckt` utan de lyfta (L4), `liftedChanged` utan
// skadan av `liftedLast_` (L5), `collectLiftedDamage` utan grenen för en lyft
// som inte syns (L6) och `setOwnerForTree` utan `leaving` (L7).
//
// INGEN SKIP_RETURN_CODE (clip_gate-beslutet): utan headless-yta blir ctest
// röd. Före de partiella proven prövas att fönstrets retained-yta är giltig —
// annars hade den partiella vägen aldrig gåtts och proven varit gröna gratis.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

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
    std::fflush(stdout);
    ++g_fails;
}

constexpr gfx::Color kGrön{0, 200, 0, 255};
constexpr gfx::Color kBlå{0, 0, 200, 255};
constexpr gfx::Color kGrå{90, 90, 90, 255};
constexpr gfx::Color kMagenta{200, 0, 200, 255};

constexpr float kUtfällning = 120.0f;   // logiska px under den lyfta

// Ett barn som räknar sina tryck och fyller sin yta.
class Ruta : public glaze::Widget {
public:
    explicit Ruta(gfx::Color f) : färg(f) {}
    gfx::Color färg;
    int        tryck = 0;

protected:
    void draw(const glaze::Ctx& c) override { c.r->fillRect(c.box, färg); }
    void mouseDown(const glaze::Ctx&, float, float) override { ++tryck; }
};

// Den klippande remsan.
class Remsa : public glaze::Widget {
public:
    bool       clipsChildren() const override { return true; }
    gfx::Rectf clipRect(const glaze::Ctx& c) const override { return resolve(c); }

protected:
    void draw(const glaze::Ctx& c) override { c.r->fillRect(c.box, kGrå); }
};

// Den ODOCKADE mellanföräldern i remsan: utan egen yta. Att dölja den lägger
// ingen remsa om (ingen full omritning), så L6 går den partiella vägen.
class Mellan : public glaze::Widget {
protected:
    void draw(const glaze::Ctx&) override {}
};

// Den lyfta: sin rekt plus en utfällning rakt ned, barnen i utfällningen.
class Lyft : public glaze::Widget {
public:
    int  tryck = 0;
    void lyft(bool på) { setLifted(på); }

    gfx::Rectf liftedRect(const glaze::Ctx& c) const override
    {
        gfx::Rectf r = resolve(c);
        r.h += kUtfällning * c.scale;
        return r;
    }
    gfx::Rectf paintBounds(const glaze::Ctx& c) const override
    {
        return liftedRect(c);
    }
    bool       clipsChildren() const override { return true; }
    gfx::Rectf clipRect(const glaze::Ctx& c) const override { return liftedRect(c); }
    gfx::Rectf childArea(const glaze::Ctx& c) const override
    {
        const gfx::Rectf r = resolve(c);
        return gfx::Rectf{r.x, r.y + r.h, r.w, kUtfällning * c.scale};
    }

protected:
    void draw(const glaze::Ctx& c) override { c.r->fillRect(liftedRect(c), kGrön); }
    void mouseDown(const glaze::Ctx&, float, float) override { ++tryck; }
};

// Syskonet under, med ett overlay-lager. Lagret ritas efter bilden som
// `captureFrame` läser, så grinden läser KLIPPET inne i kroken
// (`Renderer::clipBounds`, middle_gate-vägen): ett anrop per bit av ytan
// som inte är täckt.
class Under : public glaze::Widget {
public:
    int                     tryck = 0;
    std::vector<gfx::Rectf> lagerKlipp;
    bool                    hasOverlay() const override { return true; }

protected:
    void draw(const glaze::Ctx& c) override { c.r->fillRect(c.box, kBlå); }
    void drawOverlay(const glaze::Ctx& c) override
    {
        gfx::Rectf k;
        if (c.r->clipBounds(k))
            lagerKlipp.push_back(k);
    }
    void mouseDown(const glaze::Ctx&, float, float) override { ++tryck; }
};

bool iNågon(const std::vector<gfx::Rectf>& v, gfx::Pointf p)
{
    for (const gfx::Rectf& r : v)
        if (r.w > 0.0f && r.h > 0.0f && r.contains(p.x, p.y))
            return true;
    return false;
}

class Fönster : public glaze::AppWindow {
public:
    Fönster() : glaze::AppWindow("lift_gate", 400, 300, gfx::Chrome::None)
    {
        remsan.name   = "remsan";
        remsan.dock   = glaze::Dock::Top;
        remsan.height = 40;
        mellan.name   = "mellan";
        mellan.x      = 0;
        mellan.y      = 0;
        mellan.width  = 300;
        mellan.height = 40;
        lyft.name     = "lyft";
        lyft.x        = 10;
        lyft.y        = 5;
        lyft.width    = 100;
        lyft.height   = 30;
        barn.name     = "barn";
        barn.x        = 4;
        barn.y        = 4;
        barn.width    = 20;
        barn.height   = 20;
        under.name    = "under";
        under.dock    = glaze::Dock::Fill;
        root().adopt(remsan);
        remsan.adopt(mellan);
        mellan.adopt(lyft);
        lyft.adopt(barn);
        root().adopt(under);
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

    Remsa  remsan;
    Mellan mellan;
    Lyft   lyft;
    Ruta  barn{kMagenta};
    Under under;
};

struct Bild {
    std::vector<std::uint8_t> px;
    int                       w = 0, h = 0;

    gfx::Color at(gfx::Pointf p) const
    {
        const int x = static_cast<int>(p.x), y = static_cast<int>(p.y);
        if (x < 0 || y < 0 || x >= w || y >= h)
            return gfx::Color{0, 0, 0, 0};
        const std::uint8_t* q = &px[(static_cast<std::size_t>(y) * w + x) * 4];
        return gfx::Color{q[0], q[1], q[2], q[3]};
    }
};

bool lika(gfx::Color a, gfx::Color b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

std::string text(gfx::Color c)
{
    char b[32];
    std::snprintf(b, sizeof b, "(%d, %d, %d)", c.r, c.g, c.b);
    return b;
}

Bild ta(Fönster& w)
{
    Bild b;
    w.window().captureFrame(b.px, b.w, b.h);
    return b;
}

// En partiell bild jämförd med en full: samma pixlar överallt.
void jämför(Fönster& w, const Bild& partiell, const std::string& fall)
{
    w.invalidate();
    w.window().renderFrame();
    const Bild full = ta(w);
    int        olika = 0;
    if (partiell.w != full.w || partiell.h != full.h || partiell.px.empty()) {
        check(false, fall + ": bilderna kunde inte jämföras");
        return;
    }
    for (std::size_t i = 0; i < full.px.size(); ++i)
        olika += partiell.px[i] != full.px[i] ? 1 : 0;
    check(olika == 0, fall + ": den partiella bilden är den fulla",
          std::to_string(olika) + " olika bytes");
}

void fallLyft()
{
    Fönster w;
    w.setOffscreen(true);
    w.show();
    if (!w.isOpen()) {
        check(false, "fönstret kunde inte öppnas");
        return;
    }
    w.lyft.lyft(true);
    w.window().renderFrame();
    const float      s = w.window().uiScale();
    const gfx::Rectf r = w.lyft.resolve(w.lyft.behaviorCtx());
    // Utfällningens tomma del (till höger om barnet) och en punkt bredvid den,
    // båda på `under`s yta.
    const gfx::Pointf tom{r.x + r.w - 10.0f * s, r.y + r.h + 100.0f * s};
    const gfx::Pointf bredvid{r.x + r.w + 60.0f * s, r.y + r.h + 100.0f * s};
    const gfx::Rectf  rb = w.barn.resolve(w.barn.behaviorCtx());
    const gfx::Pointf iBarnet{rb.x + rb.w / 2.0f, rb.y + rb.h / 2.0f};
    // L1 + L4 i den fulla bilden
    {
        w.under.lagerKlipp.clear();
        w.invalidate();
        w.window().renderFrame();
        check(!w.under.lagerKlipp.empty(), "L4: overlay-lagret ritas");
        check(!iNågon(w.under.lagerKlipp, tom),
              "L4: overlay-lagret klipps bort under utfällningen");
        check(iNågon(w.under.lagerKlipp, bredvid), "L4: overlay-lagret bredvid");
        const Bild b = ta(w);
        check(lika(b.at(tom), kGrön), "L1: utfällningen ritas ovanpå syskonet",
              text(b.at(tom)));
        check(lika(b.at(bredvid), kBlå), "L1: syskonet bredvid utfällningen",
              text(b.at(bredvid)));
        check(lika(b.at(iBarnet), kMagenta), "L1: den lyftas barn i utfällningen",
              text(b.at(iBarnet)));
    }

    check(w.window().retainedValid(),
          "retained-ytan är giltig (de partiella proven går den partiella vägen)");

    // L2
    w.under.invalidate();
    w.window().renderFrame();
    {
        const Bild b = ta(w);
        check(lika(b.at(tom), kGrön),
              "L2: utfällningen ritas om ovanpå syskonets skada", text(b.at(tom)));
        jämför(w, b, "L2");
    }

    // L3
    w.klicka(tom);
    w.klicka(iBarnet);
    w.klicka(bredvid);
    check(w.lyft.tryck == 1, "L3: utfällningens tomma yta träffar den lyfta",
          std::to_string(w.lyft.tryck));
    check(w.barn.tryck == 1, "L3: barnet i utfällningen träffas",
          std::to_string(w.barn.tryck));
    check(w.under.tryck == 1, "L3: bredvid utfällningen träffas syskonet",
          std::to_string(w.under.tryck));

    // L5
    w.window().renderFrame();
    w.lyft.lyft(false);
    w.window().renderFrame();
    {
        const Bild b = ta(w);
        check(lika(b.at(tom), kBlå), "L5: sänkt — utfällningen är klippt bort",
              text(b.at(tom)));
        jämför(w, b, "L5");
    }

    // L6
    w.lyft.lyft(true);
    w.window().renderFrame();
    w.mellan.hide();
    w.window().renderFrame();
    {
        const Bild b = ta(w);
        check(lika(b.at(tom), kBlå), "L6: dold förälder — utfällningen är borta",
              text(b.at(tom)));
        jämför(w, b, "L6");
    }
    w.mellan.show();
    w.window().renderFrame();

    // L7
    w.invalidate();
    w.window().renderFrame();
    w.mellan.unadopt(w.lyft);
    w.window().renderFrame();
    {
        const Bild b = ta(w);
        check(lika(b.at(tom), kBlå), "L7: lämnat fönstret — ingenting kvar",
              text(b.at(tom)));
        jämför(w, b, "L7");
    }
}

} // namespace

int main(int argc, char** argv)
{
    g_verbose = argc > 1 && std::strcmp(argv[1], "-v") == 0;
    std::printf("lift_gate — det lyfta lagret\n");
    fallLyft();
    std::printf("%d fall, %d fel => %s\n", g_cases, g_fails,
                g_fails == 0 ? "GRÖN" : "FÄLLD");
    return g_fails == 0 ? 0 : 1;
}

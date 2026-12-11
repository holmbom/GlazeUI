// turn_gate — DEN VRIDNA TEXTENS grind (CAD_UI steg 8).
//
// Kör:  ./build/tests/turn_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll
//
// ANSPRÅKET: `Renderer::drawTextTurned` ritar SAMMA glyfer som `drawText`,
// pixel för pixel, med raden vriden ett kvarts varv — glyferna flyttas,
// ingenting omsamplas. Grinden ritar samma text rak och vriden i ett dolt
// fönster (glaze-renders väg: setOffscreen → show → renderFrame →
// captureFrame), räknar rotationen SJÄLV och jämför varje pixel i blocket och
// en marginal runt det (glyfer som sticker ut ur blocket följer med):
//
//   Up    rak pixel (i, j) ↔ vriden (x + j,          y + B − 1 − i)
//   Down  rak pixel (i, j) ↔ vriden (x + H − 1 − j,  y + i)
//
// där B och H är blockets bredd och höjd i hela px (textens bredd och radens
// höjd, avrundade — fasadens kontrakt). Fallen:
//   V1–V2  Up och Down, i Slates och Cads font (två storlekar), med åäö,
//          versaler, gemener med underhäng och siffror
//   V3     tom text ritar ingenting och svarar 0
//   D1     `Draw::textTurned`: bläcket står inom rutan, mitt i dess bredd, och
//          `Align::Left`/`Right` lägger det i radens början respektive slut
//          i läsriktningen
//   D2     en för lång text kortas med "…" — bläcket stannar inom rutan
//
// SABOTAGEN den fäller (prövade i en privat kopia): uv-hörnen för Up bytta
// mot Down (V1), Down räknad med blockets bredd i stället för höjden (V2), och
// `Draw::textTurned` som centrerar tvärs med textens bredd (D1). INTE fällt,
// med flit: blocket utan avrundning — en förskjutning under en halv pixel
// träffar samma pixelcentrum med närmaste-samplingen, så felet syns aldrig.
//
// INGEN SKIP_RETURN_CODE (clip_gate-beslutet): utan headless-yta blir ctest
// röd. VAD DEN INTE MÄTER: D3D11 och GL körs bara på sina OS (raden i
// doc/os/*/TESTS.md), och hur rubrikerna SER UT i en widget (pixel_gate).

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

constexpr int kMarginal = 3;   // fysiska px runt blocket som också jämförs

// Ett prov: texten rak i (rakX, rakY) och vriden i (vridX, vridY), alla i
// fönstrets fysiska px. Ytan ritar dem i `draw` och minns blockets mått.
struct Prov {
    std::string   text;
    gfx::TextTurn turn;
    int           rakX = 0, rakY = 0, vridX = 0, vridY = 0;
    int           B = 0, H = 0;   // blocket, hela px
    float         svar  = -1.0f;   // drawTextTurned:s svar
    float         bredd = 0.0f;    // textens bredd (fysiska px)
};

class Yta : public glaze::Widget {
public:
    std::vector<Prov>* prov = nullptr;
    bool               tomtSvar = false;   // V3
    // D1/D2: Draw::textTurned i en ruta (logiska px i ytan).
    struct Ruta {
        gfx::Rectf    r;
        std::string   text;
        gfx::TextTurn turn;
        glaze::Align  align;
    };
    std::vector<Ruta> rutor;

protected:
    void draw(const glaze::Ctx& c) override
    {
        const gfx::Color fg = c.theme->colors.text;
        // Proven i fysiska px, i en kolumn per prov — det raka till vänster,
        // det vridna till höger om det.
        int x = static_cast<int>(std::ceil(c.box.x)) + 20;
        for (Prov& p : *prov) {
            const gfx::Sizef m = c.font->measure(p.text);
            p.bredd = m.w;
            p.B    = static_cast<int>(std::floor(m.w + 0.5f));
            p.H    = static_cast<int>(std::floor(c.font->height() + 0.5f));
            p.rakX = x;
            p.rakY = static_cast<int>(std::ceil(c.box.y)) + 20;
            c.r->drawText(*c.font, float(p.rakX), float(p.rakY), p.text, fg);
            p.vridX = x;
            p.vridY = p.rakY + p.H + 30;
            p.svar  = c.r->drawTextTurned(*c.font, float(p.vridX),
                                          float(p.vridY), p.text, fg, p.turn);
            x += std::max(p.B, p.H) + 40;
        }
        tomtSvar = c.r->drawTextTurned(*c.font, float(x), 30.0f, "", fg,
                                       gfx::TextTurn::Up) == 0.0f;
        for (const Ruta& r : rutor)
            glaze::Draw::textTurned(c, r.r, r.text, fg, r.turn, r.align);
    }
};

class Fönster : public glaze::AppWindow {
public:
    Fönster() : glaze::AppWindow("turn_gate", 900, 700, gfx::Chrome::None)
    {
        yta.name = "yta";
        yta.dock = glaze::Dock::Fill;
        root().adopt(yta);
    }
    Yta yta;
};

struct Bild {
    std::vector<std::uint8_t> px;
    int                       w = 0, h = 0;

    bool inne(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    const std::uint8_t* at(int x, int y) const
    {
        return &px[(static_cast<std::size_t>(y) * w + x) * 4];
    }
};

// Pixlarna som skiljer sig från bakgrunden (övre vänstra hörnet).
bool bläck(const Bild& b, int x, int y)
{
    const std::uint8_t* bg = b.at(0, 0);
    const std::uint8_t* p  = b.at(x, y);
    return std::memcmp(bg, p, 4) != 0;
}

bool rendera(glaze::UI ui, std::vector<Prov>& prov,
             std::vector<Yta::Ruta> rutor, Bild& ut, bool& tomt, float& skala,
             gfx::Rectf& box)
{
    Fönster win;
    win.setUI(ui);   // app-globalt: fonten följer ritningens stil
    win.yta.prov  = &prov;
    win.yta.rutor = std::move(rutor);
    win.setOffscreen(true);
    win.show();
    if (!win.isOpen())
        return false;
    win.window().renderFrame();
    tomt  = win.yta.tomtSvar;
    skala = win.window().uiScale();
    box   = win.yta.resolve(win.yta.behaviorCtx());
    return win.window().captureFrame(ut.px, ut.w, ut.h);
}

void fallVridet(glaze::UI ui, const char* namn)
{
    std::vector<Prov> prov = {
        {"Egenskaper", gfx::TextTurn::Up},
        {"Egenskaper", gfx::TextTurn::Down},
        {"Åäö Lager gjqpy 1203", gfx::TextTurn::Up},
        {"Åäö Lager gjqpy 1203", gfx::TextTurn::Down},
    };
    Bild       b;
    bool       tomt  = false;
    float      skala = 1.0f;
    gfx::Rectf box;
    if (!rendera(ui, prov, {}, b, tomt, skala, box)) {
        check(false, std::string(namn) + ": fönstret kunde inte ritas");
        return;
    }
    check(tomt, std::string(namn) + " V3: tom text ritar ingenting och svarar 0");

    for (const Prov& p : prov) {
        const bool        upp  = p.turn == gfx::TextTurn::Up;
        const std::string fall = std::string(namn) + (upp ? " V1 Up" : " V2 Down") +
                                 " \"" + p.text + "\"";
        int  olika = 0, bläckRakt = 0, förstaI = 0, förstaJ = 0;
        bool utanför = false;
        for (int j = -kMarginal; j < p.H + kMarginal; ++j)
            for (int i = -kMarginal; i < p.B + kMarginal; ++i) {
                const int rx = p.rakX + i, ry = p.rakY + j;
                const int vx = upp ? p.vridX + j : p.vridX + p.H - 1 - j;
                const int vy = upp ? p.vridY + p.B - 1 - i : p.vridY + i;
                if (!b.inne(rx, ry) || !b.inne(vx, vy)) {
                    utanför = true;
                    continue;
                }
                bläckRakt += bläck(b, rx, ry) ? 1 : 0;
                if (std::memcmp(b.at(rx, ry), b.at(vx, vy), 4) != 0) {
                    if (olika == 0) {
                        förstaI = i;
                        förstaJ = j;
                    }
                    ++olika;
                }
            }
        check(!utanför, fall + ": proven ryms i bilden");
        check(bläckRakt > 0, fall + ": den raka raden har bläck");
        check(olika == 0, fall + ": den vridna raden är den raka vriden, pixel för pixel",
              std::to_string(olika) + " olika pixlar, första i (" +
                  std::to_string(förstaI) + ", " + std::to_string(förstaJ) + ")");
        check(p.svar > 0.0f && std::fabs(p.svar - p.bredd) < 0.01f,
              fall + ": svaret är textens bredd",
              std::to_string(p.svar) + " mot " + std::to_string(p.bredd));
    }
}

// Bläckets låda i en logisk ruta, i fysiska px.
struct Låda {
    int  x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
    bool tom() const { return x1 < 0; }
};

Låda lådaI(const Bild& b, const gfx::Rectf& fys, int marginal)
{
    Låda l;
    for (int y = int(fys.y) - marginal; y < int(fys.y + fys.h) + marginal; ++y)
        for (int x = int(fys.x) - marginal; x < int(fys.x + fys.w) + marginal; ++x)
            if (b.inne(x, y) && bläck(b, x, y)) {
                l.x0 = std::min(l.x0, x);
                l.y0 = std::min(l.y0, y);
                l.x1 = std::max(l.x1, x);
                l.y1 = std::max(l.y1, y);
            }
    return l;
}

void fallDraw()
{
    using glaze::Align;
    const gfx::TextTurn U = gfx::TextTurn::Up, D = gfx::TextTurn::Down;
    // Rutorna i ytans logiska px: smala och höga, isär.
    std::vector<Yta::Ruta> rutor = {
        {{20, 40, 30, 300}, "Verktygspaletter", U, Align::Center},
        {{80, 40, 30, 300}, "Verktygspaletter", U, Align::Left},
        {{140, 40, 30, 300}, "Verktygspaletter", U, Align::Right},
        {{200, 40, 30, 300}, "Verktygspaletter", D, Align::Left},
        {{260, 40, 30, 300}, "Verktygspaletter", D, Align::Right},
        {{320, 40, 30, 60}, "Verktygspaletter och mer text", D, Align::Left},
    };
    std::vector<Prov> inga;
    Bild              b;
    bool              tomt  = false;
    float             skala = 1.0f;
    gfx::Rectf        box;
    if (!rendera(glaze::UI::Slate, inga, rutor, b, tomt, skala, box)) {
        check(false, "D: fönstret kunde inte ritas");
        return;
    }
    auto fys = [&](const gfx::Rectf& r) {
        return gfx::Rectf{box.x + r.x * skala, box.y + r.y * skala, r.w * skala,
                          r.h * skala};
    };
    std::vector<Låda> l;
    for (const Yta::Ruta& r : rutor)
        l.push_back(lådaI(b, fys(r.r), 0));
    // En glyf kan sticka ut en pixel ur blocket (avrundningen) — toleransen
    // är 2 fysiska px.
    const int tol = 2;
    for (std::size_t i = 0; i < rutor.size(); ++i) {
        const gfx::Rectf f = fys(rutor[i].r);
        const Låda       u = lådaI(b, f, int(10 * skala));
        check(!l[i].tom(), "D1 ruta " + std::to_string(i) + ": texten syns");
        check(u.x0 >= int(f.x) - tol && u.x1 < int(f.x + f.w) + 1 + tol &&
                  u.y0 >= int(f.y) - tol && u.y1 < int(f.y + f.h) + 1 + tol,
              "D1/D2 ruta " + std::to_string(i) + ": bläcket står inom rutan",
              std::to_string(u.x0) + ".." + std::to_string(u.x1) + " × " +
                  std::to_string(u.y0) + ".." + std::to_string(u.y1));
    }
    // Centrerad tvärs (alla) och längs (ruta 0).
    for (std::size_t i = 0; i < rutor.size(); ++i) {
        const gfx::Rectf f   = fys(rutor[i].r);
        const float      mid = f.x + f.w / 2.0f;
        const float      bm  = (l[i].x0 + l[i].x1 + 1) / 2.0f;
        check(std::fabs(bm - mid) <= 0.25f * f.w,
              "D1 ruta " + std::to_string(i) + ": raden står mitt i rutans bredd",
              std::to_string(bm) + " mot " + std::to_string(mid));
    }
    {
        const gfx::Rectf f  = fys(rutor[0].r);
        const float      bm = (l[0].y0 + l[0].y1 + 1) / 2.0f;
        check(std::fabs(bm - (f.y + f.h / 2.0f)) <= 4.0f * skala,
              "D1: Center står mitt längs rutan", std::to_string(bm));
    }
    // Läsriktningens början: Up börjar NEDTILL, Down UPPTILL.
    const gfx::Rectf f1 = fys(rutor[1].r), f2 = fys(rutor[2].r),
                     f3 = fys(rutor[3].r), f4 = fys(rutor[4].r);
    check(f1.y + f1.h - (l[1].y1 + 1) <= tol + 2 * skala &&
              l[1].y0 - f1.y > f1.h / 3.0f,
          "D1: Up + Left börjar nedtill", std::to_string(l[1].y0) + ".." +
                                              std::to_string(l[1].y1));
    check(l[2].y0 - f2.y <= tol + 2 * skala && f2.y + f2.h - l[2].y1 > f2.h / 3.0f,
          "D1: Up + Right slutar upptill", std::to_string(l[2].y0));
    check(l[3].y0 - f3.y <= tol + 2 * skala && f3.y + f3.h - l[3].y1 > f3.h / 3.0f,
          "D1: Down + Left börjar upptill", std::to_string(l[3].y0));
    check(f4.y + f4.h - (l[4].y1 + 1) <= tol + 2 * skala,
          "D1: Down + Right slutar nedtill", std::to_string(l[4].y1));
}

} // namespace

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "-v") == 0)
            g_verbose = true;

    std::printf("turn_gate\n");
    fallVridet(glaze::UI::Slate, "Slate");
    fallVridet(glaze::UI::Cad, "Cad");
    fallDraw();

    std::printf("%s  %d fall, %d fel\n", g_fails ? "FEL " : "OK  ", g_cases,
                g_fails);
    return g_fails ? 1 : 0;
}

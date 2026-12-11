#include "cad_window.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

namespace {

// EGENSKAPSPALETTENS BILDER — data och inte tema: en färgruta är färgen, ett
// linjeprov är linjen. Måtten i bildens px (en ruta kvadratisk, ett prov tre
// gånger så brett som högt — listan ritar det i sitt förhållande).
constexpr int kRuta        = 16;   // färgrutans sida
constexpr int kProvB       = 48;   // linjeprovets bredd
constexpr int kProvH       = 16;   // … och höjd; linjen i mitten
constexpr int kKantFärg    = 90;   // rutans kant: en mörk grå mot ljusa färger
// Linjen i provet: ljus mot palettens mörka yta (demoCad startar mörkt).
constexpr gfx::Color kLinje{218, 221, 226, 255};
// Linjetjockleken i bildens px: en px per påbörjad kvarts mm, minst en.
constexpr double kMmPerPx  = 0.25;
// Strecken i bildens px: streckad (streck, lucka) och mittlinje (långt, lucka,
// kort, lucka).
constexpr int kStreck      = 6;
constexpr int kLucka       = 3;
constexpr int kMittLångt   = 10;
constexpr int kMittKort    = 2;

struct Rgba {
    std::vector<std::uint8_t> px;
    int                       w, h;
    Rgba(int bredd, int höjd)
        : px(std::size_t(bredd) * std::size_t(höjd) * 4u, 0), w(bredd), h(höjd)
    {}
    void sätt(int x, int y, gfx::Color c)
    {
        if (x < 0 || y < 0 || x >= w || y >= h)
            return;
        std::uint8_t* p = px.data() + (std::size_t(y) * std::size_t(w) + std::size_t(x)) * 4u;
        p[0] = c.r;
        p[1] = c.g;
        p[2] = c.b;
        p[3] = c.a;
    }
    glaze::Bitmap bild() const { return glaze::Bitmap(w, h, px.data()); }
};

// En FÄRGRUTA med en mörk kant, som en ritnings färglista — i `b` från x0.
void ritaFärgRuta(Rgba& b, int x0, gfx::Color c)
{
    const gfx::Color kant{kKantFärg, kKantFärg, kKantFärg, 255};
    for (int y = 0; y < kRuta; ++y)
        for (int x = 0; x < kRuta; ++x) {
            const bool iKant = x == 0 || y == 0 || x == kRuta - 1 || y == kRuta - 1;
            b.sätt(x0 + x, y, iKant ? kant : c);
        }
}

glaze::Bitmap färgRuta(gfx::Color c)
{
    Rgba b(kRuta, kRuta);
    ritaFärgRuta(b, 0, c);
    return b.bild();
}

// Ett LINJEPROV: en vågrät linje mitt i provet, `tjock` px tjock, längs ett
// streckmönster (tomt = heldragen) som upprepas.
glaze::Bitmap linjeProv(int tjock, const std::vector<int>& mönster = {})
{
    Rgba      b(kProvB, kProvH);
    const int y0  = (kProvH - tjock) / 2;
    int       sum = 0;
    for (int d : mönster)
        sum += d;
    for (int x = 0; x < kProvB; ++x) {
        bool på = true;
        if (sum > 0) {
            int pos = x % sum;
            for (std::size_t i = 0; i < mönster.size(); ++i) {
                if (pos < mönster[i]) {
                    på = i % 2 == 0;   // jämna poster är streck, udda luckor
                    break;
                }
                pos -= mönster[i];
            }
        }
        if (på)
            for (int y = y0; y < y0 + tjock; ++y)
                b.sätt(x, y, kLinje);
    }
    return b.bild();
}

// Linjetjockleken ur valets text ("0,25 mm") i bildens px; 1 för det som
// inte är ett mått ("Efter lager", "Standard").
int tjocklekPx(const std::string& val)
{
    double mm = 0.0;
    std::string t = val;
    std::replace(t.begin(), t.end(), ',', '.');
    if (std::sscanf(t.c_str(), "%lf", &mm) != 1)
        return 1;
    return std::max(1, static_cast<int>(std::lround(mm / kMmPerPx)));
}

// Färgernas namn och värden i färglistan (de grundläggande ritfärgerna).
struct NamnadFärg {
    const char* namn;
    gfx::Color  färg;
};
constexpr NamnadFärg kFärger[] = {
    {"Röd", {255, 0, 0, 255}},     {"Gul", {255, 255, 0, 255}},
    {"Grön", {0, 255, 0, 255}},    {"Cyan", {0, 255, 255, 255}},
    {"Blå", {0, 0, 255, 255}},     {"Magenta", {255, 0, 255, 255}},
    {"Vit", {255, 255, 255, 255}},
};
constexpr gfx::Color kEfterLager{255, 255, 255, 255};   // vit ruta, som Vit
constexpr const char* kValjFarg = "Välj färg…";

// Färgen med namnet `namn` i färglistan; "Efter lager" och det okända är vita.
gfx::Color färgFör(const std::string& namn)
{
    for (const NamnadFärg& f : kFärger)
        if (namn == f.namn)
            return f.färg;
    return kEfterLager;
}

// Linjetypens prov: streckad och mittlinje i sina mönster, annars heldragen.
glaze::Bitmap linjetypProv(const std::string& namn)
{
    if (namn == "Streckad")
        return linjeProv(1, {kStreck, kLucka});
    if (namn == "Mittlinje")
        return linjeProv(1, {kMittLångt, kLucka, kMittKort, kLucka});
    return linjeProv(1);
}

// Lagren i ritningen, i lagerlistans ordning (fältets lagerval): färgen och om
// lagret är på och låst — Fönster är släckt och låst, som i lagerpanelen.
struct LagerData {
    const char* lager;
    const char* färg;
    bool        på;
    bool        låst;
};
constexpr LagerData kLager[] = {
    {"0", "Vit", true, false},       {"Väggar", "Vit", true, false},
    {"Dörrar", "Gul", true, false},  {"Fönster", "Blå", false, true},
    {"Möbler", "Cyan", true, false}, {"Mått", "Grön", true, false},
    {"Text", "Vit", true, false},
};

// LAGERVALETS BILD — lampan, solen, låset och färgrutan i rad, som ett
// ritprograms lagerlista: EN bild per rad. Varje ikon i en ruta på
// `kLagerIkon` px med `kLagerLucka` emellan, formerna i rutans px och
// kantutjämnade med `kProv` × `kProv` prov per px.
constexpr int   kLagerIkon   = 16;
constexpr int   kLagerLucka  = 2;
constexpr int   kLagerIkoner = 4;
constexpr int   kProv        = 4;
// Lampan: kupan och sockeln; tänd gul, släckt grå.
constexpr float kKupaX = 8.0f, kKupaY = 6.5f, kKupaR = 4.5f;
constexpr float kSockelX0 = 6.0f, kSockelY0 = 10.5f, kSockelX1 = 10.0f, kSockelY1 = 14.0f;
constexpr gfx::Color kLampaPå{242, 201, 76, 255};
constexpr gfx::Color kLampaAv{110, 114, 120, 255};
constexpr gfx::Color kSockel{170, 172, 175, 255};
// Solen (lagret är inte fruset): skivan och åtta strålar.
constexpr float kSolX = 8.0f, kSolY = 8.0f, kSolR = 3.0f;
constexpr float kStråleIn = 4.5f, kStråleUt = 6.8f, kStråleBredd = 0.6f;
constexpr int   kStrålar = 8;
constexpr gfx::Color kSol{245, 166, 35, 255};
// Låset: kroppen och bygeln, öppen bygel lyft så det syns en lucka.
constexpr float kKroppX0 = 4.0f, kKroppY0 = 8.0f, kKroppX1 = 12.0f, kKroppY1 = 14.0f;
constexpr float kBygelX = 8.0f, kBygelY = 6.0f, kBygelIn = 2.0f, kBygelUt = 3.2f;
constexpr float kBygelLyft = 2.0f;
constexpr gfx::Color kLås{214, 160, 60, 255};

// Färgen `c` över pixeln med täckningen `t` (rak alfa, "över").
void blanda(Rgba& b, int x, int y, gfx::Color c, float t)
{
    if (t <= 0.0f || x < 0 || y < 0 || x >= b.w || y >= b.h)
        return;
    std::uint8_t* p  = b.px.data() + (std::size_t(y) * std::size_t(b.w) + std::size_t(x)) * 4u;
    const float   sa = t * float(c.a) / 255.0f;
    const float   da = float(p[3]) / 255.0f;
    const float   oa = sa + da * (1.0f - sa);
    const auto    kanal = [&](std::uint8_t s, std::uint8_t d) {
        return std::uint8_t(std::lround((float(s) * sa + float(d) * da * (1.0f - sa)) / oa));
    };
    p[0] = kanal(c.r, p[0]);
    p[1] = kanal(c.g, p[1]);
    p[2] = kanal(c.b, p[2]);
    p[3] = std::uint8_t(std::lround(oa * 255.0f));
}

// Formen `inne(x, y)` (rutans px) i ruta nummer `ruta`, i färgen `c`.
template <class F>
void fyllForm(Rgba& b, int ruta, gfx::Color c, F&& inne)
{
    const int x0 = ruta * (kLagerIkon + kLagerLucka);
    for (int y = 0; y < kLagerIkon; ++y)
        for (int x = 0; x < kLagerIkon; ++x) {
            int träff = 0;
            for (int sy = 0; sy < kProv; ++sy)
                for (int sx = 0; sx < kProv; ++sx)
                    träff += inne(float(x) + (float(sx) + 0.5f) / kProv,
                                  float(y) + (float(sy) + 0.5f) / kProv);
            blanda(b, x0 + x, y, c, float(träff) / float(kProv * kProv));
        }
}

bool iCirkel(float x, float y, float cx, float cy, float r)
{
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

bool iRuta(float x, float y, float x0, float y0, float x1, float y1)
{
    return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

glaze::Bitmap lagerBild(const LagerData& l)
{
    constexpr double kVarv = 2.0 * std::numbers::pi;
    Rgba b(kLagerIkoner * kLagerIkon + (kLagerIkoner - 1) * kLagerLucka, kLagerIkon);
    // Lampan.
    fyllForm(b, 0, l.på ? kLampaPå : kLampaAv,
             [](float x, float y) { return iCirkel(x, y, kKupaX, kKupaY, kKupaR); });
    fyllForm(b, 0, kSockel, [](float x, float y) {
        return iRuta(x, y, kSockelX0, kSockelY0, kSockelX1, kSockelY1);
    });
    // Solen: skivan och strålarna (avståndet till strålens mittlinje).
    fyllForm(b, 1, kSol, [](float x, float y) {
        if (iCirkel(x, y, kSolX, kSolY, kSolR))
            return true;
        const float dx = x - kSolX, dy = y - kSolY;
        const float r  = std::sqrt(dx * dx + dy * dy);
        if (r < kStråleIn || r > kStråleUt)
            return false;
        for (int i = 0; i < kStrålar; ++i) {
            const double v = kVarv * i / kStrålar;
            if (std::fabs(dx * std::sin(v) - dy * std::cos(v)) <= kStråleBredd)
                if (dx * std::cos(v) + dy * std::sin(v) > 0.0)
                    return true;
        }
        return false;
    });
    // Låset: bygeln (lyft när det är öppet) och kroppen.
    const float lyft = l.låst ? 0.0f : kBygelLyft;
    fyllForm(b, 2, kLås, [lyft](float x, float y) {
        const float cy = kBygelY - lyft;
        const float dx = x - kBygelX, dy = y - cy;
        const float r  = std::sqrt(dx * dx + dy * dy);
        const bool  båge = r >= kBygelIn && r <= kBygelUt && y <= cy;
        const bool  ben  = y >= cy && y <= kKroppY0 - lyft &&
                          std::fabs(std::fabs(dx) - (kBygelIn + kBygelUt) / 2.0f) <=
                              (kBygelUt - kBygelIn) / 2.0f;
        return båge || ben;
    });
    fyllForm(b, 2, kLås, [](float x, float y) {
        return iRuta(x, y, kKroppX0, kKroppY0, kKroppX1, kKroppY1);
    });
    // Färgrutan.
    ritaFärgRuta(b, (kLagerIkoner - 1) * (kLagerIkon + kLagerLucka), färgFör(l.färg));
    return b.bild();
}

// RITYTANS HUD i ritytans lokala logiska px (y nedåt). Färgerna är ritytans,
// som linjernas: HUD:en står på den mörka ytan också i ljust läge.
//
// Hårkorset: armarna från pekaren och väljarrutan i mitten.
constexpr double     kKorsArm    = 60.0;
constexpr double     kVäljarSida = 8.0;
constexpr gfx::Color kKorsFärg{230, 232, 235, 255};
// UCS-ikonen i nedre vänstra hörnet: origo, axlarnas längd, rutan i origo
// och axelbokstäverna bortom ändarna.
constexpr double     kUcsKant    = 20.0;
constexpr double     kUcsAxel    = 46.0;
constexpr double     kUcsRuta    = 7.0;
constexpr double     kUcsBokstav = 9.0;
constexpr float      kUcsText    = 13.0f;
constexpr gfx::Color kUcsFärg{228, 229, 230, 255};
// Vykuben uppe till höger: mitten mätt från ritytans högra och övre kant,
// kompassens ring (mittlinjens radie och bredd), bokstäverna utanpå ringen och
// översidan med sin inre ruta. WCS-knappen under den är en widget
// (`wcsKnapp`), placerad i `.glazeui` under kubens mitt.
constexpr double     kKubHöger      = 66.0;
constexpr double     kKubTopp       = 90.0;
constexpr double     kRingRadie     = 40.0;
constexpr float      kRingBredd     = 10.0f;
constexpr double     kBokstavRadie  = 46.0;
constexpr float      kBokstavText   = 16.0f;
constexpr double     kSida          = 46.0;
constexpr double     kSidaInre      = 34.0;
constexpr float      kSidaText      = 12.0f;
constexpr gfx::Color kRingFärg{78, 83, 88, 255};
constexpr gfx::Color kBokstavFärg{174, 176, 178, 255};
constexpr gfx::Color kSidaFärg{170, 172, 175, 255};
constexpr gfx::Color kSidaInreFärg{150, 154, 160, 255};
constexpr gfx::Color kSidaTextFärg{95, 100, 108, 255};
constexpr gfx::Color kGenomskinlig{0, 0, 0, 0};
// Koordinaterna i statusraden: ritningens enhet är meter, och de visas i mm
// som måtten.
constexpr double kMmPerEnhet = 1000.0;

// En HUD-text: fet eller inte, i sin storlek och färg, alltid synlig.
glaze::TextStyle hudText(float storlek, gfx::Color färg, bool fet)
{
    return glaze::TextStyle{.size = glaze::px(storlek), .bold = fet, .color = färg,
                            .collide = false};
}

// Vyetikettens menyer: riktningarna och de visuella stilarna.
constexpr const char* kRiktningar[] = {"Ovan", "Under", "Vänster", "Höger", "Framifrån",
                                       "Bakifrån", "SV-isometrisk", "SO-isometrisk",
                                       "NO-isometrisk", "NV-isometrisk"};
constexpr const char* kStilar[] = {"2D-trådram", "Konceptuell", "Dold", "Realistisk", "Skuggad",
                                   "Skuggad med kanter", "Gråskala", "Skiss", "Trådram"};

// En rullgardins poster får var sin bild ur `bild` (postens text → bilden).
template <class F>
void sättBilder(glaze::Dropdown& d, F&& bild)
{
    const std::vector<std::string> poster = d.items();
    for (std::size_t i = 0; i < poster.size(); ++i)
        d.setItem(int(i), poster[i], glaze::ImageSource(bild(poster[i])));
}

// Raden med namnet `namn` i griddens rader, −1 utan.
int radMed(const glaze::PropertyGrid& g, const std::string& namn)
{
    const auto& rader = g.rows();
    for (std::size_t i = 0; i < rader.size(); ++i)
        if (rader[i].name == namn && rader[i].kind != glaze::PropertyGrid::Kind::Category)
            return int(i);
    return -1;
}

// "RGB r, g, b" — en egen färgs post i listan.
std::string egenFärgText(gfx::Color c)
{
    char buf[48];
    std::snprintf(buf, sizeof buf, "RGB %d, %d, %d", c.r, c.g, c.b);
    return buf;
}

} // namespace

// STARTLOGIKEN — ritningen och läget är APPENS val i drift (designraden i
// `.glazeui` beskriver bara ritbordet). Ett ritprogram startar mörkt: ritytan
// är det som ska synas, och gränssnittet runt den ska inte lysa.
void CadWindow::onLoad(glaze::Widget*, glaze::EventArgs&)
{
    setUI(glaze::UI::Cad);
    setThemeMode(glaze::ThemeMode::Dark);
    fyllEgenskapsbilder();
    fyllBandbilder();
    egenskapsGrid.onChange = [this] { egenskapAndrad(); };

    byggVymenyer();
    rityta.onPaintOverlay = [this](glaze::Widget*, glaze::PaintArgs& e) { ritaHud(e.painter); };
    rityta.onMouseMove = [this](glaze::Widget*, glaze::CanvasMouseArgs& e) { pekareFlyttad(e); };
    rityta.onHover = [this](glaze::Widget*, glaze::HoverArgs& e) {
        if (!e.entered) {
            pekare_.reset();
            invalidateOverlay();
        }
    };
}

// HUD:EN — hårkorset vid pekaren, UCS-ikonen i nedre vänstra hörnet och
// vykuben med kompassen uppe till höger. Bara bilden: vykuben vrider inget.
void CadWindow::ritaHud(glaze::Painter& p)
{
    const gfx::Sizef yta = p.size();

    // UCS-IKONEN: Y uppåt och X åt höger ur en liten ruta i origo.
    const glaze::Point o{kUcsKant, yta.h - kUcsKant};
    const glaze::Stroke ucs{.paint = kUcsFärg};
    p.drawLine(o, {o.x, o.y - kUcsAxel}, ucs);
    p.drawLine(o, {o.x + kUcsAxel, o.y}, ucs);
    p.drawRect({o.x - kUcsRuta / 2, o.y - kUcsRuta / 2, kUcsRuta, kUcsRuta}, ucs);
    p.drawText({o.x, o.y - kUcsAxel - kUcsBokstav}, "Y", hudText(kUcsText, kUcsFärg, false));
    p.drawText({o.x + kUcsAxel + kUcsBokstav, o.y}, "X", hudText(kUcsText, kUcsFärg, false));

    // VYKUBEN: kompassens ring med väderstrecken, översidan i mitten och
    // koordinatsystemets platta under.
    const glaze::Point k{yta.w - kKubHöger, kKubTopp};
    p.draw(glaze::Shape::circle(k, kRingRadie, kGenomskinlig,
                                glaze::Stroke{.paint = kRingFärg, .width = glaze::px(kRingBredd)}));
    const auto bokstav = hudText(kBokstavText, kBokstavFärg, true);
    p.drawText({k.x, k.y - kBokstavRadie}, "N", bokstav);
    p.drawText({k.x + kBokstavRadie, k.y}, "Ö", bokstav);
    p.drawText({k.x, k.y + kBokstavRadie}, "S", bokstav);
    p.drawText({k.x - kBokstavRadie, k.y}, "V", bokstav);
    p.fillRect({k.x - kSida / 2, k.y - kSida / 2, kSida, kSida}, kSidaFärg);
    p.fillRect({k.x - kSidaInre / 2, k.y - kSidaInre / 2, kSidaInre, kSidaInre}, kSidaInreFärg);
    p.drawText(k, "OVAN", hudText(kSidaText, kSidaTextFärg, true));

    // HÅRKORSET: armarna och väljarrutan, bara när pekaren är över ytan —
    // och KLIPPT kring kommandoraden, som ligger över ritytan (ett hål i
    // ytan, raden mätt där den står).
    if (!pekare_)
        return;
    glaze::Polygon klipp{{{0, 0}, {yta.w, 0}, {yta.w, yta.h}, {0, yta.h}}, {}};
    if (kommandoPanel.isVisible())
        if (const auto f = kommandoPanel.toWindow({0.0, 0.0}))
            if (const auto r = rityta.fromWindow(*f)) {
                const gfx::Sizef s = kommandoPanel.actualSize();
                klipp.holes.push_back(
                    {{r->x, r->y}, {r->x + s.w, r->y}, {r->x + s.w, r->y + s.h}, {r->x, r->y + s.h}});
            }
    const auto          klippt = p.save(klipp);
    const glaze::Point  m      = *pekare_;
    const glaze::Stroke kors{.paint = kKorsFärg};
    p.drawLine({m.x - kKorsArm, m.y}, {m.x - kVäljarSida / 2, m.y}, kors);
    p.drawLine({m.x + kVäljarSida / 2, m.y}, {m.x + kKorsArm, m.y}, kors);
    p.drawLine({m.x, m.y - kKorsArm}, {m.x, m.y - kVäljarSida / 2}, kors);
    p.drawLine({m.x, m.y + kVäljarSida / 2}, {m.x, m.y + kKorsArm}, kors);
    p.drawRect({m.x - kVäljarSida / 2, m.y - kVäljarSida / 2, kVäljarSida, kVäljarSida}, kors);
}

// PEKAREN över ritytan: hårkorset följer den (bara overlayn ritas om), och
// statusradens koordinater visar världspunkten under den i mm.
void CadWindow::pekareFlyttad(const glaze::CanvasMouseArgs& e)
{
    pekare_ = e.local;
    invalidateOverlay();
    if (e.world) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%.4f, %.4f, 0.0000", e.world->x * kMmPerEnhet,
                      e.world->y * kMmPerEnhet);
        koordinater.setText(buf);
    }
}

// VYETIKETTENS MENYER: [-] visningsfönstrets kontroller, riktningen och den
// visuella stilen — de två sista radioval som skriver om sin del av etiketten.
void CadWindow::byggVymenyer()
{
    vyMinusMeny_.addItem("Maximera visningsfönster");
    vyMinusMeny_.addItem("Visningsfönsterkonfiguration");
    vyMinusMeny_.addSeparator();
    vyMinusMeny_.addCheck("Vykub", true);
    vyMinusMeny_.addCheck("Navigeringsfält");

    for (const char* r : kRiktningar)
        vyRiktningMeny_.addRadio(r, std::string(r) == "Ovan").onClick = [this, r] {
            vyRiktning.setText("[" + std::string(r) + "]");
        };
    for (const char* s : kStilar)
        vyStilMeny_.addRadio(s, std::string(s) == "2D-trådram").onClick = [this, s] {
            vyStil.setText("[" + std::string(s) + "]");
        };

    vyMinus.onMouseDown = [this] { visaVymeny(vyMinusMeny_, vyMinus); };
    vyRiktning.onMouseDown = [this] { visaVymeny(vyRiktningMeny_, vyRiktning); };
    vyStil.onMouseDown = [this] { visaVymeny(vyStilMeny_, vyStil); };
}

// Menyn under sin del av etiketten — ankaret är delens yta i fönstret.
void CadWindow::visaVymeny(glaze::Menu& meny, glaze::Label& etikett)
{
    const gfx::Sizef s = etikett.actualSize();
    const auto       a = etikett.toWindow({0.0, 0.0});
    const auto       b = etikett.toWindow({s.w, s.h});
    if (a && b)
        meny.popupAtRect(etikett, {a->x, a->y, b->x - a->x, b->y - a->y});
}

// MENYFLIKSFÄLTETS rullgardiner får samma bilder som paletten: lagret och
// färgen en färgruta, linjetjockleken och linjetypen ett linjeprov.
void CadWindow::fyllBandbilder()
{
    sättBilder(lagerVal, [](const std::string& lager) {
        LagerData d{lager.c_str(), "", true, false};
        for (const LagerData& l : kLager)
            if (lager == l.lager)
                d = l;
        return lagerBild(d);
    });
    sättBilder(fargVal, [](const std::string& val) { return färgRuta(färgFör(val)); });
    sättBilder(tjocklekVal, [](const std::string& val) { return linjeProv(tjocklekPx(val)); });
    sättBilder(linjetypVal, [](const std::string& val) { return linjetypProv(val); });
}

// Valens BILDER — färgrutorna, färghjulet och linjeproven — som `.glazeui`
// inte kan bära (de är pixlar ur koden).
void CadWindow::fyllEgenskapsbilder()
{
    if (const int i = radMed(egenskapsGrid, "Färg"); i >= 0) {
        glaze::PropertyGrid::Row r = egenskapsGrid.rows()[std::size_t(i)];
        r.choiceIcons.clear();
        for (const std::string& val : r.choices)
            r.choiceIcons.push_back(
                val == kValjFarg
                    ? glaze::drawnIcon("Färghjul", kRuta, glaze::IconStyle::Color)
                    : glaze::ImageSource(färgRuta(färgFör(val))));
        egenskapsGrid.setRow(i, r);
    }
    if (const int i = radMed(egenskapsGrid, "Linjetyp"); i >= 0) {
        glaze::PropertyGrid::Row r = egenskapsGrid.rows()[std::size_t(i)];
        r.choiceIcons.clear();
        for (const std::string& val : r.choices)
            r.choiceIcons.push_back(linjetypProv(val));
        egenskapsGrid.setRow(i, r);
    }
    if (const int i = radMed(egenskapsGrid, "Linjetjocklek"); i >= 0) {
        glaze::PropertyGrid::Row r = egenskapsGrid.rows()[std::size_t(i)];
        r.choiceIcons.clear();
        for (const std::string& val : r.choices)
            r.choiceIcons.push_back(linjeProv(tjocklekPx(val)));
        egenskapsGrid.setRow(i, r);
    }
}

// En ändrad rad: färgradens "Välj färg…" öppnar dialogen — POSTAD, för
// händelsen kommer ur vallistans popup, och en modal dialog öppnas inte mitt i
// den. Annars är värdet färgradens senaste riktiga.
void CadWindow::egenskapAndrad()
{
    const int i = egenskapsGrid.changedRow();
    if (i < 0 || i != radMed(egenskapsGrid, "Färg"))
        return;
    const std::string& v = egenskapsGrid.rows()[std::size_t(i)].value;
    if (v == kValjFarg)
        glaze::app().post([this] { valjFarg(); });
    else
        farg_ = v;
}

// FÄRGDIALOGEN: OK lägger färgen i listan före "Välj färg…" (en gång) och
// väljer den; Avbryt går tillbaka till det som stod.
void CadWindow::valjFarg()
{
    const int i = radMed(egenskapsGrid, "Färg");
    if (i < 0)
        return;
    glaze::PropertyGrid::Row r = egenskapsGrid.rows()[std::size_t(i)];
    glaze::ColorDialog dlg;
    dlg.setColor(kEfterLager);
    if (dlg.run(*this) == glaze::DialogResult::OK) {
        const gfx::Color  c    = dlg.color();
        const std::string namn = egenFärgText(c);
        const auto        pos  = std::find(r.choices.begin(), r.choices.end(), kValjFarg);
        if (std::find(r.choices.begin(), r.choices.end(), namn) == r.choices.end() &&
            pos != r.choices.end()) {
            const auto k = std::size_t(pos - r.choices.begin());
            r.choices.insert(pos, namn);
            r.choiceIcons.insert(r.choiceIcons.begin() + std::ptrdiff_t(k),
                                 glaze::ImageSource(färgRuta(c)));
        }
        farg_ = namn;
    }
    r.value = farg_;
    egenskapsGrid.setRow(i, r);
}

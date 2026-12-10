#include "cad_window.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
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

// En FÄRGRUTA med en mörk kant, som en ritnings färglista.
glaze::Bitmap färgRuta(gfx::Color c)
{
    Rgba b(kRuta, kRuta);
    const gfx::Color kant{kKantFärg, kKantFärg, kKantFärg, 255};
    for (int y = 0; y < kRuta; ++y)
        for (int x = 0; x < kRuta; ++x) {
            const bool iKant = x == 0 || y == 0 || x == kRuta - 1 || y == kRuta - 1;
            b.sätt(x, y, iKant ? kant : c);
        }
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

// Lagrens färger i ritningen, i lagerlistans ordning (fältets lagerval).
struct LagerFärg {
    const char* lager;
    const char* färg;
};
constexpr LagerFärg kLagerFärger[] = {
    {"0", "Vit"},      {"Väggar", "Vit"}, {"Dörrar", "Gul"}, {"Fönster", "Blå"},
    {"Möbler", "Cyan"}, {"Mått", "Grön"},  {"Text", "Vit"},
};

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
}

// MENYFLIKSFÄLTETS rullgardiner får samma bilder som paletten: lagret och
// färgen en färgruta, linjetjockleken och linjetypen ett linjeprov.
void CadWindow::fyllBandbilder()
{
    sättBilder(lagerVal, [](const std::string& lager) {
        std::string färg;
        for (const LagerFärg& l : kLagerFärger)
            if (lager == l.lager)
                färg = l.färg;
        return färgRuta(färgFör(färg));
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

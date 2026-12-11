#pragma once
#include <functional>
#include <string>
#include <vector>

#include "glaze/draw.h"
#include "glaze/menu.h"

// FLIKRADEN (INTERN) — delad av `TabControl` och `TabStrip`, `sash.h`s
// prejudikat: geometrin och ritningen av en rad flikar EN gång, så att
// flikkontrollens rad och flikremsan aldrig kan se olika ut eller räkna olika.
// Ingenting här är ett tal eller en färg: måtten är stilens `tab*`, färgerna
// temats. Allt är widget-lokala LOGISKA px — ritningen skickar `c.bounds()`,
// beteendet `Draw::bounds(c, resolve(c))`.
//
// Det som INTE står här är respektive widgets: flikkontrollens ram och sidor,
// remsans baslinje och `+`-knapp, och tillståndet (valet, hovern, trycken).

namespace glaze::tabrow {

// VAR INNEHÅLLET STÅR i förhållande till raden. `Below`: raden står ovanför
// sitt innehåll och den valda fliken öppnar sig NEDÅT i det (flikkontrollen,
// filflikar). `Above`: raden står under innehållet och fliken öppnar sig UPPÅT
// (Modell/Layout under en ritning). `Right` och `Left` (CAD_UI steg 8) är
// STÅENDE flikar: raden står till vänster respektive höger om sitt innehåll,
// flikarna staplas uppifrån och den valda öppnar sig åt innehållet. En stående
// flik är `layout`s rekt TRANSPONERAD — samma bredder blir längder — och
// rubriken läses uppifrån och ned (`gfx::TextTurn::Down`) på båda sidorna.
enum class Side { Below, Above, Right, Left };

inline bool isVertical(Side s) { return s == Side::Right || s == Side::Left; }

// En fliks innehåll: rubriken och en valfri bild före den. `accent` ritar
// rubriken i `accent` (menyfliksfältets KONTEXTUELLA flikar).
struct Tab {
    const std::string* text = nullptr;
    ImageSource        img{};
    bool               accent = false;
};

// Den minsta bredden en flik krymper till, och den bredd den vill ha — luften
// (`tabPadX`) på båda sidor, bilden och rubriken, och stängknappens kvadrat i
// stället för högerluften. `rowH` är radens höjd (kvadratens sida).
// `document`: en LIGGANDE rad dokumentflikar (TabControl, TabStrip Top/Bottom —
// inte menyfliksfältets flikar och inte stående): med stilens `tabSlant` > 0
// får varje flik lutningen till sin bredd, och med `tabSelectedBold` mäts
// rubriken fet (den valda ritas fet, och bredden hoppar inte när den väljs).
float minWidth(const Ctx& c, float rowH, bool closable, bool document = false);
float naturalWidth(const Ctx& c, float rowH, const Tab& tab, bool closable,
                   bool document = false);

// Står raden i den SNEDA formen (Cad: `tabSlant` > 0, en rad dokumentflikar)?
// Då fyller widgeten sin rad med `drawRowSurface` och ritar ingen baslinje.
bool slantedRow(const Ctx& c, bool document);
// Radens yta i den sneda formen — `titlebar`, som filflikraden i ett ritprogram;
// ingenting annars.
void drawRowSurface(const Ctx& c, const gfx::Rectf& b, bool document);

// FLIKARNAS REKTANGLAR i raden `s`: naturalbredderna, och ryms de inte krymper
// de LIKA LÅNGT (de längsta först, vattenfyllning) ned mot `minW` — räcker inte
// ens det förskjuts raden så att den VALDA fliken slutar vid radens högerkant.
// Tillståndslöst: allt räknas ur bredderna, valet och raden vid varje fråga.
// `vertical`: raden är en kolumn — samma räkning längs höjden, flikarna
// uppifrån och den valda vid kolumnens nederkant när den förskjuts.
std::vector<gfx::Rectf> layout(const Ctx& c, const gfx::Rectf& s,
                               const std::vector<float>& natural, float minW,
                               int selected, bool vertical = false);

// Stängknappen: en kvadrat lika hög som fliken längst till höger (stående:
// lika bred som fliken längst ned), minus `tabCloseInset`. Rubrikens yta:
// fliken minus luften (och kvadraten) längs raden.
gfx::Rectf closeRect(const Ctx& c, const gfx::Rectf& t, bool vertical = false);
gfx::Rectf titleRect(const Ctx& c, const gfx::Rectf& t, bool closable,
                     bool vertical = false);

// Det ritningen läser ur widgetens tillstånd.
struct State {
    int  selected   = -1;
    int  hover      = -1;   // fliken pekaren står över
    int  hoverClose = -1;   // fliken vars stängknapp pekaren står över
    int  pressClose = -1;   // stängknappen trycket började på
    bool pressStill = false;   // pekaren står kvar över den
    bool enabled    = true;
    bool hovered    = false;
    bool pressed    = false;
    bool closable   = false;
    Side side       = Side::Below;
    bool document   = false;   // en rad dokumentflikar (se `naturalWidth`)
    // Cad: den valda fliken är en PLATTA i `windowBg` på raden — innehållets
    // yta som sticker upp, utan accentstreck och med texten i `text`
    // (menyfliksfältets flikrad på `titlebar`). Slate och Glaze rör den inte.
    bool raisedSelected = false;
};

// FLIKARNA, klippta mot raden: formen per familj (Slate och Glaze en flik,
// Cad en rubrik med accentstreck), rubrikerna och stängknapparna. Tabellen
// över tillstånden står i tab_row.cpp.
void drawTabs(const Ctx& c, const gfx::Rectf& s,
              const std::vector<gfx::Rectf>& tabs, const std::vector<Tab>& innehåll,
              const State& st);

// EN KNAPP I RADEN (stäng, ny flik): plattan när den är tänd eller tryckt,
// verktygsknappens recept per familj. Tecknet ritar anroparen.
void drawButtonPlate(const Ctx& c, const gfx::Rectf& k, bool het, bool nere,
                     bool på);

// Tecknets färg på en knapp i raden: dämpat i vila, `text` tänd, `border`
// inaktiv.
gfx::Color glyphColor(const Ctx& c, bool het, bool på);

// ---- RADENS KNAPPAR: ☰ (alla flikar, en meny) FÖRST och `+` (ny flik) efter
// den sista fliken — kvadrater lika tjocka som raden. Ytan `b` är hela raden
// med knapparna; `vertical` är en stående rad (knapparna uppifrån och nedifrån).
// I en LIGGANDE rad är ☰ en lutning (`Style::tabSlant`, 0 utom i Cad) bredare:
// luft på sidorna om tecknet, och plats för det sneda strecket efter det.
//
// Flikarnas yta: `b` minus ☰-knappen först och `+`-kvadraten sist.
gfx::Rectf tabArea(const Ctx& c, const gfx::Rectf& b, bool list, bool add, bool vertical);
// ☰ först i raden — tom utan `list`.
gfx::Rectf listRect(const Ctx& c, const gfx::Rectf& b, bool list, bool vertical);
// ☰-MENYN, delad av TabControl och TabStrip: en radiopost per flik (den valda
// ikryssad, flikens bild som postens ikon), öppnad under ☰ (`ankare`, FYSISKA
// px i fönstret) i menyradens toggle-ordning. `öppen` är ägarens flagga — satt
// FÖRE öppningen, för en gammal kedja stängs synkront. `lever` är ägarens
// vakt (`HandlerGuard`), frågad efter öppningen, som kan ha stängt andra
// popuper och därmed kört en handler. `bevaka` kopplar kedjans stängning
// till flaggan (konstruktorn).
struct ListEntry {
    TrText      text;
    ImageSource img;
};
void openListMenu(Widget& ägare, Menu& meny, bool& öppen,
                  const std::vector<ListEntry>& flikar, int vald,
                  const std::function<void(int)>& välj, const gfx::Rectf& ankare,
                  const std::function<bool()>& lever);
void closeListMenu(Widget& ägare, Menu& meny, bool& öppen);
void bevakaListMenu(Widget& ägare, Menu& meny, bool& öppen);
// `+` direkt efter den sista fliken (efter flikluckan), aldrig utanför `b` —
// när flikarna fyller raden står den i radens slut, och utan flikar efter ☰
// (`list`). Tom utan `add`.
gfx::Rectf addRect(const Ctx& c, const gfx::Rectf& b,
                   const std::vector<gfx::Rectf>& tabs, bool list, bool add,
                   bool vertical);
// Knapparna: plattan (`drawButtonPlate`, i kvadraten minus `tabCloseInset`) och
// tecknet — `+` i stängknappens storlek, ☰ ramverkets menyikon.
void drawAddButton(const Ctx& c, const gfx::Rectf& k, bool het, bool nere,
                   bool på);
void drawListButton(const Ctx& c, const gfx::Rectf& k, bool het, bool nere,
                    bool på);

} // namespace glaze::tabrow

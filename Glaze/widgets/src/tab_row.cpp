// Flikraden — geometrin och ritningen som TabControl och TabStrip delar.
// Kontraktet står i tab_row.h. Inga tal och inga färger: måtten är stilens
// `tab*`, färgerna temats.

#include "tab_row.h"

#include "glaze/app_window.h"
#include "glaze/stock_icon.h"

#include "row_icon.h"

#include <algorithm>

namespace glaze::tabrow {

namespace {

// Bildens sida i en flik (rowicon) — 0 utan. En flik visar en ikon, och den är
// kvadratisk: rubriken står också STÅENDE, där ett brett prov hade vänts fel.
float bildSida(const Ctx& c, const ImageSource& img)
{
    return img.valid() ? rowicon::side(c, img) : 0.0f;
}

float innehållsBredd(const Ctx& c, const Tab& tab)
{
    const float sida = bildSida(c, tab.img);
    const float text = tab.text ? Draw::measure(c, *tab.text).w : 0.0f;
    return (sida > 0.0f ? sida + c.style->iconGap : 0.0f) + text;
}

// Rubrikens Ctx: fet när den ska vara det (den valda dokumentfliken), annars
// radens egen.
Ctx rubrikCtx(const Ctx& c, bool fet)
{
    return fet ? Draw::withFont(c, gfx::FontFamily::UI, gfx::FontStyle::Bold) : c;
}

// En dokumentflik i den sneda formen (Cads ritgren): lutningen, annars 0.
float lutning(const Ctx& c, bool document)
{
    return document && c.ui == UI::Cad ? c.style->tabSlant : 0.0f;
}

} // namespace

// ---------------------------------------------------------------- geometrin

// Stängknappens kvadrat ERSÄTTER högerluften, och minsta bredden växer lika
// mycket — `tabMinW` är rubrikens flik, så en stängbar flik som krympt till
// botten har lika mycket rum för text som en vanlig.
float minWidth(const Ctx& c, float rowH, bool closable, bool document)
{
    return c.style->tabMinW + (closable ? rowH - c.style->tabPadX : 0.0f) +
           lutning(c, document);
}

float naturalWidth(const Ctx& c, float rowH, const Tab& tab, bool closable,
                   bool document)
{
    const float knapp = closable ? rowH - c.style->tabPadX : 0.0f;
    const Ctx   mät   = rubrikCtx(c, lutning(c, document) > 0.0f &&
                                         c.style->tabSelectedBold);
    return std::max(minWidth(c, rowH, closable, document),
                    2.0f * c.style->tabPadX + innehållsBredd(mät, tab) + knapp +
                        lutning(c, document));
}

bool slantedRow(const Ctx& c, bool document)
{
    return lutning(c, document) > 0.0f;
}

void drawRowSurface(const Ctx& c, const gfx::Rectf& b, bool document)
{
    if (slantedRow(c, document))
        Draw::rect(c, b, 0.0f, c.theme->colors.titlebar);
}

namespace {

gfx::Rectf transponerad(const gfx::Rectf& r) { return {r.y, r.x, r.h, r.w}; }

} // namespace

std::vector<gfx::Rectf> layout(const Ctx& c, const gfx::Rectf& s0,
                               const std::vector<float>& natural, float minW,
                               int selected, bool vertical)
{
    // En kolumn räknas som en rad med axlarna bytta — en sanning för båda.
    if (vertical) {
        std::vector<gfx::Rectf> ut =
            layout(c, transponerad(s0), natural, minW, selected, false);
        for (gfx::Rectf& r : ut)
            r = transponerad(r);
        return ut;
    }
    const gfx::Rectf& s = s0;
    const auto&       m = *c.style;
    const int   n = int(natural.size());
    std::vector<gfx::Rectf> ut;
    if (n == 0)
        return ut;

    // TAKET — vattenfyllning över de sorterade bredderna: den minsta bredd
    // `tak` där summan av min(bredd, tak) ryms.
    std::vector<float> bredd = natural;
    const float rum   = s.w - float(n) * m.tabGap;
    float       summa = 0.0f;
    for (float w : bredd)
        summa += w;
    if (summa > rum) {
        std::vector<float> sorterad = bredd;
        std::sort(sorterad.begin(), sorterad.end());
        float tak   = minW;
        float under = 0.0f;   // summan av de bredder som redan ryms
        for (std::size_t k = 0; k < sorterad.size(); ++k) {
            const float kvar = float(sorterad.size() - k);
            if (under + kvar * sorterad[k] >= rum) {
                tak = std::max(minW, (rum - under) / kvar);
                break;
            }
            under += sorterad[k];
        }
        for (float& w : bredd)
            w = std::min(w, tak);
    }

    float x = s.x + m.tabGap;
    for (int i = 0; i < n; ++i) {
        ut.push_back(gfx::Rectf{x, s.y, bredd[std::size_t(i)], s.h});
        x += bredd[std::size_t(i)] + m.tabGap;
    }

    // Den VALDA fliken syns alltid hel.
    if (selected >= 0 && selected < n) {
        const gfx::Rectf& v     = ut[std::size_t(selected)];
        const float       skjut = std::max(0.0f, v.x + v.w - (s.x + s.w));
        for (gfx::Rectf& r : ut)
            r.x -= skjut;
    }
    return ut;
}

gfx::Rectf closeRect(const Ctx& c, const gfx::Rectf& t, bool vertical)
{
    if (vertical)
        return Draw::inset(gfx::Rectf{t.x, t.y + t.h - t.w, t.w, t.w},
                           c.style->tabCloseInset);
    return Draw::inset(gfx::Rectf{t.x + t.w - t.h, t.y, t.h, t.h},
                       c.style->tabCloseInset);
}

gfx::Rectf titleRect(const Ctx& c, const gfx::Rectf& t, bool closable,
                     bool vertical)
{
    const float pad = c.style->tabPadX;
    if (vertical) {
        const float under = closable ? t.w : pad;
        return gfx::Rectf{t.x, t.y + pad, t.w, std::max(0.0f, t.h - pad - under)};
    }
    const float höger = closable ? t.h : pad;
    return gfx::Rectf{t.x + pad, t.y, std::max(0.0f, t.w - pad - höger), t.h};
}

// ---------------------------------------------------------------- knapparna

void drawButtonPlate(const Ctx& c, const gfx::Rectf& k, bool het, bool nere,
                     bool på)
{
    if (!på || (!het && !nere))
        return;
    const auto&      m      = *c.style;
    const auto&      col    = c.theme->colors;
    const gfx::Color platta = nere ? col.buttonPress : col.buttonHover;
    switch (c.ui) {
    case UI::Glaze:
        Draw::rect(c, k, m.cornerRadius, platta);
        if (het && !nere)
            Draw::laminate(c, k, m.cornerRadius, col.sheen, m.sheenLower,
                           col.sheenHigh, m.sheenUpper);
        Draw::frame(c, k, m.cornerRadius, Pen{col.buttonBorder, m.borderWidth});
        break;
    case UI::Cad:
        Draw::rect(c, k, m.cornerRadius, platta,
                   Pen{nere ? col.accent : col.buttonBorder, m.borderWidth});
        break;
    case UI::Slate:
    default:
        Draw::rect(c, k, m.cornerRadius, platta);
        break;
    }
}

gfx::Color glyphColor(const Ctx& c, bool het, bool på)
{
    const auto& col = c.theme->colors;
    return !på ? col.border : het ? col.text : col.textDim;
}

// ---------------------------------------------------------------- knapparna

namespace {

// ☰-knappens längd längs raden: en kvadrat, i en liggande rad en lutning till.
float listLängd(const Ctx& c, const gfx::Rectf& b, bool vertical)
{
    return vertical ? b.w : b.h + c.style->tabSlant;
}

} // namespace

gfx::Rectf tabArea(const Ctx& c, const gfx::Rectf& b, bool list, bool add, bool vertical)
{
    const float tjock = vertical ? b.w : b.h;
    const float före  = list ? listLängd(c, b, vertical) : 0.0f;
    const float efter = add ? tjock : 0.0f;
    if (vertical)
        return gfx::Rectf{b.x, b.y + före, b.w,
                          std::max(0.0f, b.h - före - efter)};
    return gfx::Rectf{b.x + före, b.y, std::max(0.0f, b.w - före - efter), b.h};
}

gfx::Rectf listRect(const Ctx& c, const gfx::Rectf& b, bool list, bool vertical)
{
    if (!list)
        return gfx::Rectf{};
    const float tjock = vertical ? b.w : b.h;
    return vertical ? gfx::Rectf{b.x, b.y, tjock, tjock}
                    : gfx::Rectf{b.x, b.y, listLängd(c, b, vertical), tjock};
}

gfx::Rectf addRect(const Ctx& c, const gfx::Rectf& b,
                   const std::vector<gfx::Rectf>& tabs, bool list, bool add,
                   bool vertical)
{
    if (!add)
        return gfx::Rectf{};
    // Utan flikar börjar `+` där flikarnas yta börjar — efter ☰.
    const gfx::Rectf yta = tabArea(c, b, list, add, vertical);
    if (vertical) {
        const float efter = tabs.empty() ? yta.y
                                         : tabs.back().y + tabs.back().h +
                                               c.style->tabGap;
        const float y     = std::min(efter, b.y + b.h - b.w);
        return gfx::Rectf{b.x, y, b.w, b.w};
    }
    const float efter = tabs.empty() ? yta.x
                                     : tabs.back().x + tabs.back().w +
                                           c.style->tabGap;
    const float x     = std::min(efter, b.x + b.w - b.h);
    return gfx::Rectf{x, b.y, b.h, b.h};
}

void drawAddButton(const Ctx& c, const gfx::Rectf& r, bool het, bool nere,
                   bool på)
{
    const auto&      m = *c.style;
    const gfx::Rectf k = Draw::inset(r, m.tabCloseInset);
    drawButtonPlate(c, k, het, nere, på);
    const float g = m.tabCloseGlyph;
    Draw::plus(c, {k.x + (k.w - g) / 2.0f, k.y + (k.h - g) / 2.0f, g, g},
               Pen{glyphColor(c, på && het, på), m.borderWidth});
}

// ☰ är ramverkets menyikon i Mono (textens färg, tonad inaktiv) i ikonernas
// reservsida — tre streck behöver en hel ikons rutnät för att stå skarpt.
void drawListButton(const Ctx& c, const gfx::Rectf& r, bool het, bool nere,
                    bool på)
{
    const auto&      m = *c.style;
    const gfx::Rectf k = Draw::inset(r, m.tabCloseInset);
    drawButtonPlate(c, k, het, nere, på);
    const float g = std::min(m.iconFallback, std::min(k.w, k.h));
    Draw::stateGlyph(c, {k.x + (k.w - g) / 2.0f, k.y + (k.h - g) / 2.0f, g, g},
                     stockIcon(StockIcon::Menu, int(m.iconFallback),
                               IconStyle::Mono),
                     på);
}

// ---------------------------------------------------------------- flikarna
//
//   SLATE   fliken är en FLIK: den valda är innehållets yta som sticker ut —
//           `panel` med hårlinjen `border` runt hörnen mot raden, öppen mot
//           innehållet. De andra är rubriker utan platta; hover `panelHeader`
//           (knappens hover syns inte mot fönstrets bakgrund i ljust läge).
//   GLAZE   samma form med familjens BESTÄMDA kant (`buttonBorder`), och den
//           tända fliken är en tänd Glaze-platta: `buttonHover`, laminerad,
//           med kontur.
//   CAD     ingen flikform — flikarna är rubriker i en rad, den valda bär
//           accentstrecket (`tabMarkerW`) mot innehållet och texten i
//           `accent`; hover `buttonHover`. Med `raisedSelected`
//           (menyfliksfältet) är den valda en platta i `windowBg` med texten
//           i `text`, utan streck.
//
//   inaktiv  all text `textDim`, ingen hover, kanterna i `border` och Cads
//            streck i `textDim`. Stängknappen syns på den valda fliken och den
//            pekaren står över.
void drawTabs(const Ctx& c, const gfx::Rectf& s,
              const std::vector<gfx::Rectf>& tabs, const std::vector<Tab>& innehåll,
              const State& st)
{
    const auto& m     = *c.style;
    const auto& col   = c.theme->colors;
    const bool  på    = st.enabled;
    const bool  stå   = isVertical(st.side);
    const int   n     = int(std::min(tabs.size(), innehåll.size()));
    const Ctx&  tabrowCtx = c;   // rubriken skuggar `c` med sin (feta) font

    auto tänd = [&](int i) {
        return på && st.hovered && i == st.hover && i != st.selected;
    };
    // FLIKFORMEN: rundade hörn mot raden och en ÖPPEN kant mot innehållet — en
    // rundad rekt som når en hel flikhöjd (stående: flikbredd) in i
    // innehållet, klippt vid flikens kant, så bågarna och den kanten hamnar
    // utanför klippet (kapselns teknik). Klippet sträcker sig en flik-storlek
    // åt sidorna och bort från innehållet: måttet är flikens eget, inget tal.
    auto flikKlipp = [&](const gfx::Rectf& t) {
        switch (st.side) {
        case Side::Below:
            Draw::clip(c, {t.x - t.w, t.y - t.h, 3.0f * t.w, 2.0f * t.h});
            break;
        case Side::Above:
            Draw::clip(c, {t.x - t.w, t.y, 3.0f * t.w, 2.0f * t.h});
            break;
        case Side::Right:
            Draw::clip(c, {t.x - t.w, t.y - t.h, 2.0f * t.w, 3.0f * t.h});
            break;
        case Side::Left:
            Draw::clip(c, {t.x, t.y - t.h, 2.0f * t.w, 3.0f * t.h});
            break;
        }
    };
    auto form = [&](const gfx::Rectf& t) {
        switch (st.side) {
        case Side::Above: return gfx::Rectf{t.x, t.y - t.h, t.w, 2.0f * t.h};
        case Side::Right: return gfx::Rectf{t.x, t.y, 2.0f * t.w, t.h};
        case Side::Left:  return gfx::Rectf{t.x - t.w, t.y, 2.0f * t.w, t.h};
        case Side::Below:
        default:          return gfx::Rectf{t.x, t.y, t.w, 2.0f * t.h};
        }
    };
    // Cads ACCENTSTRECK mot innehållet.
    auto streck = [&](const gfx::Rectf& t) {
        const float w = m.tabMarkerW;
        switch (st.side) {
        case Side::Above: return gfx::Rectf{t.x, t.y, t.w, w};
        case Side::Right: return gfx::Rectf{t.x + t.w - w, t.y, w, t.h};
        case Side::Left:  return gfx::Rectf{t.x, t.y, w, t.h};
        case Side::Below:
        default:          return gfx::Rectf{t.x, t.y + t.h - w, t.w, w};
        }
    };
    auto flik = [&](const gfx::Rectf& t, gfx::Color fyll) {
        flikKlipp(t);
        Draw::rect(c, form(t), m.tabRadius, fyll);
        Draw::endClip(c);
    };
    auto flikRam = [&](const gfx::Rectf& t, gfx::Color kant) {
        flikKlipp(t);
        Draw::frame(c, form(t), m.tabRadius, Pen{kant, m.borderWidth});
        Draw::endClip(c);
    };
    // Rubriken — bilden och texten som ett block i mitten när de ryms, annars
    // bilden först och texten kortad med ellips.
    // STÅENDE: bilden överst och texten vriden under den, uppifrån och ned.
    auto rubrik = [&](int i, gfx::Color fg, bool fet = false) {
        const Ctx        c    = rubrikCtx(tabrowCtx, fet);
        const Tab&       tab  = innehåll[std::size_t(i)];
        const gfx::Rectf r    = titleRect(c, tabs[std::size_t(i)], st.closable, stå);
        const std::string& text = tab.text ? *tab.text : std::string();
        const float      sida = bildSida(c, tab.img);
        if (stå) {
            constexpr gfx::TextTurn ned = gfx::TextTurn::Down;
            if (sida <= 0.0f) {
                Draw::textTurned(c, r, text, fg, ned, Align::Center);
                return;
            }
            const float block = innehållsBredd(c, tab);
            const float y     = block <= r.h ? r.y + (r.h - block) / 2.0f : r.y;
            Draw::stateGlyph(c, {r.x + (r.w - sida) / 2.0f, y, sida, sida}, tab.img,
                             på);
            const float ty = y + sida + m.iconGap;
            Draw::textTurned(c, {r.x, ty, r.w, std::max(0.0f, r.y + r.h - ty)},
                             text, fg, ned, Align::Left);
            return;
        }
        if (sida <= 0.0f) {
            Draw::textElided(c, r, text, fg, Align::Center);
            return;
        }
        const float block = innehållsBredd(c, tab);
        const float x     = block <= r.w ? r.x + (r.w - block) / 2.0f : r.x;
        Draw::stateGlyph(c, {x, r.y + (r.h - sida) / 2.0f, sida, sida}, tab.img,
                         på);
        const float tx = x + sida + m.iconGap;
        Draw::textElided(c, {tx, r.y, std::max(0.0f, r.x + r.w - tx), r.h}, text,
                         fg, Align::Left);
    };
    auto stäng = [&](int i) {
        if (!st.closable ||
            (i != st.selected && !(på && st.hovered && i == st.hover)))
            return;
        const gfx::Rectf k    = closeRect(c, tabs[std::size_t(i)], stå);
        const bool       nere = st.pressed && i == st.pressClose && st.pressStill;
        const bool       het  = st.hovered && i == st.hoverClose;
        drawButtonPlate(c, k, het, nere, på);
        const float g = m.tabCloseGlyph;
        Draw::cross(c, {k.x + (k.w - g) / 2.0f, k.y + (k.h - g) / 2.0f, g, g},
                    Pen{glyphColor(c, på && het, på), m.borderWidth});
    };

    // En sned flik och strecket före den första lutar en halv lutning UT ur
    // flikarnas yta — klippet tar med den, annars kapas strecket på mitten.
    // Aldrig utanför widgeten: där ligger grannarnas pixlar.
    const float      utanför = slantedRow(c, st.document) ? m.tabSlant / 2.0f : 0.0f;
    const gfx::Rectf hel     = c.bounds();
    const float      klippX0 = std::max(s.x - utanför, hel.x);
    const float      klippX1 = std::min(s.x + s.w + utanför, hel.x + hel.w);
    Draw::clip(c, {klippX0, s.y, std::max(0.0f, klippX1 - klippX0), s.h});
    // CADS DOKUMENTFLIKAR — parallellogram kant i kant på radens yta
    // (`drawRowSurface`, widgetens): den valda en sned yta i fönstrets färg med
    // fet rubrik i `text`, de andra rubriker i `textDim` skilda med ett snett
    // streck i `panel` (svagt mot raden — det delar, det drar inte blicken),
    // den tända en sned platta i `buttonHover`. En flik når en halv lutning in
    // i grannarna, så två ytor möts längs samma sneda linje.
    if (slantedRow(c, st.document)) {
        const float sl   = m.tabSlant;
        auto        sned = [&](const gfx::Rectf& t) {
            return gfx::Rectf{t.x - sl / 2.0f, t.y, t.w + sl, t.h};
        };
        auto streck = [&](float x, const gfx::Rectf& t) {
            Draw::line(c, x - sl / 2.0f, t.y + t.h, x + sl / 2.0f, t.y,
                       Pen{på ? col.panel : col.border, m.borderWidth});
        };
        for (int i = 0; i < n; ++i) {
            const gfx::Rectf& t = tabs[std::size_t(i)];
            if (i == st.selected)
                Draw::slanted(c, sned(t), sl, col.windowBg);
            else if (tänd(i))
                Draw::slanted(c, sned(t), sl, col.buttonHover);
        }
        // Strecken i varje skarv — före den första, mellan två och efter den
        // sista — utom där en fylld flik (vald eller tänd) redan bär kanten.
        auto fylld = [&](int i) { return i == st.selected || tänd(i); };
        for (int i = 0; n > 0 && i <= n; ++i) {
            if ((i > 0 && fylld(i - 1)) || (i < n && fylld(i)))
                continue;
            const gfx::Rectf& t = tabs[std::size_t(std::min(i, n - 1))];
            streck(i < n ? t.x : t.x + t.w, t);
        }
        for (int i = 0; i < n; ++i) {
            const bool vald = i == st.selected;
            rubrik(i,
                   !på ? col.textDim
                   : innehåll[std::size_t(i)].accent ? col.accent
                   : vald || tänd(i)                 ? col.text
                                                     : col.textDim,
                   vald && m.tabSelectedBold);
            stäng(i);
        }
        Draw::endClip(c);
        return;
    }
    switch (c.ui) {
    case UI::Cad:
        for (int i = 0; i < n; ++i) {
            const gfx::Rectf& t    = tabs[std::size_t(i)];
            const bool        vald = i == st.selected;
            if (tänd(i))
                Draw::rect(c, t, 0.0f, col.buttonHover);
            if (vald && st.raisedSelected)
                Draw::rect(c, t, 0.0f, col.windowBg);
            else if (vald)
                Draw::rect(c, streck(t), 0.0f, på ? col.accent : col.textDim);
            rubrik(i, !på                                    ? col.textDim
                      : innehåll[std::size_t(i)].accent      ? col.accent
                      : vald && !st.raisedSelected           ? col.accent
                                                             : col.text);
            stäng(i);
        }
        break;

    case UI::Glaze: {
        const gfx::Color kant = på ? col.buttonBorder : col.border;
        for (int i = 0; i < n; ++i) {
            const gfx::Rectf& t = tabs[std::size_t(i)];
            if (i == st.selected) {
                flik(t, col.panel);
                flikRam(t, kant);
            } else if (tänd(i)) {
                flik(t, col.buttonHover);
                Draw::laminate(c, t, m.tabRadius, col.sheen, m.sheenLower,
                               col.sheenHigh, m.sheenUpper);
                flikRam(t, kant);
            }
            rubrik(i, !på ? col.textDim
                      : innehåll[std::size_t(i)].accent ? col.accent
                                                        : col.text);
            stäng(i);
        }
        break;
    }

    case UI::Slate:
    default:
        for (int i = 0; i < n; ++i) {
            const gfx::Rectf& t = tabs[std::size_t(i)];
            if (i == st.selected) {
                flik(t, col.panel);
                flikRam(t, col.border);
            } else if (tänd(i)) {
                flik(t, col.panelHeader);
            }
            rubrik(i, !på ? col.textDim
                      : innehåll[std::size_t(i)].accent ? col.accent
                                                        : col.text);
            stäng(i);
        }
        break;
    }
    Draw::endClip(c);
}

void openListMenu(Widget& ägare, Menu& meny, bool& öppen,
                  const std::vector<ListEntry>& flikar, int vald,
                  const std::function<void(int)>& välj, const gfx::Rectf& ankare,
                  const std::function<bool()>& lever)
{
    const AppWindow* f = ägare.appWindow();
    if (öppen || !ägare.isEnabled() || flikar.empty() || !f || !f->isOpen())
        return;
    meny.items.clear();
    for (int i = 0; i < int(flikar.size()); ++i) {
        MenuItem& post = meny.addRadio(flikar[std::size_t(i)].text, i == vald);
        post.icon      = flikar[std::size_t(i)].img;
        post.onClick   = [välj, i] { välj(i); };
    }
    öppen = true;   // FÖRE öppningen — en gammal kedja stängs synkront
    meny.popupAtRect(ägare, ankare);
    if (!lever())
        return;   // öppningen stängde andra popuper, och en handler rev ägaren
    if (!meny.isOpen())
        öppen = false;
    ägare.invalidate();
}

void closeListMenu(Widget& ägare, Menu& meny, bool& öppen)
{
    if (!öppen)
        return;
    meny.close();   // uppskjutet
    öppen = false;
    ägare.invalidate();
}

// Kedjan stängd (ett val, Escape, ett klick utanför): flaggan släcks bara när
// INGEN kedja lever (verktygsknappens regel — en gammal kedja som rivs när en
// ny öppnas får inte släcka den nya).
void bevakaListMenu(Widget& ägare, Menu& meny, bool& öppen)
{
    meny.onChainClosed = [&ägare, &meny, &öppen] {
        if (öppen && !meny.isOpen()) {
            öppen = false;
            ägare.invalidate();
        }
    };
}

} // namespace glaze::tabrow

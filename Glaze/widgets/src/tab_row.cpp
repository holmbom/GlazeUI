// Flikraden — geometrin och ritningen som TabControl och TabStrip delar.
// Kontraktet står i tab_row.h. Inga tal och inga färger: måtten är stilens
// `tab*`, färgerna temats.

#include "tab_row.h"

#include <algorithm>

namespace glaze::tabrow {

namespace {

// Bildens sida i en flik: storleksklassen, annars stilens reservsida — 0 utan.
float bildSida(const Ctx& c, const ImageSource& img)
{
    if (!img.valid())
        return 0.0f;
    const float k = img.sizeClass();
    return k > 0.0f ? k : c.style->iconFallback;
}

float innehållsBredd(const Ctx& c, const Tab& tab)
{
    const float sida = bildSida(c, tab.img);
    const float text = tab.text ? Draw::measure(c, *tab.text).w : 0.0f;
    return (sida > 0.0f ? sida + c.style->iconGap : 0.0f) + text;
}

} // namespace

// ---------------------------------------------------------------- geometrin

// Stängknappens kvadrat ERSÄTTER högerluften, och minsta bredden växer lika
// mycket — `tabMinW` är rubrikens flik, så en stängbar flik som krympt till
// botten har lika mycket rum för text som en vanlig.
float minWidth(const Ctx& c, float rowH, bool closable)
{
    return c.style->tabMinW + (closable ? rowH - c.style->tabPadX : 0.0f);
}

float naturalWidth(const Ctx& c, float rowH, const Tab& tab, bool closable)
{
    const float knapp = closable ? rowH - c.style->tabPadX : 0.0f;
    return std::max(minWidth(c, rowH, closable),
                    2.0f * c.style->tabPadX + innehållsBredd(c, tab) + knapp);
}

std::vector<gfx::Rectf> layout(const Ctx& c, const gfx::Rectf& s,
                               const std::vector<float>& natural, float minW,
                               int selected)
{
    const auto& m = *c.style;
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

gfx::Rectf closeRect(const Ctx& c, const gfx::Rectf& t)
{
    return Draw::inset(gfx::Rectf{t.x + t.w - t.h, t.y, t.h, t.h},
                       c.style->tabCloseInset);
}

gfx::Rectf titleRect(const Ctx& c, const gfx::Rectf& t, bool closable)
{
    const float pad   = c.style->tabPadX;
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
//           `accent`; hover `buttonHover`.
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
    const bool  nedåt = st.side == Side::Below;
    const int   n     = int(std::min(tabs.size(), innehåll.size()));

    auto tänd = [&](int i) {
        return på && st.hovered && i == st.hover && i != st.selected;
    };
    // FLIKFORMEN: rundade hörn mot raden och en ÖPPEN kant mot innehållet — en
    // rundad rekt som når en hel flikhöjd in i innehållet, klippt vid flikens
    // kant, så bågarna och den kanten hamnar utanför klippet (kapselns
    // teknik). Klippet sträcker sig en flik-storlek åt sidorna och bort från
    // innehållet: måttet är flikens eget, inget tal.
    auto flikKlipp = [&](const gfx::Rectf& t) {
        Draw::clip(c, nedåt ? gfx::Rectf{t.x - t.w, t.y - t.h, 3.0f * t.w, 2.0f * t.h}
                            : gfx::Rectf{t.x - t.w, t.y, 3.0f * t.w, 2.0f * t.h});
    };
    auto form = [&](const gfx::Rectf& t) {
        return nedåt ? gfx::Rectf{t.x, t.y, t.w, 2.0f * t.h}
                     : gfx::Rectf{t.x, t.y - t.h, t.w, 2.0f * t.h};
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
    auto rubrik = [&](int i, gfx::Color fg) {
        const Tab&       tab  = innehåll[std::size_t(i)];
        const gfx::Rectf r    = titleRect(c, tabs[std::size_t(i)], st.closable);
        const std::string& text = tab.text ? *tab.text : std::string();
        const float      sida = bildSida(c, tab.img);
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
        const gfx::Rectf k    = closeRect(c, tabs[std::size_t(i)]);
        const bool       nere = st.pressed && i == st.pressClose && st.pressStill;
        const bool       het  = st.hovered && i == st.hoverClose;
        drawButtonPlate(c, k, het, nere, på);
        const float g = m.tabCloseGlyph;
        Draw::cross(c, {k.x + (k.w - g) / 2.0f, k.y + (k.h - g) / 2.0f, g, g},
                    Pen{glyphColor(c, på && het, på), m.borderWidth});
    };

    Draw::clip(c, s);
    switch (c.ui) {
    case UI::Cad:
        for (int i = 0; i < n; ++i) {
            const gfx::Rectf& t = tabs[std::size_t(i)];
            if (tänd(i))
                Draw::rect(c, t, 0.0f, col.buttonHover);
            if (i == st.selected)
                Draw::rect(c,
                           {t.x, nedåt ? t.y + t.h - m.tabMarkerW : t.y, t.w,
                            m.tabMarkerW},
                           0.0f, på ? col.accent : col.textDim);
            rubrik(i, !på ? col.textDim
                      : i == st.selected || innehåll[std::size_t(i)].accent
                          ? col.accent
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

} // namespace glaze::tabrow

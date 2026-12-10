// RibbonGroup — EN GRUPP i menyfliksfältet. `layout(c, nivå)` är EN sanning i
// logiska px för placeringen, bredden per nivå (som fliken kollapsar med) och
// formen ett verktyg ritas i; nivån läses ur gruppens bredd (`levelFor`), så
// ingenting sparas mellan placeringen och ritningen. Ritningen: rubriken,
// dialogstartaren och skiljelinjen. Inga tal och inga färger: måtten är
// stilens `ribbon*`, färgerna temats.

#include "glaze/widgets/ribbon_group.h"

#include <algorithm>

#include "../prop_parse.h"
#include "../tab_row.h"
#include "glaze/widgets/tool_button.h"

namespace glaze {

// Registrerar typnamnet i widget-registret — hela widgeten bor här.
GLAZE_REGISTER_WIDGET("ribbongroup", RibbonGroup)

// ---------------------------------------------------------- tillståndet

void RibbonGroup::setText(TrText t)
{
    if (text_ == t)
        return;
    text_ = std::move(t);
    invalidate();
    relayoutSiblings();   // rubriken kan bestämma gruppens bredd
}

void RibbonGroup::setItemSize(Widget& item, RibbonSize size)
{
    for (auto& [w, s] : sizes_)
        if (w == &item) {
            if (s == size)
                return;
            s = size;
            invalidate();
            relayoutSiblings();
            return;
        }
    sizes_.push_back({&item, size});
    invalidate();
    relayoutSiblings();
}

RibbonSize RibbonGroup::itemSize(const Widget& item) const
{
    for (const auto& [w, s] : sizes_)
        if (w == &item)
            return s;
    return RibbonSize::Medium;
}

void RibbonGroup::setDialogLauncher(bool on)
{
    if (launcher_ == on)
        return;
    launcher_ = on;
    invalidate();
    relayoutSiblings();
}

bool RibbonGroup::setProp(const std::string& key, const std::string& value)
{
    if (key == "text") {
        setText(value);
        return true;
    }
    if (key == "dialogLauncher") {
        setDialogLauncher(propparse::parseBool(value));
        return true;
    }
    return Widget::setProp(key, value);   // basen SIST — konventionen
}

// Ett barn som tas bort tar sin storlek med sig — pekaren jämförs aldrig mer.
void RibbonGroup::childRemoved(Widget& child)
{
    sizes_.erase(std::remove_if(sizes_.begin(), sizes_.end(),
                                [&](const auto& p) { return p.first == &child; }),
                 sizes_.end());
}

// ---------------------------------------------------------- utlägget

// Storleken på en nivå: 0 som satt, 1 gör Large till Medium, 2 gör allt
// Small. Bara en verktygsknapp byter form; annat är alltid en rad.
RibbonSize RibbonGroup::effectiveSize(const Widget& item, int level) const
{
    if (!dynamic_cast<const ToolButton*>(&item))
        return RibbonSize::Medium;
    const RibbonSize s = itemSize(item);
    if (level <= 0)
        return s;
    if (level == 1)
        return s == RibbonSize::Large ? RibbonSize::Medium : s;
    return RibbonSize::Small;
}

gfx::Sizef RibbonGroup::itemExtent(const Ctx& c, const Widget& item,
                                   RibbonSize s) const
{
    if (const auto* tb = dynamic_cast<const ToolButton*>(&item))
        return tb->ribbonExtent(c, s);
    return gfx::Sizef{measure(item, c).w, c.style->ribbonRowH};
}

// Kolumnerna: ett Large-verktyg tar en egen kolumn i full höjd och avslutar
// kolumnen före sig; övriga står i kolumner om tre rader, vänsterställda.
// Luckan mellan kolumnerna är verktygsfältets (`toolGap`).
RibbonGroup::Utlägg RibbonGroup::layout(const Ctx& c, int level) const
{
    const auto& m    = *c.style;
    const float rad  = m.ribbonRowH;
    const float hela = 3.0f * rad;
    Utlägg      u;
    float       x = 0.0f, kolumnB = 0.0f;
    int         rader = 0;
    auto        avsluta = [&] {
        if (rader > 0)
            x += kolumnB + m.toolGap;
        kolumnB = 0.0f;
        rader   = 0;
    };
    for (const Widget* ch : children()) {
        if (!ch->isVisible())
            continue;
        const RibbonSize s = effectiveSize(*ch, level);
        const gfx::Sizef e = itemExtent(c, *ch, s);
        if (s == RibbonSize::Large) {
            avsluta();
            u.platser.push_back({ch, {x, 0.0f, e.w, hela}, s});
            x += e.w + m.toolGap;
            continue;
        }
        if (rader == 3)
            avsluta();
        u.platser.push_back({ch, {x, float(rader) * rad, e.w, rad}, s});
        kolumnB = std::max(kolumnB, e.w);
        ++rader;
    }
    avsluta();
    u.w = u.platser.empty() ? 0.0f : x - m.toolGap;
    return u;
}

// Gruppens yttre bredd: kolumnerna och luften, minst rubriken (och startaren).
// AXELREGELN: en SATT bredd vinner på varje nivå — gruppen kollapsar då inte,
// och verktygen ritas i den största form som ryms i den.
float RibbonGroup::widthAt(const Ctx& c, int level) const
{
    if (width > 0.0f)
        return width;
    const auto& m      = *c.style;
    const float rubrik = Draw::measure(c, text()).w + 2.0f * m.ribbonGroupPadX +
                         (launcher_ ? m.ribbonTitleH : 0.0f);
    return std::max(layout(c, level).w + 2.0f * m.ribbonGroupPadX, rubrik);
}

// NIVÅN UR BREDDEN — den minsta nivå vars kolumner ryms i innehållets bredd
// (en halv px marginal mot avrundningen). Fliken ger gruppen exakt bredden för
// den nivå den valt, och den tar bara ett steg som gör gruppen smalare, så
// svaret blir samma nivå.
int RibbonGroup::levelFor(const Ctx& c, float innerW) const
{
    for (int l = 0; l < kLevels; ++l)
        if (layout(c, l).w <= innerW + 0.5f)
            return l;
    return kLevels - 1;
}

RibbonSize RibbonGroup::itemSizeFor(const Widget& item, const Ctx& c) const
{
    return effectiveSize(item, levelFor(c, c.area.w / c.scale));
}

// ---------------------------------------------------------- geometrin

gfx::Rectf RibbonGroup::innerRect(const Ctx& c, const gfx::Rectf& b) const
{
    const auto& m = *c.style;
    return gfx::Rectf{b.x + m.ribbonGroupPadX, b.y + m.ribbonGroupPadY,
                      std::max(0.0f, b.w - 2.0f * m.ribbonGroupPadX),
                      3.0f * m.ribbonRowH};
}

gfx::Rectf RibbonGroup::titleRect(const Ctx& c, const gfx::Rectf& b) const
{
    const float h = c.style->ribbonTitleH;
    return gfx::Rectf{b.x, b.y + b.h - h, b.w, h};
}

// Startaren: en kvadrat lika hög som rubrikraden längst till höger i den,
// minus gruppens lodräta luft runt plattan.
gfx::Rectf RibbonGroup::launcherRect(const Ctx& c, const gfx::Rectf& b) const
{
    const gfx::Rectf t = titleRect(c, b);
    return Draw::inset(gfx::Rectf{t.x + t.w - t.h, t.y, t.h, t.h},
                       c.style->ribbonGroupPadY);
}

bool RibbonGroup::launcherAt(const Ctx& c, float mx, float my) const
{
    if (!launcher_)
        return false;
    const gfx::Rectf r = resolve(c);
    return launcherRect(c, Draw::bounds(c, r))
        .contains(Draw::localX(c, r, mx), Draw::localY(c, r, my));
}

gfx::Rectf RibbonGroup::childArea(const Ctx& c) const
{
    const gfx::Rectf r = resolve(c);
    return Draw::project(c, r, innerRect(c, Draw::bounds(c, r)));
}

gfx::Rectf RibbonGroup::clipRect(const Ctx& c) const
{
    return childArea(c);
}

// `c` är VERKTYGETS Ctx: `c.area` är gruppens innehållsyta (fysisk), och
// nivån läses ur dess bredd.
gfx::Rectf RibbonGroup::placeChild(const Widget& child, const Ctx& c) const
{
    const Utlägg u = layout(c, levelFor(c, c.area.w / c.scale));
    for (const Plats& p : u.platser)
        if (p.item == &child)
            return gfx::Rectf{c.area.x + p.r.x * c.scale, c.area.y + p.r.y * c.scale,
                              p.r.w * c.scale, p.r.h * c.scale};
    return gfx::Rectf{c.area.x, c.area.y, 0.0f, 0.0f};   // ett dolt barn
}

gfx::Sizef RibbonGroup::contentSize(const Ctx& c) const
{
    switch (c.ui) {
    case UI::Slate:
    default: {
        // AXELREGELN: höjden är fältets (luften, tre rader, rubrikraden),
        // AUTO-bredden storlekarna som satta (nivå 0).
        const auto& m = *c.style;
        gfx::Sizef  s{width, height};
        if (s.w <= 0.0f)
            s.w = widthAt(c, 0);
        if (s.h <= 0.0f)
            s.h = 2.0f * m.ribbonGroupPadY + 3.0f * m.ribbonRowH + m.ribbonTitleH;
        return s;
    }
    }
}

// ---------------------------------------------------------- ritningen

// Rubriken i `textDim` mitt i rubrikraden (startaren får sin kvadrat), och
// skiljelinjen mot nästa grupp i högerkanten, innanför den lodräta luften.
// Startaren är flikradens knapp (verktygsknappens platta) med en pil snett
// nedåt höger, ritad med två streck och en hake.
//
// GLAZE och CAD ritar som SLATE med sina linjefärger, och det är ett BESLUT:
// gruppen är en rubrik och en linje på fältets yta, och det som skiljer
// familjerna är verktygens egna ritningar och linjens färg.
//
//   rubriken   `textDim` (inaktiv: `textDim`)
//   linjen     Slate `border`, Glaze och Cad `buttonBorder`
//   startaren  vila: bara tecknet i `textDim`; hover/tryck: plattan
void RibbonGroup::draw(const Ctx& c)
{
    const gfx::Rectf b   = c.bounds();
    const auto&      m   = *c.style;
    const auto&      col = c.theme->colors;
    const bool       på  = isEnabled();

    gfx::Color linje = col.border;
    switch (c.ui) {
    case UI::Glaze:
    case UI::Cad:
        linje = på ? col.buttonBorder : col.border;
        break;
    case UI::Slate:
    default:
        break;
    }

    gfx::Rectf t = titleRect(c, b);
    if (launcher_)
        t.w = std::max(0.0f, t.w - t.h);
    Draw::textElided(c, t, text(), col.textDim, Align::Center);

    const float lx = b.x + b.w - Draw::penWidth(c, Pen{linje, m.borderWidth});
    Draw::line(c, lx, b.y + m.ribbonGroupPadY, lx, b.y + b.h - m.ribbonGroupPadY,
               Pen{linje, m.borderWidth});

    if (!launcher_)
        return;
    const gfx::Rectf k    = launcherRect(c, b);
    const bool       het  = hovered() && hotLauncher_;
    const bool       nere = pressed() && pressLauncher_ && pressStill_;
    tabrow::drawButtonPlate(c, k, het, nere, på);
    const float      g  = m.tabCloseGlyph;
    const gfx::Rectf r  = {k.x + (k.w - g) / 2.0f, k.y + (k.h - g) / 2.0f, g, g};
    const Pen        pn{tabrow::glyphColor(c, på && het, på), m.borderWidth};
    Draw::line(c, r.x, r.y, r.x + r.w, r.y + r.h, pn);
    Draw::line(c, r.x + r.w / 2.0f, r.y + r.h, r.x + r.w, r.y + r.h, pn);
    Draw::line(c, r.x + r.w, r.y + r.h / 2.0f, r.x + r.w, r.y + r.h, pn);
}

// ---------------------------------------------------------- beteendet

void RibbonGroup::mouseDown(const Ctx& c, float mx, float my)
{
    pressLauncher_ = launcherAt(c, mx, my);
    pressStill_    = pressLauncher_;
    if (pressLauncher_)
        invalidate();
}

void RibbonGroup::mouseDrag(const Ctx& c, float mx, float my)
{
    if (!pressLauncher_)
        return;
    const bool kvar = launcherAt(c, mx, my);
    if (kvar == pressStill_)
        return;
    pressStill_ = kvar;
    invalidate();
}

bool RibbonGroup::mouseUp(const Ctx& c, float mx, float my)
{
    const bool tryckt = pressLauncher_;
    pressLauncher_    = false;
    pressStill_       = false;
    if (!tryckt)
        return false;
    invalidate();
    if (!isEnabled() || !launcherAt(c, mx, my) || !onLaunch)
        return false;
    fireEvent(onLaunch);
    return true;
}

void RibbonGroup::mouseMove(const Ctx& c, float mx, float my)
{
    const bool het = launcherAt(c, mx, my);
    if (het == hotLauncher_)
        return;
    hotLauncher_ = het;
    invalidate();
}

} // namespace glaze

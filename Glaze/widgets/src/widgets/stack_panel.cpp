// StackPanel — STAPELN. Ritningen är Panels (ytan och remsorna); det som bor
// här är PLACERINGEN. `layout` är EN sanning i logiska px som placeringen,
// utsträckningen (`contentExtent`) och autostorleken läser — så det barnen
// placeras mot, det remsorna rullar och det föräldern mäter aldrig kan glida
// isär. Inga tal i filen: luften är stilens avståndsskala (`gapSize`).

#include "glaze/widgets/stack_panel.h"

#include <algorithm>

#include "../prop_parse.h"
#include "glaze/draw.h"

namespace glaze {

// Registrerar typnamnet i widget-registret — hela widgeten bor här.
GLAZE_REGISTER_WIDGET("stackpanel", StackPanel)

// ---------------------------------------------------------- tillståndet
// Varje sättare ändrar stapelns EGET mått (autostorleken), så syskonen i en
// förälder som lägger ut sina barn flyttar också (`relayoutSiblings`). Barnen
// är inte dirty, men de ligger inom stapelns yta, som `invalidate()` ritar om.

void StackPanel::setOrientation(Orientation o)
{
    if (orientation_ == o)
        return;
    orientation_ = o;
    invalidate();
    relayoutSiblings();
}

void StackPanel::setSpacing(Gap g)
{
    if (spacing_ == g)
        return;
    spacing_ = g;
    invalidate();
    relayoutSiblings();
}

void StackPanel::setPadding(Gap g)
{
    if (padding_ == g)
        return;
    padding_ = g;
    invalidate();
    relayoutSiblings();
}

bool StackPanel::setProp(const std::string& key, const std::string& value)
{
    if (key == "orientation") {
        if (value == "vertical")
            setOrientation(Orientation::Vertical);
        else if (value == "horizontal")
            setOrientation(Orientation::Horizontal);
        else
            return false;
        return true;
    }
    if (key == "spacing" || key == "padding") {
        Gap g = Gap::None;
        if (!propparse::parseGap(value, g))
            return false;
        if (key == "spacing")
            setSpacing(g);
        else
            setPadding(g);
        return true;
    }
    return Panel::setProp(key, value);   // basen SIST — konventionen
}

// ---------------------------------------------------------- placeringen

float StackPanel::ram(const Ctx& c) const
{
    return isBorder() ? c.style->panelInset : 0.0f;
}

// Stapeln i två pass, Bar-flexens form med en tvärled till:
//   1. varje SYNLIGT barns mått — längs: höjden för barnets bredd (lodrät)
//      eller den mätta bredden (vågrät); tvärs: det satta måttet, annars hela
//      ytan minus luften (okänd yta: det mätta måttet) — och grow-vikterna;
//   2. det som blir över när stapeln är kortare än ytan delas efter vikt, och
//      barnen packas i barnordning med `spacing` MELLAN två synliga.
// Ett dolt barn tar varken plats eller lucka. Mätningarna är uppslag i
// mätcachen, och `c.area` läses aldrig — måtten kommer in som argument, så
// autostorleken (som inte får läsa ytan) kan dela vägen.
StackPanel::Utlägg StackPanel::layout(const Ctx& c, float w, float h) const
{
    const Style& m      = *c.style;
    const float  pad    = gapSize(m, padding_);
    const float  gap    = gapSize(m, spacing_);
    const bool   lodrät = orientation_ == Orientation::Vertical;
    const float  tvärYta  = lodrät ? w : h;
    const float  längsYta = lodrät ? h : w;
    const bool   tvärKänd = tvärYta > 0.0f;
    const float  tvärInne = std::max(0.0f, tvärYta - 2.0f * pad);

    struct Mått {
        const Widget* barn;
        float         längs, tvär, vikt;
    };
    std::vector<Mått> mått;
    float summa = 0.0f, vikter = 0.0f, tvärMax = 0.0f;
    for (const Widget* ch : children()) {
        if (!ch->isVisible())
            continue;
        float längs = 0.0f, tvär = 0.0f;
        if (lodrät) {
            tvär = ch->width > 0.0f ? ch->width
                   : tvärKänd       ? tvärInne
                                    : measure(*ch, c).w;
            const std::optional<float> hw = measureHeightForWidth(*ch, c, tvär);
            längs = hw ? *hw : measure(*ch, c).h;
        } else {
            längs = measure(*ch, c).w;
            tvär  = ch->height > 0.0f ? ch->height
                    : tvärKänd        ? tvärInne
                                      : measure(*ch, c).h;
        }
        const float vikt = std::max(0.0f, ch->flexGrow());
        mått.push_back({ch, längs, tvär, vikt});
        summa += längs;
        vikter += vikt;
        tvärMax = std::max(tvärMax, tvär);
    }
    if (mått.size() > 1)
        summa += gap * static_cast<float>(mått.size() - 1);

    const float längd  = summa + 2.0f * pad;
    const float över   = längsYta > 0.0f ? std::max(0.0f, längsYta - längd) : 0.0f;

    Utlägg u;
    u.platser.reserve(mått.size());
    float pos = pad;
    for (const Mått& a : mått) {
        float l = a.längs;
        if (a.vikt > 0.0f && vikter > 0.0f)
            l += över * a.vikt / vikter;
        u.platser.push_back(
            {a.barn, lodrät ? gfx::Rectf{pad, pos, a.tvär, l}
                            : gfx::Rectf{pos, pad, l, a.tvär}});
        pos += l + gap;
    }
    const float tvärTotal = tvärMax + 2.0f * pad;
    u.total = lodrät ? gfx::Sizef{tvärTotal, längd} : gfx::Sizef{längd, tvärTotal};
    return u;
}

// `c` är BARNETS Ctx: `c.area` är stapelns innehållsyta, förskjuten med
// scrollen (Panels `childArea`), och den läses bara här — som mått in i
// `layout` och som origo ut. Logiska px blir fysiska på konsumtionssidan.
gfx::Rectf StackPanel::placeChild(const Widget& child, const Ctx& c) const
{
    const Utlägg u = layout(c, c.area.w / c.scale, c.area.h / c.scale);
    for (const Plats& p : u.platser)
        if (p.barn == &child)
            return gfx::Rectf{c.area.x + p.r.x * c.scale,
                              c.area.y + p.r.y * c.scale, p.r.w * c.scale,
                              p.r.h * c.scale};
    return gfx::Rectf{c.area.x, c.area.y, 0.0f, 0.0f};   // ett dolt barn
}

// Stapelns längd i FYSISKA px, mot den OSCROLLADE innehållsytan — Panels
// kontrakt för `contentExtent`. Räknad ur `layout` i stället för basens väg,
// som resolvar varje barn (och därmed lägger ut stapeln en gång per barn).
gfx::Sizef StackPanel::contentExtent(const Ctx& c) const
{
    const gfx::Rectf in = innerRect(c);
    const Utlägg     u  = layout(c, in.w / c.scale, in.h / c.scale);
    return gfx::Sizef{u.total.w * c.scale, u.total.h * c.scale};
}

// ---------------------------------------------------------- autostorleken

gfx::Sizef StackPanel::contentSize(const Ctx& c) const
{
    switch (c.ui) {
    case UI::Slate:
    default: {
        // AXELREGELN med AUTOSTORLEK UR BARNEN: en satt axel vinner, en
        // AUTO-axel blir stapelns mått plus ramen. Med en satt bredd mäts en
        // lodrät stapels barn i innerbredden (deras höjd kan bero på den).
        gfx::Sizef s{width, height};
        if (s.w > 0.0f && s.h > 0.0f)
            return s;
        const float  r = 2.0f * ram(c);
        const Utlägg u = layout(c, s.w > 0.0f ? s.w - r : 0.0f,
                                s.h > 0.0f ? s.h - r : 0.0f);
        if (s.w <= 0.0f)
            s.w = u.total.w + r;
        if (s.h <= 0.0f)
            s.h = u.total.h + r;
        return s;
    }
    }
}

// HÖJD FÖR BREDD — en lodrät stapel med auto-höjd svarar med höjden för den
// bredd layouten ger, mätt med barnens bredd (en radbruten etikett, en
// gruppram). En vågrät staples höjd beror inte på bredden.
std::optional<float> StackPanel::heightForWidth(const Ctx& c, float bredd) const
{
    if (height > 0.0f || orientation_ != Orientation::Vertical)
        return std::nullopt;
    const float r = 2.0f * ram(c);
    return layout(c, std::max(0.0f, bredd - r), 0.0f).total.h + r;
}

} // namespace glaze

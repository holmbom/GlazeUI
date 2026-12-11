// RibbonTab — EN FLIK i menyfliksfältet: grupperna i en rad och kollapsen när
// de inte ryms. Ritar ingenting själv — ytan och rubriken är fältets.

#include "glaze/widgets/ribbon_tab.h"

#include "../prop_parse.h"
#include "glaze/widgets/ribbon.h"
#include "glaze/widgets/ribbon_group.h"

namespace glaze {

// Registrerar typnamnet i widget-registret — hela widgeten bor här.
GLAZE_REGISTER_WIDGET("ribbontab", RibbonTab)

// Rubriken och den kontextuella färgen ritas i FÄLTETS flikrad, så det är
// fältet som ritas om (och lägger om flikraden: rubriken bestämmer bredden).
void RibbonTab::setText(TrText t)
{
    if (text_ == t)
        return;
    text_ = std::move(t);
    if (Widget* p = parent())
        p->invalidate();
    invalidate();
}

void RibbonTab::setContextual(bool on)
{
    if (contextual_ == on)
        return;
    contextual_ = on;
    if (Widget* p = parent())
        p->invalidate();
}

bool RibbonTab::setProp(const std::string& key, const std::string& value)
{
    if (key == "text") {
        setText(value);
        return true;
    }
    if (key == "contextual") {
        setContextual(propparse::parseBool(value));
        return true;
    }
    return Widget::setProp(key, value);   // basen SIST — konventionen
}

bool RibbonTab::showsChildren() const
{
    const auto* r = dynamic_cast<const Ribbon*>(parent());
    return !r || r->showsTab(*this);
}

// KOLLAPSEN — tre pass från höger: pass 1 gör en grupp till nivå 1, pass 2
// till nivå 2 och pass 3 till en KNAPP (`kCollapsed`), och bara när det gör
// gruppen SMALARE (annars hade gruppen läst en annan nivå ur sin bredd än den
// fliken valde). Slutar när raden ryms.
std::vector<int> RibbonTab::levels(const Ctx& c, float w) const
{
    std::vector<const RibbonGroup*> grupper;
    for (const Widget* ch : children())
        if (ch->isVisible())
            if (const auto* g = dynamic_cast<const RibbonGroup*>(ch))
                grupper.push_back(g);
    // Det KOMPAKTA fältet (minimerat till rubriker eller knappar): varje grupp
    // är sin rubrik eller knapp.
    if (const auto* band = dynamic_cast<const Ribbon*>(parent()); band && band->isCompact())
        return std::vector<int>(grupper.size(), RibbonGroup::kCollapsed);
    std::vector<int>   nivå(grupper.size(), 0);
    std::vector<float> bredd(grupper.size());
    float              summa = 0.0f;
    for (std::size_t i = 0; i < grupper.size(); ++i)
        summa += bredd[i] = grupper[i]->widthAt(c, 0);
    for (int steg = 1; steg <= RibbonGroup::kCollapsed; ++steg)
        for (std::size_t i = grupper.size(); i-- > 0;) {
            if (summa <= w)
                return nivå;
            const float ny = grupper[i]->widthAt(c, steg);
            if (ny < bredd[i]) {
                summa -= bredd[i] - ny;
                bredd[i] = ny;
                nivå[i]  = steg;
            }
        }
    return nivå;
}

// `c` är GRUPPENS Ctx: `c.area` är flikens yta. Grupperna i barnordning,
// var och en så bred som sin nivå, i flikens fulla höjd.
gfx::Rectf RibbonTab::placeChild(const Widget& child, const Ctx& c) const
{
    const std::vector<int> nivå = levels(c, c.area.w / c.scale);
    float                  x    = c.area.x;
    std::size_t            i    = 0;
    for (const Widget* ch : children()) {
        const auto* g = dynamic_cast<const RibbonGroup*>(ch);
        if (!ch->isVisible() || !g)
            continue;
        const float w = g->widthAt(c, nivå[i++]) * c.scale;
        if (ch == &child)
            return gfx::Rectf{x, c.area.y, w, c.area.h};
        x += w;
    }
    return gfx::Rectf{c.area.x, c.area.y, 0.0f, 0.0f};   // dolt eller ingen grupp
}

gfx::Rectf RibbonTab::clipRect(const Ctx& c) const
{
    return resolve(c);
}

gfx::Rectf RibbonTab::liftedRect(const Ctx& c) const
{
    gfx::Rectf r = resolve(c);
    if (const auto* band = dynamic_cast<const Ribbon*>(parent()))
        r.h *= band->flyoutFraction();
    return r;
}

gfx::Sizef RibbonTab::contentSize(const Ctx& c) const
{
    switch (c.ui) {
    case UI::Slate:
    default:
        // Fältet ger fliken dess yta; fristående (previewn, registret) är den
        // en placeringsyta som appen dimensionerar — Panel-beslutet.
        return gfx::Sizef{width, height};
    }
}

// Fliken ritar ingenting i någon familj, och det är ett BESLUT: ytan under
// grupperna och rubriken i flikraden är FÄLTETS, så att en ovald flik inte
// har något att rita och fältet ser likadant ut vilken flik som än är vald.
// UTFÄLLD (lyft) ritar den fältets yta själv — fältet är då bara flikraden, och
// ytan måste ligga ovanpå det som står under fältet; formen är fältets
// (`Ribbon::drawSurface`), lika i alla tre familjerna som fältets egen.
void RibbonTab::draw(const Ctx& c)
{
    switch (c.ui) {
    case UI::Glaze:
    case UI::Cad:
    case UI::Slate:
    default:
        if (isLifted())
            Ribbon::drawSurface(c, c.bounds(), isEnabled());
        break;
    }
}

} // namespace glaze

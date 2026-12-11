// Expander — MÖNSTER: widgeten ritar SIG SJÄLV (hård regel 3) med FÅ RADER:
// kategoriraden (`valuecell::drawCategoryRow`) och fokusringen. Måtten kommer
// ur stilen (`expander*`, avståndsskalan), färgerna ur temat — inga tal och
// inga färger i filen. Geometrin bor i två privata metoder som ritningen OCH
// containerkrokarna läser.

#include "glaze/widgets/expander.h"

#include <algorithm>

#include "../prop_parse.h"
#include "../value_cell.h"
#include "glaze/app_window.h"

namespace glaze {

// Registrerar typnamnet i widget-registret — hela widgeten bor här.
GLAZE_REGISTER_WIDGET("expander", Expander)

// ---------------------------------------------------------- tillståndet

void Expander::setText(TrText t)
{
    if (text_ == t)
        return;
    text_ = std::move(t);
    invalidate();   // autobredden följer rubriken
    relayoutSiblings();
}

void Expander::setImg(ImageSource img)
{
    if (img_ == img)
        return;
    img_ = std::move(img);
    invalidate();
    relayoutSiblings();
}

void Expander::setExpanded(bool on)
{
    if (expanded_ != on)
        applyExpanded(on);
}

void Expander::setPadding(Gap g)
{
    if (padding_ == g)
        return;
    padding_ = g;
    invalidate();
    relayoutSiblings();
}

// Läget, sedan ytan: `invalidate()` tar den gamla och nya ytan, och syskonen
// i en stapel eller dockade remsor flyttar (`relayoutSiblings`). Fälls det
// medan ett barn har fokus går fokus till rubriken — ett fokus i en tom yta
// hade tagit tangenterna utan att synas.
void Expander::applyExpanded(bool on)
{
    expanded_ = on;
    invalidate();
    relayoutSiblings();
    if (on)
        return;
    AppWindow* fönster = appWindow();
    if (!fönster)
        return;
    const Widget* f = fönster->focusedWidget();
    for (const Widget* p = f ? f->parent() : nullptr; p; p = p->parent())
        if (p == this) {
            focus();
            return;
        }
}

bool Expander::expandFromUser(bool on)
{
    if (expanded_ == on || !isEnabled())
        return true;
    applyExpanded(on);
    return fireEvent(on ? onExpand : onCollapse);
}

bool Expander::setProp(const std::string& key, const std::string& value)
{
    if (key == "text") {
        setText(value);
        return true;
    }
    if (key == "expanded") {
        setExpanded(propparse::parseBool(value));
        return true;
    }
    if (key == "padding") {
        Gap g = Gap::None;
        if (!propparse::parseGap(value, g))
            return false;
        setPadding(g);
        return true;
    }
    if (key == "img") {
        // "lista/nyckel" — Buttons och dockningspanelens par.
        AssetHandle h;
        if (!propparse::parseImg(value, h))
            return false;
        setImg(h);
        return true;
    }
    return Widget::setProp(key, value);   // basen SIST — konventionen
}

// ---------------------------------------------------------- geometrin

// Rubriken: hela bredden, `expanderHeaderH` hög, överst.
gfx::Rectf Expander::headerRect(const Ctx& c, const gfx::Rectf& b) const
{
    return gfx::Rectf{b.x, b.y, b.w, std::min(b.h, c.style->expanderHeaderH)};
}

// Innehållsytan: ytan minus luften (`childInsets`) — och TOM när avsnittet är
// fällt, också om layouten ger avsnittet mer höjd än rubriken (sträckt).
gfx::Rectf Expander::innerRect(const Ctx& c, const gfx::Rectf& b) const
{
    const Insets in = *Expander::childInsets(c);
    const float  x  = b.x + in.left;
    const float  y  = b.y + in.top;
    const float  w  = std::max(0.0f, b.w - in.left - in.right);
    if (!expanded_)
        return gfx::Rectf{x, y, w, 0.0f};
    return gfx::Rectf{x, y, w, std::max(0.0f, b.h - in.top - in.bottom)};
}

// LUFTEN — EN gång för barnens yta, autostorleken och höjden för en bredd:
// stegets luft runt om, och rubriken plus luften upptill.
std::optional<Widget::Insets> Expander::childInsets(const Ctx& c) const
{
    const float pad = gapSize(*c.style, padding_);
    return Insets{pad, c.style->expanderHeaderH + pad, pad, pad};
}

// ---------------------------------------------------- containerkrokarna

gfx::Rectf Expander::childArea(const Ctx& c) const
{
    const gfx::Rectf r = resolve(c);
    return Draw::project(c, r, innerRect(c, Draw::bounds(c, r)));
}

gfx::Rectf Expander::clipRect(const Ctx& c) const
{
    return childArea(c);
}

// ---------------------------------------------------------- måtten

gfx::Sizef Expander::contentSize(const Ctx& c) const
{
    switch (c.ui) {
    case UI::Slate:
    default: {
        // AXELREGELN med AUTOSTORLEK UR BARNEN — basens, ur luften. En
        // auto-bredd är minst rubrikens; FÄLLT är höjden rubrikens, också
        // med en satt höjd (den är den utfällda).
        gfx::Sizef s = Widget::contentSize(c);
        if (width <= 0.0f)
            s.w = std::max(s.w, valuecell::categoryRowWidth(c, text(), img_,
                                                            c.style->expanderPadX,
                                                            c.style->expanderHeaderH));
        if (!expanded_)
            s.h = c.style->expanderHeaderH;
        return s;
    }
    }
}

std::optional<float> Expander::heightForWidth(const Ctx& c, float bredd) const
{
    if (!expanded_)
        return c.style->expanderHeaderH;
    return Widget::heightForWidth(c, bredd);
}

// ---------------------------------------------------------- ritningen

void Expander::draw(const Ctx& c)
{
    const gfx::Rectf r = headerRect(c, c.bounds());

    switch (c.ui) {
    // GLAZE och CAD ritar som SLATE, och det är ett BESLUT: rubriken ÄR
    // kategoriraden, och den ritas redan likadant i alla tre familjerna
    // (PropertyGrids och tabellernas kategorier). Ett avsnitt som såg ut som
    // något annat än kategorin bredvid hade varit en tredje sorts rubrik.
    // Familjerna skiljer sig i MÅTTEN (`expanderHeaderH`, luften) och
    // FÄRGERNA, och båda axlarna är redan bytta.
    case UI::Glaze:
    case UI::Cad:

    // SLATE — rubriken och inget annat: innehållet står på förälderns yta.
    //
    // De fyra tillstånden (princip 7): vila och inaktiv (texten dämpas,
    // `drawCategoryRow`), fokus (ringen runt rubriken). Hover och tryck har
    // ingen egen form — kategoriraden har det inte heller.
    case UI::Slate:
    default:
        valuecell::drawCategoryRow(c, r, text(), img_, expanded_, isEnabled(),
                                   c.style->expanderPadX);
        if (focused() && isEnabled())
            drawFocusRing(c, r, 0.0f);
        break;
    }
}

// ---------------------------------------------------------- beteendet

// Trycket minns om det började på RUBRIKEN — bara då fäller klicket.
void Expander::mouseDown(const Ctx& c, float mx, float my)
{
    const gfx::Rectf r = resolve(c);
    pressHeader_ =
        Draw::project(c, r, headerRect(c, Draw::bounds(c, r))).contains(mx, my);
}

void Expander::clicked()
{
    const bool rubrik = pressHeader_;
    pressHeader_      = false;
    if (rubrik && !expandFromUser(!expanded_))
        return;   // en handler rev avsnittet
    Widget::clicked();
}

// SPACE växlar, VÄNSTER fäller ihop och HÖGER ut (trädets pilar). ENTER är
// INTE avsnittets: den bubblar till fönstrets standardknapp, som kryssrutans.
bool Expander::keyDown(gfx::Key k, std::uint32_t mods)
{
    if (mods != 0)
        return false;
    if (k == gfx::Key::Space) {
        expandFromUser(!expanded_);
        return true;
    }
    if (k == gfx::Key::Left && expanded_) {
        expandFromUser(false);
        return true;
    }
    if (k == gfx::Key::Right && !expanded_) {
        expandFromUser(true);
        return true;
    }
    return false;
}

} // namespace glaze

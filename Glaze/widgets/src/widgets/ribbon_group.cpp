// RibbonGroup — EN GRUPP i menyfliksfältet. `layout(c, nivå)` är EN sanning i
// logiska px för placeringen, bredden per nivå (som fliken kollapsar med) och
// formen ett verktyg ritas i; nivån läses ur gruppens bredd (`levelFor`), så
// ingenting sparas mellan placeringen och ritningen. Ritningen: rubriken,
// dialogstartaren och skiljelinjen. Inga tal och inga färger: måtten är
// stilens `ribbon*`, färgerna temats.

#include "glaze/widgets/ribbon_group.h"

#include <algorithm>

#include "../menu_query.h"
#include "../overlay_watch.h"
#include "../prop_parse.h"
#include "../tab_row.h"
#include "glaze/app_window.h"
#include "glaze/widgets/ribbon.h"
#include "glaze/widgets/tool_button.h"

namespace glaze {

// Registrerar typnamnet i widget-registret — hela widgeten bor här.
GLAZE_REGISTER_WIDGET("ribbongroup", RibbonGroup)

RibbonGroup::RibbonGroup(TrText t) : text_(std::move(t))
{
    leaveTimer_.onTick = [this] { leaveCheck(); };
}

// ---------------------------------------------------------- tillståndet

void RibbonGroup::setImg(ImageSource img)
{
    img_ = std::move(img);
    invalidate();
    relayoutSiblings();   // knappens bredd kan följa bilden
}

// Den hopfällda knappens bild: den satta, annars det första synliga verktygets.
ImageSource RibbonGroup::shownImage() const
{
    if (img_.valid())
        return img_;
    for (const Widget* ch : children())
        if (const auto* t = dynamic_cast<const ToolButton*>(ch);
            t && t->isVisible() && t->img().valid())
            return t->img();
    return ImageSource{};
}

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
    if (key == "img") {
        AssetHandle h;
        if (!propparse::parseImg(value, h))
            return false;
        setImg(h);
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
    const auto& m = *c.style;
    if (level >= kCollapsed) {
        // KNAPPEN: bilden över rubriken, minst ett stort verktygs bredd.
        const gfx::Sizef ct = Draw::measure(c, buttonContent(c));
        return std::max(m.ribbonLargeMinW, ct.w + 2.0f * m.toolButtonPadX) +
               2.0f * m.ribbonGroupPadX;
    }
    const float rubrik = Draw::measure(c, text()).w + 2.0f * m.ribbonGroupPadX +
                         (launcher_ ? m.ribbonTitleH : 0.0f);
    return std::max(layout(c, level).w + 2.0f * m.ribbonGroupPadX, rubrik);
}

// NIVÅN UR BREDDEN — den minsta nivå vars kolumner ryms i innehållets bredd
// (en halv px marginal mot avrundningen). Fliken ger gruppen exakt bredden för
// den nivå den valt, och den tar bara ett steg som gör gruppen smalare, så
// svaret blir samma nivå. Ryms ingen är gruppen HOPFÄLLD — utom med en satt
// bredd, som aldrig kollapsar (verktygen står då i sin minsta form).
int RibbonGroup::levelFor(const Ctx& c, float innerW) const
{
    for (int l = 0; l < kLevels; ++l)
        if (layout(c, l).w <= innerW + 0.5f)
            return l;
    return width > 0.0f ? kLevels - 1 : kCollapsed;
}

bool RibbonGroup::isCollapsed(const Ctx& c) const
{
    if (width > 0.0f)
        return false;
    const gfx::Rectf r = resolve(c);
    return levelFor(c, innerRect(c, Draw::bounds(c, r)).w) == kCollapsed;
}

Content RibbonGroup::buttonContent(const Ctx& c) const
{
    const auto& m = *c.style;
    Content     ct{shownImage(), text(),
                   isEnabled() ? c.theme->colors.text : c.theme->colors.textDim,
                   ImagePos::Above, m.toolButtonPadY, m.ribbonLargeIcon};
    ct.imgEnabled = isEnabled();
    return ct;
}

gfx::Rectf RibbonGroup::flyoutLocal(const Ctx& c, const gfx::Rectf& r) const
{
    const auto& m  = *c.style;
    const float s  = c.scale;
    const float fw = std::max(layout(c, 0).w + 2.0f * m.ribbonGroupPadX,
                              Draw::measure(c, text()).w + 2.0f * m.ribbonGroupPadX +
                                  (launcher_ ? m.ribbonTitleH : 0.0f));
    const float vänster = (c.area.x - r.x) / s;             // flikens vänsterkant
    const float höger   = (c.area.x + c.area.w - r.x) / s;  // och högerkant
    float       x       = 0.0f;
    if (x + fw > höger)
        x = std::max(vänster, höger - fw);
    return gfx::Rectf{x, r.h / s, fw, r.h / s};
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

// Startaren står i gruppens rubrikrad — i den hopfällda gruppen i
// utfällningens, och bara medan den är ute.
bool RibbonGroup::launcherAt(const Ctx& c, float mx, float my) const
{
    if (!launcher_)
        return false;
    const gfx::Rectf r = resolve(c);
    gfx::Rectf       b = Draw::bounds(c, r);
    if (isCollapsed(c)) {
        if (!open_)
            return false;
        b = flyoutLocal(c, r);
    }
    return launcherRect(c, b).contains(Draw::localX(c, r, mx), Draw::localY(c, r, my));
}

// Innehållsytan: gruppens tre rader — i den hopfällda gruppen utfällningens,
// och en tom yta medan den är inne (verktygen varken ritas eller träffas).
gfx::Rectf RibbonGroup::childArea(const Ctx& c) const
{
    const gfx::Rectf r = resolve(c);
    if (isCollapsed(c)) {
        if (!open_)
            return gfx::Rectf{r.x, r.y, 0.0f, 0.0f};
        return Draw::project(c, r, innerRect(c, flyoutLocal(c, r)));
    }
    return Draw::project(c, r, innerRect(c, Draw::bounds(c, r)));
}

gfx::Rectf RibbonGroup::liftedRect(const Ctx& c) const
{
    const gfx::Rectf r = resolve(c);
    if (!open_ || !isCollapsed(c))
        return r;
    const gfx::Rectf f  = Draw::project(c, r, flyoutLocal(c, r));
    const float      x0 = std::min(r.x, f.x), y0 = std::min(r.y, f.y);
    const float      x1 = std::max(r.x + r.w, f.x + f.w);
    const float      y1 = std::max(r.y + r.h, f.y + f.h);
    return gfx::Rectf{x0, y0, x1 - x0, y1 - y0};
}

gfx::Rectf RibbonGroup::paintBounds(const Ctx& c) const
{
    const gfx::Rectf p = Widget::paintBounds(c);
    if (!open_)
        return p;
    const gfx::Rectf l  = liftedRect(c);
    const float      x0 = std::min(p.x, l.x), y0 = std::min(p.y, l.y);
    const float      x1 = std::max(p.x + p.w, l.x + l.w);
    const float      y1 = std::max(p.y + p.h, l.y + l.h);
    return gfx::Rectf{x0, y0, x1 - x0, y1 - y0};
}

// Hopfälld och inne visar gruppen inga barn — Tab går inte in. Svaret
// kräver gruppens yta, alltså ett öppet fönster; utan är gruppen fristående.
bool RibbonGroup::showsChildren() const
{
    const AppWindow* f = appWindow();
    if (open_ || !f || !f->isOpen())
        return true;
    return !isCollapsed(behaviorCtx());
}

gfx::Rectf RibbonGroup::clipRect(const Ctx& c) const
{
    return childArea(c);
}

// `c` är VERKTYGETS Ctx: `c.area` är gruppens innehållsyta (fysisk), och
// nivån läses ur dess bredd.
gfx::Rectf RibbonGroup::placeChild(const Widget& child, const Ctx& c) const
{
    const int nivå = levelFor(c, c.area.w / c.scale);
    if (nivå == kCollapsed)
        return gfx::Rectf{c.area.x, c.area.y, 0.0f, 0.0f};   // hopfälld och inne
    const Utlägg u = layout(c, nivå);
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
//   HOPFÄLLD   en knapp i gruppens yta — flikradens platta vid hover och
//              medan den är ute, bilden över rubriken i `text` och en ▾ under;
//              UTFÄLLD under sig fältets yta (`Ribbon::drawSurface`) med en
//              ram i linjens färg och rubriken (och startaren) nederst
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

    const float lx = b.x + b.w - Draw::penWidth(c, Pen{linje, m.borderWidth});
    if (isCollapsed(c)) {
        const gfx::Rectf k = Draw::inset(b, m.ribbonGroupPadY);
        tabrow::drawButtonPlate(c, k, hovered() && hotButton_, open_, på);
        const float pil = m.toolArrowW;
        Draw::content(c, {k.x, k.y, k.w, std::max(0.0f, k.h - pil)}, buttonContent(c));
        const float g  = m.toolArrowGlyph;
        const float gh = m.toolArrowGlyphH;
        Draw::chevron(c,
                      {k.x + (k.w - g) / 2.0f, k.y + k.h - pil + (pil - gh) / 2.0f, g, gh},
                      Dir::Down, Pen{på ? col.text : col.textDim, m.borderWidth});
        Draw::line(c, lx, b.y + m.ribbonGroupPadY, lx, b.y + b.h - m.ribbonGroupPadY,
                   Pen{linje, m.borderWidth});
        if (!open_)
            return;
        // Utfällningen: fältets yta med en ram, rubriken nederst.
        const gfx::Rectf f = flyoutLocal(c, c.box);
        Ribbon::drawSurface(c, f, på);
        Draw::frame(c, f, 0.0f, Pen{linje, m.borderWidth});
        gfx::Rectf ft = titleRect(c, f);
        if (launcher_)
            ft.w = std::max(0.0f, ft.w - ft.h);
        Draw::textElided(c, ft, text(), col.textDim, Align::Center);
        if (launcher_)
            drawLauncher(c, launcherRect(c, f));
        return;
    }

    gfx::Rectf t = titleRect(c, b);
    if (launcher_)
        t.w = std::max(0.0f, t.w - t.h);
    Draw::textElided(c, t, text(), col.textDim, Align::Center);

    Draw::line(c, lx, b.y + m.ribbonGroupPadY, lx, b.y + b.h - m.ribbonGroupPadY,
               Pen{linje, m.borderWidth});

    if (launcher_)
        drawLauncher(c, launcherRect(c, b));
}

// Startaren: flikradens platta och en pil snett nedåt höger, ritad med två
// streck och en hake.
void RibbonGroup::drawLauncher(const Ctx& c, const gfx::Rectf& k) const
{
    const auto&      m    = *c.style;
    const bool       på   = isEnabled();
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

// TRYCKET: startaren börjar en knapptryckning; den hopfällda gruppens knapp
// fäller ut eller in direkt (dropdownens regel).
void RibbonGroup::mouseDown(const Ctx& c, float mx, float my)
{
    pressLauncher_ = launcherAt(c, mx, my);
    pressStill_    = pressLauncher_;
    if (pressLauncher_) {
        invalidate();
        return;
    }
    if (isEnabled() && isCollapsed(c) && resolve(c).contains(mx, my))
        setOpen(!open_);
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
    const bool het  = launcherAt(c, mx, my);
    const bool knpp = isCollapsed(c) && resolve(c).contains(mx, my);
    if (het == hotLauncher_ && knpp == hotButton_)
        return;
    hotLauncher_ = het;
    hotButton_   = knpp;
    invalidate();
}

// ---------------------------------------------------------- utfällningen
//
// Den hopfällda gruppen LYFTS medan den är ute (`setLifted`) — utan glidning:
// den står under sin knapp som en rullgardins lista. Lämna-prövningen är
// fältets (src/overlay_watch.h), och högst en grupp i fliken är ute.

void RibbonGroup::openFlyout()
{
    const AppWindow* f = appWindow();
    if (f && f->isOpen() && isCollapsed(behaviorCtx()))
        setOpen(true);
}

void RibbonGroup::closeFlyout()
{
    setOpen(false);
}

void RibbonGroup::setOpen(bool on)
{
    if (open_ == on)
        return;
    if (on)   // en annan utfälld grupp i fliken fälls in
        if (Widget* p = parent())
            for (Widget* ch : p->children())
                if (auto* g = dynamic_cast<RibbonGroup*>(ch); g && g != this)
                    g->closeFlyout();
    const bool fokusInne = !on && detail::holdsFocus(*this);
    open_                = on;
    setLifted(on);
    if (fokusInne)   // fokus i verktygen går till närmaste fokuserbara förfader
        for (Widget* p = parent(); p; p = p->parent())
            if (p->focusable()) {
                p->focus();
                break;
            }
    const AppWindow* f = appWindow();
    detail::syncLeaveTimer(leaveTimer_, watching(), f ? f->style().ribbonHideDelayMs : 0);
    invalidate();
}

// Gruppen syns i ett öppet fönster: varje förfader synlig och visar sina barn
// (en ovald flik gör det inte).
bool RibbonGroup::watching() const
{
    const AppWindow* f = appWindow();
    if (!open_ || !f || !f->isOpen() || f->isHidden())
        return false;
    for (const Widget* w = this; w; w = w->parent()) {
        if (!w->isVisible())
            return false;
        if (w->parent() && !w->parent()->showsChildren())
            return false;
    }
    return true;
}

void RibbonGroup::leaveCheck()
{
    if (!watching()) {
        setOpen(false);
        return;
    }
    if (pointerOver() || detail::holdsFocus(*this) || detail::pressIn(*this) ||
        subtreeHasOpenPopup(*this) || menuPresentationHostedIn(*this))
        return;
    setOpen(false);
}

bool RibbonGroup::pointerOver() const
{
    const AppWindow*                 f = appWindow();
    const std::optional<gfx::Pointf> p =
        f ? f->mousePosition() : std::optional<gfx::Pointf>{};
    return p && liftedRect(behaviorCtx()).contains(p->x, p->y);
}

// Varje bild: en utfällning som inte längre hör till en hopfälld, synlig grupp
// (fönstret blev bredare, fliken byttes) fälls in.
void RibbonGroup::frameStep()
{
    if (!open_)
        return;
    const AppWindow* f = appWindow();
    if (!watching() || !f || !isCollapsed(behaviorCtx()))
        setOpen(false);
}

void RibbonGroup::shownChanged()
{
    const AppWindow* f = appWindow();
    detail::syncLeaveTimer(leaveTimer_, watching(), f ? f->style().ribbonHideDelayMs : 0);
}

bool RibbonGroup::descendantKeyDown(gfx::Key k, std::uint32_t mods)
{
    if (k != gfx::Key::Escape || mods != 0 || !open_)
        return false;
    setOpen(false);
    return true;
}

} // namespace glaze

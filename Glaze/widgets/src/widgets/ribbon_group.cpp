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
#include "glaze/strings.h"
#include "glaze/widgets/ribbon.h"
#include "glaze/widgets/tool_button.h"

namespace glaze {

// Registrerar typnamnet i widget-registret — hela widgeten bor här.
GLAZE_REGISTER_WIDGET("ribbongroup", RibbonGroup)

RibbonGroup::RibbonGroup(TrText t) : text_(std::move(t))
{
    leaveTimer_.onTick = [this] { leaveCheck(); };
}

namespace {

// Fältet gruppen står i (flikens förälder), eller nullptr fristående.
const Ribbon* bandFör(const Widget& g)
{
    const Widget* flik = g.parent();
    return flik ? dynamic_cast<const Ribbon*>(flik->parent()) : nullptr;
}

// Fältets KOMPAKTA form, eller Tabs när fältet inte är kompakt.
RibbonMinimizeForm kompakt(const Widget& g)
{
    const Ribbon* b = bandFör(g);
    return b && b->isCompact() ? b->minimizeForm() : RibbonMinimizeForm::Tabs;
}

// En utfällning som fälldes in med fokus i sina verktyg: fokus går till
// närmaste fokuserbara förfader (fältet), aldrig kvar i en bortklippt yta.
void fokusUppåt(Widget& g)
{
    for (Widget* p = g.parent(); p; p = p->parent())
        if (p->focusable()) {
            p->focus();
            return;
        }
}

} // namespace

// ---------------------------------------------------------- tillståndet

void RibbonGroup::setImg(ImageSource img)
{
    img_ = std::move(img);
    invalidate();
    relayoutSiblings();   // knappens bredd kan följa bilden
}

void RibbonGroup::setExpanderStart(Widget& start)
{
    if (expStart_ == &start)
        return;
    expStart_ = &start;
    // En knappnål satt FÖRE startbarnet (`.glazeui`s ordning: settrarna,
    // trädbygget, sedan startbarnet) lyfter gruppen först nu.
    syncLift();
    syncLeave();
    invalidate();
    relayoutSiblings();   // gruppens bredd följer verktygen som står kvar
}

bool RibbonGroup::hasExpander() const
{
    if (!expStart_)
        return false;
    for (const Widget* ch : children())
        if (ch == expStart_)
            return true;
    return false;   // satt före `adopt` — gäller när barnet kommer
}

void RibbonGroup::setExpanderPinned(bool on)
{
    if (expPinned_ == on)
        return;
    expPinned_ = on;
    syncLift();
    syncLeave();
    invalidate();
}

void RibbonGroup::openExpander()
{
    if (!hasExpander() || expOpen_)
        return;
    expOpen_ = true;
    syncLift();
    syncLeave();
    invalidate();
}

void RibbonGroup::closeExpander()
{
    if (!expOpen_ && !expPinned_)
        return;
    const bool fokusInne = detail::holdsFocus(*this);
    expOpen_             = false;
    expPinned_           = false;
    syncLift();
    syncLeave();
    if (fokusInne)
        fokusUppåt(*this);
    invalidate();
}

// Står barnet i utfällningen — startbarnet och allt efter det i barnordning?
bool RibbonGroup::inSlide(const Widget* child) const
{
    if (!expStart_)
        return false;
    bool efter = false;
    for (const Widget* ch : children()) {
        if (ch == expStart_)
            efter = true;
        if (ch == child)
            return efter;
    }
    return false;
}

// Gruppen lyfts medan någon av utfällningarna är ute (eller fäst).
void RibbonGroup::syncLift()
{
    setLifted(open_ || (hasExpander() && (expOpen_ || expPinned_)));
}

void RibbonGroup::syncLeave()
{
    const AppWindow* f = appWindow();
    detail::syncLeaveTimer(leaveTimer_, watching(), f ? f->style().ribbonHideDelayMs : 0);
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
    if (key == "expanderPinned") {
        setExpanderPinned(propparse::parseBool(value));
        return true;
    }
    return Widget::setProp(key, value);   // basen SIST — konventionen
}

// Ett barn som tas bort tar sin storlek med sig — pekaren jämförs aldrig mer.
// Var det utfällningens startbarn finns utfällningen inte längre.
void RibbonGroup::childRemoved(Widget& child)
{
    sizes_.erase(std::remove_if(sizes_.begin(), sizes_.end(),
                                [&](const auto& p) { return p.first == &child; }),
                 sizes_.end());
    if (expStart_ == &child) {
        expStart_  = nullptr;
        expOpen_   = false;
        expPinned_ = false;
        syncLift();
        syncLeave();
    }
}

// Startbarnet satt FÖRE `adopt`: utfällningen finns från och med nu, så en
// redan satt knappnål lyfter gruppen.
void RibbonGroup::childAdded(Widget& child)
{
    if (&child == expStart_) {
        syncLift();
        syncLeave();
    }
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
        if (!ch->isVisible() || inSlide(ch))
            continue;   // fler verktyg står i utfällningen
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

// FLER VERKTYG: vänsterställda rader. En verktygsknapp i Small-form står
// bredvid den förra så länge den ryms (luckan `toolGap`, verktygsfältets);
// en annan kontroll tar en egen rad över hela bredden.
RibbonGroup::Utlägg RibbonGroup::slideLayout(const Ctx& c, float bredd) const
{
    const auto& m   = *c.style;
    const float rad = m.ribbonRowH;
    Utlägg      u;
    float       x = 0.0f, y = 0.0f;
    bool        påRad = false;   // en rad med knappar är påbörjad
    for (const Widget* ch : children()) {
        if (!ch->isVisible() || !inSlide(ch))
            continue;
        if (dynamic_cast<const ToolButton*>(ch)) {
            const gfx::Sizef e = itemExtent(c, *ch, RibbonSize::Small);
            if (påRad && x + e.w > bredd) {
                y += rad;
                x = 0.0f;
            }
            u.platser.push_back({ch, {x, y, e.w, rad}, RibbonSize::Small});
            x += e.w + m.toolGap;
            påRad = true;
            continue;
        }
        if (påRad) {
            y += rad;
            x     = 0.0f;
            påRad = false;
        }
        u.platser.push_back({ch, {0.0f, y, bredd, rad}, RibbonSize::Medium});
        y += rad;
    }
    if (påRad)
        y += rad;
    u.w = bredd;
    u.h = y;
    return u;
}

// Gruppens yttre bredd: kolumnerna och luften, minst rubriken (och startaren).
// AXELREGELN: en SATT bredd vinner på varje nivå — gruppen kollapsar då inte,
// och verktygen ritas i den största form som ryms i den.
float RibbonGroup::widthAt(const Ctx& c, int level) const
{
    const auto&              m    = *c.style;
    const RibbonMinimizeForm form = kompakt(*this);
    if (level >= kCollapsed && form != RibbonMinimizeForm::Tabs) {
        // DET KOMPAKTA FÄLTET: rubriken med ▾, i knappformen med den lilla
        // bilden före — en satt bredd gäller inte där.
        float w = Draw::measure(c, text()).w + m.toolArrowW + 2.0f * m.toolButtonPadX;
        if (form == RibbonMinimizeForm::Buttons)
            w += m.iconFallback + m.iconGap;
        return w + 2.0f * m.ribbonGroupPadX;
    }
    if (width > 0.0f)
        return width;
    if (level >= kCollapsed) {
        // KNAPPEN: bilden över rubriken, minst ett stort verktygs bredd.
        const gfx::Sizef ct = Draw::measure(c, buttonContent(c));
        return std::max(m.ribbonLargeMinW, ct.w + 2.0f * m.toolButtonPadX) +
               2.0f * m.ribbonGroupPadX;
    }
    const float rubrik = Draw::measure(c, text()).w + 2.0f * m.ribbonGroupPadX +
                         (launcher_ ? m.ribbonTitleH : 0.0f) +
                         (hasExpander() ? m.toolArrowW : 0.0f);
    return std::max(layout(c, level).w + 2.0f * m.ribbonGroupPadX, rubrik);
}

// NIVÅN UR BREDDEN — den minsta nivå vars bredd (kolumnerna, minst rubriken)
// ryms i innehållets bredd (en halv px marginal mot avrundningen). Fliken ger gruppen exakt bredden för
// den nivå den valt, och den tar bara ett steg som gör gruppen smalare, så
// svaret blir samma nivå. Ryms ingen är gruppen HOPFÄLLD — utom med en satt
// bredd, som aldrig kollapsar (verktygen står då i sin minsta form).
int RibbonGroup::levelFor(const Ctx& c, float innerW) const
{
    // Utan satt bredd räknas nivån med FLIKENS mått — `widthAt`, där rubriken
    // är ett golv — så en grupp med smala verktyg och en bred rubrik som fliken
    // gjort till en knapp också läser sig som en knapp.
    const float luft = 2.0f * c.style->ribbonGroupPadX;
    for (int l = 0; l < kLevels; ++l) {
        const float w = width > 0.0f ? layout(c, l).w : widthAt(c, l) - luft;
        if (w <= innerW + 0.5f)
            return l;
    }
    return width > 0.0f ? kLevels - 1 : kCollapsed;
}

bool RibbonGroup::isCollapsed(const Ctx& c) const
{
    if (kompakt(*this) != RibbonMinimizeForm::Tabs)
        return true;   // fältet minimerat till rubriker eller knappar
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
                                  (launcher_ ? m.ribbonTitleH : 0.0f) +
                                  (hasExpander() ? m.toolArrowW : 0.0f));
    const float vänster = (c.area.x - r.x) / s;             // flikens vänsterkant
    const float höger   = (c.area.x + c.area.w - r.x) / s;  // och högerkant
    float       x       = 0.0f;
    if (x + fw > höger)
        x = std::max(vänster, höger - fw);
    // Under knappen, i gruppens FULLA höjd — knappen i det kompakta fältet är
    // lägre än gruppen.
    const float hel = 2.0f * m.ribbonGroupPadY + 3.0f * m.ribbonRowH + m.ribbonTitleH;
    return gfx::Rectf{x, r.h / s, fw, hel};
}

// GRUPPENS RAM: dess yta, eller den hopfällda gruppens utfällning; tom när
// den hopfällda gruppen är inne (då finns ingen rubrikrad med ▾).
gfx::Rectf RibbonGroup::boxLocal(const Ctx& c, const gfx::Rectf& r) const
{
    if (!isCollapsed(c))
        return Draw::bounds(c, r);
    return open_ ? flyoutLocal(c, r) : gfx::Rectf{};
}

// FLER VERKTYGS utfällning: från ramens rubrikrad och nedåt — luften,
// verktygens rader och rubrikraden (med knappnålen) nederst.
gfx::Rectf RibbonGroup::slideLocal(const Ctx& c, const gfx::Rectf& r) const
{
    const auto&      m     = *c.style;
    const gfx::Rectf g     = boxLocal(c, r);
    const float      bredd = std::max(0.0f, g.w - 2.0f * m.ribbonGroupPadX);
    return gfx::Rectf{g.x, g.y + g.h - m.ribbonTitleH, g.w,
                      2.0f * m.ribbonGroupPadY + slideLayout(c, bredd).h +
                          m.ribbonTitleH};
}

bool RibbonGroup::slideShown(const Ctx& c) const
{
    return hasExpander() && (expOpen_ || expPinned_) && boxLocal(c, resolve(c)).w > 0.0f;
}

// ▾: rubrikraden utom startarens kvadrat — och i utfällningens rad utom
// knappnålens.
gfx::Rectf RibbonGroup::moreRect(const Ctx& c, const gfx::Rectf& box, bool nål) const
{
    gfx::Rectf t = titleRect(c, box);
    if (launcher_)
        t.w = std::max(0.0f, t.w - t.h);
    if (nål) {
        t.x += t.h;
        t.w = std::max(0.0f, t.w - t.h);
    }
    return t;
}

// Knappnålen: en kvadrat lika hög som rubrikraden nederst till vänster.
gfx::Rectf RibbonGroup::pinRect(const Ctx& c, const gfx::Rectf& slide) const
{
    const float h = c.style->ribbonTitleH;
    return Draw::inset(gfx::Rectf{slide.x, slide.y + slide.h - h, h, h},
                       c.style->ribbonGroupPadY);
}

bool RibbonGroup::moreAt(const Ctx& c, float mx, float my) const
{
    if (!hasExpander())
        return false;
    const gfx::Rectf r   = resolve(c);
    const gfx::Rectf box = boxLocal(c, r);
    if (box.w <= 0.0f)
        return false;
    // Utfälld står rubrikraden nederst i utfällningen.
    const bool       ute = slideShown(c);
    const gfx::Rectf t   = moreRect(c, ute ? slideLocal(c, r) : box, ute);
    return t.contains(Draw::localX(c, r, mx), Draw::localY(c, r, my));
}

bool RibbonGroup::pinAt(const Ctx& c, float mx, float my) const
{
    if (!slideShown(c))
        return false;
    const gfx::Rectf r = resolve(c);
    return pinRect(c, slideLocal(c, r))
        .contains(Draw::localX(c, r, mx), Draw::localY(c, r, my));
}

RibbonSize RibbonGroup::itemSizeFor(const Widget& item, const Ctx& c) const
{
    if (inSlide(&item))   // utfällningens rader: knappar små, annat en rad
        return dynamic_cast<const ToolButton*>(&item) ? RibbonSize::Small
                                                      : RibbonSize::Medium;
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
    if (slideShown(c))
        b = slideLocal(c, r);   // rubrikraden står nederst i utfällningen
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
    gfx::Rectf       u = r;
    if (open_ && isCollapsed(c))
        u = u.united(Draw::project(c, r, flyoutLocal(c, r)));
    if (slideShown(c))
        u = u.united(Draw::project(c, r, slideLocal(c, r)));
    return u;
}

gfx::Rectf RibbonGroup::paintBounds(const Ctx& c) const
{
    const gfx::Rectf p = Widget::paintBounds(c);
    return isLifted() ? p.united(liftedRect(c)) : p;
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

// Klippet: innehållsytan, och utfällningens rader när fler verktyg är ute.
gfx::Rectf RibbonGroup::clipRect(const Ctx& c) const
{
    const gfx::Rectf inne = childArea(c);
    if (!slideShown(c))
        return inne;
    const auto&      m = *c.style;
    const gfx::Rectf r = resolve(c);
    const gfx::Rectf s = slideLocal(c, r);
    const gfx::Rectf rader{s.x + m.ribbonGroupPadX, s.y + m.ribbonGroupPadY,
                           std::max(0.0f, s.w - 2.0f * m.ribbonGroupPadX),
                           std::max(0.0f, s.h - 2.0f * m.ribbonGroupPadY - m.ribbonTitleH)};
    return inne.united(Draw::project(c, r, rader));
}

// `c` är VERKTYGETS Ctx: `c.area` är gruppens innehållsyta (fysisk), och
// nivån läses ur dess bredd.
gfx::Rectf RibbonGroup::placeChild(const Widget& child, const Ctx& c) const
{
    if (inSlide(&child)) {
        // FLER VERKTYG: utfällningens rader, från ramens rubrikrad och nedåt,
        // lika breda som raderna i ramen — bara medan utfällningen är ute och
        // ramen finns.
        const auto& m = *c.style;
        if (!(expOpen_ || expPinned_) || c.area.w <= 0.0f || !child.isVisible())
            return gfx::Rectf{c.area.x, c.area.y, 0.0f, 0.0f};
        // Rubrikraden börjar en luft under ramens tre rader; raderna en luft in.
        const float  y0 = c.area.y + c.area.h + 2.0f * m.ribbonGroupPadY * c.scale;
        const Utlägg u  = slideLayout(c, c.area.w / c.scale);
        for (const Plats& p : u.platser)
            if (p.item == &child)
                return gfx::Rectf{c.area.x + p.r.x * c.scale, y0 + p.r.y * c.scale,
                                  p.r.w * c.scale, p.r.h * c.scale};
        return gfx::Rectf{c.area.x, c.area.y, 0.0f, 0.0f};
    }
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
        const gfx::Rectf         k    = Draw::inset(b, m.ribbonGroupPadY);
        const RibbonMinimizeForm form = kompakt(*this);
        const float              pil  = m.toolArrowW;
        const float              g    = m.toolArrowGlyph;
        const float              gh   = m.toolArrowGlyphH;
        const Pen                pp{på ? col.text : col.textDim, m.borderWidth};
        tabrow::drawButtonPlate(c, k, hovered() && hotButton_, open_, på);
        if (form == RibbonMinimizeForm::Tabs) {
            // Den hopfällda gruppen: bilden över rubriken och ▾ under.
            Draw::content(c, {k.x, k.y, k.w, std::max(0.0f, k.h - pil)}, buttonContent(c));
            Draw::chevron(c,
                          {k.x + (k.w - g) / 2.0f, k.y + k.h - pil + (pil - gh) / 2.0f, g, gh},
                          Dir::Down, pp);
        } else {
            // Det kompakta fältet: [liten bild] rubriken ▾ på en rad.
            Content ct{form == RibbonMinimizeForm::Buttons ? shownImage() : ImageSource{},
                       text(), på ? col.text : col.textDim, ImagePos::Left, m.iconGap,
                       form == RibbonMinimizeForm::Buttons ? m.iconFallback : 0.0f};
            ct.imgEnabled = på;
            Draw::content(c, {k.x, k.y, std::max(0.0f, k.w - pil), k.h}, ct);
            Draw::chevron(c,
                          {k.x + k.w - pil + (pil - g) / 2.0f, k.y + (k.h - gh) / 2.0f, g, gh},
                          Dir::Down, pp);
        }
        Draw::line(c, lx, b.y + m.ribbonGroupPadY, lx, b.y + b.h - m.ribbonGroupPadY,
                   Pen{linje, m.borderWidth});
        if (!open_)
            return;
        // Utfällningen: fältets yta med en ram, rubrikraden nederst.
        const gfx::Rectf f = flyoutLocal(c, c.box);
        Ribbon::drawSurface(c, f, på);
        Draw::frame(c, f, 0.0f, Pen{linje, m.borderWidth});
        drawTitleRow(c, f, false);
        drawSlide(c, linje);
        return;
    }

    drawTitleRow(c, b, false);
    Draw::line(c, lx, b.y + m.ribbonGroupPadY, lx, b.y + b.h - m.ribbonGroupPadY,
               Pen{linje, m.borderWidth});
    drawSlide(c, linje);
}

// RUBRIKRADEN i ramen `box`: rubriken (med ▾ efter sig när gruppen har fler
// verktyg — raden är då en knapp med flikradens platta) och startaren. I
// utfällningens rad (`nål`) står knappnålen först och rubriken utan pil.
void RibbonGroup::drawTitleRow(const Ctx& c, const gfx::Rectf& box, bool nål) const
{
    const auto&      m   = *c.style;
    const auto&      col = c.theme->colors;
    const bool       på  = isEnabled();
    const gfx::Rectf t   = moreRect(c, box, nål);
    if (hasExpander() && nål) {
        tabrow::drawButtonPlate(c, Draw::inset(t, m.ribbonGroupPadY),
                                hovered() && hotMore_, false, på);
        Draw::textElided(c, t, text(), col.textDim, Align::Center);
    } else if (hasExpander()) {
        const bool ute = expOpen_ || expPinned_;
        tabrow::drawButtonPlate(c, Draw::inset(t, m.ribbonGroupPadY),
                                hovered() && hotMore_, ute, på);
        const float      pil = m.toolArrowW;
        const float      tw  = std::min(Draw::measure(c, text()).w,
                                        std::max(0.0f, t.w - pil));
        const float      x0  = t.x + (t.w - tw - pil) / 2.0f;
        Draw::textElided(c, {x0, t.y, tw, t.h}, text(), col.textDim, Align::Left);
        const float g  = m.toolArrowGlyph;
        const float gh = m.toolArrowGlyphH;
        Draw::chevron(c, {x0 + tw + (pil - g) / 2.0f, t.y + (t.h - gh) / 2.0f, g, gh},
                      ute ? Dir::Up : Dir::Down,
                      Pen{tabrow::glyphColor(c, på && hotMore_, på), m.borderWidth});
    } else {
        Draw::textElided(c, t, text(), col.textDim, Align::Center);
    }
    if (launcher_)
        drawLauncher(c, launcherRect(c, box));
}

// FLER VERKTYG: fältets yta med en ram från ramens rubrikrad och nedåt,
// verktygen (barnen) i raderna, och nederst rubrikraden med knappnålen till
// vänster — fäst eller inte.
void RibbonGroup::drawSlide(const Ctx& c, gfx::Color linje) const
{
    if (!slideShown(c))
        return;
    const auto&      m  = *c.style;
    const bool       på = isEnabled();
    const gfx::Rectf s  = slideLocal(c, c.box);
    Ribbon::drawSurface(c, s, på);
    Draw::frame(c, s, 0.0f, Pen{linje, m.borderWidth});
    drawTitleRow(c, s, true);
    const gfx::Rectf k = pinRect(c, s);
    tabrow::drawButtonPlate(c, k, hovered() && hotPin_, false, på);
    Draw::icon(c, k, expPinned_ ? Icon::Pinned : Icon::Unpinned,
               Pen{tabrow::glyphColor(c, på && hotPin_, på), m.borderWidth});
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
    if (!isEnabled())
        return;
    if (pinAt(c, mx, my)) {   // fäst — eller lossa, och den står kvar tills lämnad
        const bool fäst = !expPinned_;
        expOpen_        = true;
        setExpanderPinned(fäst);
        return;
    }
    if (moreAt(c, mx, my)) {   // ▾ — fäst fälls in också
        if (expOpen_ || expPinned_)
            closeExpander();
        else
            openExpander();
        return;
    }
    if (isCollapsed(c) && resolve(c).contains(mx, my))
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
    const bool mer  = moreAt(c, mx, my);
    const bool nål  = pinAt(c, mx, my);
    const bool knpp = !mer && isCollapsed(c) && resolve(c).contains(mx, my);
    if (het == hotLauncher_ && knpp == hotButton_ && mer == hotMore_ && nål == hotPin_)
        return;
    hotLauncher_ = het;
    hotButton_   = knpp;
    hotMore_     = mer;
    hotPin_      = nål;
    invalidate();
}

TrText RibbonGroup::toolTipAt(const Ctx& c, float x, float y) const
{
    if (pinAt(c, x, y))
        return tr(expPinned_ ? str::DockAutoHide : str::DockPin);
    if (moreAt(c, x, y))
        return tr(str::RibbonMore);
    return Widget::toolTipAt(c, x, y);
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
    syncLift();
    if (fokusInne)
        fokusUppåt(*this);
    syncLeave();
    invalidate();
}

namespace {

// Syns gruppen i ett öppet fönster (`AppWindow::shownInTree` — en ovald flik
// visar inte sina barn)?
bool synsIFönster(const Widget& g)
{
    const AppWindow* f = g.appWindow();
    return f && f->isOpen() && !f->isHidden() && AppWindow::shownInTree(g);
}

} // namespace

// Lämna-prövningen går medan en utfällning som INTE är fäst är ute och
// gruppen syns.
bool RibbonGroup::watching() const
{
    return (open_ || (expOpen_ && !expPinned_)) && synsIFönster(*this);
}

void RibbonGroup::leaveCheck()
{
    if (watching() &&
        (pointerOver() || detail::holdsFocus(*this) || detail::pressIn(*this) ||
         subtreeHasOpenPopup(*this) || menuPresentationHostedIn(*this)))
        return;
    if (expOpen_ && !expPinned_) {
        expOpen_ = false;
        syncLift();
        syncLeave();   // `setOpen` nedan återvänder direkt när gruppen inte är ute
        invalidate();
    }
    setOpen(false);   // också prövningens timer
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
    if (!open_ && !(expOpen_ && !expPinned_))
        return;
    const bool syns = synsIFönster(*this);
    if (open_ && (!syns || !isCollapsed(behaviorCtx())))
        setOpen(false);
    if (expOpen_ && !expPinned_ && !syns) {
        const bool fokusInne = detail::holdsFocus(*this);
        expOpen_             = false;
        syncLift();
        syncLeave();
        if (fokusInne)   // som den hopfällda gruppens infällning
            fokusUppåt(*this);
        invalidate();
    }
}

void RibbonGroup::shownChanged()
{
    syncLeave();
}

// Escape: fler verktyg som inte är fästa fälls in först, sedan den hopfällda
// gruppens utfällning.
bool RibbonGroup::descendantKeyDown(gfx::Key k, std::uint32_t mods)
{
    if (k != gfx::Key::Escape || mods != 0)
        return false;
    if (expOpen_ && !expPinned_) {
        closeExpander();
        return true;
    }
    if (!open_)
        return false;
    setOpen(false);
    return true;
}

} // namespace glaze

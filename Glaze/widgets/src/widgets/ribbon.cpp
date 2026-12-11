// Ribbon — MENYFLIKSFÄLTET: flikraden (flikradens regler, `../tab_row.h`),
// ytan under den, minimeringen och valet. Grupperna och verktygen är flikarnas
// och gruppernas. Inga tal och inga färger: måtten är stilens `tab*` och
// `ribbon*`, färgerna temats.

#include "glaze/widgets/ribbon.h"

#include <algorithm>

#include <gfx/platform.h>

#include "../menu_query.h"
#include "../overlay_watch.h"
#include "../prop_parse.h"
#include "../tab_row.h"
#include "glaze/app_window.h"
#include "glaze/strings.h"
#include "glaze/widgets/app_icon.h"
#include "glaze/widgets/ribbon_tab.h"

namespace glaze {

// Registrerar typnamnet i widget-registret — hela widgeten bor här.
GLAZE_REGISTER_WIDGET("ribbon", Ribbon)

Ribbon::Ribbon()
{
    dock               = Dock::Top;
    leaveTimer_.onTick = [this] { flyoutCheck(); };
    // Formmenyns ▾ ritas nedtryckt medan menyn är öppen (`formMenu_.isOpen()`
    // i ritningen) — en stängning med Escape eller ett klick utanför ritar om.
    formMenu_.onChainClosed = [this] { invalidate(); };
}

// ---------------------------------------------------------------- flikarna

int Ribbon::tabCount() const
{
    int n = 0;
    for (const Widget* ch : children())
        if (dynamic_cast<const RibbonTab*>(ch))
            ++n;
    return n;
}

RibbonTab* Ribbon::tab(int index) const
{
    int n = 0;
    for (Widget* ch : children())
        if (auto* t = dynamic_cast<RibbonTab*>(ch))
            if (n++ == index)
                return t;
    return nullptr;
}

std::vector<int> Ribbon::visibleTabs() const
{
    std::vector<int> ut;
    int              n = 0;
    for (const Widget* ch : children())
        if (const auto* t = dynamic_cast<const RibbonTab*>(ch)) {
            if (t->isVisible())
                ut.push_back(n);
            ++n;
        }
    return ut;
}

// ---------------------------------------------------------------- valet

void Ribbon::setSelectedIndex(int index)
{
    if (index < 0) {
        gfx::log("Ribbon(%s): setSelectedIndex(%d) — negativt, ingen ändring",
                 name.c_str(), index);
        return;
    }
    if (selectedIndex_ == index)
        return;
    selectedIndex_ = index;
    syncLift();   // en utfälld flik följer valet
    invalidate();
}

// EFFEKTIVT: den lagrade fliken (klampad) om den syns, annars den första som
// syns — en kontextuell flik som göms lämnar valet åt den första.
int Ribbon::selectedIndex() const
{
    const std::vector<int> syns = visibleTabs();
    if (syns.empty())
        return -1;
    const int vald = std::clamp(selectedIndex_, 0, tabCount() - 1);
    return std::find(syns.begin(), syns.end(), vald) != syns.end() ? vald
                                                                   : syns.front();
}

bool Ribbon::showsTab(const RibbonTab& t) const
{
    const bool ute = !minimized_ || isCompact() || flyOpen_ || flyNow_ > 0.0f;
    return ute && t.isVisible() && tab(selectedIndex()) == &t;
}

namespace {

// Står fokus i en flik fältet inte visar? Då går det till fältet — ett fokus
// i en bortklippt yta hade tagit tangenterna utan att synas.
void vaktaFokus(Ribbon& r)
{
    AppWindow* fönster = r.appWindow();
    if (!fönster)
        return;
    const Widget* f = fönster->focusedWidget();
    for (const Widget* p = f ? f->parent() : nullptr; p; p = p->parent())
        if (const auto* t = dynamic_cast<const RibbonTab*>(p))
            if (t->parent() == &r && !r.showsTab(*t)) {
                r.focus();
                return;
            }
}

} // namespace

namespace {

// Grupperna läser fältets form — rita om flikarna och deras grupper.
void ritaOmFlikarna(Ribbon& r)
{
    for (Widget* ch : r.children()) {
        ch->invalidate();
        for (Widget* g : ch->children())
            g->invalidate();
    }
}

} // namespace

void Ribbon::setMinimized(bool on)
{
    if (minimized_ == on)
        return;
    setFlyout(false, false);   // en utfällning hör till det minimerade fältet
    minimized_ = on;
    vaktaFokus(*this);
    ritaOmFlikarna(*this);
    invalidate();
    relayoutSiblings();   // höjden ändrades — syskonen flyttar
}

void Ribbon::setMinimizeForm(RibbonMinimizeForm f)
{
    if (form_ == f)
        return;
    setFlyout(false, false);
    form_ = f;
    if (!minimized_)
        return;   // formen gäller nästa minimering
    vaktaFokus(*this);
    ritaOmFlikarna(*this);
    invalidate();
    relayoutSiblings();   // höjden ändrades
}

void Ribbon::setMinimizeCycle(bool on)
{
    cycle_ = on;
}

// KNAPPENS STEG: helt ↔ formen, eller med växlingen helt → flikar → rubriker →
// knappar → helt (formen står då på flikar inför nästa varv).
void Ribbon::stepMinimize()
{
    if (!cycle_) {
        setMinimized(!minimized_);
        return;
    }
    if (!minimized_) {
        setMinimizeForm(RibbonMinimizeForm::Tabs);
        setMinimized(true);
    } else if (form_ == RibbonMinimizeForm::Tabs) {
        setMinimizeForm(RibbonMinimizeForm::Titles);
    } else if (form_ == RibbonMinimizeForm::Titles) {
        setMinimizeForm(RibbonMinimizeForm::Buttons);
    } else {
        setMinimized(false);
        setMinimizeForm(RibbonMinimizeForm::Tabs);
    }
}

// FORMMENYN: formerna som radioposter (ett val minimerar till formen) och
// växlingen som en kryssruta.
void Ribbon::openFormMenu(const Ctx& c)
{
    formMenu_.items.clear();
    const RibbonMinimizeForm former[] = {RibbonMinimizeForm::Tabs,
                                         RibbonMinimizeForm::Titles,
                                         RibbonMinimizeForm::Buttons};
    const std::uint32_t      texter[] = {str::RibbonToTabs, str::RibbonToTitles,
                                         str::RibbonToButtons};
    for (std::size_t i = 0; i < std::size(former); ++i) {
        const RibbonMinimizeForm f = former[i];
        formMenu_.addRadio(tr(texter[i]), minimized_ && form_ == f).onClick = [this, f] {
            setMinimizeForm(f);
            setMinimized(true);
        };
    }
    formMenu_.addSeparator();
    formMenu_.addCheck(tr(str::RibbonCycle), cycle_).onClick = [this] {
        setMinimizeCycle(!cycle_);
    };
    const gfx::Rectf r = resolve(c);
    formMenu_.popupAtRect(*this, Draw::project(c, r, formArrowRect(c, Draw::bounds(c, r))));
}

// ---------------------------------------------------------------- utfällningen
//
// Fliken LYFTS medan den är ute eller på väg (`syncLift`), och dess lyfta yta
// är den del som glidit fram (`RibbonTab::liftedRect`). Glidningen stegas en
// gång per bild i pump-svansen (`frameStep` → `stepFlyout`), lämna-prövningen
// är en timer som bara går medan utfällningen är öppen och syns — dockningens
// mekanik, src/overlay_watch.h.

void Ribbon::openFlyout()
{
    setFlyout(true, true);
}

void Ribbon::closeFlyout()
{
    setFlyout(false, true);
}

void Ribbon::setFlyout(bool open, bool glide)
{
    if (open && (!minimized_ || isCompact() || selectedIndex() < 0))
        return;   // inget att fälla ut
    const float mål = open ? 1.0f : 0.0f;
    if (flyOpen_ == open && flyNow_ == mål && !flyGlides_)
        return;
    flyOpen_                = open;
    const AppWindow* f      = appWindow();
    const bool       kan    = glide && f && f->isOpen() && !f->isHidden();
    const float      längd  = kan ? detail::glideMs(f->style().ribbonAnimMs, flyNow_, mål)
                                  : 0.0f;
    if (längd > 0.0f) {
        flyFrom_   = flyNow_;
        flyTo_     = mål;
        flyMs_     = längd;
        flyStart_  = gfx::ticksMs();
        flyGlides_ = true;
    } else {
        flyNow_    = mål;
        flyGlides_ = false;
    }
    syncLift();
    if (!flyOpen_ && !flyGlides_)
        vaktaFokus(*this);
    detail::syncLeaveTimer(leaveTimer_, flyoutWatching(),
                           f ? f->style().ribbonHideDelayMs : 0);
    if (RibbonTab* t = tab(selectedIndex()))
        t->invalidate();
    invalidate();
}

void Ribbon::stepFlyout()
{
    if (!flyGlides_)
        return;
    flyGlides_ =
        detail::glideStep(flyFrom_, flyTo_, flyStart_, flyMs_, gfx::ticksMs(), flyNow_);
    syncLift();
    if (RibbonTab* t = tab(selectedIndex()))
        t->invalidate();
    invalidate();
    if (!flyGlides_ && !flyOpen_)
        vaktaFokus(*this);   // fliken är inne — ett fokus där går till fältet
}

// Den valda fliken är LYFT när fältet är minimerat och utfällningen är ute
// eller på väg; alla andra flikar är sänkta.
void Ribbon::syncLift()
{
    const bool ute  = minimized_ && !isCompact() && (flyOpen_ || flyNow_ > 0.0f);
    const int  vald = selectedIndex();
    int        n    = 0;
    for (Widget* ch : children())
        if (auto* t = dynamic_cast<RibbonTab*>(ch)) {
            t->liftFor(ute && n == vald && t->isVisible());
            ++n;
        }
}

bool Ribbon::flyoutWatching() const
{
    const AppWindow* f = appWindow();
    return flyOpen_ && f && f->isOpen() && !f->isHidden() && AppWindow::shownInTree(*this);
}

// LÄMNAR = pekaren utanför raden och utfällningen, inget fokus och inget tryck
// i dem, och ingen öppen popup eller meny i fliken — en rullgardin i en grupp
// är utfällningens egen popup.
void Ribbon::flyoutCheck()
{
    if (!flyoutWatching()) {
        leaveTimer_.stop();
        return;
    }
    const RibbonTab* t = tab(selectedIndex());
    if (!t) {
        setFlyout(false, false);
        return;
    }
    if (pointerOverFlyout() || detail::holdsFocus(*t) || detail::pressIn(*this) ||
        subtreeHasOpenPopup(*t) || menuPresentationHostedIn(*t))
        return;
    setFlyout(false, true);
}

// Pekaren GEOMETRISKT över flikraden, den utfällda fliken eller en utfälld
// grupp i den — `hovered()`
// svarar inte över ett inaktiverat verktyg.
bool Ribbon::pointerOverFlyout() const
{
    const AppWindow*                 f = appWindow();
    const std::optional<gfx::Pointf> p =
        f ? f->mousePosition() : std::optional<gfx::Pointf>{};
    if (!p)
        return false;
    if (resolve(behaviorCtx()).contains(p->x, p->y))
        return true;
    const RibbonTab* t = tab(selectedIndex());
    if (!t)
        return false;
    if (t->resolve(t->behaviorCtx()).contains(p->x, p->y))
        return true;
    // En utfälld grupp i fliken (den hopfällda gruppens utfällning, fler
    // verktyg) hänger UNDER fliken — dess lyfta yta räknas också.
    for (const Widget* ch : t->children())
        if (ch->isLifted() && ch->liftedRect(ch->behaviorCtx()).contains(p->x, p->y))
            return true;
    return false;
}

void Ribbon::frameStep()
{
    if (flyGlides_)
        detail::postStepOnce(*this, stepPosted_, [this] { stepFlyout(); });
}

void Ribbon::shownChanged()
{
    const AppWindow* f = appWindow();
    detail::syncLeaveTimer(leaveTimer_, flyoutWatching(),
                           f ? f->style().ribbonHideDelayMs : 0);
}

void Ribbon::childVisibilityChanged(Widget&)
{
    // En dold utfälld flik: valet går till en annan, och den följer.
    if (flyOpen_ && tab(selectedIndex()) == nullptr)
        setFlyout(false, false);
    syncLift();
}

void Ribbon::childRemoved(Widget& child)
{
    auto* t = dynamic_cast<RibbonTab*>(&child);
    if (!t)
        return;
    // En lyft flik lämnar inte fältet lyft — och var det den UTFÄLLDA fälls
    // utfällningen in, i stället för att följa valet till en flik som visas
    // utan att lyftas.
    const bool utfälld = t->isLifted();
    t->liftFor(false);
    if (utfälld)
        setFlyout(false, false);
    syncLift();
}

bool Ribbon::descendantKeyDown(gfx::Key k, std::uint32_t mods)
{
    if (k != gfx::Key::Escape || mods != 0 || !flyOpen_)
        return false;
    setFlyout(false, true);
    focus();   // fokus lämnar verktygen i utfällningen
    return true;
}

bool Ribbon::setProp(const std::string& key, const std::string& value)
{
    if (key == "selectedIndex") {
        int i = 0;
        if (!propparse::parseInt(value, i))
            return false;
        setSelectedIndex(i);
        return true;
    }
    if (key == "minimized") {
        setMinimized(propparse::parseBool(value));
        return true;
    }
    if (key == "minimizeForm") {
        if (value == "tabs")
            setMinimizeForm(RibbonMinimizeForm::Tabs);
        else if (value == "titles")
            setMinimizeForm(RibbonMinimizeForm::Titles);
        else if (value == "buttons")
            setMinimizeForm(RibbonMinimizeForm::Buttons);
        else
            return false;
        return true;
    }
    if (key == "minimizeCycle") {
        setMinimizeCycle(propparse::parseBool(value));
        return true;
    }
    return Widget::setProp(key, value);   // basen SIST — konventionen
}

// ---------------------------------------------------------------- geometrin

float Ribbon::tabRowHeight(const Ctx& c) const
{
    return c.style->tabHeaderH;
}

float Ribbon::contentH(const Ctx& c) const
{
    const auto& m = *c.style;
    return 2.0f * m.ribbonGroupPadY + 3.0f * m.ribbonRowH + m.ribbonTitleH;
}

// Innehållets höjd SOM DET VISAS: helt, en rad rubriker, en rad knappar eller
// inget (minimerat till flikar).
float Ribbon::shownContentH(const Ctx& c) const
{
    const auto& m = *c.style;
    if (!minimized_)
        return contentH(c);
    switch (form_) {
    case RibbonMinimizeForm::Titles:
        return m.ribbonTitleH + 2.0f * m.ribbonGroupPadY;
    case RibbonMinimizeForm::Buttons:
        return m.ribbonRowH + 2.0f * m.ribbonGroupPadY;
    case RibbonMinimizeForm::Tabs:
    default:
        return 0.0f;
    }
}

namespace {

// Den stora programikonens plats bredvid flikraden: (vänster, höger).
std::pair<float, float> ikonensPlats(const Ribbon& r, const Ctx& c)
{
    const AppWindow* w = r.appWindow();
    if (!w || w->appIcon.rowBeside() != &r)
        return {0.0f, 0.0f};
    const float bredd = w->appIcon.reservedWidth(c, AppIcon::Row::Menu);
    return AppIcon::onRightSide() ? std::pair{0.0f, bredd}
                                  : std::pair{bredd, 0.0f};
}

} // namespace

gfx::Rectf Ribbon::rowRect(const Ctx& c, const gfx::Rectf& b) const
{
    const auto [v, h] = ikonensPlats(*this, c);
    const float rad   = tabRowHeight(c);
    const float pil   = c.style->toolArrowW;
    return gfx::Rectf{b.x + v, b.y, std::max(0.0f, b.w - v - h - rad - pil), rad};
}

// Formmenyns pil: en remsa `toolArrowW` bred till vänster om knappen.
gfx::Rectf Ribbon::formArrowRect(const Ctx& c, const gfx::Rectf& b) const
{
    const gfx::Rectf k   = minimizeRect(c, b);
    const float      pil = c.style->toolArrowW;
    return gfx::Rectf{k.x - pil, k.y, pil, k.h};
}

bool Ribbon::formArrowAt(const Ctx& c, float mx, float my) const
{
    const gfx::Rectf r = resolve(c);
    return formArrowRect(c, Draw::bounds(c, r))
        .contains(Draw::localX(c, r, mx), Draw::localY(c, r, my));
}

gfx::Rectf Ribbon::minimizeRect(const Ctx& c, const gfx::Rectf& b) const
{
    const auto [v, h] = ikonensPlats(*this, c);
    const float rad   = tabRowHeight(c);
    return gfx::Rectf{b.x + b.w - h - rad, b.y, rad, rad};
}

gfx::Rectf Ribbon::contentRect(const Ctx& c, const gfx::Rectf& b) const
{
    const float rad = tabRowHeight(c);
    return gfx::Rectf{b.x, b.y + rad, b.w, shownContentH(c)};
}

std::vector<gfx::Rectf> Ribbon::tabRects(const Ctx& c, const gfx::Rectf& b) const
{
    const gfx::Rectf       s    = rowRect(c, b);
    const std::vector<int> syns = visibleTabs();
    const int              vald = selectedIndex();
    std::vector<float>     bredd;
    int                    pos = -1;
    for (std::size_t i = 0; i < syns.size(); ++i) {
        const RibbonTab* t = tab(syns[i]);
        bredd.push_back(
            tabrow::naturalWidth(c, s.h, {&t->text(), {}, t->isContextual()}, false));
        if (syns[i] == vald)
            pos = int(i);
    }
    return tabrow::layout(c, s, bredd, tabrow::minWidth(c, s.h, false), pos);
}

int Ribbon::tabAt(const Ctx& c, float mx, float my) const
{
    const gfx::Rectf r  = resolve(c);
    const gfx::Rectf b  = Draw::bounds(c, r);
    const float      lx = Draw::localX(c, r, mx);
    const float      ly = Draw::localY(c, r, my);
    if (!rowRect(c, b).contains(lx, ly))
        return -1;
    const std::vector<gfx::Rectf> rekt = tabRects(c, b);
    const std::vector<int>        syns = visibleTabs();
    for (std::size_t i = 0; i < rekt.size(); ++i)
        if (rekt[i].contains(lx, ly))
            return syns[i];
    return -1;
}

bool Ribbon::minimizeAt(const Ctx& c, float mx, float my) const
{
    const gfx::Rectf r = resolve(c);
    return minimizeRect(c, Draw::bounds(c, r))
        .contains(Draw::localX(c, r, mx), Draw::localY(c, r, my));
}

// `c` är FLIKENS Ctx: `c.area` är fältets yta (fysisk). Den visade fliken får
// innehållet under flikraden, de andra en tom yta där.
gfx::Rectf Ribbon::placeChild(const Widget& child, const Ctx& c) const
{
    const float y = c.area.y + tabRowHeight(c) * c.scale;
    if (const auto* t = dynamic_cast<const RibbonTab*>(&child); t && showsTab(*t)) {
        // Minimerat till flikar står den utfällda fliken i full höjd under
        // raden; annars i innehållets höjd som det visas.
        const bool  utfälld = minimized_ && !isCompact();
        const float h       = utfälld ? contentH(c) : shownContentH(c);
        return gfx::Rectf{c.area.x, y, c.area.w, h * c.scale};
    }
    return gfx::Rectf{c.area.x, y, 0.0f, 0.0f};
}

gfx::Rectf Ribbon::clipRect(const Ctx& c) const
{
    return resolve(c);
}

gfx::Sizef Ribbon::contentSize(const Ctx& c) const
{
    switch (c.ui) {
    case UI::Slate:
    default: {
        // AXELREGELN: höjden är flikraden och (utfällt) gruppernas höjd;
        // AUTO-bredden flikarnas naturliga bredder och knappen.
        const float rad = tabRowHeight(c);
        gfx::Sizef  s{width, height};
        if (s.h <= 0.0f)
            s.h = rad + shownContentH(c);
        if (s.w <= 0.0f) {
            float w = c.style->tabGap + rad + c.style->toolArrowW;
            for (int i : visibleTabs()) {
                const RibbonTab* t = tab(i);
                w += tabrow::naturalWidth(c, rad, {&t->text(), {}, false}, false) +
                     c.style->tabGap;
            }
            s.w = w;
        }
        return s;
    }
    }
}

// ---------------------------------------------------------------- ritningen
//
// Flikarna är flikradens (`tabrow::drawTabs` — formen per familj och den
// kontextuella flikens rubrik i `accent`). Fältets eget: innehållets yta
// `panel` med en hårlinje nederst, linjen under flikraden — i Slate och Glaze
// ÖPPEN under den valda fliken, som flikkontrollens ram — och
// minimeringsknappen (flikradens platta, pilen upp för att minimera och ned
// för att fälla ut).
//
//   SLATE   linjerna `border`
//   GLAZE   linjerna `buttonBorder`, flikarnas familjeform
//   CAD     flikraden i `titlebar` som namnlisten och ingen linje under den;
//           den valda fliken en platta i ytans färg (`windowBg`)
//   minimerat  ingen yta och ingen vald flik — bara raden och dess linje;
//              UTFÄLLD är fliken vald, och ytan ritas av den lyfta fliken
//   inaktiv    linjerna `border`, rubrikerna `textDim`
//   fokus      ingen ring — den valda fliken är markeringen
namespace {

// Familjens linjefärg — under flikraden och nederst i innehållets yta.
gfx::Color linjeFärg(const Ctx& c, bool på)
{
    const auto& col = c.theme->colors;
    switch (c.ui) {
    case UI::Cad:
    case UI::Glaze:
        return på ? col.buttonBorder : col.border;
    case UI::Slate:
    default:
        return col.border;
    }
}

} // namespace

// INNEHÅLLETS YTA: Slate och Glaze `panel`, Cad fönstrets yta (`windowBg` —
// i Cad står gruppernas verktyg på samma yta som paletterna och fälten är
// ljusare än den), och en hårlinje nederst. Delad med den utfällda fliken.
void Ribbon::drawSurface(const Ctx& c, const gfx::Rectf& inne, bool på)
{
    const auto&      col  = c.theme->colors;
    const gfx::Color l    = linjeFärg(c, på);
    const float      lw   = Draw::penWidth(c, Pen{l, c.style->borderWidth});
    gfx::Color       fyll = col.panel;
    switch (c.ui) {
    case UI::Cad:
        fyll = col.windowBg;
        break;
    case UI::Glaze:
    case UI::Slate:
    default:
        break;
    }
    Draw::rect(c, inne, 0.0f, fyll);
    Draw::rect(c, {inne.x, inne.y + inne.h - lw, inne.w, lw}, 0.0f, l);
}

void Ribbon::draw(const Ctx& c)
{
    const gfx::Rectf b   = c.bounds();
    const auto&      m   = *c.style;
    const bool       på  = isEnabled();
    const float      rad = tabRowHeight(c);

    const gfx::Color linje = linjeFärg(c, på);
    bool             lucka = true;    // linjen öppen under den valda fliken
    bool             chrome = false;  // flikraden i namnlistens färg, den valda en platta
    switch (c.ui) {
    // CAD — flikraden är chrome i `titlebar`, ihop med namnlisten ovanför, och
    // den valda fliken en platta i innehållets yta som går ihop med den; ingen
    // linje mellan raden och innehållet (färgskiftet är gränsen).
    case UI::Cad:
        lucka  = false;
        chrome = true;
        break;
    case UI::Glaze:
    case UI::Slate:
    default:
        break;
    }
    const float lw = Draw::penWidth(c, Pen{linje, m.borderWidth});
    if (chrome)
        Draw::rect(c, {b.x, b.y, b.w, rad}, 0.0f, c.theme->colors.titlebar);

    const std::vector<gfx::Rectf> rekt = tabRects(c, b);
    const std::vector<int>        syns = visibleTabs();
    const int vald = minimized_ && !isCompact() && !flyOpen_ ? -1 : selectedIndex();
    int                           pos  = -1;
    for (std::size_t i = 0; i < syns.size(); ++i)
        if (syns[i] == vald)
            pos = int(i);

    const bool yta = !minimized_ || isCompact();
    if (yta)
        drawSurface(c, contentRect(c, b), på);
    // Linjen under flikraden — överst i innehållet, eller i radens nederkant
    // när fältet är minimerat till flikar. En chrome-rad över innehållet har
    // ingen: raden och innehållet skiljs av färgen.
    const float y = yta ? b.y + rad : b.y + rad - lw;
    if (!(chrome && yta)) {
        if (lucka && pos >= 0) {
            const gfx::Rectf& t  = rekt[std::size_t(pos)];
            const float       x0 = t.x + lw, x1 = t.x + t.w - lw;
            Draw::rect(c, {b.x, y, std::max(0.0f, x0 - b.x), lw}, 0.0f, linje);
            Draw::rect(c, {x1, y, std::max(0.0f, b.x + b.w - x1), lw}, 0.0f, linje);
        } else {
            Draw::rect(c, {b.x, y, b.w, lw}, 0.0f, linje);
        }
    }

    std::vector<tabrow::Tab> innehåll;
    for (int i : syns) {
        const RibbonTab* t = tab(i);
        innehåll.push_back({&t->text(), {}, t->isContextual()});
    }
    int hover = -1;
    for (std::size_t i = 0; i < syns.size(); ++i)
        if (syns[i] == hoverTab_)
            hover = int(i);
    tabrow::State st;
    st.selected = pos;
    st.hover    = hover;
    st.enabled  = på;
    st.hovered  = hovered();
    st.pressed  = pressed();
    st.raisedSelected = chrome;
    tabrow::drawTabs(c, rowRect(c, b), rekt, innehåll, st);

    const gfx::Rectf k    = Draw::inset(minimizeRect(c, b), m.tabCloseInset);
    const bool       het  = hovered() && hoverMin_;
    const bool       nere = pressed() && pressMin_ && pressStill_;
    tabrow::drawButtonPlate(c, k, het, nere, på);
    const float g  = m.toolArrowGlyph;
    const float gh = m.toolArrowGlyphH;
    Draw::chevron(c, {k.x + (k.w - g) / 2.0f, k.y + (k.h - gh) / 2.0f, g, gh},
                  minimized_ ? Dir::Down : Dir::Up,
                  Pen{tabrow::glyphColor(c, på && het, på), m.borderWidth});

    // Formmenyns pil: flikradens platta vid hover och medan menyn är öppen.
    const gfx::Rectf a    = Draw::inset(formArrowRect(c, b), m.tabCloseInset);
    const bool       aHet = hovered() && hoverArrow_;
    tabrow::drawButtonPlate(c, a, aHet, formMenu_.isOpen(), på);
    const float acx = a.x + a.w / 2.0f, acy = a.y + a.h / 2.0f;
    Draw::chevron(c, {acx - m.chevronW, acy - m.chevronH, 2.0f * m.chevronW, 2.0f * m.chevronH},
                  Dir::Down, Pen{tabrow::glyphColor(c, på && aHet, på), m.borderWidth});
}

// ---------------------------------------------------------------- beteendet

bool Ribbon::selectFromUser(int index)
{
    if (index < 0 || index >= tabCount() || index == selectedIndex())
        return false;
    selectedIndex_ = index;
    syncLift();   // en utfälld flik följer valet
    vaktaFokus(*this);
    invalidate();
    fireEvent(onChange);
    return true;
}

// Pilarna och Home/End bland de SYNLIGA flikarna, stannar i kanten. Alt är
// menyernas och appens.
bool Ribbon::keyDown(gfx::Key k, std::uint32_t mods)
{
    if (k == gfx::Key::Escape && mods == 0 && flyOpen_) {
        setFlyout(false, true);
        return true;
    }
    const std::vector<int> syns = visibleTabs();
    if (syns.empty() || mods != 0)
        return false;
    const int pos =
        int(std::find(syns.begin(), syns.end(), selectedIndex()) - syns.begin());
    const int sist = int(syns.size()) - 1;
    int       mål  = pos;
    switch (k) {
    case gfx::Key::Left:  mål = std::max(pos - 1, 0); break;
    case gfx::Key::Right: mål = std::min(pos + 1, sist); break;
    case gfx::Key::Home:  mål = 0; break;
    case gfx::Key::End:   mål = sist; break;
    default:
        return false;
    }
    selectFromUser(syns[std::size_t(mål)]);
    return true;   // också i kanten — tangenten är fältets
}

// TRYCKET: minimeringsknappen börjar en knapptryckning; en flik väljs direkt
// — och i det minimerade fältet fälls den ut OVANPÅ innehållet (ett tryck på
// den utfällda fäller in den).
void Ribbon::mouseDown(const Ctx& c, float mx, float my)
{
    pressMin_   = minimizeAt(c, mx, my);
    pressStill_ = pressMin_;
    if (pressMin_) {
        invalidate();
        return;
    }
    if (formArrowAt(c, mx, my)) {
        if (formMenu_.isOpen())
            formMenu_.close();
        else
            openFormMenu(c);
        invalidate();
        return;
    }
    const int t = tabAt(c, mx, my);
    if (t < 0)
        return;
    if (minimized_ && flyOpen_ && t == selectedIndex()) {
        setFlyout(false, true);
        return;
    }
    const HandlerGuard vakt(*this);
    selectFromUser(t);
    if (!vakt.ok())
        return;   // handlern rev fältet
    if (minimized_ && !isCompact())
        setFlyout(true, true);
}

void Ribbon::mouseDrag(const Ctx& c, float mx, float my)
{
    if (!pressMin_)
        return;
    const bool kvar = minimizeAt(c, mx, my);
    if (kvar == pressStill_)
        return;
    pressStill_ = kvar;
    invalidate();
}

bool Ribbon::mouseUp(const Ctx& c, float mx, float my)
{
    const bool tryckt = pressMin_;
    pressMin_         = false;
    pressStill_       = false;
    if (!tryckt)
        return false;
    invalidate();
    if (isEnabled() && minimizeAt(c, mx, my))
        stepMinimize();
    return false;
}

// Dubbelklick på en flik växlar minimeringen — en utfällning som trycken
// öppnade och stängde följer inte med.
void Ribbon::mouseDoubleClick(const Ctx& c, float mx, float my)
{
    if (isEnabled() && tabAt(c, mx, my) >= 0)
        setMinimized(!minimized_);
}

void Ribbon::mouseMove(const Ctx& c, float mx, float my)
{
    const int  t = tabAt(c, mx, my);
    const bool k = minimizeAt(c, mx, my);
    const bool a = formArrowAt(c, mx, my);
    if (t == hoverTab_ && k == hoverMin_ && a == hoverArrow_)
        return;
    hoverTab_   = t;
    hoverMin_   = k;
    hoverArrow_ = a;
    invalidate();
}

TrText Ribbon::toolTipAt(const Ctx& c, float x, float y) const
{
    if (minimizeAt(c, x, y))
        return tr(minimized_ ? str::RibbonExpand : str::RibbonMinimize);
    return Widget::toolTipAt(c, x, y);
}

} // namespace glaze

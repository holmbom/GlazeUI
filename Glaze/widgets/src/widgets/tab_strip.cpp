// TabStrip — FLIKREMSAN. Flikarnas geometri och ritning är FLIKRADENS
// (`../tab_row.h`, delade med TabControl); HÄR står remsans eget: datan, valet,
// baslinjen mot innehållet, `+`-knappen och musens och tangenternas vägar.
// Inga tal och inga färger: måtten är stilens `tab*`, färgerna temats.

#include "glaze/widgets/tab_strip.h"

#include <algorithm>

#include <gfx/platform.h>

#include "glaze/app_window.h"
#include "glaze/language.h"
#include "glaze/strings.h"

#include "../prop_parse.h"
#include "../tab_row.h"

namespace glaze {

// Registrerar typnamnet i widget-registret — hela widgeten bor här.
GLAZE_REGISTER_WIDGET("tabstrip", TabStrip)

// Flikmenyn stängdes (ett val, Escape, ett klick utanför) — ☰ släpps. Bara när
// INGEN kedja lever (verktygsknappens regel: en gammal kedja som rivs när en ny
// öppnas får inte släcka den nya).
TabStrip::TabStrip()
{
    listMenu_.onChainClosed = [this] {
        if (listOpen_ && !listMenu_.isOpen()) {
            listOpen_ = false;
            invalidate();
        }
    };
}

namespace {

const TrText& tomText()
{
    static const TrText tom;
    return tom;
}

} // namespace

// ---------------------------------------------------- KOLLEKTIONSVOKABULÄREN
// Varje ändring kan ändra remsans AUTO-bredd, så syskonen läggs om.

void TabStrip::addTab(TrText text, ImageSource img)
{
    tabs_.push_back({std::move(text), std::move(img)});
    invalidate();
    relayoutSiblings();
}

void TabStrip::setTab(int index, TrText text, ImageSource img)
{
    if (index < 0 || index >= tabCount()) {
        gfx::log("TabStrip(%s): setTab(%d) utanför 0..%d — ingen ändring",
                 name.c_str(), index, tabCount() - 1);
        return;
    }
    tabs_[std::size_t(index)] = {std::move(text), std::move(img)};
    invalidate();
    relayoutSiblings();
}

void TabStrip::setTabs(std::vector<Tab> tabs)
{
    tabs_ = std::move(tabs);
    hoverTab_ = hoverClose_ = pressClose_ = -1;
    invalidate();
    relayoutSiblings();
}

// Valet FÖLJER FLIKEN: en flik före den valda flyttar talet ett steg, och en
// borttagen vald flik lämnar valet åt grannen till höger (läsningen klampar
// den sista till vänster). Inget event — det är appens borttagning.
void TabStrip::removeTab(int index)
{
    if (index < 0 || index >= tabCount()) {
        gfx::log("TabStrip(%s): removeTab(%d) utanför 0..%d — ingen ändring",
                 name.c_str(), index, tabCount() - 1);
        return;
    }
    if (index < selectedIndex())
        selectedIndex_ = selectedIndex() - 1;
    else
        selectedIndex_ = selectedIndex();
    tabs_.erase(tabs_.begin() + index);
    hoverTab_ = hoverClose_ = pressClose_ = -1;
    invalidate();
    relayoutSiblings();
}

const std::string& TabStrip::tabText(int index) const
{
    return tabTextToken(index).str();
}

const TrText& TabStrip::tabTextToken(int index) const
{
    return index >= 0 && index < tabCount() ? tabs_[std::size_t(index)].text
                                            : tomText();
}

ImageSource TabStrip::tabImg(int index) const
{
    return index >= 0 && index < tabCount() ? tabs_[std::size_t(index)].img
                                            : ImageSource{};
}

// ---------------------------------------------------------------- valet

void TabStrip::setSelectedIndex(int index)
{
    if (index < 0) {
        gfx::log("TabStrip(%s): setSelectedIndex(%d) — negativt, ingen ändring",
                 name.c_str(), index);
        return;
    }
    if (selectedIndex_ == index)
        return;
    selectedIndex_ = index;
    invalidate();
}

int TabStrip::selectedIndex() const
{
    return tabs_.empty() ? -1 : std::clamp(selectedIndex_, 0, tabCount() - 1);
}

void TabStrip::setClosable(bool on)
{
    if (closable_ == on)
        return;
    closable_ = on;
    invalidate();
    relayoutSiblings();
}

void TabStrip::setShowAddButton(bool on)
{
    if (addButton_ == on)
        return;
    addButton_ = on;
    invalidate();
    relayoutSiblings();
}

void TabStrip::setShowListButton(bool on)
{
    if (listButton_ == on)
        return;
    listButton_ = on;
    if (!on)
        closeListMenu();
    invalidate();
    relayoutSiblings();
}

void TabStrip::enabledChanged()
{
    if (!isEnabled())
        closeListMenu();
}

// Liggande ↔ stående byter remsans AUTO-mått, så syskonen läggs om.
void TabStrip::setAlignment(Alignment a)
{
    if (alignment_ == a)
        return;
    alignment_ = a;
    invalidate();
    relayoutSiblings();
}

bool TabStrip::setProp(const std::string& key, const std::string& value)
{
    if (key == "selectedIndex") {
        int i = 0;
        if (!propparse::parseInt(value, i))
            return false;
        setSelectedIndex(i);
        return true;
    }
    if (key == "closable") {
        setClosable(propparse::parseBool(value));
        return true;
    }
    if (key == "showAddButton") {
        setShowAddButton(propparse::parseBool(value));
        return true;
    }
    if (key == "showListButton") {
        setShowListButton(propparse::parseBool(value));
        return true;
    }
    if (key == "alignment") {
        if (value == "top")
            setAlignment(Alignment::Top);
        else if (value == "bottom")
            setAlignment(Alignment::Bottom);
        else if (value == "left")
            setAlignment(Alignment::Left);
        else if (value == "right")
            setAlignment(Alignment::Right);
        else
            return false;
        return true;
    }
    return Widget::setProp(key, value);   // basen SIST — konventionen
}

// ---------------------------------------------------------------- geometrin

bool TabStrip::vertical() const
{
    return alignment_ == Alignment::Left || alignment_ == Alignment::Right;
}

gfx::Rectf TabStrip::rowRect(const Ctx&, const gfx::Rectf& b) const
{
    return tabrow::tabArea(b, listButton_, addButton_, vertical());
}

std::vector<gfx::Rectf> TabStrip::tabRects(const Ctx& c,
                                           const gfx::Rectf& b) const
{
    const gfx::Rectf   s     = rowRect(c, b);
    const bool         stå   = vertical();
    const float        tjock = stå ? s.w : s.h;
    std::vector<float> bredd;
    bredd.reserve(tabs_.size());
    for (const Tab& t : tabs_)
        bredd.push_back(tabrow::naturalWidth(c, tjock, {&t.text.str(), t.img},
                                             closable_, !stå));
    return tabrow::layout(c, s, bredd,
                          tabrow::minWidth(c, tjock, closable_, !stå),
                          selectedIndex(), stå);
}


int TabStrip::tabAt(const Ctx& c, float mx, float my) const
{
    const gfx::Rectf r  = resolve(c);
    const gfx::Rectf b  = Draw::bounds(c, r);
    const float      lx = Draw::localX(c, r, mx);
    const float      ly = Draw::localY(c, r, my);
    if (!rowRect(c, b).contains(lx, ly))
        return -1;   // också en flik som förskjutits ut ur raden
    const std::vector<gfx::Rectf> tabs = tabRects(c, b);
    for (std::size_t i = 0; i < tabs.size(); ++i)
        if (tabs[i].contains(lx, ly))
            return int(i);
    return -1;
}

int TabStrip::closeAt(const Ctx& c, float mx, float my) const
{
    if (!closable_)
        return -1;
    const int t = tabAt(c, mx, my);
    if (t < 0)
        return -1;
    const gfx::Rectf r = resolve(c);
    const gfx::Rectf k = tabrow::closeRect(
        c, tabRects(c, Draw::bounds(c, r))[std::size_t(t)], vertical());
    return k.contains(Draw::localX(c, r, mx), Draw::localY(c, r, my)) ? t : -1;
}

bool TabStrip::addAt(const Ctx& c, float mx, float my) const
{
    if (!addButton_)
        return false;
    const gfx::Rectf r = resolve(c);
    const gfx::Rectf b = Draw::bounds(c, r);
    return tabrow::addRect(c, b, tabRects(c, b), listButton_, addButton_, vertical())
        .contains(Draw::localX(c, r, mx), Draw::localY(c, r, my));
}

bool TabStrip::listAt(const Ctx& c, float mx, float my) const
{
    if (!listButton_)
        return false;
    const gfx::Rectf r = resolve(c);
    return tabrow::listRect(Draw::bounds(c, r), true, vertical())
        .contains(Draw::localX(c, r, mx), Draw::localY(c, r, my));
}

TrText TabStrip::toolTipAt(const Ctx& c, float x, float y) const
{
    if (listAt(c, x, y))
        return tr(str::AllTabs);
    return Widget::toolTipAt(c, x, y);
}

gfx::Sizef TabStrip::contentSize(const Ctx& c) const
{
    switch (c.ui) {
    case UI::Slate:
    default: {
        // AXELREGELN: tjockleken är flikradens (`tabHeaderH`), AUTO-längden
        // flikarnas naturliga bredder med luckorna och `+`-knappen — liggande
        // höjd × bredd, stående bredd × höjd.
        gfx::Sizef  s{width, height};
        const float h   = c.style->tabHeaderH;
        const bool  stå = vertical();
        float&      tjock = stå ? s.w : s.h;
        float&      längd = stå ? s.h : s.w;
        if (tjock <= 0.0f)
            tjock = h;
        if (längd <= 0.0f) {
            float w = c.style->tabGap;
            for (const Tab& t : tabs_)
                w += tabrow::naturalWidth(c, h, {&t.text.str(), t.img},
                                          closable_, !stå) +
                     c.style->tabGap;
            längd = w + (addButton_ ? h : 0.0f) + (listButton_ ? h : 0.0f);
        }
        return s;
    }
    }
}

// ---------------------------------------------------------------- ritningen
//
// Flikarna är flikradens (`tabrow::drawTabs`, tabellen i tab_row.cpp). Remsans
// eget är BASLINJEN mot innehållet — på den sida där innehållet står — och `+`.
//
//   SLATE   baslinjen `border`; den valda flikens yta `panel` täcker den under
//           fliken, så fliken öppnar sig mot innehållet
//   GLAZE   samma med familjens bestämda kant (`buttonBorder`)
//   CAD     baslinjen `buttonBorder` hel; den valda flikens accentstreck står
//           på den. LIGGANDE är flikarna dokumentflikar i den sneda formen
//           (stilens `tabSlant`): raden fylld med `titlebar`
//           (`tabrow::drawRowSurface`) och ingen baslinje
//   `+`     verktygsknappens platta tänd och tryckt, tecknet `Draw::plus` i
//           stängknappens storlek (`tabCloseGlyph`)
//
//   inaktiv  baslinjen `border`, tecknen `border`
//   fokus    ingen ring — den valda fliken är markeringen
void TabStrip::draw(const Ctx& c)
{
    const gfx::Rectf              b    = c.bounds();
    const auto&                   m    = *c.style;
    const auto&                   col  = c.theme->colors;
    const bool                    på   = isEnabled();
    const std::vector<gfx::Rectf> tabs = tabRects(c, b);

    gfx::Color linjeFärg = col.border;
    switch (c.ui) {
    case UI::Glaze:
    case UI::Cad:
        linjeFärg = på ? col.buttonBorder : col.border;
        break;
    case UI::Slate:
    default:
        break;
    }
    // Baslinjen på INNEHÅLLETS sida.
    const float      linje = Draw::penWidth(c, Pen{linjeFärg, m.borderWidth});
    tabrow::Side     sida  = tabrow::Side::Below;
    gfx::Rectf       bas{b.x, b.y + b.h - linje, b.w, linje};
    switch (alignment_) {
    case Alignment::Bottom:
        sida = tabrow::Side::Above;
        bas  = {b.x, b.y, b.w, linje};
        break;
    case Alignment::Left:
        sida = tabrow::Side::Right;
        bas  = {b.x + b.w - linje, b.y, linje, b.h};
        break;
    case Alignment::Right:
        sida = tabrow::Side::Left;
        bas  = {b.x, b.y, linje, b.h};
        break;
    case Alignment::Top:
        break;
    }
    const bool dokument = !vertical();
    tabrow::drawRowSurface(c, b, dokument);
    if (!tabrow::slantedRow(c, dokument))
        Draw::rect(c, bas, 0.0f, linjeFärg);

    std::vector<tabrow::Tab> innehåll;
    innehåll.reserve(tabs_.size());
    for (const Tab& t : tabs_)
        innehåll.push_back({&t.text.str(), t.img});
    tabrow::State st;
    st.selected   = selectedIndex();
    st.hover      = hoverTab_;
    st.hoverClose = hoverClose_;
    st.pressClose = pressClose_;
    st.pressStill = pressStill_;
    st.enabled    = på;
    st.hovered    = hovered();
    st.pressed    = pressed();
    st.closable   = closable_;
    st.side       = sida;
    st.document   = dokument;
    tabrow::drawTabs(c, rowRect(c, b), tabs, innehåll, st);

    if (addButton_)
        tabrow::drawAddButton(c,
                              tabrow::addRect(c, b, tabs, listButton_, true, vertical()),
                              hovered() && hoverAdd_,
                              pressed() && pressAdd_ && pressStill_, på);
    if (listButton_)
        tabrow::drawListButton(c, tabrow::listRect(b, true, vertical()),
                               hovered() && hoverList_, listOpen_ && på, på);
}

// ---------------------------------------------------------------- beteendet

int TabStrip::cycled(int dir) const
{
    const int n = tabCount();
    return n == 0 ? -1 : ((selectedIndex() + dir) % n + n) % n;
}

// ANVÄNDARVÄGEN — tillståndet och omritningen först, handlern SIST (en
// handler får ta bort fliken den just fick).
bool TabStrip::selectFromUser(int index)
{
    if (index < 0 || index >= tabCount() || index == selectedIndex())
        return false;
    selectedIndex_ = index;
    invalidate();
    fireEvent(onChange);
    return true;
}

// Pilarna stannar i kanten, Ctrl-varianterna går runt om (flikkontrollens
// tabell); en stående remsa tar också Upp och Ner. Alt är menyernas och appens.
bool TabStrip::keyDown(gfx::Key k, std::uint32_t mods)
{
    const int n = tabCount();
    if (n == 0 || (mods & gfx::kModAlt))
        return false;
    const bool ctrl  = (mods & gfx::kModCtrl) != 0;
    const bool shift = (mods & gfx::kModShift) != 0;
    const int  sel   = selectedIndex();
    int        mål   = -1;
    switch (k) {
    case gfx::Key::Tab:
        if (!ctrl)
            return false;   // en vanlig Tab är fokusvandringens
        mål = cycled(shift ? -1 : 1);
        break;
    case gfx::Key::PageDown:
    case gfx::Key::PageUp:
        if (!ctrl)
            return false;
        mål = cycled(k == gfx::Key::PageDown ? 1 : -1);
        break;
    case gfx::Key::Up:
        if (!vertical())
            return false;
        [[fallthrough]];
    case gfx::Key::Left:  mål = std::max(sel - 1, 0); break;
    case gfx::Key::Down:
        if (!vertical())
            return false;
        [[fallthrough]];
    case gfx::Key::Right: mål = std::min(sel + 1, n - 1); break;
    case gfx::Key::Home:  mål = 0; break;
    case gfx::Key::End:   mål = n - 1; break;
    default:
        return false;
    }
    selectFromUser(mål);
    return true;   // också i kanten — tangenten är remsans
}

// FLIKMENYN — byggs vid varje öppning ur flikarna (radioposter, den valda
// markerad, med flikens bild), och ett val är ett användarbyte. Posternas
// sender är remsan, och en handler som river den rör inget efteråt (menyns
// egen vakt).
void TabStrip::openListMenu(const Ctx& c)
{
    if (listOpen_ || !isEnabled() || tabs_.empty() || !appWindow() ||
        !appWindow()->isOpen())
        return;
    listMenu_.items.clear();
    const int sel = selectedIndex();
    for (int i = 0; i < tabCount(); ++i) {
        MenuItem& post = listMenu_.addRadio(tabs_[std::size_t(i)].text, i == sel);
        post.icon      = tabs_[std::size_t(i)].img;
        post.onClick   = [this, i] { selectFromUser(i); };
    }
    const gfx::Rectf   r = resolve(c);
    const HandlerGuard vakt(*this);
    listOpen_ = true;   // FÖRE öppningen — en gammal kedja stängs synkront
    listMenu_.popupAtRect(
        *this,
        Draw::project(c, r, tabrow::listRect(Draw::bounds(c, r), true, vertical())));
    if (!vakt.ok())
        return;   // öppningen stängde andra popuper, och en handler rev oss
    if (!listMenu_.isOpen())
        listOpen_ = false;
    invalidate();
}

void TabStrip::closeListMenu()
{
    if (!listOpen_)
        return;
    listMenu_.close();   // uppskjutet
    listOpen_ = false;
    invalidate();
}

// TRYCKET — ☰ öppnar flikmenyn (och stänger en öppen: menyradens toggle), på
// en knapp börjar det en knapptryckning (fliken väljs inte), på en flik väljer
// det fliken direkt.
void TabStrip::mouseDown(const Ctx& c, float mx, float my)
{
    if (listAt(c, mx, my)) {
        if (listOpen_)
            closeListMenu();
        else if (isEnabled())
            openListMenu(c);
        return;
    }
    pressAdd_   = addAt(c, mx, my);
    pressClose_ = pressAdd_ ? -1 : closeAt(c, mx, my);
    pressStill_ = pressAdd_ || pressClose_ >= 0;
    if (pressStill_) {
        invalidate();
        return;
    }
    const int t = tabAt(c, mx, my);
    if (t >= 0)
        selectFromUser(t);
}

void TabStrip::mouseDrag(const Ctx& c, float mx, float my)
{
    if (!pressAdd_ && pressClose_ < 0)
        return;
    const bool kvar = pressAdd_ ? addAt(c, mx, my)
                                : closeAt(c, mx, my) == pressClose_;
    if (kvar == pressStill_)
        return;   // regel 1: ingen ändring, ingen omritning
    pressStill_ = kvar;
    invalidate();
}

// SLÄPPET — knappens klick när trycket släpps över SAMMA knapp (dra bort för
// att ångra). Remsan ändrar inga flikar själv: appen gör det i handlern.
bool TabStrip::mouseUp(const Ctx& c, float mx, float my)
{
    const int  stäng = pressClose_;
    const bool ny    = pressAdd_;
    pressClose_      = -1;
    pressAdd_        = false;
    pressStill_      = false;
    if (stäng < 0 && !ny)
        return false;
    invalidate();
    if (!isEnabled())
        return false;
    if (ny) {
        if (!addAt(c, mx, my) || !onAdd)
            return false;
        fireEvent(onAdd);
        return true;
    }
    if (closeAt(c, mx, my) != stäng || !onTabClose)
        return false;
    TabCloseArgs e;
    e.index = stäng;
    fireEvent(onTabClose, e);
    return true;   // en handler körde — AppWindow ritar om allt
}

// Hovern tänder en flik, en stängknapp och `+` — omritning bara vid en ändring.
void TabStrip::mouseMove(const Ctx& c, float mx, float my)
{
    const int  t = tabAt(c, mx, my);
    const int  k = closeAt(c, mx, my);
    const bool a = addAt(c, mx, my);
    const bool l = listAt(c, mx, my);
    if (t == hoverTab_ && k == hoverClose_ && a == hoverAdd_ && l == hoverList_)
        return;
    hoverTab_   = t;
    hoverClose_ = k;
    hoverAdd_   = a;
    hoverList_  = l;
    invalidate();
}

} // namespace glaze

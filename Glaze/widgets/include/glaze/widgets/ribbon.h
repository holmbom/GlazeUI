#pragma once
#include <vector>

#include "glaze/draw.h"

// Ribbon — MENYFLIKSFÄLTET (CAD_UI steg 6; AutoCADs och Offices ribbon). En
// FLIKRAD överst och den valda flikens GRUPPER under den. Flikarna
// (`RibbonTab`) är RIKTIGA BARN i adopt-ordning, grupperna (`RibbonGroup`)
// deras barn och verktygen gruppernas — så hela fältet uttrycks i `.glazeui`
// med trädbyggets `adopt`, settrar och vanliga `onClick`, och previewn utför
// det med registret. MÖNSTER: widgeten ritar SIG SJÄLV — ytan, flikraden och
// minimeringsknappen — med switch (c.ui) i src/widgets/ribbon.cpp; flikarna
// ritas av FLIKRADEN (src/tab_row.h), delad med TabControl och TabStrip.
//
// FLIKARNA. Fältet äger VALET (`setSelectedIndex`, lagrat som det sätts och
// läst EFFEKTIVT: den valda om den syns, annars den första synliga, −1 utan),
// fliken äger sin SYNLIGHET (en kontextuell flik visas och göms av appen). Den
// valda flikens grupper får innehållsytan; en ovald flik får en tom yta och
// klipper sina grupper, och Tab går inte in i den.
//
// MINIMERAT (`setMinimized`) är fältet bara flikraden — knappen längst till
// höger i raden och ett dubbelklick på en flik växlar, och ett tryck på en
// flik i det minimerade fältet fäller ut det igen. Höjden ändras, så syskonen
// flyttar (`relayoutSiblings`). SKRIVEN GRÄNS: AutoCADs utfällning OVANPÅ
// ritytan (fältet minimerat, en grupp hopfälld till en knapp) finns inte än —
// den kräver ett lager i fönstret ovanför syskonen.
//
// ANVÄNDAREN byter flik med ett tryck och, med fältet i fokus, Vänster/Höger
// och Home/End (stannar i kanten) — ETT tabbstopp, `onChange` en gång per
// byte, aldrig av sättaren.
//
// HÖJDEN är flikraden (`tabHeaderH`) plus gruppernas (`ribbonGroupPadY`, tre
// `ribbonRowH` och `ribbonTitleH`) — samma för varje flik, som AutoCADs. Den
// STORA PROGRAMIKONEN (`AppIcon::setLarge`) står bredvid flikraden när fältet
// är dockat överst, och raden lämnar plats för den.

namespace glaze {

class RibbonTab;

class Ribbon : public Widget {
public:
    Ribbon() { dock = Dock::Top; }

    // Flikarna — barnen som är `RibbonTab`, i adopt-ordning.
    int        tabCount() const;
    RibbonTab* tab(int index) const;

    // VALET — index bland flikarna (också de dolda). Negativt ⇒ logg + no-op.
    void setSelectedIndex(int index);
    int  selectedIndex() const;

    void setMinimized(bool on);
    bool isMinimized() const { return minimized_; }

    // ANVÄNDAREN bytte flik (den nya ur sender).
    Handler<ChangeArgs> onChange;

    bool focusable() const override { return true; }

    // setProp-egenskaper: selectedIndex, minimized.
    bool setProp(const std::string& key, const std::string& value) override;

    // Containerkrokarna — fältet PLACERAR den valda fliken och klipper.
    bool       placesChildren() const override { return true; }
    gfx::Rectf placeChild(const Widget& child, const Ctx& c) const override;
    bool       clipsChildren() const override { return true; }
    gfx::Rectf clipRect(const Ctx& c) const override;

    // Visar fältet fliken `t`s grupper? (Vald, synlig, fältet inte minimerat.)
    bool showsTab(const RibbonTab& t) const;
    // Flikradens höjd i logiska px — den stora programikonens rad.
    float tabRowHeight(const Ctx& c) const;

    // Minimeringsknappens tooltip; annars fältets egen.
    TrText toolTipAt(const Ctx& c, float x, float y) const override;

protected:
    gfx::Sizef contentSize(const Ctx& c) const override;
    void       draw(const Ctx& c) override;
    bool       keyDown(gfx::Key k, std::uint32_t mods) override;
    void       mouseDown(const Ctx& c, float mx, float my) override;
    void       mouseDrag(const Ctx& c, float mx, float my) override;
    bool       mouseUp(const Ctx& c, float mx, float my) override;
    void       mouseMove(const Ctx& c, float mx, float my) override;
    void       mouseDoubleClick(const Ctx& c, float mx, float my) override;

    // ANVÄNDARENS byte — den ENDA vägen som fyrar `onChange`.
    bool selectFromUser(int index);

private:
    // Flikarnas index (bland flikarna) som SYNS, i ordning.
    std::vector<int> visibleTabs() const;

    // GEOMETRIN i widget-lokala LOGISKA px ur ytan `b`:
    //   flikraden    överst, `tabHeaderH`, minus den stora ikonens plats och
    //                minimeringsknappens kvadrat
    //   innehållet   under raden: gruppernas höjd (tom när minimerat)
    float                   contentH(const Ctx& c) const;
    gfx::Rectf              rowRect(const Ctx& c, const gfx::Rectf& b) const;
    gfx::Rectf              minimizeRect(const Ctx& c, const gfx::Rectf& b) const;
    gfx::Rectf              contentRect(const Ctx& c, const gfx::Rectf& b) const;
    std::vector<gfx::Rectf> tabRects(const Ctx& c, const gfx::Rectf& b) const;

    // TRÄFF i fysiska px: fliken (index bland flikarna, −1), knappen.
    int  tabAt(const Ctx& c, float mx, float my) const;
    bool minimizeAt(const Ctx& c, float mx, float my) const;

    int  selectedIndex_ = 0;
    bool minimized_     = false;
    int  hoverTab_      = -1;      // fliken pekaren står över (index bland flikarna)
    bool hoverMin_      = false;
    bool pressMin_      = false;
    bool pressStill_    = false;
    // Trycket som FÄLLDE UT ett minimerat fält börjar en följd vars
    // dubbelklick inte minimerar igen: 2 vid utfällningen, ett steg ned per
    // tryck — dubbelklicket kommer efter det andra trycket.
    int fälldUt_ = 0;
};

} // namespace glaze

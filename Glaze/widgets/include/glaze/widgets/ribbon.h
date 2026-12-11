#pragma once
#include <cstdint>
#include <vector>

#include "glaze/draw.h"
#include "glaze/menu.h"
#include "glaze/timer.h"

// Ribbon — MENYFLIKSFÄLTET (CAD_UI steg 6; ritprogrammens ribbon). En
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
// höger i raden och ett dubbelklick på en flik växlar. Höjden ändras, så
// syskonen flyttar (`relayoutSiblings`).
//
// UTFÄLLNINGEN: ett tryck på en flik i det MINIMERADE fältet fäller ut fliken
// OVANPÅ innehållet under fältet — fliken LYFTS (`Widget::setLifted`), så den
// ritas över ritytan utan att något flyttar — och den glider fram
// (`Style::ribbonAnimMs`). Ett tryck på samma flik fäller in den, en annan
// flik byter. Den fälls in när pekaren, fokus, ett tryck och popuperna alla
// lämnat raden och utfällningen (en lämna-prövning var
// `Style::ribbonHideDelayMs`, dockningens mekanik i src/overlay_watch.h), med
// Escape inifrån och när fältet fälls ut eller minimeras. Utfällningen är ett
// DRIFTTILLSTÅND: den sparas inte och fyrar inget utöver flikbytets `onChange`.
// `openFlyout()`/`closeFlyout()` gör samma sak från koden.
//
// MINIMERINGENS FORM (`setMinimizeForm`): vad det minimerade fältet visar —
// `Tabs` bara flikraden (förval, med utfällningen ovan), `Titles` gruppernas
// rubriker i en rad under flikarna och `Buttons` grupperna som små knappar.
// I de två KOMPAKTA formerna är varje grupp en knapp som fäller ut gruppen
// under sig (den hopfällda gruppens utfällning). Knappen längst till höger
// växlar mellan helt och formen — eller, med `setMinimizeCycle(true)`, stegar
// genom alla fyra (helt → flikar → rubriker → knappar → helt) — och den lilla
// ▾ bredvid öppnar en meny med formerna och växlingen.
//
// ANVÄNDAREN byter flik med ett tryck och, med fältet i fokus, Vänster/Höger
// och Home/End (stannar i kanten) — ETT tabbstopp, `onChange` en gång per
// byte, aldrig av sättaren.
//
// HÖJDEN är flikraden (`tabHeaderH`) plus gruppernas (`ribbonGroupPadY`, tre
// `ribbonRowH` och `ribbonTitleH`) — samma för varje flik. Den
// STORA PROGRAMIKONEN (`AppIcon::setLarge`) står bredvid flikraden när fältet
// är dockat överst, och raden lämnar plats för den.

namespace glaze {

class RibbonTab;

// Vad det minimerade fältet visar (se ovan).
enum class RibbonMinimizeForm { Tabs, Titles, Buttons };

class Ribbon : public Widget {
public:
    Ribbon();

    // Flikarna — barnen som är `RibbonTab`, i adopt-ordning.
    int        tabCount() const;
    RibbonTab* tab(int index) const;

    // VALET — index bland flikarna (också de dolda). Negativt ⇒ logg + no-op.
    void setSelectedIndex(int index);
    int  selectedIndex() const;

    void setMinimized(bool on);
    bool isMinimized() const { return minimized_; }

    // UTFÄLLNINGEN av den valda fliken i det minimerade fältet (se ovan). Utan
    // minimering eller utan synlig flik gör `openFlyout` ingenting.
    void  openFlyout();
    void  closeFlyout();
    bool  isFlyoutOpen() const { return flyOpen_; }
    // Hur långt utfällningen glidit fram, 0–1 — fliken lyfter så stor del av
    // sin yta (`RibbonTab::liftedRect`).
    float flyoutFraction() const { return flyNow_; }

    // MINIMERINGENS FORM och VÄXLINGEN (setter-fält); KOMPAKT = minimerat till
    // rubriker eller knappar — grupperna läser det (`RibbonGroup::isCollapsed`).
    void               setMinimizeForm(RibbonMinimizeForm f);
    RibbonMinimizeForm minimizeForm() const { return form_; }
    void               setMinimizeCycle(bool on);
    bool               minimizeCycle() const { return cycle_; }
    bool isCompact() const { return minimized_ && form_ != RibbonMinimizeForm::Tabs; }

    // ANVÄNDAREN bytte flik (den nya ur sender).
    Handler<ChangeArgs> onChange;

    bool focusable() const override { return true; }

    // setProp-egenskaper: selectedIndex, minimized, minimizeForm, minimizeCycle.
    bool setProp(const std::string& key, const std::string& value) override;

    // Containerkrokarna — fältet PLACERAR den valda fliken och klipper.
    bool       placesChildren() const override { return true; }
    gfx::Rectf placeChild(const Widget& child, const Ctx& c) const override;
    bool       clipsChildren() const override { return true; }
    gfx::Rectf clipRect(const Ctx& c) const override;

    // Visar fältet fliken `t`s grupper? (Vald, synlig, fältet inte minimerat
    // eller fliken utfälld.)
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
    // Escape inifrån utfällningen fäller in den.
    bool       descendantKeyDown(gfx::Key k, std::uint32_t mods) override;
    // Glidningens steg postas en gång per bild; lämna-prövningen följer synligheten.
    void       frameStep() override;
    void       shownChanged() override;
    // En flik som döljs eller lämnar fältet: lyftet följer.
    void       childVisibilityChanged(Widget& child) override;
    void       childRemoved(Widget& child) override;

    // ANVÄNDARENS byte — den ENDA vägen som fyrar `onChange`.
    bool selectFromUser(int index);

private:
    friend class RibbonTab;     // ytan (`drawSurface`)
    friend class RibbonGroup;   // den hopfällda gruppens utfällning

    // Fältets innehållsyta i `inne` (widget-lokala logiska px): `panel` och en
    // hårlinje nederst i familjens linjefärg — under den valda fliken och i
    // den utfällda.
    static void drawSurface(const Ctx& c, const gfx::Rectf& inne, bool enabled);

    // UTFÄLLNINGEN: öppna eller stäng, med glidning när fönstret visar fältet
    // och stilen har en längd; fliken lyfts medan den är ute eller på väg.
    void setFlyout(bool open, bool glide);
    void stepFlyout();
    void syncLift();
    bool flyoutWatching() const;
    void flyoutCheck();
    bool pointerOverFlyout() const;
    // Flikarnas index (bland flikarna) som SYNS, i ordning.
    std::vector<int> visibleTabs() const;

    // GEOMETRIN i widget-lokala LOGISKA px ur ytan `b`:
    //   flikraden    överst, `tabHeaderH`, minus den stora ikonens plats,
    //                formmenyns pil och minimeringsknappens kvadrat
    //   innehållet   under raden: gruppernas höjd, i de kompakta formerna en
    //                rad rubriker eller knappar, tom minimerat till flikar
    float                   contentH(const Ctx& c) const;
    float                   shownContentH(const Ctx& c) const;
    gfx::Rectf              rowRect(const Ctx& c, const gfx::Rectf& b) const;
    gfx::Rectf              minimizeRect(const Ctx& c, const gfx::Rectf& b) const;
    gfx::Rectf              formArrowRect(const Ctx& c, const gfx::Rectf& b) const;
    bool                    formArrowAt(const Ctx& c, float mx, float my) const;
    // Knappens steg: helt ↔ formen, eller genom alla fyra med växlingen.
    void                    stepMinimize();
    void                    openFormMenu(const Ctx& c);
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

    // UTFÄLLNINGEN — öppen, och glidningens andel (0 = inne, 1 = ute).
    bool          flyOpen_   = false;
    float         flyFrom_   = 0.0f;
    float         flyTo_     = 0.0f;
    float         flyNow_    = 0.0f;
    float         flyMs_     = 0.0f;
    std::uint64_t flyStart_  = 0;
    bool          flyGlides_ = false;   // en glidning pågår
    bool          stepPosted_ = false;  // ett steg väntar i svansen
    Timer         leaveTimer_;          // lämna-prövningen

    // MINIMERINGENS FORM, växlingen, formmenyns pil och menyn.
    RibbonMinimizeForm form_     = RibbonMinimizeForm::Tabs;
    bool               cycle_    = false;
    bool               hoverArrow_ = false;
    Menu               formMenu_;
};

} // namespace glaze

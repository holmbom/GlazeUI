#pragma once
#include <vector>

#include "glaze/draw.h"
#include "glaze/menu.h"

// TabStrip — FLIKREMSAN (CAD_UI steg 5; filflikar, Modell/Layout-raden). En rad
// flikar UTAN sidor: flikarna är DATA i kollektionsvokabulären, och vad ett
// byte betyder är appens (`onChange`). MÖNSTER: widgeten ritar SIG SJÄLV —
// draw()/contentSize() bor i src/widgets/tab_strip.cpp med switch (c.ui);
// flikarnas geometri och ritning är FLIKRADENS (src/tab_row.h), delade med
// `TabControl`, så de två ser likadana ut och krymper likadant.
//
// SKILLNADEN MOT TabControl är ett beslut: flikkontrollen ÄGER sina sidor
// (riktiga barn, synligheten), remsan äger INGENTING under sig — den står ovanför
// en dokumentyta som appen byter innehåll i, eller under en ritning där
// flikarna är lägen och inte sidor.
//
// FLIKARNA är `Tab { TrText text; ImageSource img; }` — rubriken (literal eller
// `glaze::tr(id)`) och en valfri bild före den. Kollektionsvokabulären:
// `addTab(text[, bild])` · `setTab(index, text[, bild])` (tilldelning — en
// utelämnad bild nollas) · `setTabs({…})` · och `removeTab(index)`. Index
// utanför ⇒ `gfx::log` + no-op.
//
// VALET lagras som det sätts och läses KLAMPAT (−1 utan flikar) — flikkontrollens
// regel, så `setSelectedIndex(1)` före flikarna gäller när de kommer. En
// borttagen VALD flik lämnar valet åt grannen till höger (den sista: vänster).
//
// ANVÄNDAREN väljer med ett tryck (vid TRYCKET, som Windows) och tangenterna
// — Vänster/Höger (stannar i kanten), Home/End, Ctrl+Tab/Ctrl+Shift+Tab och
// Ctrl+PageDown/PageUp (runt om) — och `onChange` fyras EN gång per byte,
// aldrig av sättaren. ETT tabbstopp, ingen fokusring (den valda fliken är
// markeringen, som i flikkontrollen).
//
// STÄNGKNAPPEN (`setClosable`) och NY FLIK-knappen (`setShowAddButton`, ett `+`
// efter flikarna) fyrar `onTabClose` (`TabCloseArgs { index }`) respektive
// `onAdd` när trycket SLÄPPS över samma knapp — remsan tar aldrig bort eller
// lägger till en flik själv. ALLA FLIKAR-knappen (`setShowListButton`, ett ☰
// först i raden) öppnar vid TRYCKET en meny med flikarna, den valda markerad, och
// ett val där är ett användarbyte (`onChange`) — vägen till en flik som raden
// förskjutit ut.
//
// SIDAN (`Alignment`): `Top` = remsan står OVANFÖR sitt innehåll och fliken
// öppnar sig nedåt (filflikar), `Bottom` = UNDER det och fliken öppnar sig uppåt
// (Modell/Layout). Baslinjen mot innehållet ritas på den sidan. `Left` och
// `Right` (CAD_UI steg 8) är STÅENDE flikar — en ritpalett med flikar i kanten:
// remsan står till vänster respektive höger om innehållet, flikarna staplas
// uppifrån, rubriken läses uppifrån och ned och `+` står under den sista; Upp
// och Ner byter flik som Vänster och Höger.
//
// DEN FULLA RADEN: flikarna krymper lika långt mot `tabMinW` (ellips), och räcker
// det inte förskjuts raden så att den VALDA syns hel. Tjockleken är
// `tabHeaderH` (höjden liggande, bredden stående), AUTO-längden flikarnas och
// knappens.

namespace glaze {

class TabStrip : public Widget {
public:
    enum class Alignment { Top, Bottom, Left, Right };

    struct Tab {
        TrText      text;
        ImageSource img{};
    };

    TabStrip();

    // ---- KOLLEKTIONSVOKABULÄREN
    void addTab(TrText text, ImageSource img = {});
    void setTab(int index, TrText text, ImageSource img = {});
    void setTabs(std::vector<Tab> tabs);
    void removeTab(int index);
    int  tabCount() const { return int(tabs_.size()); }
    // Läsvägarna — tom text och ingen bild utanför intervallet.
    const std::string& tabText(int index) const;
    const TrText&      tabTextToken(int index) const;
    ImageSource        tabImg(int index) const;

    // ---- VALET — lagrat som det sätts, läst klampat (−1 utan flikar).
    // Negativt ⇒ logg + no-op. Fyrar aldrig.
    void setSelectedIndex(int index);
    int  selectedIndex() const;

    // ---- KNAPPARNA OCH SIDAN
    void setClosable(bool on);
    bool isClosable() const { return closable_; }
    void setShowAddButton(bool on);
    bool showsAddButton() const { return addButton_; }
    void setShowListButton(bool on);
    bool showsListButton() const { return listButton_; }
    void      setAlignment(Alignment a);
    Alignment alignment() const { return alignment_; }

    // ANVÄNDAREN bytte flik (den nya ur sender), bad att få stänga en (index i
    // args) eller tryckte på `+`.
    Handler<ChangeArgs>   onChange;
    Handler<TabCloseArgs> onTabClose;
    Handler<ClickArgs>    onAdd;

    bool focusable() const override { return true; }

    // setProp-egenskaper: selectedIndex, closable, showAddButton,
    // showListButton, alignment ("top"/"bottom"/"left"/"right"). Flikarna är
    // Call-satser (en lista har ingen textform).
    bool setProp(const std::string& key, const std::string& value) override;

    // ☰-knappens tooltip ("Alla flikar"); resten är basens.
    TrText toolTipAt(const Ctx& c, float x, float y) const override;

protected:
    // Flikmenyn är en popup i mitt delträd (borttagningens deny), och en
    // inaktiverad remsa stänger den.
    bool hasOpenPopup() const override { return listMenu_.isOpen(); }
    void enabledChanged() override;

    gfx::Sizef contentSize(const Ctx& c) const override;
    void       draw(const Ctx& c) override;

    bool keyDown(gfx::Key k, std::uint32_t mods) override;
    void mouseDown(const Ctx& c, float mx, float my) override;
    void mouseDrag(const Ctx& c, float mx, float my) override;
    bool mouseUp(const Ctx& c, float mx, float my) override;
    void mouseMove(const Ctx& c, float mx, float my) override;

    // ANVÄNDARENS byte — den ENDA vägen som fyrar `onChange`.
    bool selectFromUser(int index);

private:
    // GEOMETRIN — EN sanning i widget-lokala LOGISKA px som tar ytan `b`:
    //   flikraden  ytan minus ☰- och `+`-knapparnas kvadrater (när de visas)
    //   flikarna   flikradens regler (src/tab_row.h)
    //   knapparna  ☰ först, `+` direkt efter den sista fliken, aldrig utanför ytan
    // Stående (`Left`/`Right`) gäller samma sak längs höjden.
    bool                    vertical() const;
    gfx::Rectf              rowRect(const Ctx& c, const gfx::Rectf& b) const;
    std::vector<gfx::Rectf> tabRects(const Ctx& c, const gfx::Rectf& b) const;

    // TRÄFF i fysiska fönster-px: fliken, dess stängknapp, `+` och ☰
    // (−1/false = ingen).
    int  tabAt(const Ctx& c, float mx, float my) const;
    int  closeAt(const Ctx& c, float mx, float my) const;
    bool addAt(const Ctx& c, float mx, float my) const;
    bool listAt(const Ctx& c, float mx, float my) const;

    // Nästa eller föregående flik runt om.
    int cycled(int dir) const;

    // FLIKMENYN — byggs vid öppningen, öppnas under ☰ (menyradens toggle).
    void openListMenu(const Ctx& c);
    void closeListMenu();

    std::vector<Tab> tabs_;
    int              selectedIndex_ = 0;
    bool             closable_      = false;
    bool             addButton_     = false;
    bool             listButton_    = false;
    Alignment        alignment_     = Alignment::Top;

    Menu listMenu_;              // ☰-knappens meny
    bool listOpen_  = false;     // ☰ visas intryckt medan den är öppen
    bool hoverList_ = false;     // pekaren står över ☰

    int  hoverTab_   = -1;      // fliken pekaren står över
    int  hoverClose_ = -1;      // fliken vars stängknapp pekaren står över
    bool hoverAdd_   = false;   // pekaren står över `+`
    int  pressClose_ = -1;      // stängknappen trycket började på
    bool pressAdd_   = false;   // trycket började på `+`
    bool pressStill_ = false;   // pekaren står kvar över knappen
};

} // namespace glaze

#pragma once
#include <cstdint>
#include <vector>

#include "glaze/draw.h"
#include "glaze/timer.h"

// RibbonGroup — EN GRUPP i menyfliksfältet (CAD_UI steg 6; namnet
// `Panel` var upptaget). Verktygen är RIKTIGA BARN
// (verktygsknappar, rullgardiner, kryssrutor …), rubriken (`text`) står i en
// rad NEDERST, och en valfri DIALOGSTARTARE (`setDialogLauncher`) står längst
// till höger i den raden och fyrar `onLaunch`. MÖNSTER: widgeten ritar SIG
// SJÄLV — rubriken, startaren och skiljelinjen — med switch (c.ui) i
// src/widgets/ribbon_group.cpp; inga tal, ingen färg.
//
// STORLEKARNA. Varje verktyg har en STORLEK, satt med ett anrop med barnet
// som argument (`dockPanel`s och `setChildAnchor`s form, så den går att
// uttrycka i `.glazeui`):
//   `grupp.setItemSize(linje, glaze::RibbonSize::Large);`
//   Large   en egen kolumn i gruppens fulla höjd: stor ikon (`ribbonLargeIcon`)
//           och texten under (rullgardinens pil under texten)
//   Medium  en rad: liten ikon och texten till höger (förval)
//   Small   en rad: bara ikonen
// Medium- och Small-verktyg står i KOLUMNER om upp till tre rader
// (`ribbonRowH`); ett Large-verktyg avslutar kolumnen före sig. Bara en
// `ToolButton` byter form; ett annat barn (en `Dropdown`) är alltid en rad med
// sitt mätta mått.
//
// KOLLAPSEN är tillståndslös och FÖRÄLDERNS (`RibbonTab`): när flikens grupper
// inte ryms tar fliken ned dem ett STEG i taget från höger — steg 1 gör Large
// till Medium, steg 2 gör allt till Small. Gruppen läser vilket steg den fått
// UR SIN BREDD (`levelFor`): den minsta nivå vars bredd ryms. Verktyget frågar
// gruppen om sin form på samma väg (`itemSizeFor` med verktygets Ctx), så
// placeringen, ritningen och träffen räknar ur samma indata och aldrig ur ett
// sparat tillstånd.
//
// HÖJDEN är fältets: luften (`ribbonGroupPadY`), tre rader och rubrikraden
// (`ribbonTitleH`) — samma i varje grupp. BREDDEN är kolumnernas med luften
// (`ribbonGroupPadX`), minst rubrikens och startarens.
//
// HOPFÄLLD (`kCollapsed`, kollapsens sista steg): ryms inte ens allt Small tar
// fliken ned gruppen till EN KNAPP — gruppens bild (`setImg`, förval det
// första verktygets) över rubriken och en ▾. Ett tryck på knappen fäller ut
// gruppen UNDER sig, ovanpå innehållet (gruppen lyfts, `Widget::setLifted`),
// med verktygen i sin fulla form och rubriken nederst; ett tryck till, Escape,
// en annan grupp som fälls ut och lämna-prövningen (`Style::ribbonHideDelayMs`)
// fäller in den. Utfällningen står under gruppen, klämd mot flikens högerkant.
// En SATT `width` kollapsar aldrig, inte heller till en knapp. Hopfälld och
// infälld visar gruppen inga barn (`showsChildren`), så Tab går inte in.
//
// FLER VERKTYG (`▾`): med `setExpanderStart(barn)` står verktygen från det
// barnet och framåt i barnordning INTE i gruppen utan i en utfällning som
// börjar där gruppens rubrikrad står och fortsätter nedåt, lika bred som
// gruppen. Verktygen står VÄNSTERSTÄLLDA i rader: en verktygsknapp i Small-form
// (bara bilden) bredvid nästa så länge den ryms, en annan kontroll (en rad med
// en bild och en vallista) ensam över hela raden. Rubrikraden (utom startaren)
// får en ▾ och är knappen: ett tryck fäller ut eller in. Utfälld är rubriken
// utfällningens SISTA rad, med en KNAPPNÅL till vänster som fäster den
// (`setExpanderPinned`): fäst står den kvar så länge gruppen syns, annars
// fälls den in av lämna-prövningen och Escape. Utfälld är gruppen lyft. I den
// hopfällda gruppen hänger ▾ i utfällningens rubrikrad, och fler verktyg
// fälls ut därifrån.

namespace glaze {

class ToolButton;

enum class RibbonSize { Large, Medium, Small };

class RibbonGroup : public Widget {
public:
    explicit RibbonGroup(TrText t = {});

    // RUBRIKEN — ett TOKEN som `text` på varje widget.
    void setText(TrText t);
    const std::string& text() const { return text_.str(); }
    const TrText&      textToken() const { return text_; }

    // VERKTYGETS STORLEK — barnet som argument; den får sättas före `adopt`
    // (pekaren jämförs bara, den läses aldrig). Ett barn utan storlek är
    // Medium.
    void       setItemSize(Widget& item, RibbonSize size);
    RibbonSize itemSize(const Widget& item) const;

    // DIALOGSTARTAREN — en liten knapp längst till höger i rubrikraden.
    void setDialogLauncher(bool on);
    bool hasDialogLauncher() const { return launcher_; }

    // ANVÄNDAREN tryckte på dialogstartaren (trycket släppt över den).
    Handler<ClickArgs> onLaunch;

    // FORMEN ett verktyg ritas i JUST NU: storleken efter gruppens nivå, och
    // den läses ur verktygets Ctx (`c.area` är gruppens innehållsyta). Frågan
    // verktygsknappen ställer i sin ritning och träff.
    RibbonSize itemSizeFor(const Widget& item, const Ctx& c) const;

    // GRUPPENS BREDD på en nivå (0 = storlekarna som satta, 1 = Large blir
    // Medium, 2 = allt Small, `kCollapsed` = EN knapp) i logiska px — fliken
    // kollapsar med den.
    float widthAt(const Ctx& c, int level) const;
    static constexpr int kLevels    = 3;         // verktygens tre nivåer
    static constexpr int kCollapsed = kLevels;   // gruppen som en knapp

    // KNAPPENS BILD när gruppen är hopfälld; ogiltig = det första synliga
    // verktygets bild.
    void               setImg(ImageSource img);
    const ImageSource& img() const { return img_; }

    // HOPFÄLLD? Läst ur gruppens bredd i `c` (dess förälders Ctx, som
    // `resolve`): ingen av verktygens nivåer ryms.
    bool isCollapsed(const Ctx& c) const;

    // UTFÄLLNINGEN av den hopfällda gruppen (se ovan). `openFlyout` öppnar
    // bara en grupp som är hopfälld i ett öppet fönster.
    void openFlyout();
    void closeFlyout();
    bool isFlyoutOpen() const { return open_; }

    // FLER VERKTYG (se ovan). Startbarnet får sättas före `adopt` (pekaren
    // jämförs bara) och glöms när barnet tas bort. Knappnålen är ett
    // setter-fält; att fälla ut och in är användarens och kodens.
    void setExpanderStart(Widget& start);
    bool hasExpander() const;
    void setExpanderPinned(bool on);
    bool isExpanderPinned() const { return expPinned_; }
    void openExpander();
    void closeExpander();
    bool isExpanderOpen() const { return expOpen_ || expPinned_; }

    // Tooltipen per del: ▾ och knappnålen.
    TrText toolTipAt(const Ctx& c, float x, float y) const override;

    // Utfälld är gruppen LYFT: den lyfta ytan är knappen och utfällningarna.
    gfx::Rectf liftedRect(const Ctx& c) const override;
    gfx::Rectf paintBounds(const Ctx& c) const override;
    bool       showsChildren() const override;

    // setProp-egenskaper: text, dialogLauncher, img, expanderPinned.
    // Storlekarna och startbarnet är Call-satser.
    bool setProp(const std::string& key, const std::string& value) override;
    bool setTextToken(const std::string& key, const TrText& value) override
    {
        if (key == "text") {
            setText(value);
            return true;
        }
        return Widget::setTextToken(key, value);
    }

    // Containerkrokarna — gruppen PLACERAR sina verktyg.
    bool       placesChildren() const override { return true; }
    gfx::Rectf placeChild(const Widget& child, const Ctx& c) const override;
    gfx::Rectf childArea(const Ctx& c) const override;
    bool       clipsChildren() const override { return true; }
    gfx::Rectf clipRect(const Ctx& c) const override;

protected:
    gfx::Sizef contentSize(const Ctx& c) const override;
    void       draw(const Ctx& c) override;
    void       mouseDown(const Ctx& c, float mx, float my) override;
    void       mouseDrag(const Ctx& c, float mx, float my) override;
    bool       mouseUp(const Ctx& c, float mx, float my) override;
    void       mouseMove(const Ctx& c, float mx, float my) override;
    void       childRemoved(Widget& child) override;
    void       childAdded(Widget& child) override;
    // Escape inifrån utfällningen fäller in den.
    bool       descendantKeyDown(gfx::Key k, std::uint32_t mods) override;
    // En utfällning som inte längre hör till en hopfälld, synlig grupp fälls in.
    void       frameStep() override;
    void       shownChanged() override;

private:
    // Utfällningen i widget-lokala logiska px: under gruppen, lika bred som
    // gruppen på nivå 0, klämd mot flikens högerkant. `r` är `resolve(c)`.
    gfx::Rectf flyoutLocal(const Ctx& c, const gfx::Rectf& r) const;
    // Knappens innehåll: bilden över rubriken.
    Content    buttonContent(const Ctx& c) const;
    void       drawLauncher(const Ctx& c, const gfx::Rectf& k) const;
    void       drawTitleRow(const Ctx& c, const gfx::Rectf& box, bool nål) const;
    void       drawSlide(const Ctx& c, gfx::Color linje) const;
    ImageSource shownImage() const;
    void       setOpen(bool on);
    bool       watching() const;
    void       leaveCheck();
    bool       pointerOver() const;
    // FLER VERKTYG: står barnet i utfällningen? Gruppens ram (bounds, eller
    // den hopfällda gruppens utfällning; tom när den är inne), utfällningen
    // under den, och de träffbara delarna i rubrikraden och utfällningen.
    bool       inSlide(const Widget* child) const;
    bool       slideShown(const Ctx& c) const;
    gfx::Rectf boxLocal(const Ctx& c, const gfx::Rectf& r) const;
    gfx::Rectf slideLocal(const Ctx& c, const gfx::Rectf& r) const;
    // ▾-knappen i ramens rubrikrad; `nål` = utfällningens rad, där knappnålen
    // står först.
    gfx::Rectf moreRect(const Ctx& c, const gfx::Rectf& box, bool nål) const;
    gfx::Rectf pinRect(const Ctx& c, const gfx::Rectf& slide) const;
    bool       moreAt(const Ctx& c, float mx, float my) const;
    bool       pinAt(const Ctx& c, float mx, float my) const;
    void       syncLift();
    void       syncLeave();
    // En nivås utlägg i logiska px relativt innehållsytans hörn: varje synligt
    // verktygs rekt och form, och innehållets bredd.
    struct Plats {
        const Widget* item;
        gfx::Rectf    r;
        RibbonSize    size;
    };
    struct Utlägg {
        std::vector<Plats> platser;
        float              w = 0.0f;
        float              h = 0.0f;   // utfällningens rader
    };
    Utlägg     layout(const Ctx& c, int level) const;
    // Fler verktygs rader i en innerbredd, relativt radernas övre vänstra hörn.
    Utlägg     slideLayout(const Ctx& c, float bredd) const;
    int        levelFor(const Ctx& c, float innerW) const;
    RibbonSize effectiveSize(const Widget& item, int level) const;
    gfx::Sizef itemExtent(const Ctx& c, const Widget& item, RibbonSize s) const;

    // Geometrin i widget-lokala logiska px ur ytan `b`.
    gfx::Rectf innerRect(const Ctx& c, const gfx::Rectf& b) const;
    gfx::Rectf titleRect(const Ctx& c, const gfx::Rectf& b) const;
    gfx::Rectf launcherRect(const Ctx& c, const gfx::Rectf& b) const;
    bool       launcherAt(const Ctx& c, float mx, float my) const;

    TrText                                         text_;
    std::vector<std::pair<const Widget*, RibbonSize>> sizes_;
    bool                                           launcher_     = false;
    bool                                           hotLauncher_  = false;
    bool                                           pressLauncher_ = false;
    bool                                           pressStill_   = false;

    // HOPFÄLLD: knappens bild och tillstånd, och utfällningen.
    ImageSource img_{};
    bool        open_       = false;
    bool        hotButton_  = false;
    Timer       leaveTimer_;   // lämna-prövningen

    // FLER VERKTYG: startbarnet (jämförs bara), utfällt och fäst, och hovern.
    const Widget* expStart_  = nullptr;
    bool          expOpen_   = false;
    bool          expPinned_ = false;
    bool          hotMore_   = false;
    bool          hotPin_    = false;
};

} // namespace glaze

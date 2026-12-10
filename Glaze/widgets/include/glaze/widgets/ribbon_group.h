#pragma once
#include <vector>

#include "glaze/draw.h"

// RibbonGroup — EN GRUPP i menyfliksfältet (CAD_UI steg 6; AutoCADs "panel",
// Offices "group" — `Panel` var upptaget). Verktygen är RIKTIGA BARN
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

namespace glaze {

class ToolButton;

enum class RibbonSize { Large, Medium, Small };

class RibbonGroup : public Widget {
public:
    explicit RibbonGroup(TrText t = {}) : text_(std::move(t)) {}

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
    // Medium, 2 = allt Small) i logiska px — fliken kollapsar med den.
    float widthAt(const Ctx& c, int level) const;
    static constexpr int kLevels = 3;

    // setProp-egenskaper: text, dialogLauncher. Storlekarna är Call-satser.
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

private:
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
    };
    Utlägg     layout(const Ctx& c, int level) const;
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
};

} // namespace glaze

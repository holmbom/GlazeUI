#pragma once
#include "glaze/draw.h"

// Expander — DET HOPFÄLLBARA AVSNITTET (WPF Expander, en sektion i en palett).
// En RUBRIKRAD — pil, valfri bild och `text` — över sitt innehåll; ett tryck på
// rubriken fäller innehållet ihop och ut. MÖNSTER: widgeten ritar SIG SJÄLV —
// draw()/contentSize() bor i src/widgets/expander.cpp med switch (c.ui) och
// ritar via Draw:: (hård regel 3); förlagan är `group_box.h`.
//
// RUBRIKEN ÄR KATEGORIRADEN — samma rad som PropertyGrids och tabellernas
// kategorier (`panelHeader`, pilen i `textDim`), i dockningsrubrikens höjd
// (`Style::expanderHeaderH`). Ett avsnitt i en palett och en kategori i
// egenskapslistan bredvid ser alltså ut som samma sak.
//
// EN CONTAINER, MEN INTE EN PANEL (gruppramens beslut): ett avsnitt rullar
// inte — avsnitten står i en rullande `StackPanel` (eller en Panel med
// `dock = Top`-barn), och det är DEN som rullar. Barnen placeras som i vilken
// container som helst (dock, anchors) i innehållsytan under rubriken, med
// luften `padding` runt om (ett steg ur stilens avståndsskala, förval `S`).
//
// FÄLLNINGEN:
//   * FÄLLD är höjden RUBRIKENS — också med en satt `height`, som är den
//     UTFÄLLDA höjden: att fälla är att krympa. Bredden står kvar.
//   * Innehållet DÖLJS INTE (`hide()` hade skrivit över appens egna
//     synlighetsval): innehållsytan blir tom och klipper barnen, så de varken
//     ritas eller träffas, och `showsChildren()` håller Tab utanför — samma
//     väg som dockningens inaktiva flikar.
//   * Har ett barn fokus när avsnittet fälls går fokus till RUBRIKEN.
//   * Syskonen flyttar (`relayoutSiblings`), så avsnitt i en stapel följer
//     varandra.
//
// ANVÄNDAREN fäller med ett tryck på rubriken, Space (växlar), Vänster (ihop)
// och Höger (ut) — ETT tabbstopp. Enter går vidare till fönstrets
// standardknapp, som för kryssrutan. ANVÄNDARENS fällning fyrar
// `onExpand`/`onCollapse` (PropertyGrids och trädets namn); `setExpanded` gör
// det aldrig. Läs läget ur sender (`isExpanded()`).
//
// AUTOSTORLEK UR BARNEN (axelregeln): utfälld rubriken plus barnens
// utsträckning (`childrenExtent`) och luften, minst så bred som rubriken —
// basens `contentSize`/`heightForWidth` med luften i `childInsets`.
//
// `enabled` KASKADAR INTE (Panel-regeln): ett inaktiverat avsnitt dämpar sin
// rubrik och fälls inte av användaren; appen släcker barnen själv.

namespace glaze {

class Expander : public Widget {
public:
    explicit Expander(TrText t = {}) : text_(std::move(t)) {}

    // TILLSTÅNDET är PRIVAT och byts via SETTRAR — settern INVALIDERAR.
    //
    // TEXTEN ÄR ETT TOKEN — literal ELLER översättnings-id
    // (getter-paret och skälen står i `label.h`).
    void setText(TrText t);
    const std::string& text() const { return text_.str(); }
    const TrText&      textToken() const { return text_; }

    // Bilden i rubriken, före texten (Buttons `ImageSource` — en asset eller
    // en `Bitmap`; `{}` = ingen).
    void               setImg(ImageSource img);
    const ImageSource& img() const { return img_; }

    // UTFÄLLD (förval) eller fälld. Programmatisk — fyrar aldrig.
    void setExpanded(bool on);
    bool isExpanded() const { return expanded_; }

    // Luften runt barnen, ett steg ur stilens avståndsskala. Förval `Gap::S`.
    void setPadding(Gap g);
    Gap  padding() const { return padding_; }

    // ANVÄNDAREN fällde ut respektive ihop avsnittet. Värdet ur sender.
    Handler<ChangeArgs> onExpand;
    Handler<ChangeArgs> onCollapse;

    bool focusable() const override { return true; }
    // Fällt: Tab går inte in i innehållet (ritning och träff följer den tomma
    // innehållsytan).
    bool showsChildren() const override { return expanded_; }

    // setProp-egenskaper: text, img ("lista/nyckel"), expanded, padding
    // ("none"/"xs"/"s"/"m"/"l"/"xl"). Inget `title`-alias.
    bool setProp(const std::string& key, const std::string& value) override;

    // ÖVERSATT rubrik — regel 8:s tr-väg, kedjad till basens `toolTip`.
    bool setTextToken(const std::string& key, const TrText& value) override
    {
        if (key == "text") {
            setText(value);
            return true;
        }
        return Widget::setTextToken(key, value);
    }

protected:
    gfx::Sizef            contentSize(const Ctx& c) const override;
    std::optional<float>  heightForWidth(const Ctx& c, float width) const override;
    std::optional<Insets> childInsets(const Ctx& c) const override;
    void                  draw(const Ctx& c) override;

    // Containerkrokarna (PUBLIKA på `Widget`). Barnen bor i innehållsytan och
    // klipps alltid mot den — fälld är den tom.
    gfx::Rectf childArea(const Ctx& c) const override;
    bool       clipsChildren() const override { return true; }
    gfx::Rectf clipRect(const Ctx& c) const override;

    void mouseDown(const Ctx& c, float mx, float my) override;
    void clicked() override;
    bool keyDown(gfx::Key k, std::uint32_t mods) override;

    // ANVÄNDARENS fällning — den ENDA vägen som fyrar. Svarar som
    // `fireEvent`: false = en handler rev avsnittet.
    bool expandFromUser(bool on);

private:
    // GEOMETRIN — EN sanning i widget-lokala LOGISKA px, och den tar ytan `b`
    // som argument (ritningen `c.bounds()`, beteendet
    // `Draw::bounds(c, resolve(c))`).
    gfx::Rectf headerRect(const Ctx& c, const gfx::Rectf& b) const;
    gfx::Rectf innerRect(const Ctx& c, const gfx::Rectf& b) const;

    // Läget, invalideringen, syskonen och fokus — delad av sättaren och
    // användarvägen.
    void applyExpanded(bool on);

    TrText      text_;
    ImageSource img_{};
    bool        expanded_    = true;
    Gap         padding_     = Gap::S;
    bool        pressHeader_ = false;   // trycket började på rubriken
};

} // namespace glaze

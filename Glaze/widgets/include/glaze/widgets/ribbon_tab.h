#pragma once
#include <vector>

#include "glaze/draw.h"

// RibbonTab — EN FLIK i menyfliksfältet (CAD_UI steg 6). Rubriken är `text`,
// grupperna (`RibbonGroup`) är RIKTIGA BARN i adopt-ordning, och fliken lägger
// dem i en rad från vänster. MÖNSTER: widgeten ritar ingenting själv — ytan
// och flikraden är fältets (`Ribbon`) — men har sin `switch (c.ui)` med
// beslutet skrivet i src/widgets/ribbon_tab.cpp.
//
// SYNLIGHETEN ÄR FLIKENS EGEN (`show()`/`hide()`), inte fältets: en KONTEXTUELL
// flik (`setContextual(true)` — rubriken i `accent`) visas av appen när den
// behövs och göms igen. Vilken flik som är VALD är fältets; en ovald flik får
// en tom yta av fältet och klipper sina grupper, och Tab går inte in i den.
//
// KOLLAPSEN (tillståndslös, räknad vid varje placering): ryms grupperna inte
// tar fliken ned dem ett steg i taget FRÅN HÖGER — först gör varje grupp sina
// Large-verktyg Medium, sedan gör de allt Small, sist blir de en KNAPP som
// fäller ut gruppen (`RibbonGroup::kCollapsed`) — och bara ett steg som gör
// gruppen smalare tas. Gruppen läser steget ur den bredd den får.

namespace glaze {

class RibbonTab : public Widget {
public:
    explicit RibbonTab(TrText t = {}) : text_(std::move(t)) {}

    // RUBRIKEN — ett TOKEN; den ritas i fältets flikrad.
    void setText(TrText t);
    const std::string& text() const { return text_.str(); }
    const TrText&      textToken() const { return text_; }

    // KONTEXTUELL — rubriken i `accent`. Synligheten är appens (`show`/`hide`).
    void setContextual(bool on);
    bool isContextual() const { return contextual_; }

    // setProp-egenskaper: text, contextual.
    bool setProp(const std::string& key, const std::string& value) override;
    bool setTextToken(const std::string& key, const TrText& value) override
    {
        if (key == "text") {
            setText(value);
            return true;
        }
        return Widget::setTextToken(key, value);
    }

    // Containerkrokarna — fliken PLACERAR sina grupper och klipper dem.
    bool       placesChildren() const override { return true; }
    gfx::Rectf placeChild(const Widget& child, const Ctx& c) const override;
    bool       clipsChildren() const override { return true; }
    gfx::Rectf clipRect(const Ctx& c) const override;
    // Visar fältet mig? Annars går Tab inte in i grupperna.
    bool showsChildren() const override;

    // KOLLAPSENS NIVÅ per synlig grupp i barnordning för innehållets bredd
    // `w` (logiska px) — fliken och provet (ribbon_gate) räknar med den.
    std::vector<int> levels(const Ctx& c, float w) const;

    // UTFÄLLD i det minimerade fältet är fliken LYFT (`Ribbon::openFlyout`):
    // den lyfta ytan är den del av fliken som glidit fram, uppifrån.
    gfx::Rectf liftedRect(const Ctx& c) const override;

protected:
    gfx::Sizef contentSize(const Ctx& c) const override;
    void       draw(const Ctx& c) override;

private:
    friend class Ribbon;   // lyfter och sänker fliken (`liftFor`)
    void liftFor(bool on) { setLifted(on); }

    TrText text_;
    bool   contextual_ = false;
};

} // namespace glaze

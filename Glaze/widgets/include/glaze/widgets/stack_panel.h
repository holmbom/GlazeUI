#pragma once
#include "glaze/widgets/panel.h"

// StackPanel — STAPELN (WPF StackPanel, WinForms FlowLayoutPanel i en
// riktning). En Panel som LÄGGER UT sina barn själv: i barnordning, uppifrån
// och ned (eller från vänster till höger), med LUFTEN ur stilens
// avståndsskala i stället för koordinater och luftrader. MÖNSTER: widgeten
// ritar SIG SJÄLV — Panels yta och remsor, ingenting eget; placeringen bor i
// src/widgets/stack_panel.cpp (hård regel 3: inga tal, ingen färg).
//
// EN PANEL, och det är ett beslut: en stapel i en palett är längre än sin
// ruta, och då ska den RULLA — Panels hjul, overlay-remsor och `setScroll`
// följer med, liksom `setBorder`/`setClip`. Innehållets utsträckning
// (`contentExtent`) räknas ur stapeln, så remsorna vet hur långt den är.
//
// REGLERNA (Bar-flexens, i en riktning till):
//   * PLACERINGEN ÄR STAPELNS — barnets `dock`, `anchors`, `x`/`y` och
//     syskonankare ignoreras (`placesChildren`), som i en `Bar`.
//   * LÄNGS stapeln får varje barn sitt MÄTTA mått: i en lodrät stapel höjden
//     för den bredd barnet får (`heightForWidth` — en radbruten etikett, en
//     gruppram), annars `measure`. En `Spacer` (eller annat barn med
//     `flexGrow`) delar det som blir över när stapeln är KORTARE än sin ruta
//     — längre stapel rullar, och ingen växer.
//   * TVÄRS stapeln är barnet SPÄNT över hela ytan (minus luften), utom när
//     tvärmåttet är SATT (`width` i en lodrät, `height` i en vågrät): då står
//     det med sitt mått mot början. Axelregeln: en satt axel vinner.
//   * Ett DOLT barn tar varken plats eller lucka.
//   * LUFTEN är två steg ur skalan (`Gap`, talen i `Style::gapXS` … `gapXL`):
//     `spacing` MELLAN barnen (förval `S`) och `padding` RUNT dem, innanför
//     panelens ram (förval `None`). Samma `.glazeui` ger alltså 8 px i Slate
//     och 4 i den täta Cad.
//
// AUTOSTORLEK UR BARNEN (axelregeln, en satt axel vinner): längs stapeln
// summan av barnens mått, luckorna och luften; tvärs det bredaste barnet och
// luften; ramen (`panelInset`) läggs till med `border`. En lodrät stapel
// svarar dessutom på `heightForWidth` — höjden för den bredd layouten ger
// (sträckt vågrätt, eller Top/Bottom-dockad), mätt med barnens bredd.
//
// Ett barn som byter storlek (en Expander som fälls) kallar
// `relayoutSiblings()`; stapeln ritas då om och placerar syskonen på nytt.
// Placeringen är tillståndslös och räknas per anrop — O(barn) per barn, och
// mätningarna är uppslag i mätcachen.

namespace glaze {

class StackPanel : public Panel {
public:
    // RIKTNINGEN — lodrät (förval) staplar uppifrån och ned, vågrät från
    // vänster till höger.
    enum class Orientation { Vertical, Horizontal };

    StackPanel() = default;

    // TILLSTÅNDET är PRIVAT och byts via SETTRAR — settern är den som
    // INVALIDERAR (och lägger om syskonen när stapelns eget mått kan ändras).
    void setOrientation(Orientation o);
    Orientation orientation() const { return orientation_; }

    // Luften MELLAN barnen, ett steg ur skalan. Förval `Gap::S`.
    void setSpacing(Gap g);
    Gap  spacing() const { return spacing_; }

    // Luften RUNT barnen, innanför ramen. Förval `Gap::None`.
    void setPadding(Gap g);
    Gap  padding() const { return padding_; }

    // setProp-egenskaper: orientation ("vertical"/"horizontal"), spacing och
    // padding ("none"/"xs"/"s"/"m"/"l"/"xl") — enum-svansen gement, som
    // `.glazeui`-vägen ger dem. Allt annat till Panel (clip, border).
    bool setProp(const std::string& key, const std::string& value) override;

    // Containerkrokarna. PUBLIKA på `Widget` (previewvandringen och
    // `resolve()` når dem därigenom).
    bool       placesChildren() const override { return true; }
    gfx::Rectf placeChild(const Widget& child, const Ctx& c) const override;

protected:
    gfx::Sizef           contentSize(const Ctx& c) const override;
    std::optional<float> heightForWidth(const Ctx& c, float width) const override;
    // Stapelns längd — panelens remsor rullar den. FYSISKA px, Panels kontrakt.
    gfx::Sizef           contentExtent(const Ctx& c) const override;

private:
    // EN SANNING om placeringen, i LOGISKA px relativt innehållsytans hörn
    // (oscrollat): `w`/`h` är ytans mått, och en axel ≤ 0 är OBESTÄMD (då
    // växer ingen, och tvärs får barnen sitt mätta mått). `total` är stapelns
    // mått med luften — utsträckningen och autostorleken läser den.
    struct Plats {
        const Widget* barn;
        gfx::Rectf    r;
    };
    struct Utlägg {
        std::vector<Plats> platser;
        gfx::Sizef         total;
    };
    Utlägg layout(const Ctx& c, float w, float h) const;

    // Ramens tjocklek (`panelInset` med `border`, annars 0) — i logiska px.
    float ram(const Ctx& c) const;

    Orientation orientation_ = Orientation::Vertical;
    Gap         spacing_     = Gap::S;
    Gap         padding_     = Gap::None;
};

} // namespace glaze

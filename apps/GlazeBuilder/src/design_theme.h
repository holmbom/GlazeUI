#pragma once
#include <string>

#include <glaze/glaze.h>

#include "window_model.h"

// design_theme — designtaggens AVKODNING: strängar → glaze::UI / Theme /
// Style.
//
// Två nivåer, hårt isärhållna:
//
//   builder_core (window_model)  REN std — splittrar raden i nyckel/värde
//                                (bld::parseDesignLine). Vet inget om glaze.
//   design_theme (den här filen) beror på `glaze` och kompileras därför av
//                                BÅDE GlazeBuilder och glaze-render, precis
//                                som palette.cpp/standin_widget.cpp — inte
//                                av rena builder_core.
//
// VÄRDESYNTAXEN speglar C++-API:t, för namnrymden är PER UI och inte global
// (ett temanamn är bara meningsfullt tillsammans med sin familj):
//
//   ui=Glaze | Slate | Cad
//   theme=<familj>(<namn>)   t.ex. slate(Teal), slate(Windows),
//                            cad(Graphite), glaze(Lavender)
//   style=<index>            index i familjens style-lista (0 = default)
//   lang=<BCP-47-tagg>       sv · en · nb · fi — RITBORDETS språk
//
// Odekodbart värde ⇒ LOGG + axeln behandlas som osatt. Det gäller även ett
// style-index utanför intervallet: `styleAt` klampar tyst till 0, och en
// tyst klampning döljer gammal eller skadad metadata — därför loggar
// avkodaren INNAN klampningen får ske.

namespace bld {

// Avkodad tagg. `has*` skiljer "osatt" från "satt till familjens default" —
// partiell tagg följer setUI-resetens semantik och behöver den skillnaden.
struct DesignTag {
    bool               hasUI    = false;
    glaze::UI          ui       = glaze::UI::Slate;
    bool               hasTheme = false;
    const glaze::Theme* theme   = nullptr;
    bool               hasStyle = false;
    int                styleIndex = 0;
    // SPRÅKET — ritbordets fjärde axel. Lagras som
    // TAGGSTRÄNG och inte som ett index: språkbutiken äger listan, och
    // `decodeDesignLine` får inte behöva fråga den.
    bool               hasLang = false;
    std::string        lang;
};

// Ritningens NAMN ↔ värde ("Glaze", "Slate", "Cad") — EN tabell, delad av
// designradens `ui=` och fönsteranropen `setWindowUI(glaze::UI::Cad)` i
// previewn (apply_props). Ett okänt namn är hellre en loggad miss än en
// gissning.
bool        uiByName(const std::string& v, glaze::UI& out);
const char* uiName(glaze::UI u);

// Avkodar designradens TEXT (den som ligger i WindowModel::designLine).
// Tom rad ⇒ tom tagg. Trasig rad (bld::parseDesignLine == false) ⇒ logg +
// tom tagg; raden bevaras ändå av writern.
DesignTag decodeDesignLine(const std::string& designLine);

// Sätter APPENS utseende ur taggen (`glaze::App::setUI` …) — ritbordets: ett
// fönsters eget utseende står i filens `setWindow*`-anrop och läggs på
// fönstret ovanpå. ORDNINGEN är bärande: `setUI` återställer tema OCH mått
// till familjens defaults, så UI först, därefter theme, därefter style. Det
// är också semantiken för en PARTIELL tagg: bara `ui=Cad` ⇒ Cads defaults,
// aldrig verktygets egna Slate/Teal på Cads form.
void applyDesignTag(const DesignTag& tag);

// Kort människoläsbar beskrivning av det som faktiskt gäller i `w` efter
// applyDesignTag och fönstrets egna anrop — statusradens text i GlazeBuilder.
// `ownAppearance` säger att fönstrets fil bär ett eget utseende
// (`setWindow*`), som då står före appens i beskrivningen.
std::string describeDesign(const glaze::AppWindow& w,
                           const std::string& designLine,
                           bool               ownAppearance = false);

} // namespace bld

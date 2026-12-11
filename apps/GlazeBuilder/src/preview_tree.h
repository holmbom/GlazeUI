#pragma once
#include <vector>

#include <glaze/glaze.h>

// preview_tree — PREVIEWVANDRINGEN, en sanning.
//
// GlazeBuilder ritar sitt preview-träd UTANFÖR ett `AppWindow`: canvasen är
// en yta i editorfönstret, inte ett eget OS-fönster, så `AppWindow::drawTree`
// går inte att anropa. Vandringen är därför en PARALLELL implementation —
// och just därför måste den hålla exakt samma kontrakt. Två punkter som en
// parallell kopia lätt tappar:
//
//   * `drawAfterChildren` måste anropas (kroken är `protected`), annars syns
//     en Panels overlay-remsor i den byggda appen men aldrig i canvasen.
//   * SYNLIGHETSVAKTEN: `drawTree` returnerar tidigt för en osynlig widget,
//     så barnen till en DOLD Panel får inte ritas.
//
// Att den bor i `builder_preview` betyder en funktion i stället för en
// privat kopia, och därmed GRINDBAR headless (`tests/preview_gate.cpp`).
//
// Vad den INTE gör: hit-test (`hitTestTree` har sin egen vandring — och
// behöver ingenting av det här, remsorna är rena rit-overlays) och
// markeringsramar (de är builderns egen ritning ovanpå trädet).

namespace bld {

// Rita `w` och hela dess delträd i `c`. Speglar `AppWindow::drawTree`:
//
//   1. OSYNLIG widget ⇒ inget ritas, varken den eller barnen.
//   2. Widgetens EGEN rect bärs i Ctx:t under `draw()` — `Draw::phys`
//      projicerar varje ritanrop mot `c.box`, och en osatt box lägger allt
//      i en nollstor rect (widgeten "fanns" men ritade i ingenting).
//   3. Barnen ritas i förälderns `childArea`, klippta mot `clipRect` när
//      containern klipper.
//   4. `drawAfterChildren` SIST — ovanpå barnen och UTANFÖR barnklippet.
//   5. Ett LYFT barn (`Widget::isLifted`) hoppas över — det ritas av
//      `drawPreviewLifted`, efter hela trädet.
void drawPreviewTree(glaze::Widget& w, const glaze::Ctx& c);

// DET LYFTA LAGRET i previewn — `AppWindow::drawLifted`s regel under en
// previewrot i stället för ett fönster: de lyfta i trädordning, ritade efter
// hela trädet med förälderkedjans Ctx (`childArea` och `childTheme`) och
// klippta bara till `liftedRect ∩ c.area`. Hjälparna delas med builderns
// träffprov, så det man ser och det man träffar är samma yta.
std::vector<glaze::Widget*> previewLifted(glaze::Widget& root);
bool previewShown(const glaze::Widget& w, const glaze::Widget& root);
glaze::Ctx previewLiftedCtx(const glaze::Widget& w, const glaze::Widget& root,
                            const glaze::Ctx& c);
gfx::Rectf previewLiftedClip(const glaze::Widget& w, const glaze::Ctx& lc,
                             const glaze::Ctx& c);
void drawPreviewLifted(glaze::Widget& root, const glaze::Ctx& c);

} // namespace bld

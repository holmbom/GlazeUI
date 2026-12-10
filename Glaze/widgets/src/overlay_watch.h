#pragma once
#include <cstdint>
#include <functional>

// INTERN header (prejudikatet är `sash.h` och `tab_row.h` i samma mapp) —
// UTFÄLLNINGARNAS MEKANIK, delad av dockningsvärdens overlay (`DockHost`) och
// menyfliksfältets utfällningar (`Ribbon`). EN regel för det de har gemensamt:
//
//   LÄMNA-PRÖVNINGEN  en utfällning fälls in när pekaren, tangentfokus, ett
//                     tryck och dess popuper alla är utanför den. Inget event
//                     säger att pekaren eller fokus LÄMNAT ett delträd, så
//                     prövningen är en upprepad `glaze::Timer` som bara går
//                     medan utfällningen är öppen och syns (`syncLeaveTimer`);
//                     `holdsFocus`/`pressIn` är två av de fyra frågorna, den
//                     geometriska pekarfrågan och popuperna är ägarens.
//   GLIDNINGEN        en andel 0–1 mot ett mål längs husets kurva
//                     (`easeInOut`); ett omslag mitt i förloppet glider från
//                     där den står, och tiden är resten av vägen
//                     (`glideMs`/`glideStep`).
//   STEGET            ETT steg per bild, postat till pump-svansen från
//                     ritningen (`postStepOnce`) — aldrig en render-loop
//                     (regel 1): framme = ingen post.
//
// Fälten (timern, glidningens från/mål/start/längd/nu) bor i ägarens header,
// för de publika widget-headerna kan inte inkludera den här.

namespace glaze {
class Timer;
class Widget;
}

namespace glaze::detail {

// Håller widgeten, eller någon i dess delträd, tangentfokus?
bool holdsFocus(const Widget& w);

// Pågår ett TRYCK i widgeten eller dess delträd?
bool pressIn(const Widget& w);

// Lämna-prövningens timer: stoppad när `watching` är falskt, annars igång med
// perioden `delayMs` (0 = timerns minsta intervall). En gående timer med samma
// period rörs inte; en ny period startar om den.
void syncLeaveTimer(Timer& t, bool watching, int delayMs);

// Glidningens längd i ms: hela vägens längd × den del av vägen som återstår.
// 0 = ingen glidning (läget sätts direkt).
float glideMs(int helaMs, float from, float to);

// Ett steg vid `nu` (gfx::ticksMs): `now` sätts längs kurvan. Svarar false när
// glidningen är framme — då är `now == to`.
bool glideStep(float from, float to, std::uint64_t start, float ms,
               std::uint64_t nu, float& now);

// Posta `steg` till pump-svansen EN gång: `posted` är ägarens flagga, satt
// tills steget kört, och ett steg vars widget dött körs inte.
void postStepOnce(Widget& w, bool& posted, std::function<void()> steg);

} // namespace glaze::detail

// DEMOCADS RITADE IKONER — de bilder ramverkets standardikoner saknar, i
// standardikonernas språk (en ruta på 24 × 24, rad 0 överst, ett lager per `|`;
// glaze/stock_icon.h). Hämtas med `glaze::drawnIcon("namn", storlek, stil)`.

#include <glaze/glaze.h>

// FÄRGHJULET — "Välj färg…" i egenskapspalettens färglista: fyra sektorer i
// rött, gult, grönt och blått kring mitten, var och en ett eget lager med sin
// yta fylld (`F`) och sin kontur i en djup ton. Sektorerna möts i en kant, så
// lagren lägger inget kontrastkrav mot varandra (`contrast 1`).
#define CAD_SEKTOR_1 "M 12 12 L 12 3 L 18.4 5.6 L 21 12 Z"
#define CAD_SEKTOR_2 "M 12 12 L 21 12 L 18.4 18.4 L 12 21 Z"
#define CAD_SEKTOR_3 "M 12 12 L 12 21 L 5.6 18.4 L 3 12 Z"
#define CAD_SEKTOR_4 "M 12 12 L 3 12 L 5.6 5.6 L 12 3 Z"
GLAZE_REGISTER_ICON("Färghjul",
    CAD_SEKTOR_1 " | " CAD_SEKTOR_2 " | " CAD_SEKTOR_3 " | " CAD_SEKTOR_4,
    "all deep red gradient red F " CAD_SEKTOR_1 " | "
    "all deep amber gradient yellow contrast 1 F " CAD_SEKTOR_2 " | "
    "all deep green gradient green contrast 1 F " CAD_SEKTOR_3 " | "
    "all deep blue gradient blue contrast 1 F " CAD_SEKTOR_4)

// TÄNJ — menyfliksfältets Ändra: en rektangel vars högra halva ligger i ett
// streckat urvalsfönster, och en pil i blått som drar ut den.
GLAZE_REGISTER_ICON("Tänj",
    "M 12 6 H 3 V 18 H 12 | M 9 4 H 10.5 M 12.5 4 H 14 M 16 4 H 17.5 M 19.5 4 H 21 V 5.5 M 21 7.5 V 9 "
    "M 21 15 V 16.5 M 21 18.5 V 20 H 19.5 M 17.5 20 H 16 M 14 20 H 12.5 M 10.5 20 H 9 "
    "| M 12 12 H 21 M 18 9 L 21 12 L 18 15",
    " | all deep blue | over blue M 12 12 H 21 M 18 9 L 21 12 L 18 15")

// HÄNVISNING — Kommentarer: en pil i ena änden, linjen snett upp till en hylla
// (i blått), och två textrader vid hyllan.
GLAZE_REGISTER_ICON("Hänvisning",
    "M 4 20 L 13 9 H 21 F M 3 21 L 4.2 15.6 L 8 18.6 Z | M 15 4 H 21 M 15 6.5 H 19",
    "over blue M 4 20 L 13 9 H 21 F M 3 21 L 4.2 15.6 L 8 18.6 Z | ")

// MATCHA EGENSKAPER — Egenskaper: en pensel som målar en ruta — rutan i grönt,
// borsten i blått och skaftet i bärnsten, var och en ett eget lager.
#define CAD_ME_SKAFT "M 16.4 6.4 L 20.2 2.6 Q 21.2 1.6 22.2 2.6 Q 23.2 3.6 22.2 4.6 L 18.4 8.4 Z"
#define CAD_ME_BORSTE "M 15.6 5.6 L 19.2 9.2 L 15 13.4 Q 12 16.4 8 16.4 Q 8.4 12.4 11.4 9.8 Z"
GLAZE_REGISTER_ICON("Matcha egenskaper",
    "R 2 13 9 9 1 | " CAD_ME_BORSTE " | " CAD_ME_SKAFT,
    "all deep green gradient green B 2 13 9 9 1 | all deep blue gradient blue F " CAD_ME_BORSTE
    " | all deep amber gradient amber F " CAD_ME_SKAFT)

// LINJETYP — Egenskaper: tre linjer, heldragen, streckad och punktstreckad.
GLAZE_REGISTER_ICON("Linjetyp",
    "M 3 6 H 21 M 3 12 H 7 M 10 12 H 14 M 17 12 H 21 M 3 18 H 9 M 11.5 18 H 12.5 M 15 18 H 21",
    "all blue")

// LINJETJOCKLEK — Egenskaper: tre linjer i ökande tjocklek, de tjocka som
// fyllda band.
GLAZE_REGISTER_ICON("Linjetjocklek", "M 3 5.5 H 21 B 3 10.5 18 2 0 B 3 16 18 3.5 0", "all blue")

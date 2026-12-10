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

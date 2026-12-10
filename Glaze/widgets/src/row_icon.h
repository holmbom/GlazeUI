#pragma once
#include <gfx/geometry.h>

#include "glaze/canvas/image_source.h"
#include "glaze/widget.h"

// INTERN header (`sash.h`-prejudikatet) — EN RADS BILD: ikonen före texten i
// listorna, tabellerna, vallistorna, kategoriraderna och flikarna. Regeln för
// bildens STORLEK stod tidigare i fem kopior; den står här, så att en lista och
// en tabell aldrig ger samma bild olika mått.
//
// HÖJDEN är sidan (`side`): en satt ikonstorlek, annars bildens storleksklass,
// annars stilens reservsida (`iconFallback` — en bild ur pixlar har ingen
// klass). BREDDEN följer bildens förhållande (`box`), så ett brett prov — en
// linjetyp, en linjetjocklek — ritas i sitt förhållande i stället för
// ihoptryckt till en kvadrat. En kvadratisk bild får exakt samma ruta som förut;
// en bild vars mått inte är kända (en ritad standardikon, en asset utan
// fönstrets cache) är kvadratisk.
//
// Knapparnas och menyradernas `Draw::Content` är fortfarande kvadratisk
// (skriven gräns): de visar ikoner, inte prov.

namespace glaze::rowicon {

// Sidan i LOGISKA px: `set` (> 0), annars `img.sizeClass()`, annars
// `iconFallback`. Frågar inte om bilden är giltig — det gör anroparen (en satt
// storlek gäller också en rad utan bild, så texten står i linje).
float side(const Ctx& c, const ImageSource& img, float set = 0.0f);

// Rutan i LOGISKA px: höjden `side`, bredden i bildens förhållande ur
// `Draw::imageSize` — kvadratisk när förhållandet inte är känt eller bilden är
// ogiltig.
gfx::Sizef box(const Ctx& c, const ImageSource& img, float set = 0.0f);

// Rutan nedskalad med bevarat förhållande så att den ryms i höjden `maxH`
// (en cell lägre än bilden); oförändrad när den redan ryms.
gfx::Sizef fitHeight(gfx::Sizef box, float maxH);

} // namespace glaze::rowicon

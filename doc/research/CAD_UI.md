# CAD-gränssnittet — vad som krävs

En djupdykning i vad det kräver att göra GlazeUI till ett ramverk som ett program likt AutoCAD kan byggas i, och
vad som redan finns. Underlaget är en genomgång av koden 2026-12-10: dockningen, verktygsfältet och flikarna,
Minimalistic-ritningen och layoutsystemet. Fil:rad-hänvisningarna gäller `main` vid 0.12.0.

## Besluten (Erik 2026-12-10)

1. **Minimalistic skrivs om och döps om till Cad** (`UI::Cad`). Ingen fjärde ritning — TODO:s öppna fråga
   ("en egen `UI` med sina teman eller en tät `Style` under Minimalistic") är därmed avgjord.
2. **Målet är ett program likt AutoCAD**: en striktare layout, ett menyfliksfält (ribbon) med AutoCAD-ribbonens
   funktionalitet och sidopaneler med minimerbara paneler inuti.
3. **Demon är demoCad**, ett eget program i `apps/demoCad/`. **Bara gränssnittet** — ingen funktion bakom knappar och
   kontroller. Det ska SE UT som AutoCAD.
4. **95 % AutoCAD-stil** — *"Det ska definitivt påminna om AutoCAD, MEN ändå vara GlazeUI. Vi ska INTE kopiera exakt,
   mer liknande."* Se nästa avsnitt.
5. **Temat heter Graphite** — ETT handskrivet tema med ljust och mörkt läge.
6. **demoCads texter är literaler** i fönstret, ingen språkfil: demoCad blir aldrig mer än ett gränssnitt med någon
   liten popup eller text.

## 95 % AutoCAD — påminner, men är GlazeUI

| Beslut | Avgjort |
|---|---|
| Formspråket | **platt yta med hårlinjer**, som AutoCAD (2.3) |
| Temat | **Graphite**, ett handskrivet tema med ljust och mörkt läge. De nio kulörerna utgår — Glazes prejudikat, ett tema |
| Vald rad | **hela raden** i accentton |
| Lodrät rubrik och hover | **behövs**: AutoCADs paletter har titeln lodrätt längs sidan, verktygspaletterna har lodräta flikar, och en förankrad palett fälls ut när pekaren vilar på dess flik |
| Sidopanelernas avsnitt | **Expander** — AutoCADs Egenskaper fäller kategorier inne i EN palett; avsnitten dockas inte var för sig |
| demoCads texter | literaler i fönstret, på svenska |

**Det som gör det GlazeUI — de 5 procenten.** Upplägget, tätheten, tonstegen och beteendena påminner om AutoCAD;
kännetecknen är våra:

- **Kapselklustret** står kvar som fönsterknappar — ramverkets form, lika på alla tre OS:en — och fönstrets radie
  härleds ur den som förut. Det är det mest igenkännbara i en GlazeUI-app.
- **Ikonerna** ritas i vårt ikonspråk: fästa mot pixelrutnätet, med kanten mot bakgrunden lyft till 3:1.
- **Programknappen** är appens egen ikon (förvalet: GlazeUI-ikonen), inte en bokstav i en färgad ruta.
- **Graphite** är vår palett, designad mot vår kontrastgrind — en blågrå ton i mörkt läge med en mörkare rityta, inte
  uppmätta AutoCAD-värden. Autodesk publicerar inga färgvärden för gränssnittet, och vi ska inte heller mäta dem.
- **Typsnittet** är ramverkets UI-font.

Autodesks logotyp, ikoner och namn används inte.

**Det lägger till**, utöver det som står i avsnitten nedan:

- **Roterad text** — en ny primitiv i alla tre backendarna (DirectWrite, Core Text, FreeType), eller en väg genom
  ritytans SDF-text. Palettrubriken, verktygspalettens flikar och de förankrade palettflikarna behöver den. L.
- **Lodrät palettrubrik** i DockPanel: titeln längs sidan, stäng, auto-hide och egenskapsmenyn överst. M.
- **Utfällning vid hover** för förankrade paletter — i dag en skriven gräns (dock_host.h:80). M.
- **Lodräta flikar** — verktygspalettens flikar längs sidan; flikremsan stående.
- **Stora knappar med text på två rader** och pilen på andra raden (`Poly-` / `linje`, `Cirkel ▾`).
- **Rik tooltip blir måste**: kommandots namn i fetstil, en beskrivning, kommandonamnet och en utökad del med bild
  efter längre vila.
- **Kommandoraden halvgenomskinlig** över ritytans nederkant, med historikraderna ovanför. Att kontrollera: att
  ritytans barn ritas ovanpå scenen med alfa.
- **ViewCube** som en liten egen rityta i 3D — en kub med text på sidorna och en kompassring, med `Camera3D`. Det finns.
- **Hårkorset över hela ritytan** med sökrutan i mitten, ritat i `onPaintOverlay` efter pekaren, med pekaren dold
  (`PointerShape::Hidden`).

### Hur AutoCAD beter sig — ur Autodesks hjälp

Ingen skärmbild och inget mätt värde, bara BETEENDEN att likna (källorna sist i avsnittet):

- **Minimeringen** har fyra lägen i ordningen helt → gruppknappar → grupprubriker → bara flikar. Kontrollen sitter i
  flikradens högra ände: en större pil som stegar genom lägena och en mindre som öppnar en meny med dem.
- **Utfällningen** öppnas med pilen mitt i grupprubriken och visar fler verktyg. Den stängs av sig själv när man klickar
  i en annan grupp, och knappnålen nere till vänster i utfällningen håller den öppen.
- **Dialogstartaren** är en pil nere till höger i grupprubriken; alla grupper har den inte.
- **En grupp kan dras ut** och flyta, och lämnas tillbaka med en knapp på den flytande gruppen (senare hos oss).
- **De förankrade paletterna** (höger- eller vänsterklick på rubriken → Förankra höger/vänster) ligger över ritytan när
  de är öppna och kan inte nålas fast. Ett dubbelklick på förankringsfliken låter paletten flyta igen.
- **Verktygspaletterna** samlar verktygen i flikar.
- **Statusraden** har lägesknappar bundna till funktionstangenter: F3 objektsnäpp, F7 rutnät, F8 orto, F9 snäpp, F10
  polär, F11 objektsnäppsspårning. Knappar med pil har egna menyer, och anpassningsknappen längst till höger väljer
  vilka som syns (också koordinaterna). I demoCad ändrar funktionstangenterna knapparnas läge och inget annat.
- **Tooltipen** har två steg: en enkel vid vila, en utökad efter en fördröjning som går att ställa in eller stänga av.
- **Ritytans bakgrund** är enligt en tredjepartskälla RGB 33, 40, 48 som förval — en mörk blågrå. Graphite tar
  riktningen, inte talet.

Källor: [About the Ribbon](https://help.autodesk.com/cloudhelp/2018/ENU/AutoCAD-LT/files/GUID-D20EF1D7-4135-48A7-B68E-65BF3BFF3D70.htm) ·
[ribbonens minimeringslägen](https://help.autodesk.com/cloudhelp/2018/ENU/AutoCAD-LT/files/GUID-627FCA86-38B1-404B-BB09-9FC3348B54F2.htm) ·
[Dock a Window or Palette](https://help.autodesk.com/cloudhelp/2025/ENU/AutoCAD-LT/files/GUID-893A3C0A-C735-49E4-878E-C8641DEAD618.htm) ·
[TOOLPALETTES](https://help.autodesk.com/cloudhelp/2025/ENU/AutoCAD-LT/files/GUID-167A8594-92CB-4FCC-B72C-0F546383E97C.htm) ·
[statusradens verktyg](https://help.autodesk.com/cloudhelp/2024/ENU/AutoCAD-LT/files/GUID-E3B34B0A-EA98-45E9-937A-BF5FEF4152DB.htm) ·
[Tooltips and Extended Tooltips](https://help.autodesk.com/cloudhelp/2020/ENU/AutoCAD-LT/files/GUID-0DBFCEE4-2C57-4711-849D-9BE271495CA1.htm) ·
[tooltipens fördröjning](https://www.autodesk.com/blogs/autocad/autocad-2017-tooltip-delay/) ·
[ritytans bakgrund (tredje part)](https://blog.nobledesktop.com/learn/autocad/adjusting-your-autocad-user-interface-visual-options)

**Avgränsningen åt två håll.** demoCad lånar AutoCADs UPPLÄGG, inte Autodesks namn, logotyp eller ikoner: ikonerna
ritas i ramverkets ikonspråk (`GLAZE_REGISTER_ICON`) och programmet har ett eget namn. Ramverkets nya komponenter —
menyfliksfältet, de hopfällbara avsnitten, flikremsan — är däremot RIKTIGA och fungerande: de fäller ihop sig, öppnar
sina menyer och fyrar sina events. Det är bara demoCads kommandon som är tomma.

## Sammanfattning

| Del | Finns i dag | Saknas | Storlek |
|---|---|---|---|
| **Cad-ritningen** | Minimalistic: en gren i varje widget, nio teman, en stil | namnbytet, ett nytt formspråk, nya mått, ny palett, fokusringen innanför, hela pixlar | L |
| **Striktare layout** | Dock/Anchors, syskonankare, Bar-flexen, `setWidthGroup`/`setBuddy` | ett radmått, avståndsskalan i Style, en stapelbehållare, pixelfästning | M |
| **Menyfliksfältet** | ToolButton (ikon över text, split, rullgardin), ToolBars överflöde, TabControl, namnlistens barn, programmenyn | hela komponenten: flikar, grupper, tre rader, kollaps, utfällning, kontextflikar, minimering | XL |
| **Sidopanelerna** | DockHost (flikar, staplar, auto-hide, flytande, levande drag), PropertyGrids kategorier | ett hopfällbart avsnitt (Expander), lodrät palettrubrik, utfällning vid hover | M–L |
| **Flikremsan** (filflikar, Modell/Layout, verktygspalettens flikar) | TabControl med sidor | flikar som data, ikon, stängknapp, `+`, stående | M |
| **Övrigt** | tooltips med text, Dropdown med en ikon per post | rik tooltip och roterad text (måste), tangenttips (senare) | S–L |
| **demoCad** | demon som mönster, `glaze-icons` | appen, ett femtiotal ritade ikoner, fönstret som triplett | L |

Mer än hälften av AutoCAD-fönstret går att bygga med det som finns. Det stora som saknas är menyfliksfältet; det
som ger LOOKEN är Cad-ritningen.

---

## 1. Målbilden — AutoCAD-fönstret del för del

Uppifrån och ned:

| Del | AutoCAD | GlazeUI i dag | Behövs |
|---|---|---|---|
| Programknappen | stor knapp uppe till vänster, programmenyn | `appIcon.setLarge` + programmenyn med `{}`-roten — en vanlig meny | finns. AutoCADs stora menypanel (senaste dokument, sök) är senare |
| Snabbåtkomstfältet | Ny, Öppna, Spara, Ångra, Gör om, Skriv ut, arbetsytans val | `topBar.addStart`/`addEnd` med verktygsknappar ([top_bar.h](../../Glaze/widgets/include/glaze/widgets/top_bar.h):17-24) | finns. Inget överflöde i namnlisten (MANUAL.md:3153) |
| Titel och sökfält | centrerad titel, sökruta, hjälp | TopBar centrerar titeln (top_bar.h:26); `TextInput::setPlaceholder` | finns |
| Fönsterknapparna | Windows-knappar | kapselklustret | kapseln står kvar — GlazeUI:s kännetecken |
| Menyfliksfältet | flikar → grupper (Rita, Ändra, Lager, Block, Egenskaper …) | — | **ny komponentfamilj** (avsnitt 4) |
| Filflikarna | `Start` · `Ritning1*` · `+` | TabControl kräver sidor och ritar en ram | **flikremsa** (avsnitt 6) |
| Ritytan | mörk, hårkors, rutnät, UCS-ikon | `Canvas` (2D och 3D), `setGridSize`, `PointerShape::Crosshair`, `onPaintOverlay` | finns |
| Vyetiketten `[-][Ovan][2D-trådram]` | länkar uppe till vänster i ritytan | Link/Label i ritytans hörn | finns |
| ViewCube och navigeringsfältet | kub uppe till höger, stående fält | stående ToolBar; kuben ritas av appen i `onPaintOverlay` | finns |
| Paletterna | Egenskaper (kategorier som fälls ihop), Lager, Verktygspaletter — dockade, auto-hide, flytande | DockHost/DockPanel, PropertyGrid | **hopfällbara avsnitt** (avsnitt 5); lodrät rubrik saknas |
| Kommandoraden | historik + inmatning | `TextInput` + en läsruta i en panel vid nederkanten | finns, sammansatt i appen |
| Modell/Layout-flikarna | nederst till vänster | — | flikremsan |
| Statusraden | lägesknappar med pil (rutnät, snäpp, orto, polär, osnap …), skala `1:1 ▾`, `≡` | `statusBar` med växlingsbara verktygsknappar och rullgardiner | finns |

---

## 2. Cad-ritningen

### 2.1 Namnbytet

Före v1.00 rakt av och i ett svep, **först av allt** — allt som byggs efteråt ska heta rätt från början:

- `UI::Minimalistic` → `UI::Cad` ([style.h](../../Glaze/widgets/include/glaze/style.h):62)
- `Theme::minimalistic(Hue)`/`minimalisticDefault()` → `Theme::cad(Hue)`/`cadDefault()` (theme.h:284-295)
- `kMinimalisticRegular` → `kCadRegular`, `kMiniLight`/`kMiniDark` → `kCadLight`/`kCadDark`
- designraden `ui=Minimalistic` → `ui=Cad` och `theme=minimalistic(Hue)` → `theme=cad(Hue)`
  ([design_theme.cpp](../../apps/GlazeBuilder/src/design_theme.cpp):19, :26, :41 och design_theme.h:23-25, :60 — filen
  kompileras också in i glaze-render)

Träffarna: `UI::Minimalistic` i 72 filer. Strängen i demon (start_window.glazeui:77, start_window.cpp:43 och :344,
tables_window.cpp:103 och :981, demo.langtxt:120), i dokumenten (MANUAL.md, README.md, README.sv.md, UI_GUIDELINES.md,
`doc/os/*/TESTS.md`, CLAUDE.md-filerna, tests/CMakeLists.txt:268) och i grindarna och fixturerna (shared_gate D4,
roundtrip_gate :265 och :314, preview_gate :1423, `tests/fixtures/design_*.glazeui`). VS Code-tillägget bär inga
UI-namn. **Inget alias** för det gamla namnet (rot-CLAUDE.md: inga kompatibilitetsgrenar). API-brott ⇒ MINOR.

### 2.2 Läget i dag

`kMinimalisticRegular` ([style.cpp](../../Glaze/widgets/src/style.cpp):600-823) börjar som en kopia av Slate och sätter
119 egna fält av drygt 230; resten ärvs.

| Mått | Slate | Minimalistic | |
|---|---|---|---|
| `uiFontSize` | 13 | 10 (`kUiCompact`) | satt |
| knapphöjd | 20,72 | **18** | satt |
| fälthöjd | 20,72 | **24,16** (`fieldPadY` 6) | satt |
| `checkSize` / `radioSize` | 14 / 14 | **18 / 18** | satt — ett block kopierat ur Glaze (:614-623 = :499-508) |
| `listRowH` / `gridRowH` / `tableHeaderH` | 26 | 26 | ärvt |
| `menuRowH` (också menyradens höjd) | 24 | 24 | ärvt |
| `barHeight` (namnlisten) | 32 | 32 | ärvt |
| `toolBarH` (verktygsknappen) | 30 (24) | 24 (20) | satt |
| `statusBarH` | 28 | 24 | satt |
| `tabHeaderH` | 28 | 22 | satt |
| `dockHeaderH` | 24 | 18 | satt |
| `focusOffset` + `focusWidth` | 1 + 1 | 2 + 1 | satt |
| `overdraw` | 6 | 6 | ärvt |
| `cornerRadius` | 4 | 3 | satt |
| `windowRadius`, kapseln | 16, 26/34 | 16, 26/34 | ärvt |

**Ritningen går inte ihop med sig själv** — det är skälet till att den ska skrivas om och inte justeras:

- **Raderna är olika höga utan skäl.** Knappen 18, fältet 24,16, kryssrutan 18 (= hela knappen), list- och
  tabellraderna 26, menyraden 24, verktygsfältet 24, flikraden 22, dockningsrubriken 18. TODO:s rad om måttabellen
  säger att `checkSize` 18 ärvs från Slate — den kommer ur Glaze-blocket; Slates är 14.
- **Läran och ritningen säger emot varandra.** "Ytan är fönstrets, kanten ÄR formen" (style.h:40-42), men knappar,
  fält, kryssrutor och `Panel` fylls i vila; listor, träd och rullningslister gör det inte. panel.cpp:74-79 säger
  "INGEN fyllning" och :84 "YTAN FYLLS" i samma gren.
- **`AppIcon::draw` saknar egen gren** (bara `case UI::Slate:`, app_icon.cpp:162 och :206) och ritar Slates platta —
  mot style.h:52-56, som säger att varje `draw()` har alla tre.
- **Tooltipen fylls med `windowBg`** (tooltip.cpp:88), inte `panel`.
- **Kommentarerna i style.cpp stämmer inte**: :662-664 säger att fälthöjden "rörs inte här" (den sätts på :615),
  :760-763 kallar `checkSize` 18 "det ärvda" (satt på :616).

### 2.3 Formspråket — AutoCAD

AutoCADs gränssnitt är PLATT OCH TÄTT: ytor i få tonsteg, hårlinjer som avgränsning, inga skuggor, ingen laminering,
små radier. Riktningen för Cad, att bedöma RENDERAD innan den låses (TODO: "en tätare siffra är annars en ogrindad
gissning"):

- **Ytorna i fyra–fem tonsteg**: fönstret och fältets kropp, rubrikremsan (grupprubriker, palettrubriker), fälten,
  ritytan (mörkast). Paletten bär tonerna; widgetarna väljer bara roll.
- **Hårlinjer** mellan grupper och runt kontroller. Radie 0–2.
- **Hover = ett tonsteg ljusare platta, tryck = ett steg till.** En verktygsknapp har ingen platta i vila.
- **Växlad på** (en lägesknapp i statusraden, ortho) = accentton.
- **Vald rad** i listor och tabeller = hela raden i en accentton (`rowSelected`, som Slate) — i stället för
  Minimalistics vänsterstreck.
- **Text 12 px, ikoner 16 (små) och 32 (stora).**
- **Mörkt läge är demoCads förval** (appens val, `setThemeMode(Dark)`). Ljust läge ska finnas och se lika genomtänkt ut.

Det är ett skifte från Minimalistics "kanten är formen" till "platt yta + hårlinje", och läran i style.h skrivs om
med det.

### 2.4 Måtten — ett radmått

**Principen är strikthet: få tal, och samma tal där samma sak står.** Allt som är en rad av kontroller får ETT mått,
täta datarader ett mindre. Startvärden, att bedöma renderade:

| Mått | Cad (förslag) | Anm. |
|---|---|---|
| UI-text | 12 | nytt `gfx::fontsize::kUiDense` (fasaden är enda sifferkällan — `kTitle` 12 finns, men är titelns) |
| kontrollhöjd (knapp, fält, rullgardin, talfält, datum, färg, filväljare) | **22** | se nedan — ett EXPLICIT mått |
| menyrad och menyrader | 22 | |
| list-, träd- och tabellrader | 20 | |
| tabellhuvud, flikrad | 22 / 24 | |
| dockningsrubrik, handtag | 22 | |
| verktygsfält (knapp) | 26 (22) | |
| statusrad | 24 | |
| namnlist | 30 | |
| kryssruta, radio | 13 | |
| rullningslist | 8 | |
| radie | 2 | fönstret: härlett ur kapseln som förut, med Cads kapselmått |
| menyfliksfältet | flikrad 24, rad 22 (tre rader = 66), stora ikoner 32, små 16, grupprubrik 18 | nya fält |

**Höjden måste vara ett heltal, och i dag är den det inte.** Kontrollhöjden är radhöjden + 2 × luft, och radhöjden kommer
ur fontens mått: 14,72 vid 13 px, 12,16 vid 10 px. Ett heltal går därför inte att få genom att välja luft. Cad behöver
ett **explicit kontrollmått i Style** (t.ex. `controlH`, 0 = härled som i dag) som kontrollernas `contentSize` läser, med
texten centrerad. Det rör ett tiotal widgets och ändrar ingenting i Slate och Glaze.

### 2.5 Fokusringen innanför

**I dag ritas ringen UTANFÖR kontrollen**, på 42 ställen i 14 filer (text_field, button, checkbox, radio, dropdown,
color_picker, slider, link, listbox, list_view, tree_view, data_grid, property_grid, canvas). Mönstret är
`Draw::frame(c, Draw::inset(b, -m.focusOffset), r + m.focusOffset, …)`, men RADIEN räknas olika: listbox:723,
list_view:955, tree_view:1450 och data_grid:2217 tar `focusOffset` som radie, link `cornerRadius`, slidern ringar
tummen. Att bara byta tecken på `focusOffset` räcker alltså inte.

Ringen utanför är hela skälet till UI_GUIDELINES 8-px-golv och `overdraw` 6. **Ett tätt gränssnitt behöver kontroller
kant i kant** (verktyg i en grupp, fält i en palett), och då måste ringen ligga innanför:

1. **En hjälpare på Widget-basen** — `focusRing(c, rekt, radie)`, i samma anda som `textColor`/`hotBorder`: läser
   stilen (en negativ `focusOffset` = innanför), räknar radien EN gång. De 42 ställena flyttas dit. Det gynnar alla
   tre ritningarna. Draw själv får inte känna stilens fält, så hjälparen hör till basen.
2. **Cad: ringen ersätter kanten** (kanten blir `accent`, en–två px), förlagor finns i ritytans platta läge
   (canvas.cpp:369-373) och DockHost (dock_host.cpp:1362-1364).
3. **`overdraw` i Cad krymper** till kantutjämningen, och golvet blir 4 (0 inne i fält och remsor). `layout_gate`
   :239-252 kräver i dag 8 px också i Minimalistic, och UI_GUIDELINES får en Cad-regel.
4. **En ny kontroll i grindarna**: att ringen ryms i `overdraw`. Ingen grind mäter det i dag.

### 2.6 Hela pixlar

**Ingenting fäster rektanglarna mot pixelrutnätet.** `phys` multiplicerar bara med skalan (widget.cpp:1507-1510),
`Draw::rect`/`frame`/`line` skickar flyttalsrektanglar till renderaren (draw.cpp:207-251), och hårlinjen är en
fysisk px bred men inte fäst. Fästning finns lokalt: pennans bredd (`helaPx`), tecknens rutnät, luckan i `frameGap`,
standardikonerna, skadans `snapOut`. En tät ritning med hårlinjer ser suddig ut utan den.

Förslaget är i två steg:

1. **Heltalsmått** i Cad (2.4).
2. **En stilflagga** (t.ex. `Style::pixelSnap`) som Draw lyder för kanterna i `rect`, `frame` och `line`: på i Cad, av i
   de andra — då rör det varken Slate, Glaze eller deras grindar. Avrundning i `resolve()` för hela ramverket är
   större och kan vänta.

(Rot-CLAUDE.md:s "pixelperfekt är inget mål före v1.00" gäller referensbilderna MELLAN OS:en, inte skärpan.)

### 2.7 Paletten

I dag: nio genererade teman ur `kMiniLight`/`kMiniDark` (theme.cpp:595-616), och tre kända problem:

- `c.button = c.panel` (theme.cpp:693) ⇒ 1,00:1 i 19 av 20 teman; overlay-tummen syns inte.
- pixel_gate `kKändaFel` (:138-150), Minimalistic-Neutral: inaktiv Link (mörkt) och inaktiv Progress ser aktiva ut.
- Ogrindade hål: `border` mot `appWorkspace` 2,43–3,53 (9 av 18 under 3:1), slidertummen utan kontur 2,28:1.

Cad behöver:

- **Graphite**, ett handskrivet tema med ljust och mörkt läge (`Theme::graphite()`, förvalet för `UI::Cad`): en
  blågrå ton i mörkt läge mot en mörkare rityta, en ljusgrå i ljust. Designad av oss och inte mätt ur AutoCAD.
  `button` skild från `panel`. Trapporna och de nio genererade temana utgår, och `themeCount(UI::Cad)` blir 1 — som
  Glaze. `Theme::cad(Hue)` behövs då inte (2.1).
- **Grindat som Lavender**, med mätvärdet vid varje färg: där AutoCADs ton inte klarar sitt krav vinner tydligheten
  (husets regel i theme.cpp), och avvikelsen skrivs vid färgen.
- **Kontrastkraven står kvar**: text 4,5:1, kontrollkanter 3:1. AutoCADs egna hårlinjer mellan grupper är svagare än
  3:1 — de är avgränsningar och inte kontrollkanter, så de faller utanför kravet, men gränsen ska skrivas i grinden.

### 2.8 Alla grenar skrivs om

145 `switch (c.ui)` i ungefär 80 filer, varav ett fyrtiotal widgets och resten dialoger, dockningen, tooltipen,
textfältet, skiktet och statusbadgen. Varje `case UI::Minimalistic` blir en `case UI::Cad` med det nya formspråket,
plus den saknade i AppIcon och tooltipens yta.

**Grindarna som följer med:**

- **Mått**: toolbar_gate (:622-668 och looparna :798, :873, :959, :2145), layout_gate :239-252, dropdown_gate :230-250,
  colorpicker_gate :730-750, scrollbar_gate :376-379.
- **Pixlar och ritning**: pixel_gate (`kKändaFel`), tab_gate R2 och :1047, listview_gate R9, datagrid_gate R3,
  tree_gate 28, dock_gate :2124; looparna över alla tre UI i textarea_gate, datepicker_gate, dialog_gate,
  stockicon_gate och terminal_ui_gate.
- **Paletten och namnen**: contrast_gate (familjen, `kUIs` :220-224, unika namn, en stil per UI).
- **Namnet**: shared_gate, roundtrip_gate, preview_gate och designfixturerna (2.1).

---

## 3. Striktare layout

"Striktare" betyder här fem saker — tre är Cad-ritningens (avsnitt 2), två är nya i layoutsystemet:

1. **Ett radmått** (2.4) — kontroller i samma rad är lika höga utan att någon sätter `height`.
2. **Fokusringen innanför** (2.5) — kant i kant går, golvet sjunker.
3. **Hela pixlar** (2.6) — hårlinjerna står skarpt.
4. **En behållare som lägger ut sina barn.** Det finns ingen StackPanel, Flow-, Grid- eller tabellayout i dag; bara
   Dock/Anchors, syskonankare, Bar-flexen och `childrenExtent`. Det dokumenterade sättet att stapla är barn med
   `dock = Top` i en rullande `Panel` (MANUAL.md:3560 och :3173), och det **räcker för sidopanelerna** — ett
   hopfällbart avsnitt som ändrar höjd flyttar syskonen när det kallar `relayoutSiblings()`. En `StackPanel`
   (lodrät eller vågrät, luften ur stilen, barnen sträckta tvärs, ett barn som tar resten) gör det utan koordinater
   och luftrader. Den är **bör**, inte **måste**. Ett rutnät (rader × kolumner) kräver ett anrop med barnets id per
   cell (`grid.setCell(barn, rad, kolumn)` — prejudikaten är `dockPanel` och `setChildAnchor`) och kan vänta.
5. **Avståndsskalan i Style** — `4 · 8 · 12 · 16 · 24` står i dag bara i UI_GUIDELINES och "samma tal i alla tre"
   (UI_GUIDELINES:79). Ett tätt Cad behöver mindre luft. Med skalan som stilfält (`gapXS` … `gapXL`) tar
   behållarna (StackPanel, Expander, menyfliksfältets grupper) luften ur stilen. Handskrivna avstånd i `.glazeui`
   förblir tal — mått i grammatiken (`em`/`mm`) är v1.0+.

**Reglerna en ny behållare måste följa** (ur widget.h och widgets/CLAUDE.md):

- **Placeringen är tillståndslös.** `placeChild(barn, c)` räknas om vid varje resolve, ritning, träff och skada, en
  gång per barn. Räkna layouten EN gång per pass — DockHost gör det inte och står som en TODO-post (TODO.md:35).
- **Enheterna**: `measure`/`contentSize` svarar i logiska px, `c.area` och rektanglarna är fysiska. Gånger `c.scale`
  på konsumtionssidan (bar.cpp:97-106).
- **Mät barnen med `measure` och `measureHeightForWidth`**, aldrig `contentSize`. `heightForWidth` frågas inte
  automatiskt i en behållare som placerar själv, så en stapel måste fråga varje barn med dess bredd.
- **`contentSize` får aldrig läsa `c.area` eller `c.box`.** Mätcachens nyckel saknar `c.area` (widget.h:1860-1878).
- **Ett barn som byter storlek** kallar `invalidate()` och `relayoutSiblings()`, annars ritas syskonen inte om.
- **Dolda barn tar varken plats eller lucka**; det mätta måttet är det placerade.
- **Regel 8**: platt API (barnets id som argument, kollektionsvokabulären för listor), `GLAZE_REGISTER_WIDGET`,
  `kTypeParents`, `kSetterFields`, palettraden, preview_gate och ett round-trip-test.

MANUAL:s avsnitt `custom-widget` nämner inte `placesChildren` alls (MANUAL.md:5928-6040) — en lucka att fylla när
den första nya behållaren skrivs.

---

## 4. Menyfliksfältet

### 4.1 Vad AutoCAD-ribbonen gör

**Måste — det är looken:**

- **Flikar** (Start, Infoga, Kommentera, Parametrisk, Vy, Hantera, Utdata …).
- **Grupper** med rubriken nedtill (Rita, Ändra, Kommentarer, Lager, Block, Egenskaper …), åtskilda av hårlinjer.
- **Stora verktyg**: 32 px ikon, text under, full höjd — som delad knapp med pilen under texten.
- **Mellanstora och små** i block om upp till tre rader: 16 px ikon med text till höger, eller bara ikonen.
- **Delade knappar och rullgardiner** (Cirkel ▾, Båge ▾, Klipp ▾).
- **Riktiga kontroller i grupperna**: lagerlistan, färg-, linjetyps- och linjetjockleksrullgardinerna.
- **Utfällningen**: `▾` i grupprubriken fäller ut fler verktyg under gruppen, med en knappnål som håller den öppen.
- **Dialogstartaren**: en liten pil `↘` i grupprubriken.
- **Kollapsen** när bredden inte räcker: stort → mellan → litet → hela gruppen som EN knapp som fäller ut den.
- **Minimeringen**: knappen bredvid flikarna växlar mellan helt, gruppknappar, grupprubriker och bara flikar; i de
  minimerade lägena fälls fältet ut över ritytan.
- **Kontextuella flikar**, färgade, som visas vid ett urval. I demoCad visas en med en knapp.
- **Rika tooltips** (avsnitt 6).
- **Stora verktyg med texten på två rader** och rullgardinens pil på andra raden.
- **Dubbelklick på en flik** minimerar.

**Senare:**

- Grupper som dras ut, flyter och ordnas om.
- Fältet stående längs en kant.
- Tangenttips (Alt + bokstäver).
- Användarens egen anpassning.
- Programmenyns stora panel.

### 4.2 Det som finns att bygga på

- **ToolButton**: `setImagePos(Above)` ger ikon över text, `setIconSize(32)`, `setSplit`/`onDropDown`, växlingsbar
  (tool_button.h:122-256).
- **ToolBar**: barnen är RIKTIGA widgets, så Dropdown, Checkbox och SpinBox står i fältet (tool_bar.h:10-23). Överflödet
  är ett TILLSTÅNDSLÖST snitt (`overflowCut`, tool_bar.cpp:667) — förlagan till kollapsen.
- **DockHosts utfällning (E2)**: en overlay ritad sist och träffad först (`Widget::frontChild`), med fördröjd
  infällning — förlagan till utfällningen, den kollapsade gruppen och det minimerade fältet.
- **`Draw::icon`** har knappnålen (`Icon::Pinned`/`Unpinned`).
- **Namnlistens barn** och **programmenyn** — snabbåtkomstfältet och programknappen.
- **TabControl** har flikar men äger sidornas synlighet, saknar ikoner, insättning på index och dubbelklick
  (tab_control.h:39-96).

### 4.3 Komponenten — tre widgets med riktiga barn

ToolBars väg — verktygen är riktiga widgets — ger regel 8 gratis: `adopt`, settrar och vanliga `onClick` i
`.glazeui`, och previewn utför det med registret. MenuBars väg (verktygen som data) gör det inte. Förslaget:

- **`glaze::Ribbon`** — flikraden och innehållet, minimeringen, kollapsräkningen och overlayn.
- **`glaze::RibbonTab`** — en flik (`setText`), grupperna som barn, `setContextual(true)`. Fliken äger sin
  synlighet med `show()`/`hide()` — inte som TabControl, där kontrollen äger den.
- **`glaze::RibbonGroup`** — rubriken (`setText` — regel 6: texten heter `text`), verktygen som barn, utfällningens
  början (`setExpanderStart(barn)`), dialogstartaren (`onLaunch`), kollapsens ikon och prioritet.
- **Verktygets storlek** är ett anrop med barnets id: `grupp.setItemSize(linje, glaze::RibbonSize::Large)`.
  Prejudikaten är `dockPanel` och `setChildAnchor`.

Namnet `RibbonGroup` och inte "panel" — `glaze::Panel` finns redan.

### 4.4 De tekniska knutarna

1. **Formbytet är förälderns.** Mätkontraktet förbjuder `contentSize` att bero på `c.area`, och mätcachen nycklar
   inte på den. Kollapssteget räknas därför tillståndslöst i fältets placering, som `overflowCut`. Verktyget måste
   RITA i den form föräldern valt, men en ToolButton väljer i dag form ur sina egna attribut. Det behövs en
   tillståndslös fråga från verktyget till gruppen, med samma indata som placeringen, så att ritning och träff
   aldrig glider isär.
2. **Kollapsen** är en stege per grupp: helt → mellan → litet → kollapsad. Fältet tar ner grupperna i
   prioritetsordning (förval höger till vänster) tills de ryms. Räkna stegen EN gång per pass.
3. **Utfällningen, den kollapsade gruppen och det minimerade fältet är OVERLAYS i fönstret** (E2:s väg), inte
   popupfönster. Då öppnar en Dropdown i en utfälld grupp som vanligt. Med ett popupfönster hade regeln "en popup
   får inte skapas medan en annan lever" bitit. Verktygen flyttas in i overlayn medan den är öppen.
4. **Verktygsfältets tjocklek räknar inte texten** under ikonen (`autoThickness`, tool_bar.cpp:370-383). En stor knapp
   i en ToolBar klipps; gruppen måste mäta själv.
5. **Den stora programikonen**: `rowBeside()` svarar bara med en `Bar` (app_icon.cpp:791-795). Fältets flikrad måste
   in där, annars blir ikonen liten. Detsamma gäller TopBars `innerEdgeInsets`.
6. **Slate tonar barnen i remsor** (`mutedChildTheme`, bar.h:138-141) — ett beslut för fältet i Slate.
7. **Tangentbordet**: ToolButton är inte fokuserbar och nås inte med tangentbordet. Det räcker för demoCad;
   tangenttipsen är senare.
8. **Regel 3**: grenar i alla tre ritningarna. Cad först; Slate och Glaze får dela ritning med ett skrivet beslut.
9. **GlazeBuilder-kedjan** per ny typ: palettrad, `kTypeParents`, `kSetterFields`, `kFieldMeta`, preview_gate,
   `applyCall` för de nya anropen, `isKnownEvent` för `onLaunch` och minimeringens event, en fixtur som
   round-trippar, och `calls_fixture` som kompilerar.
10. **Språket**: ramverkets egna texter (minimeringsknappens och dialogstartarens tooltips, utfällningen) är id i fyra
    språk; `lang_gate` fäller annars.

---

## 5. Sidopanelerna med minimerbara paneler

### 5.1 Det som finns

- **DockHost** ([dock_host.h](../../Glaze/widgets/include/glaze/widgets/dock_host.h)): kant → remsa → cell → flik
  (dock_model.h:15-27). Flikgrupper, staplar med flera paneler över varandra (`dockPanel(p, mål, var)`), knappnålen
  och auto-hide som overlay, flytande paneler, levande drag och layoutsträngen v2. Dockningsrubriken har stäng,
  knappnål och `▾`.
- **"Min/max per panel" är storleksgränser** (`setMinimumSize`/`setMaximumSize`), inte knappar.
- **PropertyGrids kategorirader** fälls vid ett tryck, och gridden följer höjden (property_grid.h:86-107). Det är
  redan AutoCADs Egenskaper-palett. Table och TreeView har samma fällning.
- **`.glazeui`**: en värd med paneler och innehåll går att skriva och utförs av previewn (apply_props.cpp:3676-3744,
  fixturen calls.glazeui:611-633).

### 5.2 Det som saknas

- **Ett hopfällbart avsnitt.** Ingen Expander, Accordion eller "sliding panel" finns. Registret har 39 typer;
  `GroupBox` fälls inte. VISION.md:104 listar "Sliding panels — fällbara/döljbara ytor".
- **Fällning på plats i en stapel.** I en värd lämnar en infälld panel remsan helt och blir ett handtag på kanten
  (dock_model.cpp:852-909). Rubriken står inte kvar med syskonen omkring.
- **Lodrät rubrik.** Renderaren har ingen roterad text (dock_panel.h:59). Ett stående handtag visar ikonen eller
  titelns första tecken, titeln bara som tooltip. AutoCADs paletter har titeln lodrätt längs sidan.
- **Utfällning vid hover** är en skriven gräns (dock_host.h:80). AutoCADs förankrade paletter öppnas vid hover.

### 5.3 Två vägar — Expander först

**A. `glaze::Expander`** (rekommenderas, M). En rubrikrad (▸/▾, text, ikon i `panelHeader`-tonen) och innehållet. Den
fälls med ett tryck på rubriken, Space eller Enter (ett tabbstopp) och har `setExpanded` och `onExpand`/`onCollapse`
— samma namn som PropertyGrid. Vid fällningen kallar den `relayoutSiblings()`. Staplade med `dock = Top` i en
rullande `Panel` i en DockPanel blir de AutoCADs palett med minimerbara avsnitt, och ett avsnitt med `Fill` tar
resten. Fungerar i alla dialoger också, inte bara i paletter.

**B. Fällning på plats i DockHosts stapel** (senare, L): cellen krymper till sin rubrik och står kvar, syskonen tar
platsen. Varje avsnitt kan då också dras, flyta och sparas för sig. Kräver en ändring i modellen och en ny tagg i
layoutsträngen. Behövs bara om varje liten panel ska vara en egen dockningsbar enhet.

**Städning:** DockPanel UTAN värd har ett accordion-likt läge där knappnålen fäller panelen men har tooltipen "Dölj
automatiskt" (dock_panel.cpp:460-471). När Expander finns kan det läget tas bort rakt av före v1.00, eller få rätt ord.

**Fällorna:** DockHosts placering räknar hela layouten en gång per barn (TODO.md:35), och det växer med många
paletter. `dockPanel`, `activate` och `setLayout` måste stå EFTER trädbygget i `.glazeui`; previewn utför raderna
ändå, så felet syns först i appen. Previewn öppnar aldrig flytande fönster.

---

## 6. Övriga byggstenar

- **Flikremsan** (`glaze::TabStrip`, M) — filflikarna och Modell/Layout. Flikarna är DATA i kollektionsvokabulären
  (`addTab`/`setTab`/`setTabs`), med ikon, stängknapp per flik, en `+`-knapp, `onChange`, `onTabClose` (index i
  args) och `onAdd`. Den har ett tabbstopp och ett överflöde. TabControl kan senare rita sin flikrad med den.
- **Rik tooltip** (S–M, måste) — rubrik i fetstil, beskrivning och en bild i en utökad del efter längre vila, som
  AutoCADs. I dag finns bara text (tooltip.cpp:44, :105-108). Fet text finns genom fönstrets textfonter.
- **Lagerlistan** — AutoCADs rad har flera ikoner (lampa, sol, lås, färgruta) och namnet. Dropdown har en ikon per
  post; popupens rader är en ListBox-ättling med `drawRow` (listbox.h:348). En ritkrok för raden hos Dropdown, eller
  en ikon och text i demoCad. Den redigerbara kombinationsrutan (TODO.md:53) behövs inte här.
- **Lodrät text** (L, måste) — en ny primitiv i alla tre backendarna; se "95 % AutoCAD".
- **Tangenttips och Alt-läge** (L, senare) — det finns varken mnemonics eller Alt-aktivering av menyraden; ramverksbrett.

---

## 7. demoCad

**Ett eget program** i `apps/demoCad/`, byggt som `apps/demo` när GlazeUI är toppprojekt: `glaze_add_window`,
`glaze_app_icon`, `glaze_runtime_dlls`, en `.desktop`-fil och app_id `demoCad`.

**Huvudfönstret är en TRIPLETT** (`cad_window.h/.glazeui/.cpp`) — det är regel 8:s prov på det nya:
menyfliksfältet, paletterna och flikarna uttryckta i `.glazeui` och utförda av previewn. `.glazeui` skrivs för hand
i den genererade formen; GlazeBuilder är fas 2. Handlarna saknas eller är tomma.

**Innehållet**, utan funktion:

- **Namnlisten** med programknapp, snabbåtkomstfält, titeln `demoCad — Ritning1` och en sökruta.
- **Menyfliksfältet**: fliken Start fullt byggd (Rita, Ändra, Kommentarer, Lager, Block, Egenskaper, Grupper,
  Verktyg, Urklipp, Vy), de andra med några grupper var, och en kontextuell flik som visas med en knapp.
- **Filflikarna**.
- **Ritytan** mörk med rutnät, hårkorset över hela ytan och sökrutan i mitten, vyetiketten, ViewCube (en liten
  3D-rityta) och navigeringsfältet. En STATISK exempelritning (en planlösning av linjer, bågar, text och mått) som
  ritytans former — den säljer looken.
- **Vänster**: paletten Egenskaper med lodrät rubrik (Expanders och PropertyGrid). **Höger**: Lager, och
  Verktygspaletter med lodräta flikar. En palett förankrad som flik på kanten, som fälls ut vid hover.
- **Kommandoraden** halvgenomskinlig över ritytans nederkant, flikarna Modell/Layout1/Layout2 och statusraden med
  ett femtontal lägesknappar.
- **Ljust/mörkt och temat** går att byta (en grupp i fliken Vy), så att Cad kan bedömas i båda lägena.

**Ikonerna**: ett femtiotal ritade med `GLAZE_REGISTER_ICON` i appen, i 16 och 32, itererade med `tools/glaze-icons`.
Det är ritverktygen (linje, polylinje, cirkel, båge, rektangel, skraffering), ändringsverktygen (flytta, kopiera,
rotera, spegla, klipp, förläng, avrunda, skala, sträck, fältning, förskjut, radera, explodera), kommentarerna (text,
mått, ledare, tabell), lager, block, urklipp och statusradens lägen. TODO:s idé om recept i två nivåer (ett för små och
ett för stora) blir aktuell här.

---

## 8. Ordningen

Varje steg i en egen gren, in i `main` när det är testat.

| # | Steg | Storlek | Varför här |
|---|---|---|---|
| 0 | **Namnbytet** Minimalistic → Cad | S | mekaniskt; allt efteråt heter rätt |
| 1 | **Golvet för en tät ritning**: fokusringen i en hjälpare (och innanför), explicit kontrollhöjd, pixelfästning som stilflagga, avståndsskalan i Style | M | ändrar inget i Slate och Glaze; Cad behöver det |
| 2 | **demoCad-skalet** med det som finns: appen, DockHost, paletterna, ritytan, kommandoraden, statusraden, snabbåtkomstfältet | S–M | Cad måste ses renderad för att kunna bedömas |
| 3 | **Cad-ritningen**: formspråket, måtten, paletten, alla grenar, grindarna | L | bedöms i demoCad |
| 4 | **Expander** (+ StackPanel) | M | sidopanelerna |
| 5 | **TabStrip** | M | filflikarna, Modell/Layout |
| 6 | **Menyfliksfältet**: (a) flik/grupp med stora, små och tre rader; (b) kollapsen; (c) overlayn — utfällning, kollapsad grupp, minimerat; (d) kontextflikar och dialogstartare; (e) Slate- och Glaze-grenar, `.glazeui`, previewn, paletten, grindarna | XL | det största; delstegen var för sig |
| 7 | **Rik tooltip**, demoCads ikoner (parallellt) | S–M | |
| 8 | **Paletterna som AutoCADs**: roterad text i tre backendar, lodrät palettrubrik, lodräta flikar, hover-utfällning | L | kan gå parallellt med 6 — rör gfx och dockningen, inte fältet |
| — | Senare: fällning på plats i DockHost, tangenttips, flytande grupper, rutnätslayout | | |

---

## 9. Beslut som återstår

Inga som blockerar starten. Två lästa ur svaren, att rätta om de är fel:

1. **Kapselklustret står kvar** i Cad som GlazeUI:s kännetecken (i första omgången lästes "nästan 100 %" som
   Windows-glyferna; "ändå vara GlazeUI" vänder det).
2. **demoCads literaler är på svenska.**

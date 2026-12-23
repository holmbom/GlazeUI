# macOS — kvar att grinda (backend_metal)

Se [../README.md](../README.md) för hur listan används: ta BORT raden när den
är grön, skriv en 🐛 i `/TODO.md` om den i stället avslöjar en bugg.

Bygg: Apple clang + Homebrew-cmake/ninja.
```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/apps/demo/demo.app/Contents/MacOS/demo
```
Loggar går till unified log + stderr.

**2026-10-21, Mac-passet inför 0.2.0 — allt som går att köra här är grönt.**
Statisk och delad svit (0 varningar, `ctest` grönt — `dll_gate` del A körs inte
på Mach-O, med flit), röktest, grindarna med `MTL_DEBUG_LAYER=1` och varje
handrad i demon, galleriet, systemfältet, dockningen, fönsterlabbet,
GlazeBuilder och ett provprogram för det demon saknar (Erik). Fel som hittades
och rättades samma dag: terminalens storlek vid start (`pty_posix.cpp`),
draperingens uppskjutna bild (`contentVersion`, H8), Slates inaktiva fält
(TODO 67), det dolda fönstrets vsync-väntan (`setPresenting`) och
macOS 27-SDK:ns varningar (`metal_gpu.mm`). Det som står kvar kräver hårdvara
som inte fanns vid passet.

## Kräver hårdvara som saknas vid Mac-passet (Erik 2026-10-21)

Mac-passet inför 0.2.0 kördes på en MacBook Pro M1 med en mus med mitten- och
sidoknappar — utan andra skärm, PC-tangentbord och Intel-Mac. Raderna nedan
kunde därför inte köras, och Erik beslöt att de står här i stället för att
blockera 0.2.0: de körs när hårdvaran finns. Avsnittet de kom ur står inom
hakparentes.

- [ ] *[Kvar]* **L6a: popup-kontraktet på en SEKUNDÄRSKÄRM** (`WindowDesc::
  popupAnchorWindow/Rect`, `metal_window.mm`). Placeringen är punkter med
  top-left-flip mot HUVUDskärmens höjd — punkt/px-flippen är den klassiska
  felkällan när fönstret ligger på en annan skärm. På huvudskärmen är
  flip-uppåt och klamp-i-sidled mätgrindade, och dropdownarna + skalbytet
  mellan skärmar är Erik-testade (2026-08-10).
  *Test:* öppna tema-dropdownen nära under- resp. högerkanten medan
  demofönstret står på den ANDRA skärmen — listan ska vända uppåt resp.
  klampas in, på rätt skärm. (Att ägda fönster försvann på annan skärm är
  rättat BLINT 2026-10-07 — se sista avsnittet; huvudfönstret har ingen
  ägare och har alltid gått att dra.)

- [ ] *[Ägda fönster är inte längre barnfönster — BLINT skrivet (TODO-post 35, 2026-10-07)]* **Andra skärmen:** starta demo, Arkiv → Nytt fönster (Ctrl+N), dra det
  nya fönstret till den ANDRA skärmen → det syns där och STANNAR. Flytta
  sedan startfönstret → det ägda följer INTE med (det gjorde det förr).

- [ ] *[Navigationsklustret och numpaden — BLINT skrivet (TODO 31, 2026-10-07)]* **Med ett PC-tangentbord:** `demo --gallery`, fokusera en lista och
  tryck Insert, Page Up, Page Down — logga `e.key` i en `event()`-krok (eller
  bind dem som genvägar i en meny): `Insert`, `PageUp`, `PageDown`. Ger
  Insert något annat än keyCode 114 är antagandet fel — skriv det i
  `metal_window.mm` och här.

- [ ] *[Navigationsklustret och numpaden — BLINT skrivet (TODO 31, 2026-10-07)]* **Numpaden med NumLock "av"** (PC-tangentbordets NumLock-tangent, eller
  Clear på ett Apple-tangentbord): numpad-1 ger `KP_N1`, ALDRIG `KP_End`, och
  numpad-5 ger `KP_N5`, aldrig `KP_Begin`. En meny med genvägen "Num End"
  ska alltså aldrig gå att träffa på Mac — det är RÄTT.

- [ ] *[Ritytan — Metal och Core Text BLINT skrivna (TODO 27, CANVAS_2D etapp 1–12, 2026-10-09/10)]* **Två skärmar.** *Vad man gör:* dra galleriet till den andra skärmen
  och tillbaka. *Rätt utfall:* `windowDidChangeScreen:` mäter om och köar
  `WindowDisplayChanged` — linjalens rad visar den andra skärmens id och
  täthet, linjen mäter 100 mm där också och kartans skaltal följer. En skärm
  med Apples 72-dpi-uppskattning ger "mm: antagen" och "≈1:4000".

- [ ] *[Systemfältet, dockan och hovern i popuper — BLINT skrivet (TODO 69 och 68, SYSTEMFÄLTET, 2026-10-12)]* **Menyns plats på en ANDRA skärm** (`trayIconRect`: `w.screen` och
  dess `visibleFrame`). *Vad man gör:* med två skärmar och en menyrad på
  båda, högerklicka ikonen i den andra skärmens menyrad. *Rätt utfall:*
  menyn öppnas under menyraden på DEN skärmen.

- [ ] *[Fönster och timer — BLINT skrivet (TODO 78, FONSTER_OCH_TIMER, 2026-10-12)]* **`gfx::screens()` med flippen** (`metal_platform.mm` — `NSScreen.screens`,
  `frame`/`visibleFrame` genom `toPlacement`, primär = `screens[0]`). *Vad
  man gör:* två skärmar, den andra OVANFÖR eller till vänster; `demo
  --splash` och labbets spara/återställ. *Rätt utfall:* splashen mitt i
  primärskärmens synliga yta (under menyraden, ovanför dockan); återställd
  plats exakt.

- [ ] *[Fönster och timer — BLINT skrivet (TODO 78, FONSTER_OCH_TIMER, 2026-10-12)]* **CenterOwner** (`showOwned` → `clientToScreen` över ägarens
  `contentArea()`; meddelanderutan och filväljaren har den sedan 78). *Vad
  man gör:* öppna en meddelanderuta och filväljaren från ett fönster på en
  andra skärm. *Rätt utfall:* dialogen mitt över ägaren, på ägarens skärm.

- [ ] *[Ritytans textmått och den antagna skärmen — BLINT skrivet (TODO 83, REQ2_RITYTAN, 2026-10-13)]* **display_gate -v med en EXTERN skärm utan EDID.** *Rätt utfall:*
  `Assumed 3,7795 px/mm` i buffertens px både vid "Standard" och vid "Mer
  utrymme", och F5 är grön där. (Den inbyggda är grön 2026-10-14: Measured
  298 dpi i buffertens px, id `APP-A048-…`.)

- [ ] *[Grafikkorten — metal_gpu.mm, BLINT skrivet (REQ9 1, REQ9_GRAFIKKORTET, 2026-10-20)]* **En Intel-Mac med två kort och/eller eGPU**: `--gpus` och sedan
  `--gpu` för varje kort. *Rätt utfall:* Intel integrerat, AMD diskret, eGPU
  externt; loggen och K3 visar att varje kort ritar när det väljs.

- [ ] *[Grafikkorten — metal_gpu.mm, BLINT skrivet (REQ9 1, REQ9_GRAFIKKORTET, 2026-10-20)]* **Listan slår inte om systemets GPU**: på en Mac med automatisk
  grafikväxling, `terrain_perf --gpus` medan Aktivitetskontrollens
  GPU-kolumn/Energi-fliken är öppen. *Rätt utfall:* den kraftfulla GPU:n
  vaknar inte av listan.

- [ ] *[Träd, listor och bilder ur pixlar (TODO 75, TRAD_LISTOR_BILDER, 2026-10-12)]* **Bilder ur pixlar på en skärm med skala 1** (`picture.cpp`, `tool_button.cpp`). Retina-delen är grön (Erik 2026-10-21). *Vad man gör:* `demo --gallery`, grupp 5 och fliken "Paneler och remsor", grupp 9, på en extern skärm med skala 1. *Rätt utfall:* grupp 5:s tredje bild skarp, grupp 9:s ringikon i båda remsorna och tonad i den inaktiverade.

- [ ] *[Fönster och timer — BLINT skrivet (TODO 78, FONSTER_OCH_TIMER, 2026-10-12)]* **Geometrin och `placement()` på en ANDRA skärm** (`metal_window.mm`: `windowDidMove:`, `windowShouldZoom:toFrame:`, `trackNormalFrame`). En skärm är grön (Erik 2026-10-21). *Vad man gör:* i `demo --window-lab` flytta, zooma, minimera och återställ på den andra skärmen; "Spara geometrin" och "Öppna nytt med den sparade". *Rätt utfall:* geometriraden visar normalrutan under zoom; det nya fönstret hamnar exakt över det gamla, på den skärmen.

- [ ] *[App-API:t (APP_API — 2026-08-13)]* **`gfx::Key` på numpaden** (`metal_window.mm` `translateKey`). Skiljetecknen med svensk layout är gröna (Erik 2026-10-21); numpaden kräver ett tangentbord med numerisk del. *Vad man gör:* `mac_prov` (scratchpad) eller en `event()`-krok som loggar `e.key`: numpad-1 med och utan NumLock/Clear, och numpadens Enter på en fokuserad knapp. *Rätt utfall:* `KP_N1` i båda lägena (macOS levererar alltid `KP_*` — kontraktet vid `enum class Key`), och Enter aktiverar knappen (ihopfälld med `Return`). Faller det ut som `End` har macOS ett läge vi inte kände till, och kontraktet ska skrivas om.

### Navigationsklustret och numpaden — BLINT skrivet (TODO 31, 2026-10-07)

**Vad som ändrats:** `gfx::Key` fick `PageUp`/`PageDown`/`Insert` och
numpadens navigationsläge som egna poster (`KP_End` m.fl.). På Windows och
Linux är översättningen grindad (`tests/numpad_gate.cpp`); på macOS ska
numpaden ALDRIG ge navigationsposterna — kontraktet och tabellen står vid
`enum class Key` i `Glaze/gfx/include/gfx/events.h`.

**Var koden bor:** `Glaze/gfx/src/backend_metal/metal_window.mm`,
`translateKey`: keyCode 116 → `PageUp` (`kVK_PageUp`), 121 → `PageDown`
(`kVK_PageDown`) och **114 → `Insert` (`kVK_Help`)**. Det sista är ett
ANTAGANDE och inte kontrollerat mot Apples dokumentation: Events.h namnger
0x72 bara `kVK_Help` — det är den plats där ett PC-tangentbord har sin
Insert (USB HID 0x49 "Keyboard Insert"), och GLFW mappar den så.

**Vad man gör och rätt utfall:**

### Ritytans textmått och den antagna skärmen — BLINT skrivet (TODO 83, REQ2_RITYTAN, 2026-10-13)

Koden: reserven i `display_util.cpp` (96 dpi i BUFFERTENS px, ingen skala —
bufferten antas lika tät som panelen; en omräkning i "Mer utrymme"
byggs inte) och anropen i `metal_window.mm` `measureDisplay`; mätningen
`gfx::measureText` (`sdf.cpp`) bygger på att Core Texts `measure` och
`rasterGlyph` ger samma steg (båda genom reservens cache).

### Grafikkorten — metal_gpu.mm, BLINT skrivet (REQ9 1, REQ9_GRAFIKKORTET, 2026-10-20)

`Glaze/gfx/src/backend_metal/metal_gpu.mm` (listan, kortet i
`preferredMetalDevice`, `metalAdapterId`, `logDevice`) har aldrig kompilerats.
Den ska stå i BÅDE källistan och ARC-listan i `Glaze/gfx/CMakeLists.txt`.

### Uppladdningarna på Metal — Managed-vägen BLINT (TODO 102, REQ7_RITYTAN, 2026-10-14)

Koden: `Glaze/gfx/src/backend_metal/metal_scene.mm` (`bufferStorage`/
`wroteDirect`, `createBuffer`, `updateBuffer`) — statiska buffertar i Managed
och `didModifyRange:` efter varje direkt CPU-skrivning när GPU:n saknar delat
minne (`device.hasUnifiedMemory == NO`, en Intel-Mac med diskret GPU). Grenen
KOMPILERAS bara när den minsta macOS-versionen är under 27 (macOS 27 finns bara
för Apple silicon, och SDK:n avråder från Managed där) — på en M1 med macOS 27
byggs och körs den aldrig. Shared-vägen (Apple silicon) grindas av sviten.

- **Managed-vägen på en Intel-Mac med diskret GPU** — *Gör:* bygg på macOS 26
  eller äldre (eller med `-DCMAKE_OSX_DEPLOYMENT_TARGET=26.0`), kör
  `scene_pixel_gate` (A9–A11, B12) och `demo --gallery` → "Rityta"
  (panorera, zooma, vrid). *Rätt utfall:* fallen gröna; kartan utan
  artefakter — inga linjer eller bilder med gammalt eller halvt innehåll
  efter en ändring.

## Klippmaskerna och `glaze_clip` — BLINT skriven MSL

Koden: `kMslSceneClipSrc` (`Glaze/gfx/src/backend_metal/metal_renderer.mm`) —
`struct GlazeClipBlock` på fragmentbuffert 4, skärmmasken på texture(4),
världsmasken på texture(5), samplern på sampler(4), makron
`GLAZE_CLIP_PARAMS`/`GLAZE_CLIP_ARGS`, `glaze_clipScreen` och `glaze_clip` —
anropet sist i `linePs`, `fillPs`, `glyphPs` och `imagePs`
(`metal_scene.mm`, `metal_fill.mm`, `metal_glyph.mm`, `metal_image.mm`),
`bindSceneClip` (`metal_scene.mm`, också från `drawCustomMesh` i
`metal_program.mm`) och förspelet för egna program (`kMslPrelude` +
`kMslSceneClipSrc`). Maskerna är bara texturer att sampla — inga nya PSO:er.

- [ ] **Bygget**: biblioteken kompilerar (inga MSL-fel i loggen vid start) —
  särskilt `GlazeClipArgs` med en `constant`-pekare, texturer och en sampler som
  struct-medlemmar, och `any(uv < 0.0)` på en `float2`.
- [ ] **Grindarna**: `geom_gate` (KY), `mesh_program_gate` (K1–K6),
  `scene_pixel_gate` och `scene3d_pixel_gate` gröna, med `MTL_DEBUG_LAYER=1` —
  inga valideringsfel om obundna texturer på plats 4–5.
  *Rätt utfall:* K1/K3/K4 klipper rätt kvadrant, K2 klipper inte, K5 klipper
  utanför `screenRect`.
- [ ] **För ögat**: `demo` med en rityta vars lager klipps av ett polygonklipp
  med hål — kanten är mjuk, hålet visar bakgrunden, och inget ritas utanför
  klippet (yta, linje, text och bild) varken i 2D eller med tilt.

## Ritytans klipp: `glaze_clip` i 3D-programmen och ritytan på utskriftssidan — BLINT skriven

Koden: `Glaze/widgets/src/canvas/programs3d.cpp` (`kMeshMsl`, `kPointsMsl`:
fragmentfunktionen tar `GlazeClipArgs clip` sist och anropar
`glaze_clip(i.pos.xy, …, clip)`; punktmolnet klipper på punktens ankare),
`clip.cpp` (masker som render-mål, nästade `pushTarget` mitt i en ritning),
`painter.cpp` (`Painter::drawCanvas`) och `target3d.cpp`
(`renderCanvasTarget`).

- [ ] **Bygget**: Mesh- och Points-programmen kompilerar med den extra
  fragmentparametern (inga MSL-fel vid första ritningen av en mesh eller ett
  punktmoln).
- [ ] **Grindarna**: `painter_gate` (KL), `scene_pixel_gate` (M1–M4),
  `scene3d_pixel_gate` (KL4–KL8) och `print_gate` gröna, med
  `MTL_DEBUG_LAYER=1`. *Rätt utfall:* KL4 klipper väggen lodrätt på tre
  höjder, KL5 släpper bara punkterna vid x < 0, KL6 bakar lagrets klipp i
  draperingen, KL7 ritar markören hel förbi kanten, KL8 klipper bilden.
- [ ] **Nästlade mål**: ett lagerklipp med hål över en tiltad yta i 3D-målet
  och ett `save(Polygon)` i `onPaint` samtidigt — maskfyllningen ligger
  mitt i 3D-målets MSAA-ritning. *Rätt utfall:* ytan under målaren är oskadad
  (MSAA-innehållet förloras inte när masken pushas och poppas).
- [ ] **Utskriften**: en app som ritar en rityta på sidan med
  `Painter::drawCanvas` (två rutor, olika kameror) och skriver till PDF.
  *Rätt utfall:* rutorna har rätt mm-mått och rätt kameror, ritytans eget
  klipp och lagrens klipp gäller, och en karta med bilder har fullt skarpa
  bilder (sidan ritas om tills uppladdningen hunnit).

- [ ] **Mätcachen** (`Glaze/widgets/src/widget.cpp` `measure`, `app.cpp`
  handler-epoken): kör `measure_gate`, `layout_gate`, `groupbox_gate`,
  `label_gate` och `lang_gate`, och byt i demon språk, UI, stil och
  skärmskala medan galleriet är öppet.
  *Rätt utfall:* grindarna gröna; varje byte mäter om allt (inga avklippta
  eller för stora etiketter), och en tung panel går inte segt.

- **Klippets block och masker genom `packSceneClip`** (blint skrivet):
  `MetalRenderer::bindSceneClip` (`metal_scene.mm`) packar blocket med
  `packSceneClip` och binder om maskerna enligt `rebindClipMasks`
  (`Glaze/gfx/src/scene_clip.h`); `SceneClipBuf` är ersatt av
  `SceneClipBlock` (`metal_backend.h`). Ett världsklipp i 2D binds nu som
  skärmmask med en ruta som kan ha negativ höjd (karta med y uppåt).
  *Gör:* kör `scene_pixel_gate` (K, M), `painter_gate` (KL), `print_gate` och
  `canvas_gate`, och panorera demons karta med ✂ påslaget.
  *Rätt utfall:* grindarna gröna; klippet följer kartan vid panorering och
  zoom utan att flimra eller hamna spegelvänt, och inga Metal-valideringsfel.

- **Slates utseende och den tomma klippytan** (delad kod, provad på Windows):
  `demo --slate` visar alla komponenter. `Renderer::pushClip` lägger en tom
  snittyta på hela pixlar, och Metals scissor får den.
  *Gör:* kör `demo --slate`, rulla sidan på en skärm med bråkdelsskala och byt
  tema med F8 och läge med F9.
  *Rätt utfall:* inget streck över statusraden från en `DataGrid` utanför sidan,
  inga Metal-valideringsfel, och fönsterknapparna står till vänster utan kapsel
  med en ljusgrå hover.

- **Fönstrets gradient** (blint skrivet): `MetalRenderer::fillQuadCorners`
  (`metal_renderer.mm`) och det delade rutnätet `Renderer::fillRectCorners`.
  *Gör:* kör `gradient_gate` och `demo --login`, och växla läge med knappen uppe
  till höger.
  *Rätt utfall:* grinden grön; blått i övre vänstra hörnet mot vitt, ett dämpat
  blått mörkt, inga veck eller skarvar, och inga Metal-valideringsfel.

- **Menyer och glyfknappar i namnlisten** (delad kod, den speglade raden aldrig
  körd): `TopBar::extrasRect` (`top_bar.cpp`) och `layout_gate` fall 26, som hoppar
  över raden på macOS.
  *Gör:* kör `demo --slate` och `demo --login`, dra i fönstrets storlek, klicka på
  menyer, ⋯ och glyfer, och dra fönstret i tom yta.
  *Rätt utfall:* `[✕ – □] [glyfer] … Titel … [glyfer] [menyer] [ikon]`; titeln mitt i
  området som blir kvar, kortas och visas till sist inte, rubriker samlas under ⋯,
  och popuper hamnar under sin rubrik. Med Visa → Stor ikon står ikonen i högra
  hörnet över namnlisten och det första verktygsfältet, och fältets barn slutar före
  den (`ToolBar::childArea`).

- **En sida som bild** (delad kod, aldrig körd på Metal): `renderPageImage`
  (`Glaze/widgets/src/print.cpp`).
  *Gör:* kör `print_gate`, fall P8–P12.
  *Rätt utfall:* grinden grön, och inga Metal-valideringsfel.

- **Utskrift till fil** (blint skrivet): `MetalPrintDocument` och
  `beginPrintDocument` i `Glaze/gfx/src/backend_metal/metal_print.mm`.
  *Gör:* `setOutputFile` med en ny fil, en befintlig fil och en katalog utan
  skrivrätt; panelens eget sparval utan fil; Avbryt i systemets förloppspanel.
  *Rätt utfall:* filen blir en PDF och inget går till papper; katalogen ger
  `FileFailed`; panelens sparval fungerar som förut; Avbryt ger `Failed` med
  felbeskedet (orsaken går inte att läsa där).

- **Den stora ikonen bredvid flyttbara fält** (blint skrivet för högersidan):
  `DockHost::layoutIn` i `Glaze/widgets/src/widgets/dock_host.cpp` ger luckan
  `topEnd` när ikonen står till höger.
  *Gör:* `demo --slate`, menyerna i namnlisten, stor ikon, och fyll bandet med
  Visa → Verktygsfält → Lägg till fält.
  *Rätt utfall:* fälten slutar vid ikonen och krymper eller klipps där, och ikonen
  blir liten när inget fält är dockat överst.

- **Utskriftsdialogens utfall** (blint skrivet): `showPrintDialog` i
  `Glaze/gfx/src/backend_metal/metal_print.mm` svarar `PrintDialogResult`.
  *Gör:* kör `print_gate` fall P15, och Avbryt i dialogen i en app.
  *Rätt utfall:* grinden grön; efter Avbryt `showDialog` false och `lastError()` tom.

- **De ritade ikonerna, tecknen och ikonarket** (delad kod, körd bara på
  Windows): standardikonerna och appens i `Glaze/widgets/src/stock_icon.cpp`,
  tecknen (`check`, `checkDash`, `cross`, `chevron`, `pixelLinjer`) i
  `Glaze/widgets/src/draw.cpp` och arket i `Glaze/widgets/src/icon_sheet.cpp`.
  *Gör:* `demo --icons` i ljust och mörkt, kryssa "Inaktivera knapparna";
  `demo.app/Contents/MacOS/demo --icons-sheet ark.png`; kryssrutorna i
  `demo --slate`.
  *Rätt utfall:* glyferna, skylten och bocken ser ut som på Windows, knapparna
  blir mono och tonade när de inaktiveras, och arket skrivs.

- **Klippet läses i världspunkten** (blint skrivet MSL): Fill-, Line-, Glyph-
  och Image-programmen anropar `glaze_clip(px, världspunkt)` i stället för
  `glaze_clipScreen` (`metal_fill.mm`, `metal_scene.mm`, `metal_glyph.mm`,
  `metal_image.mm` — Image har en ny interpolant `world`).
  *Gör:* kör `scene_pixel_gate`, `scene3d_pixel_gate` (KL4–KL8),
  `painter_gate` (KL12, KL13), `canvas3d_gate` (KP3D del 5) och
  `canvas_perf3d` (serien K); `terrain_perf --synlig --klipp --steg 4`.
  *Rätt utfall:* grindarna gröna med `MTL_DEBUG_LAYER=1`, K-serien 0
  fyllningar per kameraändring, och ingen rad "en klippyta går inte att fylla".

- **Det flytande verktygsfältets tangentbord** (delad kod, körd bara på
  Windows): ägaren skickar tangenterna vidare till ett `noActivate`-fönster som
  ett tryck gett fokus (`keysFromOwner_` i `Glaze/widgets/src/app_window.cpp`).
  *Gör:* `demo --slate`, lossa fältet "Verktyg", skriv i sökfältet, välj i
  listan med pilarna, tryck sedan i huvudfönstret och skriv där; kör `dock_gate`
  (FK1–FK5).
  *Rätt utfall:* tecknen hamnar där man senast tryckte; en nonactivating panel
  levererar tangenterna till ägaren och huvudfönstret förblir key.

- **Panelrubriken och PropertyGrids typade rader** (delad kod): rollen
  `panelHeader` och griden med kryssruta, färg, tal och rubrikrader.
  *Gör:* `demo --dock` och `demo --slate` i Glaze, Slate och Cad,
  ljust och mörkt; öppna färgväljaren i en rullad grid.
  *Rätt utfall:* rubrikraden syns mot panelen, färgpopupen öppnas under cellen
  och den inaktiva griden står infälld och dämpad.

- **Rullningslisternas synlighet** (delad kod, körd bara på Windows): `Auto`
  döljer listorna `Style::scrollbarAutoHideMs` (1 s) efter den senaste
  rullningen eller pekarrörelsen, med fönstrets timer (`scrollbar_fade.cpp`,
  `Window::startTimer`).
  *Gör:* `demo --slate`; rulla en lista med styrplattan och med hjulet, rör
  pekaren över den och låt den vara; kör `scrollbar_gate`.
  *Rätt utfall:* listorna syns vid rullning och pekarrörelse och är borta en
  sekund efter, utan att appen ritar mellan; rullningen fungerar också när de är
  dolda.

- **Tabellernas typade celler, kategorier och kolumnlägen** (delad kod, körd bara
  på Windows): `DataGrid`, `ListView` och `PropertyGrid` i `demo --tables`.
  *Gör:* prova reglagen i fönstret — kryss, färg (Swatch/Hex/Both), tal med
  enhet, vallista med ikoner, knappcellen, kategorierna, kolumnlägena, Enter och
  Tab; dra i fönsterkanten och klicka sedan i en cell; öppna en vallista och en
  färgpopup.
  *Rätt utfall:* som på Windows; fönstret står kvar i den dragna storleken efter
  klicket (`AppWindow::trackClientSize`), och popupernas kant syns mot ytan bakom.

### Ritytans minneskonto och rumsliga träd

Ingen backendkod är ändrad — kontot (`Glaze/widgets/src/memory_ledger.cpp`) och
trädet (`Glaze/widgets/src/canvas/run_index.cpp`) är gemensamma — men grindarna
är bara körda på Windows.

- [ ] **Grindarna och mätningen.** *Vad man gör:* `painter_gate` (MB),
  `geom_gate` (TR), `canvas_gate` (MU), `canvas_perf3d` (G och resten) och
  `terrain_perf --rå`, också med `MTL_DEBUG_LAYER=1`. *Rätt utfall:* gröna, och
  sessionen går igenom. En chunk som vräkts över budgeten och blir synlig först
  inne i ett draperingsmål laddas upp där — `upload_breaks` får vara över 0 då,
  men bilden ska vara rätt.

### Ritytans renderingstråd — scen-kontexten (BLINT skriven)

`Glaze/gfx/src/backend_metal/metal_scene_context.mm` och ändringarna i
`metal_renderer.mm` (`initHeadless`, `initQueueAndPipeline`, `initPrograms`,
`lastCommitted`, autorelease-poolen per offscreen-block, ringnollningen i
`beginOffscreen` för en ren scen-renderare) är skrivna utan att kompileras.
Scen-renderaren delar fönstrets `MTLDevice` och har en egen kommandokö; den
delade bilden är samma `MTLTexture`, och `beginWrite` väntar in fönstrets
senast committade kommandobuffert.

- [ ] **Bygget.** *Vad man gör:* bygger med `-DGLAZE_TESTS=ON`. *Rätt utfall:*
  0 fel och 0 varningar; `metal_scene_context.mm` står i både källistan och
  ARC-listan i `Glaze/gfx/CMakeLists.txt`.
- [ ] **`scene_context_gate`.** *Vad man gör:* kör den, också med
  `MTL_DEBUG_LAYER=1`. *Rätt utfall:* S1–S4 gröna och inga valideringsfel —
  särskilt att en bild aldrig skrivs medan fönstrets kommandobuffert läser den.
- [ ] **`canvas_thread_gate`.** *Vad man gör:* kör den, också med
  `MTL_DEBUG_LAYER=1`. *Rätt utfall:* T1–T8 gröna.
- [ ] **En app med en rityta.** *Vad man gör:* `demo`, panorerar och zoomar
  ritytan, ändrar fönstrets storlek, stänger fönstret mitt i en rörelse.
  *Rätt utfall:* scenen följer, ingen halv bild, ingen hängning vid
  stängningen. Med `GLAZE_CANVAS_THREAD=0` ritar fönstret scenen själv och
  bilden är densamma.

## Bildtakten och djupets form — BLINT på macOS

- [ ] **Bygget.** `Mat4d::toDevice`/`inverseToDevice`, `gfx::depthReversed()`
  (false här, `metal_image.mm`), `Renderer::resumeTarget`, `ScreenInfo::refreshHz`
  (0 här — skärmens takt läses inte) och ritytans bildtakt är aldrig
  kompilerade på macOS. *Rätt utfall:* 0 varningar.
- [ ] **`resumeTarget` på ett mål med MSAA.** Ritytans bildtakt fortsätter
  rita i 3D-målet utan att rensa det (`renderView`, target3d.cpp). Metal löser
  upp ett MSAA-mål när det lämnas, och behåller provtagningen bara medan målet
  ligger kvar i målstacken (`resolveTarget`) — ett mål som POPPATS och sedan
  tas upp igen har alltså bara den upplösta bilden kvar, och djupet är
  DontCare. *Vad man gör:* en rityta med `setFramePacing(Fps)` och en scen
  för tung för takten, kameran still. *Rätt utfall:* bilden fylls på steg för
  steg och blir till slut densamma som med `DrawAll`. Blir kanterna taggiga
  eller ytor ritade i fel djupordning mellan stegen ska ett mål som tas upp
  igen behålla färgen OCH djupet (Store i stället för resolve/DontCare när
  ritytan ritar i steg).
- [ ] **Bildtakten i en app.** *Vad man gör:* samma scen, rör kameran.
  *Rätt utfall:* rörelsen flyter, det största syns först, och när kameran
  står still fylls resten på; `frameComplete()` blir sann.
- [ ] **Djupets form.** macOS lagrar djupet med 0 vid närplanet som förut.
  Ytor nära varandra i en kilometerstor scen med ett litet närplan flimrar
  där (TODO: omvänt djup på macOS och Linux) — det är väntat, inte ett fel i
  den här ändringen.

## Dra och släpp från andra program — BLINT på macOS

`metal_drop.mm` och vyns `NSDraggingDestination`-metoder i `metal_window.mm`
(backend_metal/CLAUDE.md, "SLÄPPMÅLET"). Provas i `demo --gallery`, fliken
Interaktion, zonen "Släpp här" i grupp 12.

- [ ] **Bygget.** `metal_drop.mm` (källistan och ARC-listan) och vyns metoder
  är aldrig kompilerade. *Rätt utfall:* 0 varningar.
- [ ] **Filer från Finder.** En och flera filer, namn med åäö och mellanslag,
  till zonen. *Rätt utfall:* markören visar + över zonen och förbud utanför
  den, zonen ramas in, och släppet skriver filnamnen i zonen och statusraden.
- [ ] **Filreferenser.** En fil ur Finders sidofält eller Senaste
  (`/.file/id=…`). *Rätt utfall:* den riktiga sökvägen, inte `/.file/id=`.
- [ ] **Text ur Safari.** Markera text och dra den till zonen. *Rätt utfall:*
  texten i zonen.
- [ ] **Retina.** *Rätt utfall:* ramen hamnar på zonen, inte förskjuten.
- [ ] **Cmd-drag** (källan erbjuder bara Move). *Rätt utfall:* förbud.
- [ ] **Fillöfte** (en bild ur Bilder). *Rätt utfall:* förbud eller inget
  släpp, ingen krasch.
- [ ] **Vila.** Håll draget stilla över zonen. *Rätt utfall:* ingen CPU —
  `wantsPeriodicDraggingUpdates` är NO.
- [ ] **dnd_gate E1–E14** i sviten. *Rätt utfall:* gröna.

## CAD mot förlagan — utfällningarna, paletterna och demoCad (grenen `cad-forlagan`, 2026-12-10)

Delad kod i widget-lagret, körd bara på Windows; ingen backendkod är ändrad.

- [ ] **Det lyfta lagret och menyfliksfältets utfällningar** (`Widget::setLifted`,
  `AppWindow::drawLifted`/`collectLiftedDamage`, `ribbon*.cpp`). *Gör:* demoCad —
  minimera fältet och tryck på en flik; smalna fönstret tills grupperna blir
  knappar och tryck på en; gruppens ▾ och knappnålen; minimeringens fyra lägen
  bakom ▾ bredvid knappen. Kör `lift_gate` och `ribbon_gate`. *Rätt utfall:*
  utfällningen ligger OVANPÅ ritytan utan att ritytan flyttar, glider fram, inga
  spöken när den fälls in, och den fälls in när pekaren och fokus lämnat den.
- [ ] **Lodrät rubrik på en flytande panel** (`DockPanel::setHeaderSide`,
  `dock_header.cpp`). *Gör:* demoCad, gör "Verktygspaletter" flytande (▾ →
  Flytande). *Rätt utfall:* rubriken står som en remsa längs vänsterkanten,
  stäng överst och ▾ under, titeln uppifrån och ned och skarp; ett drag i
  remsan flyttar fönstret och ett dubbelklick dockar panelen, och då står
  rubriken överst igen.
- [ ] **Cads sneda dokumentflikar** (`Draw::slanted` — rad för rad i fysiska px,
  `tab_row.cpp`). *Gör:* demoCad på Retina och på en skärm med skala 1;
  filflikarna och Modell/Layout-raden. *Rätt utfall:* den valda flikens sneda
  kanter jämna utan trappsteg eller glipor, och strecken mellan flikarna raka.
- [ ] **demoCads hårkors och kommandorad** (ritytans `setCursor(Hidden)`,
  `onPaintOverlay`; `Panel::setBackground` och `TextInput::setBackground` med
  alfa över ritytan). *Gör:* demoCad — för pekaren över ritytan, över
  vyetiketten och kommandoraden och ut ur fönstret; skriv i kommandoraden.
  *Rätt utfall:* över ritytan syns bara hårkorset (systemets pekare dold) och
  statusradens koordinater följer; över etiketterna, knapparna och fältet är
  pekaren tillbaka; utanför fönstret försvinner hårkorset. Kommandoradens
  mörka del och ljusa fält är halvgenomskinliga mot rutnätet, och texten är mörk.

## Utseendet per fönster, ärvt som förval (grenen `utseende-per-fonster`, 2026-12-11)

Delad kod i widget-lagret (`AppWindow::setWindowUI` m.fl., `refreshAppearance`),
körd bara på Windows; ingen backendkod är ändrad.

- [ ] **Ett fönster i en annan ritning än appen.** *Gör:* demo — Arkiv ▸ Nytt
  fönster, välj "Cad" i "Fönstrets utseende"; öppna där Om…, Visa
  meddelanderutan, Fritt fönster och en vallista, och håll pekaren över en
  knapp. *Rätt utfall:* det andra fönstret, dialogerna, meddelanderutan, det
  fria fönstret, listans popup och tooltipen ritas i Cad med Graphite, i rätt
  storlek från första bilden; huvudfönstret står kvar i appens utseende. "Ärvt"
  tar tillbaka huvudfönstrets.
- [ ] **Stilbyte med en öppen popup.** *Gör:* `appearance_gate` (U11 byter
  ägarens stil med en popup öppen — för hand går det inte, ett klick i
  huvudfönstret stänger listan först). *Rätt utfall:* grön.
- [ ] **Appens byte når bara de som ärver.** *Gör:* demo — det andra fönstret i
  Cad, byt ritning och läge i huvudfönstret. *Rätt utfall:* huvudfönstret
  byter; det andra fönstret står kvar i Cad, med appens läge bara när dess eget
  inte är satt.

## Sidopaketet Ipc (grenen `ipc`, 2026-12-11)

POSIX-delen av `Ipc/` är skriven BLINT: `process_posix.cpp`, `os_posix.cpp`,
`channel_posix.cpp` och Terminalens `pty_posix.cpp`, som nu tar programmet och
miljön ur Ipc.

- [ ] **Bygget och grindarna.** *Gör:* den statiska och den delade sviten;
  `ipc_gate` och `terminal_gate` direkt. *Rätt utfall:* 0 varningar, båda gröna
  (`ipc_gate` 77 betyder att något inte gick att köra — läs raden).
- [ ] **Kanalens katalog och `sun_path`.** *Gör:* `ipc_gate` utan dess egen
  katalog (ett program med `Server::listen("x")`), titta i
  `getconf DARWIN_USER_CACHE_DIR`. *Rätt utfall:* katalogen `glaze-ipc` med
  0700, socketen `x.<session>` 0600 och `x.<session>.lock` bredvid; vägen ryms (annars
  `InvalidArgument` med längden i texten). Kanalen finns kvar efter en natt
  (dirhelper rensar `$TMPDIR`, inte cache-katalogen).
- [ ] **Sessionen.** *Gör:* SAMMA användare — appen med `SingleInstance` från
  Terminal.app och samma app genom `ssh localhost`. *Rätt utfall:* var sin
  primär (två sessioner ger två namn ur `SessionGetInfo`); två starter i samma
  session ger en primär och en sekundär.
- [ ] **Ett stoppat barn** (`waitForExitEvent`, kqueue NOTE_EXIT). *Gör:* en
  `Process` som kör `sleep 30`; `kill -STOP <pid>`, vänta, `kill -CONT <pid>`.
  *Rätt utfall:* inget `onExit` medan barnet står stoppat; `onExit` med 0 när
  det sovit klart, och `kill()` under stoppet ger 137.
- [ ] **En server som inte tar emot** (connect icke-blockerande). *Gör:* en
  Server i en process som stoppas med `kill -STOP`, 20 klienter med
  `connect(n, 2 s)`. *Rätt utfall:* klienterna får `Timeout` eller `NotFound`
  inom tidsgränsen och deras `close()` hänger inte.
- [ ] **`waitid(WNOWAIT)` och `kill()` av gruppen.** *Gör:* `ipc_gate` P5, P6 och
  P9 (ett träd som dödas, destruktorn mitt i en körning, slutkoden 137). *Rätt utfall:* gröna, och
  inga zombier kvar i `ps -o stat` efter grinden.
- [ ] **`posix_spawn` med `addchdir_np` och CLOEXEC_DEFAULT** (macOS 10.15+).
  *Gör:* `ipc_gate` P2–P4. *Rätt utfall:* arbetskatalogen och miljön når
  barnet, och inga öppna filer ärvs (`lsof -p` på ett sovande barn).

## Filväljarens favoriter, OneDrive, ny mapp och sidoknapparna (grenen `filvaljaren`, 2026-12-22)

BLINT skrivet: sidoknapparna (`metal_window.mm`, `otherButton`) och OneDrive
(`metal_platform.mm`, `~/Library/CloudStorage`). Resten är gemensam kod
(`file_dialog.cpp`), grindad på Linux. Öppna filväljaren med `demo --gallery` →
grupp 21 → "…".

- [ ] **Bygget och `filedialog_gate`.** *Rätt utfall:* 0 varningar, grön (H11 och
  W20–W22 är nya).
- [ ] **OneDrive.** *Gör:* öppna filväljaren på en Mac med OneDrive inloggat.
  *Rätt utfall:* en rad med ett moln per konto ("OneDrive" för det privata), och
  att öppna dialogen ger ingen behörighetsfråga från macOS — frågan får komma
  först när man går in i mappen.
- [ ] **Sidoknapparna.** *Gör:* en mus med bakåt och framåt; gå in i två mappar,
  bakåt två gånger, framåt en gång. *Rätt utfall:* ett steg per tryck. En
  mittenklick i en rityta panorerar som förut.
- [ ] **Drag från Finder till Favoriter.** *Gör:* dra en mapp, sedan en fil, till
  platslistan. *Rätt utfall:* mappen blir en favorit; filen tas inte emot.
- [ ] **Radera och Byt namn.** BLINT: `moveToTrash` (`metal_platform.mm`). *Gör:* skapa en
  mapp i dialogen, markera den, F2 och ett nytt namn; Del → Nej, Del → Ja. *Rätt
  utfall:* Nej lämnar mappen; efter Ja ligger den i papperskorgen och går att
  återställa.

## Aktivitetsfältets fråga och stängningens vandring (0.17.1)

- [ ] **Bygget och en fråga i ett ägt fönster.** BLINT: `gfx::hideFromTaskbarAvailable`
  (`metal_tray.mm`, false) och `App::confirmClose` över en kopia av de ägda
  (`app.cpp`). *Gör:* bygg, kör `window_gate`, `dialog_gate` och `dock_gate`.
  *Rätt utfall:* 0 varningar, gröna.

## Helskärmen och terminalens storlek (0.18.0)

BLINT: `setFullscreen` (`metal_window.mm`, `applyFullscreen` och delegatens sex
metoder) och de tomma drag-funktionerna i `metal_drop.mm`. `demo --terminals`: F11
(Fn+F11) och glyfen i namnlisten.

- [ ] **Bygget och `fullscreen_gate`, `geometry_gate`, `dock_gate`,
  `dock_fill_gate`, `terminal_gate`, `terminal_ui_gate`.** *Rätt utfall:* 0
  varningar, gröna. Animationen tar tid; grinden väntar upp till 6 s per byte.
- [ ] **In och ut, och en snabb dubbel växling.** *Rätt utfall:* ett eget skrivbord,
  samma storlek och plats tillbaka; två snabba F11 slutar i det sista läget.
- [ ] **Minimera i helskärm** (`minimize()`). *Rätt utfall:* fönstret minimeras och
  kommer tillbaka i helskärm; gör AppKit ingenting ska degraderingen skrivas i
  `gfx/window.h`.
- [ ] **En storlek satt i maximerat läge** (`setSize` lagras nu i stället för att
  krympa det zoomade fönstret). *Rätt utfall:* den gäller vid återställningen.
- [ ] **Escape lämnar INTE helskärmen** — den är terminalens.
- [ ] **Pekaren i överkanten.** *Rätt utfall:* macOS menyrad visas, men inga
  fönsterknappar över vår yta.
- [ ] **Dialog, meny och en flytande panel.** *Gör:* öppna dem i helskärm. *Rätt
  utfall:* de syns i samma Space, ovanpå.
- [ ] **`hide()` + `show()` och stängning i helskärm.** *Rätt utfall:* ingen tom
  Space blir kvar; fönstret kommer tillbaka i helskärm.
- [ ] **Gröna knappen vid `Chrome::Native`, ett fast och ett ramlöst fönster.** *Rätt
  utfall:* `WindowFullscreenChanged` kommer, och storleken är rätt efteråt.
- [ ] **Terminalen när fönstret ändras.** *Gör:* `demo --terminals`, dra kanten fram
  och tillbaka med text i historiken. *Rätt utfall:* raderna bryts om, prompten ren.

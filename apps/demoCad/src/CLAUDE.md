# CLAUDE.md — apps/demoCad/src

**demoCad** — ett ritprograms GRÄNSSNITT i ritningen **Cad** med temat
**Graphite**: arbetsytan där Cad bedöms och där menyfliksfältet, de
hopfällbara avsnitten och flikremsan visas när de finns. Riktningen och
etapperna står i [doc/research/CAD_UI.md](../../../doc/research/CAD_UI.md).
Del av GlazeUI — se [root /CLAUDE.md](../../../CLAUDE.md) för tre-fils-modellen
och de hårda reglerna; mönstret för ett fönster är [apps/demo/src/](../../demo/src/CLAUDE.md).

**BARA GRÄNSSNITTET** (Erik 2026-12-10): ingen funktion bakom knappar,
rullgardiner och listor, och demoCad blir aldrig mer än någon liten popup eller
text. Det som rör sig är ramverkets eget — dockningen, flikarna, menyerna,
ritytans panorering och zoom. **95 % av ett stort ritprograms upplägg, men
GlazeUI**: kapselklustret, ramverkets ikoner och typsnitt, programknappen är
appens ikon. Inga andra programs namn, logotyper eller ikoner.

## Filer

- **`cad_window.h/.glazeui/.cpp`** — huvudfönstret, en TRIPLETT: hela fönstret
  står i `.glazeui` (hård regel 8) — namnlistens barn (snabbåtkomstfältet med
  ångra ▾ och gör om ▾ som DELADE glyfknappar och anpassa-menyn ▾, sökrutan med
  sin glyf, hjälpen ▾; titeln mitt i fönstret,
  `topBar.setCenterTitle`), programmenyn på den stora programikonen,
  menyfliksfältet `menyband` (fliken Start med grupperna Rita, Ändra,
  Kommentarer, Lager, Block, Egenskaper med dialogstartare, Grupper, Verktyg,
  Urklipp och Vy — stora, mellanstora och små verktyg som i förlagan, texter på
  två rader (`"Lager-\negenskaper"`), FLER VERKTYG under gruppens ▾
  (`setExpanderStart` — Rita och Block små knappar i följd, Kommentarer fyra
  stilrader med ikon och rullgardin i en vågrät `StackPanel`) och Egenskapers tre rullgardiner för färg,
  linjetjocklek och linjetyp; de andra flikarna tomma; den kontextuella
  Textredigerare dold tills en text redigeras; ritverktygen har RIKA tooltips —
  rubrik och beskrivning, Linje också en bild). Fönstret är 1680 brett, så
  Start-flikens grupper står okollapsade. Filflikarna `filflikar` (☰ och `+`) tar
  hela ytan under menyfliksfältet; på ritningssidan dockningsytan `vard`, med en
  luft ovanför statusraden (`bottom`) (Egenskaper till
  vänster med kategorier, "Externa referenser" onålad vid vänsterkanten (ett
  stående handtag med titeln vriden, som fälls ut vid vila), Lager över
  Verktygspaletter till höger — med rubriken som stående remsa när den flyter
  (`setHeaderSide`) — paletten har stående flikar i ytterkanten (en
  `TabStrip` med `Alignment::Right`) och är en rullande `StackPanel` med fyra
  `Expander`-avsnitt (Rita, Ändra, Kommentarer och ett fällt Block), vart och
  ett med en vågrät stapel ikonknappar), ritytan i huvudytan (med
  rutnät och huvudlinjer var femte i förlagans färger, X- och Y-axeln i lager 0,
  planlösningen som former i fem lager, vyetiketten som tre etiketter
  `[-]`/`[Ovan]`/`[2D-trådram]` som öppnar var sin meny, visningsfönstrets tre
  glyfknappar uppe till höger och KOMMANDORADEN över ritytans nederkant — en
  `Panel` med mörk halvgenomskinlig yta (`setBackground`) och greppet, ✕,
  inställningarna, de senaste kommandona och historiken ▲ som glyfknappar med
  menyer, och fältet ljust med mörk text (`TextInput::setBackground`/`setColor`/
  `setPlaceholderColor`)) och statusraden — Modell/Layout-flikarna först (en
  `TabStrip` med ☰ och `+` som växer fram till koordinaterna, `setFlexGrow`), koordinaterna till höger bredvid MODELL och
  lägesknapparna som glyfknappar (påslaget läge = en blå glyf).
  RITYTANS HUD är appens `onPaintOverlay` (`ritaHud`): hårkorset vid pekaren —
  ritytans pekare är dold (`setCursor(Hidden)`), overlayn ritas om vid varje
  rörelse och korset KLIPPS kring kommandoraden (`Painter::save(Polygon)` med
  raden som hål, mätt där den står) —, UCS-ikonen i nedre vänstra hörnet och
  vykuben med kompassen uppe till höger, bara bilden; under kuben WCS ▾, en
  verktygsknapp med meny (`wcsKnapp`, placerad i `.glazeui` under kubens mitt —
  kubens mått står i `.cpp`). Pekarens världspunkt står i statusradens
  koordinater, i mm.
  EGENSKAPSPALETTEN har urvalsraden överst (en `Panel` med genomskinlig yta: urvalslistan och tre
  glyfknappar ankrade från höger) och kategorierna Allmänt, 3D-visualisering, Utskriftsstil, Vy och Övrigt.
  `.cpp` bär `onLoad`: `setUI(Cad)` och mörkt läge — APPENS val i drift, för designraden
  (`ui=Cad theme=cad(Graphite)`) beskriver bara ritbordet — och palettens BILDER, som `.glazeui` inte bär:
  färgrutorna, färghjulet och linjeproven (`Bitmap`s i sitt förhållande, `fyllEgenskapsbilder`; menyfliksfältets
  färg-, linjetjockleks- och linjetypslistor samma bilder genom `fyllBandbilder`, och lagervalet EN bild per
  rad med lampan, solen, låset och färgrutan, `lagerBild`, kantutjämnade former i appens pixlar), och
  "Välj färg…", som POSTAR färgdialogen (händelsen kommer ur vallistans popup) och lägger färgen i listan.
  **`roundtrip_gate` läser filen byte-identiskt och med spar-policyn** — en
  handredigering ska stå i GlazeBuilders kanoniska form (block per medlem i
  adopt-ordning, kopplingarna, trädbygget, sist `dockPanel`/`activate`), och
  glaze-render ska läsa den med exit 0 utan opaka rader.
- **`cad_icons.cpp`** — appens RITADE ikoner (`GLAZE_REGISTER_ICON`): färghjulet, Tänj, Hänvisning, Matcha
  egenskaper, Linjetyp och Linjetjocklek. glaze-render känner dem inte och ritar bilden i deras ställe. Granskas på ett ikonark
  med `glaze-icons apps/demoCad/src/cad_icons.cpp -o ark.png`.
- **`main.cpp`** — `CadWindow win; return win.run();`.

## Konventioner

- **Texterna är svenska LITERALER**, inte tr-id: en verkstad för utseendet, som
  `demo --slate`. Ingen `language.bin`.
- **Ikonerna är ramverkets standardikoner** (`glaze::stockIcon(…, 16,
  glaze::IconStyle::Auto)`), så appen har ingen `assets.bin`. En ikon som
  saknas bland dem ritas med `GLAZE_REGISTER_ICON` i en egen cpp här.
- **Ritytans färger är DATA** (formerna följer inte temat): ytan är alltid mörk
  (`setBackground`), också i ljust läge, och linjerna har lagrens färger.
- **Mått i UI:t kommer ur stilen** — inga `height` på kontroller. Paletternas
  bredd och kolumnerna är appens tal.
- Det som demoCad visar att ramverket SAKNAR (fältets utfällning ovanpå
  ritytan, roterad text) byggs i ramverket, aldrig som en egen widget här.

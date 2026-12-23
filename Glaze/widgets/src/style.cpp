// Mått-tabellerna. HÄR bor varje tal som styr utseendet — widget-kod och
// Draw är fria från sifferkonstanter (se glaze/style.h).

#include "glaze/style.h"

#include <gfx/text.h>

namespace glaze {
namespace {

// Slate::Regular — BASEN. Mjukt rundade kontroller, tunn ram, diskret
// upphöjning. Widgetarnas `default:`-gren ritar Slate, så allt som inte
// uttryckligen avviker ser ut så här.
//
// VARJE UI ÄGER SINA EGNA styles (se noten i style.h): den här heter
// "Regular" och så gör de två andra också. Att de tre Regular är olika
// stora är i sin ordning — de tillhör olika ritningar och jämförs aldrig.
// Att de två andra tabellerna DELTAR från den här är en implementationsdetalj
// som håller dem synkade vid nya fält, inte ett släktskap i modellen.
constexpr Style kSlateRegular{
    /* name           */ "Regular",   // lang_gate:rad stilens API-namn (styleAt)
    /* uiFontSize     */ gfx::fontsize::kUi,   // fasadens konstant = basen
    /* headingFontSize*/ gfx::fontsize::kUiHeading,
    /* cornerRadius   */ 4.0f,
    /* borderWidth    */ 0.0f,   // hårlinje — se fältets doc i style.h
    /* focusOffset    */ 1.0f,   // en tunn linje tätt intill kontrollen
    /* focusWidth     */ 1.0f,

    /* sheenLower     */ 0.0f,   // Slate lamineras inte — se style.h
    /* sheenUpper     */ 0.0f,

    /* raiseDy        */ 1.0f,
    /* raiseBlur      */ 2.0f,
    /* raiseBlurHover */ 3.0f,

    /* buttonRadius   */ 4.0f,   // = cornerRadius; Slate skiljer dem inte
    /* buttonPadX     */ 12.0f,
    /* buttonPadY     */ 3.0f,   // höjden 14.72 + 2 × 3 = 20.7
    /* buttonShadowDy   */ 0.0f,   // Slate lyfter med raise* i stället
    /* buttonShadowBlur */ 0.0f,
    /* buttonPressShift */ 0.0f,   // Slate sjunker inte vid tryck
    /* iconGap        */ 6.0f,
    /* iconFallback   */ 16.0f,

    /* checkSize      */ 14.0f,
    /* checkRadius    */ 3.0f,
    /* checkGap       */ 8.0f,
    /* checkStroke    */ 2.0f,   // två fysiska px vid skala 1: en bock i
                                 // 45° på en färgad ruta behöver tyngden

    /* fieldPadX      */ 8.0f,
    /* fieldPadY      */ 3.0f,   // samma höjd som knappen
    /* fieldDefaultW  */ 120.0f,
    /* caretWidth     */ 1.0f,
    /* caretMargin    */ 2.0f,

    /* listRowH       */ 26.0f,
    /* listPadX       */ 8.0f,
    /* chevronW       */ 4.5f,
    /* chevronH       */ 2.5f,
    /* dropMaxRows    */ 10,

    /* scrollThick    */ 10.0f,
    /* scrollPad      */ 2.0f,
    /* scrollThumbMin */ 24.0f,
    /* scrollDefaultLen */ 200.0f,   // se *DefaultLen-noten nedanför tabellen
    /* wheelStep      */ 40.0f,

    // ⚠ POSITIONELL LITERAL — kSlateRegular är den ENDA i filen (Glaze och
    // Cad constexpr-kopierar och muterar PER NAMN och är därför
    // säkra). En rad på fel plats KOMPILERAR och förskjuter allt efter sig
    // tyst. `panelRadius` står här därför att den står FÖRST i sin grupp i
    // style.h — ordningen måste vara densamma i båda filerna.
    /* panelRadius    */ 0.0f,   // fyrkantigt; utseendepasset äger värdet
    /* panelInset     */ 1.0f,
    /* gridRowH       */ 26.0f,
    /* gridNameW      */ 110.0f,
    /* gridPadX       */ 8.0f,
    /* tabMarkerW     */ 2.0f,   // ritas bara av Cad — se style.h

    // HÄRLEDD, inte vald: kapselns ände är en halvcirkel med radien
    // capsuleH/2 = 13, och den ska ha SAMMA luft mot fönsterhörnet som mot
    // barens över- och underkant, dvs. (barHeight − capsuleH)/2 = 3. Då är
    // fönsterhörnets radie 13 + 3 = 16 — och eftersom 13 + 3 också är
    // barHeight/2 hamnar de två bågarna KONCENTRISKT: exakt 3 px luft hela
    // vägen runt kapselns ände. Ändras barHeight eller capsuleH måste den
    // här raden räknas om, annars glider bågarna isär.
    /* windowRadius   */ 16.0f,

    /* barHeight      */ 32.0f,
    /* statusBarH     */ 28.0f,   // en kontroll (20.7) med luft över och under
    /* captionBtnW    */ 46.0f,
    /* captionGlyph   */ 5.0f,
    /* captionStroke  */ 0.0f,   // hårlinje — backend-chromets utseende
    /* restoreOffset  */ 2.0f,
    /* trafficSize    */ 14.0f,
    /* trafficGlyph   */ 4.2f,
    /* trafficStroke  */ 1.5f,
    /* capsuleH       */ 26.0f,   // efter GNOME:s kapsel
    /* capsuleSeg     */ 34.0f,
    /* capsuleInset   */ 2.0f,
    /* capsuleStroke  */ 1.2f,

    /* separatorThickness */ 0.0f,   // hårlinje — den klassiska skiljelinjen
    /* separatorInset     */ 4.0f,
    /* separatorDefaultLen */ 200.0f,

    /* linkUnderline      */ 0.0f,   // hårlinje — som webbens standardlänk
    /* linkGap            */ 1.0f,

    /* radioSize          */ 14.0f,   // samma ruta som checkboxen
    /* radioDot           */ 6.0f,
    /* radioGap           */ 8.0f,
    /* radioStroke        */ 1.0f,

    /* sliderTrack        */ 4.0f,
    /* sliderThumb        */ 16.0f,
    /* sliderPad          */ 8.0f,
    /* sliderDefaultLen   */ 200.0f,
    /* sliderShadowDy     */ 0.0f,   // Slates tumme är platt (skrivet
    /* sliderShadowBlur   */ 0.0f,   // undantag från princip 5: bara Button
                                     // lyfter i Slate)

    /* progressHeight     */ 8.0f,
    /* progressDefaultLen */ 200.0f,
    /* progressRadius     */ 4.0f,
    /* progressChunk      */ 0.3f,
    /* progressPeriodMs   */ 1600,

    /* overdraw       */ 6.0f,

    // ---- Meddelanderutan. SIST i tabellen, precis som
    // fälten är sist i structen.
    /* msgIconSize    */ 32.0f,
    /* msgPad         */ 16.0f,
    /* msgGap         */ 12.0f,
    /* msgTextMaxW    */ 360.0f,   // konservativ med flit: Wayland har
                                   // ingen skärmrymd att klampa mot
    /* msgBtnGap      */ 8.0f,
    /* msgBtnMinW     */ 88.0f,

    // ---- Menyerna. SIST i tabellen, precis som fälten är
    // sist i structen. Talen är menyns egna — se noten i style.h om varför
    // de inte lånar `listRowH`/`listPadX`.
    /* menuRowH        */ 24.0f,
    /* menuPadX        */ 10.0f,
    /* menuSepH        */ 7.0f,    // 1 px streck + luft över och under
    /* menuShortcutGap */ 24.0f,   // genvägen ska LÄSAS som en egen kolumn
    /* menuMinW        */ 140.0f,
    /* menuBarPadX     */ 10.0f,
    /* menuArrowW      */ 3.5f,
    /* menuMaxRows     */ 20,

    // ---- Verktygsfältet. SIST i tabellen, precis som fälten är
    // sist i structen.
    //
    // HÄRLEDDA i par, inte valda var för sig: knappens naturliga höjd är
    // max(ikon 16, radhöjd 14.72) + 2 × toolButtonPadY = 16 + 8 = 24, och
    // remsan är den plus luften över och under: 24 + 2 × 3 = 30. Remsan
    // ger sina barn sin INNERhöjd, så en knapp i remsan och en knapp som
    // står fritt blir lika höga. Ändras det ena talet måste det andra
    // räknas om — annars blir knappen i remsan en annan än den fria.
    /* toolBarH        */ 30.0f,
    /* toolBarPadX     */ 4.0f,
    /* toolBarPadY     */ 3.0f,
    /* toolGap         */ 2.0f,
    /* toolButtonPadX  */ 6.0f,    // ikon-knappen blir 28 × 24 — nästan
    /* toolButtonPadY  */ 4.0f,    // kvadratisk, som verktygsfältens brukar
    /* iconFade        */ 0.55f,   // hälften och lite till: ikonen ska
                                   // fortfarande gå att KÄNNA IGEN

    // ---- Gruppramen. SIST i tabellen, precis som fälten.
    /* groupRadius      */ 4.0f,   // = cornerRadius: ramen är en kontroll-
                                   // kant, inte ett fönsterhörn
    /* groupPad         */ 8.0f,
    /* groupTitleIndent */ 8.0f,   // ≥ groupRadius — bågen ska vara slut
                                   // innan luckan börjar
    /* groupTitleGap    */ 4.0f,

    // ---- Talfältet. SIST i tabellen, precis som fälten.
    /* spinStepW        */ 18.0f,  // två 10 px höga halvor i ett 20.7 px
                                   // fält — som en NSStepper, inte smalare
    /* spinGap          */ 4.0f,
    /* spinDefaultW     */ 96.0f,  // fält 74 + 4 + 18: ett femsiffrigt tal
                                   // med decimaler ryms utan scroll

    // ---- Drag-and-drop. SIST i tabellen, precis som fälten.
    /* dragThreshold    */ 4.0f,   // Windows SM_CXDRAG — ett darrigt klick
                                   // ska förbli ett klick
    /* dragOffset       */ 16.0f,  // under pilpekarens kropp, inte på den
    /* dragBadgeSize    */ 14.0f,
    /* dragGhostPadX    */ 8.0f,
    /* dragGhostPadY    */ 4.0f,   // 14.72 + 2 × 4 ≈ 22.7: en knapp minus
                                   // luften — bilden är en ETIKETT, ingen knapp
    /* dragGhostMaxW    */ 240.0f,
    /* dropLineW        */ 2.0f,   // = fokusringen: en markering som ska
                                   // synas mot vilken rad som helst

    // ---- Trädet. SIST i tabellen, precis som fälten.
    /* treeIndent       */ 16.0f,  // = expanderns kolumn: ett barns pil står
                                   // rakt under förälderns text, så nivåerna
                                   // läser som en trappa och inte som en glipa
    /* treeExpanderW    */ 16.0f,  // = `iconFallback`: pilen och en ikon tar
                                   // lika stor plats i raden
    /* treeDropEdge     */ 0.25f,  // en kvart i var kant, halva raden IN I —
                                   // Utforskarens fördelning: det vanligaste
                                   // släppet (in i en mapp) får störst yta

    // ---- Tabellen. SIST i tabellen, precis som fälten.
    /* tableHeaderH     */ 26.0f,  // = listRowH: huvudet är en rad bland
                                   // raderna, bara av ett annat slag
    /* columnDefaultW   */ 100.0f, // ett ord eller ett tal ryms; längre
                                   // text kortas med ellips (Draw::elide)
    /* columnMinW       */ 24.0f,  // pilen och en bokstav — en smalare
                                   // kolumn går inte att greppa igen
    /* columnGrip       */ 4.0f,   // = dragThreshold: samma hand, samma
                                   // darrning

    // ---- Skiktet. SIST i tabellen, precis som fälten.
    /* splitterThick    */ 6.0f,   // greppytan — smalare än så träffas inte
                                   // utan att man siktar
    /* splitterGripLen  */ 0.0f,   // Slate ritar bara linjen

    // ---- Den dockningsbara panelen. SIST i tabellen.
    /* dockHeaderH      */ 24.0f,  // radhöjden 14.72 + ~4.6 luft per sida:
                                   // raden är en RUBRIK, inte en kontroll
    /* dockHeaderPadX   */ 8.0f,   // = fieldPadX: texten står där en rads
                                   // text står
    /* dockGlyph        */ 8.0f,   // ett snäpp under dropdownpilens ruta
                                   // (2 × chevronW = 9): två tecken i rad
                                   // bredvid en rubrik ska inte ta över den
    /* dockDefaultSize  */ 200.0f, // = remsornas `*DefaultLen` (se noten)
    /* dockDropZone     */ 48.0f,  // två knapphöjder: lätt att träffa, men
                                   // mitten av ytan förblir "ingenstans"

    // ---- Tooltipen. SIST i tabellen, precis som fälten.
    /* toolTipPadX      */ 8.0f,   // = dragGhostPadX: samma sorts flytande
    /* toolTipPadY      */ 4.0f,   //   etikett som dragbilden, samma luft
    /* toolTipMaxW      */ 320.0f, // ~45 tecken: en förklaring, inte en text
    /* toolTipOffsetY   */ 20.0f,  // pilpekarens höjd — Windows lägger
                                   // tooltipen just under den
    /* toolTipDelayMs   */ 500,    // Windows TTDT_INITIAL (= dubbelklicks-
                                   // tiden): kortare och den dyker upp när
                                   // man bara passerar, längre och man har
                                   // redan gett upp
    /* toolTipReshowMs  */ 100,    // Windows TTDT_RESHOW

    // ---- Den dockningsbara panelen, forts.. SIST i tabellen.
    /* dockButtonInset  */ 3.0f,   // plattan 18 × 18 i en 24-rad: samma luft
                                   // som en verktygsknapp har i sin remsa

    // ---- Tooltipen, forts.. SIST i tabellen.
    /* toolTipOffsetUp  */ 4.0f,   // under: pilens hela kropp (20) ska gå
                                   // fri; över: bara spetsen, så en liten
                                   // luft räcker (Qt lämnar ~8 fysiska)

    // ---- Flikarna. SIST i tabellen, precis som fälten.
    /* tabHeaderH       */ 28.0f,  // radhöjden 14.72 + ~6.6 luft per sida —
                                   // högre än knappen (20.7): fliken
                                   // är navigering, inte en kontroll bland
                                   // andra
    /* tabPadX          */ 12.0f,  // = buttonPadX: rubriken står där en
                                   // knapps text står
    /* tabMinW          */ 48.0f,  // två tecken och ellipsen — smalare går
                                   // inte att läsa eller träffa
    /* tabGap           */ 2.0f,   // flikarna är skilda plattor, men nära
    /* tabRadius        */ 4.0f,   // = cornerRadius: samma hörn som fältet
    /* tabCloseInset    */ 5.0f,   // knappen 18 × 18 i en 28-rad — lika
                                   // stor som dockningsrubrikens platta
    /* tabCloseGlyph    */ 8.0f,   // = dockGlyph: samma ✕ som en panels

    // ---- Filväljaren. SIST i tabellen, precis som fälten.
    /* iconStroke       */ 1.0f,   // en logisk px: hårlinjen vid skala 1,
                                   // två fysiska vid 2 — en ikon på 16 px
                                   // ska inte tunnas ut när skärmen blir
                                   // skarpare
    /* fileDlgW         */ 760.0f, // fyra kolumner (namn 220 · storlek 80 ·
    /* fileDlgH         */ 460.0f, // ändrad 128 · typ 120) bredvid
                                   // platslistan, och ett tiotal rader
    /* fileDlgMinW      */ 560.0f, // platslistan på sitt minimum, namnet och
    /* fileDlgMinH      */ 340.0f, // storleken hela, knappraden utan krock
    /* fileDlgPad       */ 12.0f,
    /* fileDlgGap       */ 8.0f,   // = checkGap/radioGap: luften mellan en
                                   // etikett och dess kontroll
    /* fileDlgPlacesW   */ 170.0f, // "Hämtade filer" och en volymetikett
                                   // ("Windows (C:)") ryms med ikonen
    /* fileDlgPlacesMin */ 110.0f,
    /* fileDlgListMin   */ 220.0f, // namnkolumnen ska alltid synas
    /* fileDlgFilterW   */ 210.0f, // "Bilder (*.png;*.jpg)" ryms
    /* fileDlgBtnMinW   */ 88.0f,  // = msgBtnMinW: de två dialogernas
                                   // knappar ser likadana ut i dag
    /* fileColNameW     */ 220.0f,
    /* fileColSizeW     */ 80.0f,  // "999 MB" och lite luft
    /* fileColDateW     */ 128.0f, // "2026-10-08 14:32" i sin helhet
    /* fileColTypeW     */ 120.0f, // "Tiedostokansio" (finska) är längst

    // ---- Filväljarfältet. SIST i tabellen.
    /* filePickerGap      */ 4.0f,   // = spinGap: en knapp tätt intill sitt
                                     // fält, som talfältets stegare
    /* filePickerDefaultW */ 240.0f, // två fältbredder (120): en sökväg är
                                     // längre än ett ord

    // ---- Färgväljaren. SIST i tabellen, precis som fälten.
    /* colorPickerDefaultW */ 72.0f, // färgrutan ~46 bred bredvid pilens zon
                                     // (fieldPadX + 2 × chevronW = 17)
    /* colorSwatchInset    */ 4.0f,  // rutan står innanför fältets kant, inte
                                     // på den — en ruta i kanten läser som
                                     // fältets fyllning
    /* colorSwatchRadius   */ 2.0f,  // < cornerRadius: rutan står INNANFÖR
                                     // fältet, och en lika rund ruta i ett
                                     // rundat fält ser ut att flyta
    /* colorPopupPad       */ 8.0f,  // = fileDlgGap: popupen är en liten yta
    /* colorPopupGap       */ 8.0f,
    /* colorCellSize       */ 18.0f, // = checkSize: en ruta man klickar på
                                     // ska vara lika stor som en kryssruta
    /* colorCellGap        */ 4.0f,  // rutornas ringar ryms i luften utan att
                                     // röra grannen
    /* colorSliderMinW     */ 120.0f,// 256 lägen på 120 px: varannan pixel
                                     // ett värde — pilarna tar resten

    // ---- Datumväljaren. SIST i tabellen.
    /* dateDefaultW   */ 124.0f, // "2026-10-08" (≈ 68) + fältets luft (16) +
                                 // dateGap + dateButtonW, och lite marginal
    /* dateButtonW    */ 26.0f,  // = knapphöjden: kalenderknappen är en
                                 // KVADRAT bredvid fältet
    /* dateGap        */ 4.0f,   // = spinGap/filePickerGap
    /* calPad         */ 8.0f,   // = colorPopupPad: samma sorts popup
    /* calHeaderH     */ 28.0f,  // = tabHeaderH: titelraden är navigering
    /* calCellW       */ 32.0f,  // "28" (≈ 15) med luft — sju kolumner ger
    /* calCellH       */ 26.0f,  // ett 240 px brett rutnät; höjden = listRowH
    /* calCellRadius  */ 4.0f,   // = cornerRadius

    // ---- Det flerradiga fältet. SIST i tabellen.
    /* textAreaDefaultW */ 240.0f, // = filePickerDefaultW: två fältbredder
    /* textAreaRows     */ 4,      // ett anteckningsfält visar ett stycke,
                                   // inte en rad — fyra rader är WinForms
                                   // och wx typiska flerradiga ruta

    // ---- Ritytan. SIST i tabellen.
    /* canvasDefaultW  */ 300.0f, // = GlazeBuilders palettmått (300 × 200):
    /* canvasDefaultH  */ 200.0f, // en yta man kan rita en skiss i
    /* canvasGridMin   */ 8.0f,   // tätare än 8 px blir rutnätet en grå yta
                                  // i stället för linjer
    /* canvasGridWidth */ 0.0f,   // hårlinjen: rutnätet är en hjälp, inte
                                  // innehåll, och ska vara lika tunt i varje
                                  // skala

    // ---- Ritytans gester. SIST i tabellen.
    /* canvasHitTolerance */ 4.0f,   // = dragThreshold: samma hand — en
                                     // hårlinje går att träffa utan att
                                     // pricka pixeln
    /* canvasPanStep      */ 100.0f, // MapLibres panStep: en tangent flyttar
                                     // kartan en bit, inte en pixel

    // ---- Programikonen. SIST i tabellen.
    /* appIconInset      */ 8.0f,  // 32 − 2 × 8 = 16: OS:ets lilla ikon i
                                   // namnlisten, 56 − 16 = 40 den stora
    /* appIconPlateInset */ 3.0f,  // = kapselns luft mot barens kant,
                                   // (barHeight − capsuleH) / 2
    /* appIconRadius     */ 6.0f,  // Utseendepasset
                                   // justerar värdet

    // ---- Lösenordsfältet. SIST i tabellen.
    /* passwordMask */ "\xE2\x80\xA2",   // "•" U+2022 — skälet står i style.h;
                                         // Glaze och Cad ärver det

    // ---- Dockningen, forts.. SIST i tabellen, precis som fälten.
    /* dockHandleH     */ 24.0f,  // = dockHeaderH: ett infällt handtag är
                                  // lika högt som rubriken det ersätter
    /* dockHandlePadX  */ 8.0f,   // = dockHeaderPadX: texten står där
                                  // rubrikens text står
    /* dockHandleGap   */ 2.0f,   // = tabGap: handtagen är flikar på kanten
    /* dockSnapZone    */ 12.0f,  // tre dragtrösklar: magnetiskt, men ett
                                  // mått strax bredvid går att välja
    /* dockAnimMs      */ 160,    // en glidning man ser men inte väntar på
    /* dockHideDelayMs */ 400,    // längre än en pekare som snuddar kanten,
                                  // kortare än att man undrar
    /* toolGripW       */ 8.0f,   // två prickrader och luft — går att greppa
    /* toolArrowW      */ 14.0f,  // pilens tecken (7) med luft på var sida
    /* toolArrowGlyph  */ 7.0f,   // ett snäpp under dockGlyph (8): pilen
                                  // står bredvid en ikon och ska inte ta över
    /* dockDropShare   */ 0.33f,  // en tredjedel: ovanför, en flik, nedanför
                                  // lika stora — och en cell har alltid en mitt

    // ---- Färgrutan, datumet och statuspanelen. SIST i tabellen, precis som fälten.
    /* colorCheckerCell */ 5.0f,   // färgrutan (inset 4 i ett ~27 px fält)
                                   // rymmer fyra rader: mönstret LÄSER som
                                   // ett mönster och inte som brus
    /* dateTimeDefaultW */ 168.0f, // "2026-10-08 14:32" (≈ 106) + fältets
                                   // luft (16) + dateGap + dateButtonW, och
                                   // lite marginal — dateDefaultW + en tid
    /* statusPanelPadX  */ 8.0f,   // = dockHeaderPadX: en text i en remsa
                                   // står lika långt från sin kant

    // ---- Autoskrollen och tabbstoppet. SIST i tabellen, precis som fälten.
    /* dragScrollZone    */ 16.0f, // Qt:s `autoScrollMargin`: en rad nära
                                   // kanten, inte halva listan
    /* dragScrollStep    */ 8.0f,  // 8 px per 30 ms ≈ tio rader i sekunden:
    /* dragScrollMs      */ 30,    // jämnt, och går att hinna släppa
    /* textAreaTabSpaces */ 4,     // en editors förval — Glaze och
                                   // Cad ärver det

    // ---- Markdown-vyn. SIST i tabellen, precis som fälten.
    /* subheadingFontSize   */ gfx::fontsize::kUiSubheading, // H2: mellan
                                   // rubriken (20) och brödtexten (13)
    /* markdownDefaultW     */ 300.0f, // = canvasDefaultW: en yta man läser
                                       // ett stycke i, inte en rad
    /* markdownPad          */ 8.0f,   // = fieldPadX: texten står lika långt
                                       // in som i ett fält
    /* markdownBlockGap     */ 10.0f,  // ett halvt blankt radsteg: styckena
                                       // skiljs utan att glesna
    /* markdownHeadingGap   */ 6.0f,   // rubriken hör till texten UNDER sig
    /* markdownListIndent   */ 22.0f,  // punkten och luften — en bred
                                       // siffra ("10.") får växa kolumnen
    /* markdownMarkerGap    */ 6.0f,   // = iconGap: markören är en ikon
    /* markdownBulletSize   */ 5.0f,   // en punkt, inte en knapp
    /* markdownQuoteIndent  */ 14.0f,  // strecket och dess luft
    /* markdownQuoteBarW    */ 3.0f,   // syns som en linje, inte en ram
    /* markdownCodePad      */ 8.0f,   // = fieldPadX: kodytan är ett fält
    /* markdownCodeSpanPadX */ 3.0f,   // ytan syns runt ordet utan att
                                       // raden glesnar
    /* markdownCellPadX     */ 8.0f,   // = listPadX: en cell står in som en
                                       // listrad
    /* markdownCellPadY     */ 4.0f,   // radhöjden 14.7 + 2 × 4 ≈ 23, strax
                                       // under listRowH — ett nät, inte en lista

    // ---- Den fria panelen (FloatingPanel). SIST i tabellen, precis som fälten.
    /* floatingPanelGrip */ 12.0f,  // en fingertopp i hörnet, under raden
    /* floatingPanelMinW */ 120.0f, // rubriken och stängknappen ryms
    /* floatingPanelMinH */ 60.0f,  // rubriken, en rad innehåll och greppet

    // ---- Glorian (Label::setHalo). SIST i tabellen, precis som fältet.
    /* labelHaloWidth */ 1.5f,      // = ritytans `TextStyle::haloWidth`: syns
                                    // på en bild utan att äta glyferna

    // ---- Verktygsfältets överflöde. SIST i tabellen, som fältet.
    /* toolOverflowW */ 20.0f,      // ikonen 16 och 2 på var sida: smalare än
                                    // en ikonknapp (28), så den läser som
                                    // fältets ände och inte som ett verktyg

    // ---- Det fasta mellanrummet i en remsa. SIST i tabellen, som fältet.
    /* spacerW */ 8.0f,

    // ---- Pilarna i små rutor. SIST i tabellen, som fälten.
    /* spinChevronW    */ 3.5f,     // 7 × 3.5 i en halva på 10: luft runt om
    /* spinChevronH    */ 1.75f,
    /* toolArrowGlyphH */ 3.5f,     // bredden 7: samma 2:1 som dropdownens pil

    // ---- Namnlisten. SIST i tabellen, som fälten.
    /* titleMinGap */ 24.0f,
    /* titleGlyphW */ 28.0f,        // ikonen 16 med luft: smalare än fönster-
                                    // knappens fack (`capsuleSeg` 34)

    // ---- Rullningslisternas tid. SIST i tabellen, som fältet.
    /* scrollbarAutoHideMs */ 1000, // en sekund efter den senaste rullningen
                                    // eller pekarens rörelse; pekaren på
                                    // remsan håller den kvar. Glaze och
                                    // Cad ärver det

    // ---- Tabellens kategorier och cellknappar. SIST i tabellen, som fälten.
    /* tableCategoryIndent */ 16.0f, // = `treeIndent`: en kategoris rader
                                     // står in som ett träds barn
    /* cellButtonInset     */ 2.0f,  // knappen fyller cellen utom en
                                     // hårlinjes luft och kanten

    // ---- Färgcellens ruta. SIST i tabellen, som fältet.
    /* colorCellSwatchW */ 56.0f,    // 4 × `checkSize` (14): lika hög som
                                     // rutan med hextext, fyra gånger så bred

    // ---- Den täta ritningens golv. SIST i tabellen, som fälten.
    /* controlH  */ 0.0f,            // inget golv: radhöjden + luften
    /* pixelSnap */ false,           // fasadens flyttal — Slate och Glaze
                                     // ritar som förut

    // ---- Avståndsskalan. SIST i tabellen, som fälten — UI_GUIDELINES
    // skala, och golvet 8 mellan kontroller rymmer Glazes största ring (4).
    /* gapXS */ 4.0f,
    /* gapS  */ 8.0f,
    /* gapM  */ 12.0f,
    /* gapL  */ 16.0f,
    /* gapXL */ 24.0f,

    // ---- Det hopfällbara avsnittet. SIST i tabellen, som fälten.
    /* expanderHeaderH */ 24.0f,     // = dockHeaderH: ett avsnitt i en palett
                                     // är en rubrik bland panelernas
    /* expanderPadX    */ 8.0f,      // = dockHeaderPadX

    // ---- Menyfliksfältet. SIST i tabellen, som fälten.
    /* ribbonRowH      */ 24.0f,     // = dockHeaderH: tre rader är 72
    /* ribbonLargeIcon */ 32.0f,     // den stora ikonen — dubbla 16
    /* ribbonLargeMinW */ 44.0f,     // en kort text under en 32-ikon andas
    /* ribbonTitleH    */ 20.0f,     // radhöjden 14.72 + luft
    /* ribbonGroupPadX */ 4.0f,      // = gapXS: verktygen står tätt i en grupp
    /* ribbonGroupPadY */ 3.0f,

    // ---- Dockningens handtag. Slate fäller ut vid KLICKET (Windows
    // verktygsfönster gör det med ett klick; vila är inget löfte där).
    /* dockHoverOpenMs */ 0,

    // ---- Menyfliksfältets utfällningar: dockningens overlay i samma takt, så
    // två saker som glider fram i samma fönster gör det likadant.
    /* ribbonAnimMs      */ 160,
    /* ribbonHideDelayMs */ 400,

    // ---- PropertyGrids kategoriblock: Slate är en enda lista.
    /* gridCategoryGap */ 0.0f,
    /* gridBlockInset  */ 0.0f,
    /* gridRowIndent   */ 0.0f,

    // ---- Dokumentflikarna: Slate har flikformen.
    /* tabSlant        */ 0.0f,
    /* tabSelectedBold */ false,

    // ---- Dockningspanelens rubrik: knapparna alltid synliga, inget grepp.
    /* dockHeaderGripW    */ 0.0f,
    /* dockButtonsOnHover */ false,

    /* dockEdgeZone */ 16.0f,   // smalare än en panels egen kantzon, som är det
                                // vanliga målet
};

// De fyra `*DefaultLen` är AVSIKTLIGT samma tal (200 logiska px). En remsa
// — separator, slider, scrollbar, progress — har ingen längd som är mer
// "rätt" än de andras; talet är en PLATSHÅLLARE tills den som placerar
// widgeten säger något annat med dock/anchors eller ett satt mått. Fyra
// olika tal hade antytt en precision som inte finns. De hör hemma i
// tabellen (och inte som ett delat fält) just för att en tätare stil ska
// kunna korta dem var för sig — Cad är den självklara platsen.

// Glaze::Regular — GLAZE-ritningens storlek: tydlig men
// modern, generös luft.
//
// Tabellen börjar som Slates och de rader en färdig widget äger skrivs över
// nedan. Resten är Slates mått — för det är Slate de widgetarna RITAR
// (`default:`-grenen). Delta-formen är med flit: en full kopia hade tyst
// glidit isär vid nästa nya fält.
constexpr Style kGlazeRegular = [] {
    Style m = kSlateRegular;

    // ---- Button
    m.buttonRadius   = 6.0f;    // mjuk rektangel, INTE piller: pillret läser
                                // som konsumentapp, 6 som verktyg
    m.buttonPadX     = 12.0f;   // Desktop-mått: tätt nog att det
    m.buttonPadY     = 6.3f;    // ryms knappar. Talet är HÄRLETT ur fonten
                                // och inte gissat: radhöjden vid font 13 är
                                // 14.72 logiska px, så höjden
                                // faller ut som 14.72 + 2 × 6.3 = 27.32.
    m.iconGap        = 8.0f;

    // Kontrollernas och statusradens höjder är familjens egna, inte Slates.
    m.fieldPadY      = 6.0f;
    m.checkSize      = 18.0f;
    m.colorCellSwatchW = 72.0f;   // 4 × familjens `checkSize`
    m.radioSize      = 18.0f;
    m.radioDot       = 8.0f;
    m.statusBarH     = 24.0f;
    m.spinChevronW    = 4.5f;   // dropdownens pil
    m.spinChevronH    = 2.5f;
    m.toolArrowGlyphH = 7.0f;   // = toolArrowGlyph

    m.buttonShadowDy   = 1.0f;   // kort och låg — knappen vilar PÅ ytan,
    m.buttonShadowBlur = 3.0f;   // den svävar inte över den
    m.buttonPressShift = 1.0f;

    // ---- lamineringen (DELAD)
    m.sheenLower = 0.62f;   // två breda fält, inte en rand: en rand läser
    m.sheenUpper = 0.34f;   // som en söm på 28 px höjd. Samma andelar bär
                            // kryssrutan, radion, tummarna och
                            // spårens fyllda delar — en yta som lamineras
                            // ska se ut som SAMMA material var den än sitter.

    // ---- Slider
    // Tummen är en fristående platta och kastar därför skugga, precis som
    // knappen. EGNA tal och inte buttonShadow*: 16 px tumme mot 27 px knapp.
    // Samma dy/blur råkar passa båda — men de kan justeras var för sig,
    // och det är hela poängen med två fält.
    m.sliderShadowDy   = 1.0f;
    m.sliderShadowBlur = 3.0f;

    // Fokusringen är hårfin. Ringen är den enda markeringen som
    // ligger UTANFÖR kontrollen och konkurrerar därför med allt runt
    // omkring; i Glaze räcker en hårfin ring eftersom accenten är stark.
    // Alternativet "50 % genomskinlig" valdes BORT — se kommentaren under.
    m.focusOffset    = 3.0f;
    m.focusWidth     = 1.0f;
    m.raiseDy        = 0.0f;    // raise* är SLATES lyft och används inte
    m.raiseBlur      = 0.0f;    // av Glaze — skuggan ovan ersätter den
    m.raiseBlurHover = 0.0f;

    // ---- Gruppramen — knappens radie och Glazes generösare luft.
    // Rubriken flyttar in i takt med radien, så bågen aldrig når luckan.
    m.groupRadius      = 6.0f;
    m.groupPad         = 10.0f;
    m.groupTitleIndent = 10.0f;

    // ---- Tabellen — Slates tal, och det är ett BESLUT:
    // Glaze ärver `listRowH`/`gridRowH`, och kolumnhuvudet är en rad bland
    // raderna. Greppzonen och minsta bredden är händernas mått, inte
    // familjens.

    // ---- Skiktet — Glaze ritar ett GREPP mitt på linjen: en
    // kort pille i kontrollkanten, "bestämd kontur" på det enda stället som
    // går att ta i. Tjockleken är Slates — greppytan är handens mått.
    m.splitterGripLen = 24.0f;

    // ---- Den dockningsbara panelen — Glazes generösare luft:
    // raden följer knappens 27.3 nedåt med samma marginal som Slates.
    m.dockHeaderH    = 26.0f;
    m.dockHeaderPadX = 10.0f;

    // ---- Flikarna — knappens radie och Glazes generösare luft:
    // raden följer knappens 27.3 uppåt med samma marginal som Slates.
    m.tabHeaderH = 30.0f;
    m.tabPadX    = 14.0f;
    m.tabRadius  = 6.0f;
    m.tabCloseInset = 6.0f;   // knappen 18 × 18 som i Slate — raden är högre

    // ---- Dockningens handtag — rubrikens mått i familjen: ett
    // infällt handtag ersätter rubriken och är lika högt som den.
    m.dockHandleH    = 26.0f;   // = dockHeaderH i familjen
    m.dockHandlePadX = 10.0f;   // = dockHeaderPadX i familjen
    m.expanderHeaderH = 26.0f;  // = dockHeaderH i familjen
    m.expanderPadX    = 10.0f;  // = dockHeaderPadX i familjen
    m.ribbonRowH      = 26.0f;  // = dockHeaderH i familjen
    m.ribbonLargeMinW = 48.0f;
    m.ribbonTitleH    = 22.0f;
    m.ribbonGroupPadX = 6.0f;
    m.ribbonGroupPadY = 4.0f;

    // ---- Filväljaren — Slates tal, och det är ett BESLUT:
    // dialogen är byggd av listvyn, delaren och fälten, som alla redan bär
    // Glazes former och mått; dialogens egna tal är en layout ovanpå dem
    // (meddelanderutans `msg*` gjorde samma val).

    // ---- Färgväljaren — Slates tal utom rutans hörn: Glazes
    // former är rundare (knappen 6 mot 4), och rutan följer med ett steg.
    m.colorSwatchRadius = 3.0f;

    // ---- Datumväljaren — Slates rutnät, knappens radie på
    // dagrutan och flikradens höjd på titelraden (30 i Glaze): båda är
    // navigering ovanpå samma ytor.
    m.calHeaderH    = 30.0f;
    m.calCellRadius = 6.0f;

    return m;
}();

// Cad::Regular — ritprogrammets mått (doc/research/CAD_UI.md).
//
// ETT RADMÅTT: allt som är en rad av kontroller — knappen, fältet,
// rullgardinen, talfältet, dialogernas knapprad, menyraderna, dockningens
// rubriker och handtag — är 22 logiska px, täta DATArader (listor, träd,
// tabeller, egenskaper) 20 och flikraden 24. Kontrollhöjden är ett GOLV
// (`controlH`) och inte radhöjd + luft: fontens radhöjd är aldrig ett heltal,
// och en tät ritning med hårlinjer (`pixelSnap`) vill ha kanterna på hela
// pixlar. Luften (`buttonPadY`/`fieldPadY`) är därför liten — den gäller bara
// ett innehåll som är högre än golvet (en knapp med stor ikon).
//
// Texten är 12 px (`kUiDense`), mellan Slates 13 och den kompakta 10. Platt
// hela vägen — inget lyft, ingen skugga, ingen laminering, och trycket syns i
// FYLLNADEN — med radien 2. Det som inte står här ärver Slates: dialogernas,
// filväljarens och popupernas bredder följer en text som bara är ett snäpp
// mindre, och handen och ögat (trösklar, tider, zoner) är desamma.
constexpr Style kCadRegular = [] {
    Style m = kSlateRegular;

    // ---- Typografin
    m.uiFontSize         = gfx::fontsize::kUiDense;
    m.headingFontSize    = gfx::fontsize::kUiHeadingDense;
    m.subheadingFontSize = gfx::fontsize::kUiSubheadingDense;

    // ---- Radmåttet
    m.controlH     = 22.0f;   // golvet: knapp, fält, rullgardin, talfält, knapprad
    m.listRowH     = 20.0f;   // datarader
    m.gridRowH     = 20.0f;
    m.tableHeaderH = 22.0f;   // huvudet är en kontrollrad, inte en datarad
    m.menuRowH     = 22.0f;   // också menyradens höjd
    m.statusBarH   = 24.0f;   // en 22-kontroll och en hårlinje luft

    // ---- Luften — liten, för golvet ger höjden
    m.buttonPadX  = 10.0f;
    m.buttonPadY  = 2.0f;
    m.fieldPadX   = 6.0f;
    m.fieldPadY   = 2.0f;
    m.listPadX    = 6.0f;
    m.gridPadX    = 6.0f;
    m.gridNameW   = 100.0f;
    m.menuPadX    = 8.0f;
    m.menuBarPadX = 8.0f;

    // ---- Formen — radien 2, platt
    m.buttonRadius     = 2.0f;
    m.cornerRadius     = 2.0f;
    m.checkRadius      = 2.0f;
    m.groupRadius      = 2.0f;
    m.calCellRadius    = 2.0f;
    m.raiseDy          = 0.0f;
    m.raiseBlur        = 0.0f;
    m.raiseBlurHover   = 0.0f;
    m.buttonShadowDy   = 0.0f;
    m.buttonShadowBlur = 0.0f;
    m.sheenLower       = 0.0f;
    m.sheenUpper       = 0.0f;
    m.buttonPressShift = 0.0f;
    m.sliderShadowDy   = 0.0f;
    m.sliderShadowBlur = 0.0f;

    // ---- Fokus och pixlar. RINGEN STÅR PÅ KANTEN (offset 0): den ersätter
    // hårlinjen i `accent` i stället för att lägga en andra linje utanför — en
    // tät ritning har kontroller kant i kant, och en ring utanför hade legat
    // över grannen. HELA PIXLAR: kanter och hårlinjer fästs på pixelrutnätet.
    m.focusWidth  = 1.0f;
    m.focusOffset = 0.0f;
    m.pixelSnap   = true;

    // ---- Kryssrutan och radion — 13 i en rad på 22, färgrutan fyra rutor bred
    m.checkSize        = 13.0f;
    m.radioSize        = 13.0f;
    m.radioDot         = 5.0f;
    m.colorCellSwatchW = 52.0f;   // 4 × checkSize

    // ---- Verktygsfältet — knappen 22 (ikonen 16 + 2 × 3) i en remsa på 26
    m.toolBarH        = 26.0f;
    m.toolBarPadX     = 2.0f;
    m.toolBarPadY     = 2.0f;
    m.toolButtonPadX  = 3.0f;
    m.toolButtonPadY  = 3.0f;
    m.toolOverflowW   = 22.0f;   // en ikonknapp: 16 + 2 × 3
    m.toolGripW       = 6.0f;
    m.toolArrowW      = 12.0f;
    m.toolArrowGlyph  = 6.0f;
    m.toolArrowGlyphH = 6.0f;

    // ---- Dockningen — rubriken och handtaget är en rad på 22, knapparnas
    // platta 16 (inset 3), tecknen 7
    m.dockHeaderH     = 22.0f;
    m.dockHeaderPadX  = 6.0f;
    m.dockGlyph       = 7.0f;
    m.dockButtonInset = 3.0f;
    m.dockHandleH     = 22.0f;
    m.dockHandlePadX  = 6.0f;

    // ---- Flikarna — 24, rubriker kant i kant utan radie (tab_control.cpp),
    // stängknappen 14 × 14 (inset 5)
    m.tabHeaderH    = 24.0f;
    m.tabPadX       = 10.0f;
    m.tabMinW       = 40.0f;
    m.tabGap        = 0.0f;
    m.tabRadius     = 0.0f;
    m.tabCloseInset = 5.0f;
    m.tabCloseGlyph = 7.0f;

    // ---- Rullningslisten, skiktet, gruppramen
    m.scrollThick      = 8.0f;
    m.splitterThick    = 4.0f;
    m.groupPad         = 6.0f;
    m.groupTitleIndent = 6.0f;
    m.groupTitleGap    = 3.0f;

    // ---- Talfältet, datumet och färgen — stegaren och knapparna i radens
    // höjd, popuperna med radens täthet
    m.spinStepW      = 14.0f;
    m.spinGap        = 2.0f;
    m.spinChevronW   = 4.5f;
    m.spinChevronH   = 2.5f;
    m.dateButtonW    = 22.0f;
    m.dateGap        = 2.0f;
    m.calPad         = 6.0f;
    m.calHeaderH     = 24.0f;   // = tabHeaderH
    m.calCellH       = 22.0f;
    m.colorPopupPad  = 6.0f;
    m.colorPopupGap  = 6.0f;
    m.colorCellSize  = 14.0f;
    m.colorCellGap   = 3.0f;
    m.colorSwatchInset  = 3.0f;
    m.colorSwatchRadius = 1.0f;

    // ---- Träd och tabeller — indraget som pilen, kategorins indrag lika
    m.treeIndent          = 14.0f;
    m.treeExpanderW       = 14.0f;
    m.tableCategoryIndent = 14.0f;   // = treeIndent

    // ---- Dragbilden och tooltipen — en rad med radens luft
    m.dragGhostPadX = 6.0f;
    m.dragGhostPadY = 3.0f;
    m.dragBadgeSize = 12.0f;
    m.toolTipPadX   = 6.0f;
    m.toolTipPadY   = 3.0f;
    m.statusPanelPadX = 6.0f;   // = dockHeaderPadX

    // ---- Avståndsskalan — HÄLFTEN av Slates. Golvet 8 finns för att
    // fokusringen och skuggan ritas UTANFÖR kontrollen; i Cad står ringen på
    // kanten och ingenting skuggar, så 4 mellan kontroller räcker.
    m.gapXS = 2.0f;
    m.gapS  = 4.0f;
    m.gapM  = 6.0f;
    m.gapL  = 8.0f;
    m.gapXL = 12.0f;

    // ---- Det hopfällbara avsnittet — dockningsrubrikens rad
    m.expanderHeaderH = 22.0f;  // = dockHeaderH
    m.expanderPadX    = 6.0f;   // = dockHeaderPadX

    // ---- Menyfliksfältet — raden är kontrollens (22), grupprubriken tät
    m.ribbonRowH      = 22.0f;  // = controlH: tre rader är 66
    m.ribbonLargeIcon = 24.0f;  // 24 + iconGap + två textrader ryms i 66
    m.ribbonLargeMinW = 40.0f;
    m.ribbonTitleH    = 18.0f;
    m.ribbonGroupPadX = 3.0f;
    m.ribbonGroupPadY = 2.0f;

    // ---- Dockningens handtag: en dold palett fälls ut när pekaren VILAR
    // på sitt handtag, som ett ritprograms paletter — kortare än tooltipens
    // vila, längre än en pekare som passerar kanten på väg till ritytan.
    m.dockHoverOpenMs = 300;

    // ---- Egenskapslistans KATEGORIBLOCK, som ett ritprograms palett: varje
    // kategori ett eget block med luft emellan, blocken in från kanten med
    // Cads golv, och ett indrag före namnen där blockets linjer fäster.
    m.gridCategoryGap = 4.0f;    // = gapS i Cad
    m.gridBlockInset  = 4.0f;    // = Cads golv (UI_GUIDELINES)
    m.gridRowIndent   = 14.0f;   // = tableCategoryIndent: en kategoris rader står
                                 // lika långt in i listan som i tabellen

    // ---- Dokumentflikarna som ett ritprograms filflikar: parallellogram kant i
    // kant (`tabGap` 0), skilda med ett snett streck, den valda en fylld sned yta
    // med fet rubrik. Lutningen en tredjedel av radens höjd (24).
    m.tabSlant        = 8.0f;
    m.tabSelectedBold = true;

    // ---- Dockningspanelens rubrik som en ritpalett: ett grepp först i raden
    // (verktygsfältets, `toolGripW`), och knapparna tysta tills pekaren kommer.
    m.dockHeaderGripW    = 6.0f;
    m.dockButtonsOnHover = true;

    return m;
}();

} // namespace

// ------------------------------------------------------- UI -> dess styles
//
// Uppslaget går ALLTID via UI:t — det finns ingen platt global lista där
// "Regular" kan betyda vad som helst. Varje ritning har exakt en
// storlek; listan är skriven så att en andra bara är en rad till.

int styleCount(UI)
{
    return 1;   // en storlek per UI så länge; alla heter "Regular"
}

const Style& styleAt(UI u, int index)
{
    if (index < 0 || index >= styleCount(u))
        index = 0;
    switch (u) {
    case UI::Glaze:         return kGlazeRegular;
    case UI::Cad:  return kCadRegular;
    case UI::Slate:
    default:                return kSlateRegular;
    }
}

const Style& defaultStyle(UI u)
{
    return styleAt(u, 0);
}

const Style* findStyle(UI u, std::string_view name)
{
    for (int i = 0; i < styleCount(u); ++i)
        if (styleAt(u, i).name && name == styleAt(u, i).name)
            return &styleAt(u, i);
    return nullptr;
}

} // namespace glaze

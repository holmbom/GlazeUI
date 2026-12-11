#pragma once
#include <glaze/glaze.h>

// DEMOCAD — ett ritprograms GRÄNSSNITT i ritningen Cad med temat Graphite
// (doc/research/CAD_UI.md). Det påminner om de stora ritprogrammen men är
// GlazeUI: kapselklustret, ramverkets ikoner och typsnitt, vårt namn.
//
// BARA GRÄNSSNITTET (Erik 2026-12-10): ingen funktion bakom knappar,
// rullgardiner och listor — det som rör sig är ramverkets eget (dockningen,
// flikarna, menyerna, ritytans panorering och zoom). Texterna är svenska
// literaler och inte tr-id: demoCad är en verkstad för utseendet, som
// `demo --slate`.
//
// Uppifrån och ned: namnlisten med den stora programknappen och programmenyn,
// snabbåtkomstfältet, titeln i mitten och en sökruta; menyfliksfältet med
// Start-flikens grupper; en dockningsyta med Egenskaper till vänster
// (kategorier som fälls ihop), Lager och Verktygspaletter som flikar till
// höger; i huvudytan filflikarna med startsidan och ritningen — en mörk rityta
// med rutnät, axlarna, en planlösning, vyetiketten, hårkorset, UCS-ikonen,
// vykuben och kommandoraden över nederkanten; statusraden med
// Modell/Layout-flikarna, koordinaterna och lägesknapparna.
//
// Hela fönstret står i `.glazeui` (hård regel 8) och läses av glaze-render och
// GlazeBuilder; `.cpp` bär startlogiken (ritningen Cad i mörkt läge) och det
// `.glazeui` inte bär: valens bilder, ritytans HUD och vyetikettens menyer.
class CadWindow : public glaze::AppWindow {
#pragma region GlazeBuilder
    // GENERERAD av GlazeBuilder — redigera i GlazeBuilder, inte för hand.
public:
    CadWindow();

private:
    glaze::ToolButton qatNy;
    glaze::ToolButton qatOppna;
    glaze::ToolButton qatSpara;
    glaze::ToolButton qatSparaSom;
    glaze::ToolButton qatSkrivUt;
    glaze::ToolButton qatAngra;
    glaze::ToolButton qatGorOm;
    glaze::ToolButton qatAnpassa;
    glaze::TextInput sokFalt;
    glaze::ToolButton sokKnapp;
    glaze::ToolButton hjalpKnapp;
    glaze::TabStrip layoutFlikar;
    glaze::Spacer statusLuft;
    glaze::Label koordinater;
    glaze::ToolButton modellKnapp;
    glaze::ToolButton rutnatKnapp;
    glaze::ToolButton snapKnapp;
    glaze::ToolButton ortoKnapp;
    glaze::ToolButton polarKnapp;
    glaze::ToolButton osnapKnapp;
    glaze::ToolButton sparKnapp;
    glaze::ToolButton tjocklekKnapp;
    glaze::Dropdown skalaVal;
    glaze::ToolButton anpassaKnapp;
    glaze::Ribbon menyband;
    glaze::RibbonTab startFlik;
    glaze::RibbonGroup ritaGrupp;
    glaze::ToolButton linje;
    glaze::ToolButton polylinje;
    glaze::ToolButton cirkel;
    glaze::ToolButton bage;
    glaze::ToolButton rektangel;
    glaze::ToolButton ellips;
    glaze::ToolButton skraffering;
    glaze::ToolButton spline;
    glaze::ToolButton konstruktionslinje;
    glaze::ToolButton straale;
    glaze::ToolButton punkt;
    glaze::ToolButton dela;
    glaze::ToolButton region;
    glaze::ToolButton grans;
    glaze::ToolButton maskering;
    glaze::ToolButton spiral;
    glaze::ToolButton ring;
    glaze::ToolButton revisionsmoln;
    glaze::RibbonGroup andraGrupp;
    glaze::ToolButton flytta;
    glaze::ToolButton kopiera;
    glaze::ToolButton tanj;
    glaze::ToolButton rotera;
    glaze::ToolButton spegla;
    glaze::ToolButton skala;
    glaze::ToolButton klipp;
    glaze::ToolButton avrunda;
    glaze::ToolButton faltning;
    glaze::ToolButton radera;
    glaze::ToolButton explodera;
    glaze::ToolButton forskjut;
    glaze::ToolButton ordning;
    glaze::ToolButton justera;
    glaze::RibbonGroup kommentarGrupp;
    glaze::ToolButton textKnapp;
    glaze::ToolButton mattKnapp;
    glaze::ToolButton linjart;
    glaze::ToolButton hanvisning;
    glaze::ToolButton tabell;
    glaze::StackPanel textstilRad;
    glaze::ToolButton textstilIkon;
    glaze::Dropdown textstilVal;
    glaze::StackPanel mattstilRad;
    glaze::ToolButton mattstilIkon;
    glaze::Dropdown mattstilVal;
    glaze::StackPanel hanvisningsstilRad;
    glaze::ToolButton hanvisningsstilIkon;
    glaze::Dropdown hanvisningsstilVal;
    glaze::StackPanel tabellstilRad;
    glaze::ToolButton tabellstilIkon;
    glaze::Dropdown tabellstilVal;
    glaze::RibbonGroup lagerGrupp;
    glaze::ToolButton lagerKnapp;
    glaze::Dropdown lagerVal;
    glaze::ToolButton gorAktuell;
    glaze::ToolButton matchaLager;
    glaze::ToolButton lagerAv;
    glaze::ToolButton lagerIsolera;
    glaze::ToolButton lagerLas;
    glaze::RibbonGroup blockGrupp;
    glaze::ToolButton blockKnapp;
    glaze::ToolButton identifiera;
    glaze::ToolButton skapaBlock;
    glaze::ToolButton redigeraBlock;
    glaze::ToolButton redigeraAttribut;
    glaze::ToolButton definieraAttribut;
    glaze::ToolButton hanteraAttribut;
    glaze::ToolButton synkAttribut;
    glaze::ToolButton blockredigerare;
    glaze::ToolButton skrivBlock;
    glaze::ToolButton basPunkt;
    glaze::RibbonGroup egenskapGrupp;
    glaze::ToolButton matchaEgenskaper;
    glaze::ToolButton fargIkon;
    glaze::ToolButton tjocklekIkon;
    glaze::ToolButton linjetypIkon;
    glaze::Dropdown fargVal;
    glaze::Dropdown tjocklekVal;
    glaze::Dropdown linjetypVal;
    glaze::ToolButton transparens;
    glaze::ToolButton listaKnapp;
    glaze::RibbonGroup grupperGrupp;
    glaze::ToolButton gruppKnapp;
    glaze::ToolButton avgruppera;
    glaze::ToolButton redigeraGrupp;
    glaze::ToolButton valjGrupp;
    glaze::RibbonGroup verktygGrupp;
    glaze::ToolButton matKnapp;
    glaze::ToolButton snabbval;
    glaze::ToolButton idPunkt;
    glaze::ToolButton summa;
    glaze::RibbonGroup urklippGrupp;
    glaze::ToolButton klistra;
    glaze::ToolButton klippUt;
    glaze::ToolButton kopieraUrklipp;
    glaze::RibbonGroup vyGrupp;
    glaze::ToolButton basKnapp;
    glaze::RibbonTab infogaFlik;
    glaze::RibbonTab kommenteraFlik;
    glaze::RibbonTab parametriskFlik;
    glaze::RibbonTab vyFlik;
    glaze::RibbonTab hanteraFlik;
    glaze::RibbonTab utdataFlik;
    glaze::RibbonTab samarbetaFlik;
    glaze::RibbonTab textFlik;
    glaze::TabControl filflikar;
    glaze::TabPage startSida;
    glaze::Label startRubrik;
    glaze::Label startText;
    glaze::Link nyRitning;
    glaze::Link oppnaRitning;
    glaze::Label senasteRubrik;
    glaze::ListBox senasteLista;
    glaze::TabPage ritningSida;
    glaze::DockHost vard;
    glaze::DockPanel egenskaper;
    glaze::Panel urvalsRad;
    glaze::ToolButton urvalByt;
    glaze::ToolButton urvalPeka;
    glaze::ToolButton urvalFilter;
    glaze::Dropdown urvalVal;
    glaze::PropertyGrid egenskapsGrid;
    glaze::DockPanel referenser;
    glaze::Label referensText;
    glaze::DockPanel lager;
    glaze::ListView lagerLista;
    glaze::DockPanel paletter;
    glaze::TabStrip palettFlikar;
    glaze::StackPanel palettStapel;
    glaze::Expander avsnittRita;
    glaze::StackPanel ritaRad;
    glaze::ToolButton palLinje;
    glaze::ToolButton palPolylinje;
    glaze::ToolButton palCirkel;
    glaze::ToolButton palBage;
    glaze::ToolButton palRektangel;
    glaze::ToolButton palSkraffering;
    glaze::Expander avsnittAndra;
    glaze::StackPanel andraRad;
    glaze::ToolButton palFlytta;
    glaze::ToolButton palKopiera;
    glaze::ToolButton palRotera;
    glaze::ToolButton palSpegla;
    glaze::ToolButton palSkala;
    glaze::ToolButton palTrimma;
    glaze::ToolButton palForskjut;
    glaze::ToolButton palAvrunda;
    glaze::Expander avsnittKommentarer;
    glaze::StackPanel kommentarRad;
    glaze::ToolButton palText;
    glaze::ToolButton palMatt;
    glaze::ToolButton palVinkel;
    glaze::Expander avsnittBlock;
    glaze::StackPanel blockRad;
    glaze::ToolButton palBlock;
    glaze::ToolButton palInfoga;
    glaze::Panel dokument;
    glaze::Canvas rityta;
    glaze::Label vyMinus;
    glaze::Label vyRiktning;
    glaze::Label vyStil;
    glaze::ToolButton vyStang;
    glaze::ToolButton vyMax;
    glaze::ToolButton vyMin;
    glaze::ToolButton wcsKnapp;
    glaze::Panel kommandoPanel;
    glaze::ToolButton kmdGrepp;
    glaze::ToolButton kmdStang;
    glaze::ToolButton kmdAnpassa;
    glaze::ToolButton kmdSenaste;
    glaze::ToolButton kmdHistorik;
    glaze::TextInput kommando;
    void initializeComponent();
#pragma endregion

    // Allt härunder är användarens — GlazeBuilder appendar bara handlers.
    void onLoad(glaze::Widget* sender, glaze::EventArgs& e);

    // EGENSKAPSPALETTEN och MENYFLIKSFÄLTETS rullgardiner: valens bilder
    // (färgrutor, linjeprov — `Bitmap`s, som `.glazeui` inte bär), och "Välj
    // färg…", som öppnar färgdialogen och lägger den valda färgen i listan.
    // `farg_` är radens senaste riktiga värde, så ett avbrutet val går
    // tillbaka dit.
    void fyllEgenskapsbilder();
    void fyllBandbilder();
    void egenskapAndrad();
    void valjFarg();
    std::string farg_ = "Efter lager";

    // RITYTAN: HUD:en — hårkorset (pekaren är dold över ritytan), UCS-ikonen
    // och vykuben med kompassen — ritas i `onPaintOverlay`; pekarens plats i
    // ritytans lokala px, tom när pekaren är utanför. Vyetikettens tre delar
    // öppnar var sin meny, och ett val skriver om etiketten.
    void ritaHud(glaze::Painter& p);
    void pekareFlyttad(const glaze::CanvasMouseArgs& e);
    void byggVymenyer();
    void visaVymeny(glaze::Menu& meny, glaze::Label& etikett);
    std::optional<glaze::Point> pekare_;
    glaze::Menu                 vyMinusMeny_;
    glaze::Menu                 vyRiktningMeny_;
    glaze::Menu                 vyStilMeny_;
};

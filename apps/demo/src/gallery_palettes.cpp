// Galleriets flik "Band och paletter" (CAD_UI) — ett ritprograms komponenter
// i den vanliga demon, så de syns i Glaze och Slate lika väl som i Cad
// (ritningen väljs på startsidan och gäller app-globalt):
//
//   38  menyfliksfältet — stora, mellanstora och små verktyg, en kontextuell
//       flik och en dialogstartare; Linje bär en RIK tooltip
//   39  flikremsan — överst med stäng och +, underst som en ritnings lägen
//   40  stående flikar — remsan till vänster och till höger om innehållet
//   41  stapeln med hopfällbara avsnitt — en palett med verktygsknappar
//   42  paletterna — en dockningsyta med en nålad palett och en ONÅLAD vid
//       kanten: ett stående handtag med titeln vriden (i Cad fälls den ut
//       när pekaren vilar på den)
//
// Allt är handkodat med samma ramverk som resten av galleriet; inga knappar
// gör något mer än att visa sitt tillstånd.

#include "widget_gallery.h"

#include "demo_strings.h"
#include "demo_text.h"

namespace {

glaze::ImageSource ikon(glaze::StockIcon i, int storlek = 16)
{
    return glaze::stockIcon(i, storlek, glaze::IconStyle::Auto);
}

// Fotraden SPÄND mellan gruppens kanter och radbruten — texterna är längre än
// en kolumn på flera av språken, och en fot som sticker ut hade gett gruppen
// en rullningslist.
void spänn(glaze::Label* fot)
{
    fot->anchors = {true, true, true, false};
    fot->right   = 8;
    fot->setWrap(true);
}

// Ett verktyg med text och ikon — menyfliksfältets och palettens knapp.
glaze::ToolButton* verktyg(glaze::Widget* förälder, std::uint32_t text,
                           glaze::StockIcon i)
{
    auto* k = förälder->add<glaze::ToolButton>();
    k->setText(glaze::tr(text));
    k->setImg(ikon(i));
    k->setToolTip(glaze::tr(text));
    return k;
}

} // namespace

void WidgetGallery::palettFlik(glaze::TabPage* sida)
{
    namespace str = demo::str;

    // === 38 · Menyfliksfält =================================================
    // Två kolumner breda: fliken Start med två grupper ryms hel, och smalnar
    // fönstret fälls grupperna ihop från höger.
    {
        auto* g = grupp(sida, str::G38Band, "g38", 12, 12, 620, 220);

        auto* band      = g->add<glaze::Ribbon>();
        band->dock      = glaze::Dock::None;   // i en grupp, inte överst i fönstret
        band->x         = 8;
        band->anchorTop = {"g38Sep", 10};
        band->anchors   = {true, true, true, false};
        band->right     = 8;
        band->name      = "band38";

        auto* start = band->add<glaze::RibbonTab>(glaze::tr(str::BandStart));
        auto* rita  = start->add<glaze::RibbonGroup>(glaze::tr(str::BandRita));
        auto* linje = verktyg(rita, str::VerktygLinje, glaze::StockIcon::Line);
        linje->setToolTipDescription(glaze::tr(str::VerktygLinjeTips));
        linje->setToolTipImage(ikon(glaze::StockIcon::Line, 32));
        auto* cirkel = verktyg(rita, str::VerktygCirkel, glaze::StockIcon::Circle);
        verktyg(rita, str::VerktygRektangel, glaze::StockIcon::Rectangle);
        rita->setItemSize(*linje, glaze::RibbonSize::Large);
        rita->setItemSize(*cirkel, glaze::RibbonSize::Large);
        rita->setDialogLauncher(true);

        auto* ändra = start->add<glaze::RibbonGroup>(glaze::tr(str::BandAndra));
        verktyg(ändra, str::VerktygFlytta, glaze::StockIcon::Move);
        verktyg(ändra, str::VerktygKopiera, glaze::StockIcon::Copy);
        verktyg(ändra, str::VerktygRadera, glaze::StockIcon::Delete);

        band->add<glaze::RibbonTab>(glaze::tr(str::BandInfoga));
        auto* text =
            band->add<glaze::RibbonTab>(glaze::tr(str::BandTextredigerare));
        text->setContextual(true);

        spänn(fot(g, str::BandFot, "band38", 8));
    }

    // === 39 · Flikremsa =====================================================
    {
        auto* g = grupp(sida, str::G39Remsa, "g39", 644, 12, 304, 184);

        auto* över      = g->add<glaze::TabStrip>();
        över->x         = 8;
        över->anchorTop = {"g39Sep", 10};
        över->anchors   = {true, true, true, false};
        över->right     = 8;
        över->name      = "remsa39";
        // Filnamnen är data och översätts inte (grupp 20:s regel).
        över->setTabs({{"Start"},
                       {"Ritning1*", ikon(glaze::StockIcon::FileCad)},
                       {"Ritning2"}});
        över->setSelectedIndex(1);
        över->setClosable(true);
        över->setShowAddButton(true);

        auto* under      = g->add<glaze::TabStrip>();
        under->x         = 8;
        under->anchorTop = {"remsa39", 12};
        under->anchors   = {true, true, true, false};
        under->right     = 8;
        under->name      = "remsa39b";
        under->setTabs({{glaze::tr(str::RemsaModell)},
                        {glaze::tr(str::RemsaLayout)}});
        under->setAlignment(glaze::TabStrip::Alignment::Bottom);

        spänn(fot(g, str::RemsaFot, "remsa39b", 8));
    }

    // === 40 · Stående flikar ================================================
    {
        auto* g = grupp(sida, str::G40Staende, "g40", 960, 12, 304, 420);

        auto* vänster      = g->add<glaze::TabStrip>();
        vänster->x         = 8;
        vänster->anchorTop = {"g40Sep", 10};
        vänster->height    = 320;
        vänster->name      = "stå40";
        vänster->setTabs({{glaze::tr(str::StaendeModellering)},
                          {glaze::tr(str::StaendeKommentarer),
                           ikon(glaze::StockIcon::Text)},
                          {glaze::tr(str::StaendeTabeller)}});
        vänster->setAlignment(glaze::TabStrip::Alignment::Left);

        auto* höger      = g->add<glaze::TabStrip>();
        höger->anchors   = {false, true, true, false};
        höger->right     = 8;
        höger->anchorTop = {"g40Sep", 10};
        höger->height    = 320;
        höger->name      = "stå40b";
        höger->setTabs({{glaze::tr(str::RemsaModell)},
                        {glaze::tr(str::RemsaLayout)}});
        höger->setClosable(true);
        höger->setShowAddButton(true);
        höger->setAlignment(glaze::TabStrip::Alignment::Right);

        spänn(fot(g, str::StaendeFot, "stå40", 8));
    }

    // === 41 · Stapel och avsnitt ============================================
    {
        auto* g = grupp(sida, str::G41Stapel, "g41", 12, 244, 304, 264);

        auto* stapel      = g->add<glaze::StackPanel>();
        stapel->x         = 8;
        stapel->anchorTop = {"g41Sep", 10};
        stapel->anchors   = {true, true, true, false};
        stapel->right     = 8;
        stapel->height    = 170;
        stapel->name      = "stapel41";
        stapel->setSpacing(glaze::Gap::None);

        auto avsnitt = [&](std::uint32_t titel,
                           std::initializer_list<glaze::StockIcon> ikoner,
                           bool utfällt) {
            auto* a = stapel->add<glaze::Expander>(glaze::tr(titel));
            a->setExpanded(utfällt);
            auto* rad = a->add<glaze::StackPanel>();
            rad->dock = glaze::Dock::Top;
            rad->setOrientation(glaze::StackPanel::Orientation::Horizontal);
            rad->setSpacing(glaze::Gap::XS);
            for (glaze::StockIcon i : ikoner) {
                auto* k = rad->add<glaze::ToolButton>();
                k->setImg(ikon(i));
            }
        };
        avsnitt(str::BandRita,
                {glaze::StockIcon::Line, glaze::StockIcon::Polyline,
                 glaze::StockIcon::Circle, glaze::StockIcon::Arc,
                 glaze::StockIcon::Rectangle, glaze::StockIcon::Hatch},
                true);
        avsnitt(str::BandAndra,
                {glaze::StockIcon::Move, glaze::StockIcon::Copy,
                 glaze::StockIcon::Rotate, glaze::StockIcon::Flip,
                 glaze::StockIcon::Scale, glaze::StockIcon::Trim},
                true);
        avsnitt(str::AvsnittBlock,
                {glaze::StockIcon::Block, glaze::StockIcon::Explode}, false);

        spänn(fot(g, str::StapelFot, "stapel41", 8));
    }

    // === 42 · Paletter ======================================================
    // En nålad palett till vänster och en ONÅLAD ytterst: den är ett stående
    // handtag med titeln vriden, och ett klick (i Cad också en vila) fäller ut
    // den ovanpå ritytan.
    {
        auto* g = grupp(sida, str::G42Palett, "g42", 328, 244, 620, 264);

        auto* värd      = g->add<glaze::DockHost>();
        värd->x         = 8;
        värd->anchorTop = {"g42Sep", 10};
        värd->anchors   = {true, true, true, false};
        värd->right     = 8;
        värd->height    = 180;
        värd->name      = "dock42";

        auto* egenskaper =
            värd->add<glaze::DockPanel>(glaze::tr(str::PalettEgenskaper));
        egenskaper->name  = "egenskaper42";
        egenskaper->width = 160;
        egenskaper->setImg(ikon(glaze::StockIcon::Properties));
        // Kartans lager (flikens Rityta) — redan översatta.
        auto* lista = egenskaper->add<glaze::ListBox>();
        lista->dock = glaze::Dock::Fill;
        lista->setItems({trs(str::LagerPlattor), trs(str::LagerYtor),
                         trs(str::LagerVagar), trs(str::LagerEtiketter)});
        lista->setSelectedIndex(2);

        auto* ref =
            värd->add<glaze::DockPanel>(glaze::tr(str::PalettReferenser));
        ref->name  = "referenser42";
        ref->width = 200;
        ref->setImg(ikon(glaze::StockIcon::Link));
        ref->setPinned(false);
        auto* inga = ref->add<glaze::Label>(glaze::tr(str::PalettIngaReferenser));
        inga->x    = 8;
        inga->y    = 8;
        inga->setRole(glaze::Label::Role::Dim);

        auto* yta = värd->add<glaze::Label>(glaze::tr(str::PalettRityta));
        yta->dock = glaze::Dock::Fill;
        yta->setAlign(glaze::Align::Center);
        yta->setRole(glaze::Label::Role::Dim);

        spänn(fot(g, str::PalettFot, "dock42", 8));
    }
}

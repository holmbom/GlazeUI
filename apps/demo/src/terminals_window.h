#pragma once
#include <string>
#include <vector>

#include <glaze/glaze.h>
#include <glaze_terminal/terminal.h>

// TerminalsWindow — `demo --terminals`, HANDKODAT: en dockningsyta utan fast
// huvudyta (`DockHost::setShowCenter(false)`) där varje panel är en terminal.
// Rutorna delas åt båda hållen med menyn, snabbmenyn eller ett drag i rubriken,
// tre färdiga layouter byggs med `setLayout`, och layouten sparas till en fil
// som läses vid nästa start. Knappen i mitten syns bara när ingen terminal är
// öppen. Helskärmen är appens egen koppling: glyfen i namnlisten, menyn och F11,
// och i helskärm, där namnlisten är borta, en glyf längst till höger i menyraden.
class TerminalsWindow : public glaze::AppWindow {
public:
    TerminalsWindow();

protected:
    bool event(const gfx::Event& e) override;

private:
    struct Ruta {
        glaze::DockPanel* panel    = nullptr;
        glaze::Terminal*  terminal = nullptr;
    };

    void byggMenyer();
    // En ny terminal i en egen panel, ännu inte placerad.
    Ruta skapa(const std::string& namn = {});
    // …delad ut ur den aktiva rutan, eller som flik i den.
    void ny(glaze::Dock var);
    void nyDelaStorst();   // åt det håll den aktiva rutan är störst
    void stang(glaze::DockPanel* p);
    void stangStangda();   // paneler användaren stängde med ✕
    glaze::DockPanel* aktiv() const;

    // Exakt `antal` terminaler: de som finns behålls, resten skapas eller tas bort.
    void forbered(std::size_t antal);
    void layout1Over5();
    void layout3Over2();
    void layout1Bredvid3();
    void spara();
    bool aterstall();

    glaze::ToolButton* aterstallFull_ = nullptr;   // i menyraden, bara i helskärm
    glaze::DockHost*  dock_ = nullptr;
    std::vector<Ruta> rutor_;
    glaze::DockPanel* aktiv_ = nullptr;   // senast i fokus
    glaze::Menu       snabbmeny_;
    bool              f11Nere_ = false;   // en hållen tangent växlar bara en gång
};

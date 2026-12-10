#include "cad_window.h"

// STARTLOGIKEN — ritningen och läget är APPENS val i drift (designraden i
// `.glazeui` beskriver bara ritbordet). Ett ritprogram startar mörkt: ritytan
// är det som ska synas, och gränssnittet runt den ska inte lysa.
void CadWindow::onLoad(glaze::Widget*, glaze::EventArgs&)
{
    setUI(glaze::UI::Cad);
    setThemeMode(glaze::ThemeMode::Dark);
}

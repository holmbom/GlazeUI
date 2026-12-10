// demoCad — ett ritprograms gränssnitt i ritningen Cad (se cad_window.h).
// Vanlig main även i WIN32-subsystem (MinGW:s runtime slussar WinMain→main).
#include "cad_window.h"

int main()
{
    CadWindow win;
    return win.run();
}

# demoCad — ett ritprograms GRÄNSSNITT i ritningen Cad (doc/research/CAD_UI.md).
# Bara gränssnittet: ingen funktion bakom knapparna. Fönstret är en triplett
# (`.glazeui` = genererad C++, kompilerad via glaze_add_window); ikonerna är
# ramverkets standardikoner och appens RITADE (src/cad_icons.cpp,
# GLAZE_REGISTER_ICON), så appen har ingen assets.bin, och texterna är
# literaler, så den har ingen language.bin.
set(CAD_WINDOWS "")
glaze_add_window(CAD_WINDOWS
    src/cad_window        # → src/cad_window.cpp + src/cad_window.glazeui
)
add_executable(demoCad WIN32 MACOSX_BUNDLE
    src/main.cpp
    src/cad_icons.cpp
    ${CAD_WINDOWS}
)
target_link_libraries(demoCad PRIVATE glaze)

# Programfilens ikon: GlazeUI-ikonen. `demoCad.desktop` är appens egen
# skrivbordsfil (Linux); filnamnet är app_id:t — programfilens namn.
glaze_app_icon(demoCad DESKTOP demoCad.desktop)

# GlazeUI:s DLL:er bredvid exe:n i delat läge (en no-op annars).
glaze_runtime_dlls(demoCad)

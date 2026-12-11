#pragma once
#include <string>
#include <string_view>
#include <vector>

// KOMMANDORADEN — Windows tolkar sin egen kommandorad i varje program, och
// Microsofts regler (CommandLineToArgvW, 2008-formen) är de reglerna. Ren std,
// grindad (ipc_gate C) mot Microsofts dokumenterade exempel. Terminalens
// `setArguments` tar EN sträng (.NET:s `ProcessStartInfo.Arguments`-form):
// Windows får den ORDAGRANT, POSIX delar den här, som .NET gör på Unix.
// `glaze::ipc::Process` tar en ARGUMENTLISTA och citerar varje post.
//
// REGLERNA (Microsoft, "Parsing C++ command-line arguments", 2008-formen):
//   · blanksteg och tabbar skiljer argumenten utanför citat
//   · `"` växlar citatläget; inne i citat är `""` ett bokstavligt `"`
//   · 2n bakstreck + `"` = n bakstreck och ett växlande citat
//   · 2n+1 bakstreck + `"` = n bakstreck och ett bokstavligt `"`
//   · bakstreck som inte följs av `"` står som de står
// PROGRAMNAMNET (argv[0]) har egna, enklare regler i Windows: det citeras
// bara när det bär blanksteg eller tabb (`quoteProgramName`).

namespace glaze::ipc {

// Argumenten i `commandLine`, delade med reglerna ovan.
std::vector<std::string> splitCommandLine(std::string_view commandLine);

// Ett argument CITERAT så att `splitCommandLine` (och CommandLineToArgvW)
// ger tillbaka exakt det: orört när det varken är tomt eller bär blanksteg,
// tabb, radbrytning eller `"`; annars inom citat med bakstrecken före ett
// `"` och före slutcitatet dubblade.
std::string quoteArgument(std::string_view argument);

// Programnamnet (argv[0]) som det står först på en Windows-kommandorad:
// inom citat när det bär blanksteg eller tabb (eller är tomt), annars orört.
// Ett namn kan inte innehålla `"`, så inga bakstrecksregler.
std::string quoteProgramName(std::string_view program);

// Programmets argument UTAN argv[0], i UTF-8 — för `SingleInstance::claim`
// och appens egen tolkning. Windows: `GetCommandLineW` delad med
// `CommandLineToArgvW` (`argv` ignoreras — main:s argv är i ANSI-teckentabellen
// och förstör åäö); POSIX: `argv[1..]` som de står.
std::vector<std::string> arguments(int argc, char** argv);

} // namespace glaze::ipc

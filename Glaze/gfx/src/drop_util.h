#pragma once
// drop_util.h — INTERN, backend-neutral: lagret bakom gfx/drop.h som
// backendarna matar. Backenden tar ett id per besök (`nextId`), publicerar
// lasten (`publish`) och levererar Enter/Over/Leave genom `dispatch`, vars
// svar den ger OS:et; Drop köas som en vanlig händelse efter `publish`.
//
// URI-listans regler (RFC 2483, RFC 8089) står här med formen som en
// PARAMETER, så grinden prövar Windows- och POSIX-formen på varje OS.
// Allt på UI-tråden.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "gfx/drop.h"

namespace gfx::drop {

// Ett nytt besöks id — aldrig 0.
std::uint32_t nextId();

// Lagrar besökets last. Lagret håller de två senaste besöken: det aktuella
// och det senast släppta, vars Drop kan ligga i kön när nästa besök börjar.
void publish(std::uint32_t id, DropPayload payload);

// Drophandlerns svar (kDrop*-biten eller 0); 0 utan handler.
std::uint8_t dispatch(const Event& e);

// En sökväg som `file://`-URI och en hel lista (CRLF efter varje rad).
// `windowsForm`: `C:\…` blir `file:///C:/…` och `\\server\resurs\…` blir
// `file://server/resurs/…`; annars är sökvägen POSIX (`/…`).
std::string uriFromPath(std::string_view utf8Path, bool windowsForm);
std::string uriListFromPaths(const std::vector<std::string>& utf8Paths,
                             bool windowsForm);

// Listans lokala filer i formens sökvägar. Kommentarer (`#`), tomma rader,
// andra scheman än `file:`, en ogiltig procentkodning och en värd som inte
// går att nå som fil (POSIX: allt utom tom och `localhost`) hoppas över.
std::vector<std::string> pathsFromUriList(std::string_view uriList,
                                          bool windowsForm);

} // namespace gfx::drop

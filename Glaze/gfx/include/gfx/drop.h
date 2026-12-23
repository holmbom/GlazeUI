#pragma once
// DRA OCH SLÄPP FRÅN ANDRA PROGRAM — fönstrets sida av ett OS-drag: filer
// eller text som dras från Utforskaren, Finder, en filhanterare eller en
// webbläsare och släpps i ett fönster. Bara IN från andra program; ett drag
// mellan appens EGNA fönster går genom `beginAppDrag` nedan.
//
// Backenden översätter OS:ets protokoll (Windows `IDropTarget`, macOS
// `NSDraggingDestination`, X11 XDND, Wayland `wl_data_device`) till fyra
// händelser (`EventType::DragEnter` … `Drop`, kontraktet i events.h). Enter,
// Over och Leave går SYNKRONT genom drophandlern, vars svar backenden ger
// OS:et i samma anrop; Drop köas. Allt sker på UI-tråden.
//
// LASTEN publiceras per besök och läses med `dropPayload`. Formaten är
// MIME-typer: filerna som `text/uri-list` (RFC 2483 — `file://`-URI:er,
// CRLF), texten som `text/plain` (UTF-8, LF). På Windows och macOS finns
// värdena från inträdet; på Linux är bara FORMATEN kända före släppet
// (`complete == false`, värdena tomma), och värdena kommer med Drop.
//
// Inget föränderligt tillstånd i den här filen: lagret bor i src/drop.cpp.

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gfx/events.h"

namespace gfx {

class Window;

// MASKEN — samma bitar som `glaze::DragEffect` (kontrollerat där).
inline constexpr std::uint8_t kDropCopy = 1u << 0;
inline constexpr std::uint8_t kDropMove = 1u << 1;
inline constexpr std::uint8_t kDropLink = 1u << 2;

inline constexpr const char* kMimeUriList = "text/uri-list";
inline constexpr const char* kMimeText    = "text/plain";

// Ett besöks last i källans preferensordning. `complete` = värdena är
// lästa; annars är bara formaten kända och värdena tomma.
struct DropPayload {
    std::vector<std::pair<std::string, std::string>> formats;
    bool complete = false;
};

// Svaret på DragEnter/DragOver: den kDrop*-bit målet valde, 0 = nej (också
// på DragLeave, där svaret inte läses). Utan handler svarar fönstret nej.
using DropHandler = std::uint8_t (*)(const Event& e);
void setDropHandler(DropHandler handler);

// Besökets last; false när id:t inte finns (ett besök två besök bort).
bool dropPayload(std::uint32_t dropId, DropPayload& out);

// Filerna som `text/uri-list` och tillbaka — sökvägarna i UTF-8, i det här
// operativsystemets form (`C:\…` och `\\server\resurs\…` på Windows,
// `/…` annars). En rad som inte är en lokal fil (en webblänk, en annan värd)
// hoppas över.
std::string              fileUriList(const std::vector<std::string>& utf8Paths);
std::vector<std::string> filesFromUriList(std::string_view uriList);

// ETT DRAG MELLAN APPENS EGNA FÖNSTER där fönster saknar skärmposition: ett
// fönster kan då inte räkna ut vilket av de andra pekaren står över, men
// kompositören säger det i ett OS-drag. Anropas medan vänsterknappen är nedtryckt
// i `from`. true = OS:et för draget: `from` tappar trycket
// (`MouseCaptureLost`), och `EventType::AppDrag` berättar resten. false där
// fönster har en skärmposition (Windows, macOS, X11) och utan ett levande tryck.
//
// Ett BURET fönster följer pekaren under draget och är aldrig själv ett mål:
// `carried` från början (oftast `from`), eller ett fönster som skapas under
// draget genom `carryInAppDrag` — före dess första visning. Greppet är pekarens
// plats i fönstrets klientyta, fysiska px. Kan kompositören inte bära
// (`appDragCarriesWindows()` false) FLYTTAS `carried` bara, utan att något
// fönster säger var pekaren står: då kommer End och inget annat.
bool beginAppDrag(Window& from, Window* carried = nullptr, float gripX = 0.0f,
                  float gripY = 0.0f);
void carryInAppDrag(Window& w, float gripX, float gripY);
bool appDragCarriesWindows();

} // namespace gfx

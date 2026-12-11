#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "glaze_ipc/error.h"

// MILJÖN OCH PROGRAMUPPSLAGET — det ett barnprogram startas med.

namespace glaze::ipc {

// EN miljöändring: ett värde SÄTTER variabeln, `nullopt` TAR BORT den.
struct EnvChange {
    std::string                name;
    std::optional<std::string> value;
};

// En miljö som namn–värde-par, i den ordning OS:et gav dem.
using EnvList = std::vector<std::pair<std::string, std::string>>;

// Den här processens miljö, i UTF-8. Windows: också de dolda `=C:`-posterna
// (kataloger per enhet), som ett barn ska ärva.
EnvList currentEnvironment();

// `base` med `changes` i ordning — den sista vinner; en borttagning av ett
// namn som inte finns är ingenting. Namnen jämförs med `sameEnvironmentName`.
EnvList applyEnvironment(EnvList base, const std::vector<EnvChange>& changes);

// Är två miljönamn samma variabel? Windows: skiftlägesokänsligt och ordinalt,
// som CreateProcess jämför; POSIX: exakt.
bool sameEnvironmentName(std::string_view a, std::string_view b);

// Programmet att starta, som en absolut sökväg. Ett namn MED katalogdel används
// som det står — ett relativt mot `workingDirectory` (barnets arbetskatalog;
// tom = den här processens). Ett namn UTAN söks i PATH — ALDRIG i
// arbetskatalogen eller programmets egen katalog (Windows sökning i
// CreateProcess gör det, och en fil som ligger där hade kunnat köras i
// stället): bara PATH-poster som är absoluta söks, så en tom post, "." och
// "bin" hoppas över. Windows provar namnet och, utan ändelse, namnet + ".exe".
// Saknas det: `Code::NotFound`.
Result<std::string> findProgram(std::string_view program, std::string_view workingDirectory = {});

} // namespace glaze::ipc

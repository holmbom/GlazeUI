#pragma once
#include <algorithm>
#include <string>
#include <vector>

#include "glaze_terminal/pty.h"

// INTERN — det pty-lagren delar (Networkings `sys.h`-form): Pty::Impl
// definieras per OS i pty_win.cpp respektive pty_posix.cpp. Miljön slås ihop
// av processlagret (`glaze::ipc::applyEnvironment`); här står bara terminalens
// förval. Ren std och utan tillstånd (dll_gate).

namespace glaze::term::detail {

// Appens ändringar med förvalen `TERM=xterm-256color` och
// `COLORTERM=truecolor` FÖRE, där appen inte nämnt dem — appen vinner alltid,
// också med en borttagning.
inline std::vector<EnvChange> withTerminalDefaults(const std::vector<EnvChange>& app)
{
    struct Förval {
        const char* namn;
        const char* värde;
    };
    static constexpr Förval kFörval[] = {{"TERM", "xterm-256color"},
                                         {"COLORTERM", "truecolor"}};
    std::vector<EnvChange> ut;
    for (const Förval& f : kFörval) {
        const bool nämnd = std::any_of(app.begin(), app.end(), [&](const EnvChange& c) {
            return ipc::sameEnvironmentName(c.name, f.namn);
        });
        if (!nämnd)
            ut.push_back({f.namn, std::string(f.värde)});
    }
    ut.insert(ut.end(), app.begin(), app.end());
    return ut;
}

} // namespace glaze::term::detail

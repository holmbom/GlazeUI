#pragma once
#include <glaze_ipc/command_line.h>

// KOMMANDORADEN bor i processlagret, `glaze_ipc` (glaze_ipc/command_line.h —
// reglerna står där). Terminalens namn står kvar: samma funktioner, ingen kopia.

namespace glaze::term {

using ipc::quoteArgument;
using ipc::splitCommandLine;

} // namespace glaze::term

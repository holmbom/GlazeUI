#pragma once

// glaze_ipc — PARAPLYET: processerna, den lokala kanalen och en instans.
// Paketet står utanför ramverket (Ipc/CLAUDE.md) och länkas med
// `target_link_libraries(app PRIVATE glaze_ipc)`.

#include "glaze_ipc/channel.h"
#include "glaze_ipc/command_line.h"
#include "glaze_ipc/environment.h"
#include "glaze_ipc/error.h"
#include "glaze_ipc/process.h"
#include "glaze_ipc/single_instance.h"

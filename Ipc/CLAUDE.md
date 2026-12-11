# Ipc — sidopaketet för processer och en lokal kanal (lib glaze_ipc)

**UTANFÖR ramverket.** `glaze` länkar aldrig paketet. Det beror på
`glaze_threads` (Result, Worker) men ALDRIG på `glaze` — händelserna når
UI-tråden genom trådpaketets UI-brygga. Bygger fristående (`cmake -S Ipc -B b`
drar in Threads själv). Ingen växel: inga externa beroenden, och **Terminal
bygger på det** (processlagret). I DELAT läge (`GLAZE_SHARED`) är `glaze_ipc`
libglaze_ipc i samma växel som Threads (`glaze_require_same_mode`), och den
står i `glaze_runtime_dlls`.

## Filerna

- **`include/glaze_ipc/error.h`** + `src/error.cpp` — `Code` (InvalidArgument,
  NotFound, AddressInUse, Refused, Closed, Protocol, Timeout, Overflow,
  Permission, Failed) med egen kategori, `Result<T>`/`Error` (= trådpaketets).
- **`include/glaze_ipc/command_line.h`** + `src/command_line.cpp` —
  `splitCommandLine`/`quoteArgument` (CommandLineToArgvW:s regler,
  2008-formen), `quoteProgramName` (argv[0]) och `arguments(argc, argv)`
  (Windows ur `GetCommandLineW` i UTF-8, POSIX `argv[1..]`; i OS-filerna).
  Terminalens `glaze_terminal/command_line.h` gör `using` av dem.
- **`include/glaze_ipc/environment.h`** + `src/environment.cpp` — `EnvChange`
  (Terminalens `term::EnvChange` är samma typ), `EnvList`,
  `currentEnvironment`, `applyEnvironment` (i ordning, den sista vinner),
  `sameEnvironmentName` (Windows skiftlägesokänsligt ordinalt, POSIX exakt) och
  `findProgram` (ett namn utan katalog söks i PATH, ALDRIG i arbetskatalogen —
  en tom post och "." hoppas över; Windows provar också ".exe").
- **`include/glaze_ipc/detail/os.h`** — INTERN men exporterad, delad med
  Terminal: Windows `toWide`/`toUtf8`/`systemErrorText`/`environmentBlock`
  (sorterad) och `spawnInJob` (suspenderad → jobb med KILL_ON_JOB_CLOSE →
  resume; tomma standardhandtag; ett jobb som inte går att skapa terminerar den
  suspenderade); POSIX `errnoText`/`cloexecPipe`/`setCloexec`/`setNonblock`/
  `environmentStrings`. Implementationerna i **`src/os_win.cpp`** och
  **`src/os_posix.cpp`**.

- **`include/glaze_ipc/process.h`** + `src/process.cpp` — `Process`:
  `ProcessStartInfo` (program, ARGUMENTLISTA, arbetskatalog, miljöändringar),
  `start` (startfelet direkt), `kill` (hela kedjan, hårt), `waitForExit` (aldrig
  UI-tråden), `onExit` (`ExitArgs`: slutkoden, POSIX 128 + signal, −1 med
  `notice`) i kontexten, exakt en gång per start och aldrig efter objektet.
  Väntan i en egen `Pool{1}` + `Worker`; medlemsordningen i `Impl` är
  rivningsordningen (workern väntar in väntaren efter att ~Process dödat kedjan,
  sist släpps barnet). **`src/process_sys.h`** är OS-lagret: **`process_win.cpp`**
  (`findProgram`, .bat/.cmd vägras, citeringen, 32 767 tecken, `spawnInJob` med
  CREATE_NO_WINDOW, `TerminateJobObject`) och **`process_posix.cpp`**
  (`posix_spawn` med SETPGROUP/SIGMASK/SIGDEF, `/dev/null` på 0–2,
  `addchdir_np` (glibc 2.29, macOS 10.15), `addclosefrom_np` (glibc 2.34) eller
  CLOEXEC_DEFAULT (macOS), `waitid(WNOWAIT)` — zombien skördas först när barnet
  släpps, så `kill(-pgid)` aldrig träffar ett återanvänt id).

## Fallgropar

- **Ingen global eller statisk `Process`** — den ska dö före `glaze::App`,
  som en Worker.
- **POSIX-trädet är processgruppen**: ett barn som gör `setsid` lämnar den och
  överlever `kill()`. Windows jobb tar alla.
- **Linux: barnen ärver grafikkortsvalet** (`DRI_PRIME` …) om appen inte lägger
  `gfx::childEnvironmentRemovals()` som borttagningar — paketet når inte gfx.

- **Inget föränderligt statiskt tillstånd i en header** (dll_gate läser
  `Ipc/`); delat läge ger annars en kopia per modul.
- **`findProgram` söker aldrig i arbetskatalogen** — Windows egen sökning i
  CreateProcess gör det, och därför skickas sökvägen alltid som programmet.
  Terminalens Windows-väg tar fortfarande programmet ur kommandoraden (sin
  gamla form).

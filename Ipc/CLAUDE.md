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
  `findProgram` (ett namn utan katalog söks bara i ABSOLUTA PATH-poster,
  ALDRIG i arbetskatalogen; ett relativt med katalog avser barnets
  arbetskatalog; Windows provar också ".exe").
- **`include/glaze_ipc/detail/os.h`** — INTERN men exporterad, delad med
  Terminal: Windows `toWide`/`toUtf8`/`systemErrorText`/`environmentBlock`
  (sorterad) och `spawnInJob` (suspenderad → jobb med KILL_ON_JOB_CLOSE →
  resume; anroparens standardhandtag eller tomma; ett jobb som inte går att
  skapa terminerar den suspenderade); POSIX `kChildDefaultSignals` (barnets
  signaler i förval, också Terminalens), `errnoText`/`cloexecPipe`/
  `setCloexec`/`setNonblock`/`environmentStrings`. Implementationerna i **`src/os_win.cpp`** och
  **`src/os_posix.cpp`**.

- **`include/glaze_ipc/process.h`** + `src/process.cpp` — `Process`:
  `ProcessStartInfo` (program, ARGUMENTLISTA, arbetskatalog, miljöändringar),
  `start` (startfelet direkt), `kill` (hela kedjan, hårt), `waitForExit` (aldrig
  UI-tråden), `onExit` (`ExitArgs`: slutkoden, POSIX 128 + signal, −1 med
  `notice`) i kontexten, exakt en gång per start och aldrig efter objektet.
  Väntan i en egen `Pool{1}` + `Worker`; medlemsordningen i `Impl` är
  rivningsordningen (workern väntar in väntaren efter att ~Process dödat kedjan,
  sist släpps barnet). **`src/process_sys.h`** är OS-lagret: **`process_win.cpp`**
  (`findProgram`, .bat/.cmd vägras, citeringen, 32 767 tecken med NUL,
  null-enheten som standardhandtag med HANDLE_LIST, `spawnInJob` med
  CREATE_NO_WINDOW, `TerminateJobObject`) och **`process_posix.cpp`**
  (`posix_spawn` med SETPGROUP/SIGMASK/SIGDEF, `/dev/null` på 0–2,
  `addchdir_np` (glibc 2.29, macOS 10.15), `addclosefrom_np` (glibc 2.34) eller
  CLOEXEC_DEFAULT (macOS), `waitid(WNOWAIT)` — zombien skördas först när barnet
  släpps, så `kill(-pgid)` aldrig träffar ett återanvänt id; macOS väntar
  först på kqueue NOTE_EXIT, för där svarar `waitid` också för ett STOPPAT barn).

- **`include/glaze_ipc/channel.h`** + `src/channel.cpp` — `Server`/`Client`
  (`listen` synkront med AddressInUse/Permission direkt; `connect` utan att
  blockera, utfallet i `onConnect`/`onDisconnect`; `send` köar, också före
  anslutningen; `onConnect`/`onMessage`/`onDisconnect`/`onError` i
  kontexten), `ChannelOptions` (maxMessage ≤ 64 MiB, maxConnections ≤ 30),
  `isValidName` (`[a-z0-9][a-z0-9._-]{0,31}`) och `uniqueName`. Händelserna
  levereras av mallen `leverera` — en väg för båda.
- **`include/glaze_ipc/single_instance.h`** + `src/single_instance.cpp` —
  `SingleInstance::claim` (lyssna → annars anslut, skicka, vänta på
  kvittensen → annars backoff, inom tidsgränsen) och `onArguments`
  (`ArgumentsArgs`: argumenten, arbetskatalogen, pid).
- **`include/glaze_ipc/ipc.h`** — paraplyet.
- **`src/frame.h/.cpp`** — ren std: hello (8 byte, GLZI + version 1), ramen
  (u32 LE + data, taket före allokering), argumentpaketet och kvittensen.
- **`src/channel_core.h/.cpp`** — ren std, ETT lås: förbindelserna, inkorgen
  (taket `kInboxMax` 4 MiB stannar läsningen och hälsningarnas tidsgräns,
  tömning till hälften väcker), utköerna (`kOutboxMax` 8 MiB → Overflow, men
  en tom kö tar alltid ett meddelande), hello-tidsgränsen (2 s), klientens kö
  före anslutningen, id:n unika i processen, ett slut före hälsningen =
  Refused och mitt i en ram = Closed, och EN leverans åt gången
  (`kTakeBudget` 64). Där står också det de andra delar: `kBackoffStart`/
  `kBackoffMax`/`retriesConnect`, `deadlineAfter` (mättad) och namnfelet. I
  läget SingleInstance valideras ETT paket och kvitteras I I/O-TRÅDEN (också
  innan pumpen startat).
- **`src/channel_runner.h/.cpp`** — `detail::Runner`, EN körning delad av
  Server, Client och SingleInstance: kärnan, väckaren, `Pool{1}` + `Worker`
  för I/O-tråden, leveransen som Workerns mellanbesked med körningens token
  (`stop` = `cancel` + väck + `wait` — inget levereras efteråt) och
  livstecknet + generationen efter varje handler.
- **`src/channel_sys.h`** — OS-lagret: `channelPath`, `setBaseDirectory`
  (grindens krok, POSIX), `Waker`, `openListener`, `runLoop`, och den andra
  instansens `connectOnce`/`writeAll`/`readSome`/`allowForeground`.
  **`src/channel_win.cpp`** — named pipes, överlappad I/O och
  WaitForMultipleObjects (64 handtag ⇒ taket 30), SDDL med ägaren, EN
  tillåt-ACE och integritetsetiketten NW, FIRST_PIPE_INSTANCE (ACCESS_DENIED
  och PIPE_BUSY ⇒ AddressInUse), PIPE_REJECT_REMOTE_CLIENTS, klienten med
  SECURITY_IDENTIFICATION som kontrollerar serverns ägare, session och
  integritetsnivå (inte lägre än klientens, högst medel krävs — en process på
  låg nivå som kapat namnet får inget),
  servern klientens session; en ny instans tills en VÄNTAR (annars vore
  servern döv), och vid `stop` DisconnectNamedPipe så att namnet blir ledigt
  också när en klient håller sin ände. **`src/channel_posix.cpp`** — BLIND:
  katalogen 0700 (lstat, ägare, inga rättigheter för andra), socketen 0600,
  `flock` på `<väg>.lock`, en gammal socket raderas bara under låset, poll,
  connect icke-blockerande (`kConnectWait`), accept som vilar vid EMFILE
  (`kAcceptRetry`), SO_PEERCRED / getpeereid, MSG_NOSIGNAL / SO_NOSIGPIPE,
  sessionen (macOS SessionGetInfo, Linux 0).

## Säkerheten — svaret om arbetsdatorer

- **EDR och antivirus**: named pipes och Unix-socketar är vardag (webbläsare,
  editorer). Prefixet `glaze-ipc.` är beskrivande; paketet skriver aldrig i en
  annan process; den suspenderade starten i ett jobb är webbläsarnas mönster;
  .bat/.cmd vägras, så inget `cmd.exe /c` startas av paketet.
- **Gruppolicy**: AppLocker/WDAC som blockerar barnet ger `Permission` med
  systemets text (1260).
- **Flera användare och terminalservrar**: SID och session i namnet, DACL:en
  och sessionskontrollen på båda sidor — ingen krock, ingen åtkomst.
- **Upphöjd mot vanlig**: integritetsetiketten gör att en vanlig process inte
  når en upphöjd (`claim` svarar `Permission`) — med flit. En upphöjd når en
  vanlig (samma ägare, skrivning nedåt).

## Fallgropar

- **Ingen global eller statisk `Process`** — den ska dö före `glaze::App`,
  som en Worker.
- **POSIX-trädet är processgruppen**: ett barn som gör `setsid` lämnar den och
  överlever `kill()`. Windows jobb tar alla.
- **Linux: barnen ärver grafikkortsvalet** (`DRI_PRIME` …) om appen inte lägger
  `gfx::childEnvironmentRemovals()` som borttagningar — paketet når inte gfx.
- **OVERLAPPED-livslängden** (channel_win.cpp): varje OVERLAPPED och buffert
  lever tills operationen avslutats — `~Conn` gör CancelIoEx och
  GetOverlappedResult(TRUE) före CloseHandle. En stängning medan en skrivning
  pågår väntar till nästa varv.
- **`onArguments` sätts före `claim`**: med UI-bryggan levereras inget förrän
  pumpen kör, men kvittensen går ändå (I/O-tråden).
- **Med `workerContext` körs händelserna i I/O-tråden** — en handler får då
  inte stoppa eller riva sitt objekt (poolen hade väntat på sig själv).
- **Oläst data när servern stoppar kan gå förlorad** — ett ordnat slut är ett
  meddelande i appens protokoll (och `disconnect`, som skriver det köade först).
- **Linux delar kanalen mellan sessioner** för samma användare (ingen
  sessionsidentitet utan libsystemd).

## Grinden

**`tests/ipc_gate`** (med hjälpprogrammet `tests/ipc_probe`) — C E P N F K S I,
blocken och sabotagen i filhuvudet. Länkar bara `glaze_ipc` (beviset för att
paketet står utan `glaze`) och når de interna headrarna (`Ipc/src`) för den
råa klienten och kärnan. 77 = något kunde inte köras (ingen process, ingen SMB).
På POSIX använder grinden och proben en egen kort baskatalog
(`/tmp/glaze-ipc-gate-<pid>`, till proben genom `GLAZE_IPC_GATE_BASE`).

- **Inget föränderligt statiskt tillstånd i en header** (dll_gate läser
  `Ipc/`); delat läge ger annars en kopia per modul.
- **`findProgram` söker aldrig i arbetskatalogen** — Windows egen sökning i
  CreateProcess gör det, och därför skickas sökvägen alltid som programmet.
  Terminalens Windows-väg tar fortfarande programmet ur kommandoraden (sin
  gamla form).

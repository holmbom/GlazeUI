#pragma once
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <glaze_threads/context.h>

#include "glaze_ipc/environment.h"
#include "glaze_ipc/error.h"

// PROCESSEN — starta ett program med argument och få dess slutkod i
// UI-tråden (WinForms `Process`, .NET `ProcessStartInfo.ArgumentList`):
//
//     glaze::ipc::Process hjälp;   // MEDLEM i fönstret — dör med det
//     hjälp.onExit = [this](glaze::ipc::Process&, glaze::ipc::ExitArgs& e) {
//         status.setText("klart: " + std::to_string(e.exitCode));
//     };
//     if (auto r = hjälp.start({"konvertera", {"in.dxf", "ut.pdf"}}); !r)
//         status.setText(r.error());
//
// Programmet startas med en ARGUMENTLISTA — varje post är ett argument, och
// ingen skaltolkning sker. Windows citerar varje post (command_line.h) och
// vägrar .bat och .cmd (cmd.exe har egna regler som citeringen inte gäller);
// POSIX får posterna ordagrant (`posix_spawn`, ingen fork). Barnets
// standardhandtag går till null-enheten — ingen utdata fångas.
//
// OBJEKTET ÄGER PROCESSEN och hela dess kedja: `kill()` och destruktorn dödar
// processen och dess barn (jobbobjektet på Windows, processgruppen på POSIX).
// På Windows dör kedjan också om appen kraschar (KILL_ON_JOB_CLOSE); på POSIX
// finns ingen sådan garanti, och ett barn som gör `setsid` lämnar gruppen.
// En SNÄLL avslutning är ett meddelande i appens egen kanal (channel.h);
// `kill()` är den hårda vägen.
//
// TRÅDARNA: en egen tråd väntar på processen, och `onExit` körs i objektets
// kontext (förval `threads::defaultContext()` — UI-tråden när
// `glaze_threads_ui` är länkat), EXAKT en gång per start — också efter
// `kill()` — och aldrig efter att objektet dött. Ingen global eller statisk
// Process: den ska dö före `glaze::App`, som en Worker.

namespace glaze::ipc {

struct ProcessStartInfo {
    // En sökväg (en relativ avser `workingDirectory`), eller ett namn som
    // söks i PATH (`findProgram` — aldrig i arbetskatalogen).
    std::string program;
    // Ett argument per post, utan programnamnet.
    std::vector<std::string> arguments;
    // Tomt = den här processens arbetskatalog.
    std::string workingDirectory;
    // Ändringar mot den här processens miljö, i ordning (den sista vinner).
    std::vector<EnvChange> environment;
};

struct ExitArgs {
    // Slutkoden. POSIX: 128 + signalen för en dödad process (skalens
    // konvention). −1 med en `notice` = okänd, och den säger varför; −1 utan
    // är programmets egen slutkod.
    int         exitCode = -1;
    std::string notice;
};

class Process {
public:
    Process();                                   // threads::defaultContext()
    explicit Process(threads::Context& context);
    ~Process();   // dödar kedjan och väntar in väntaren; inget onExit efteråt
    Process(const Process&)            = delete;
    Process& operator=(const Process&) = delete;

    // Startar programmet. Blockerar inte: startfelet svaras direkt
    // (NotFound, Permission — också gruppolicy —, InvalidArgument), slutet
    // kommer i `onExit`. En process som kör startas inte om
    // (InvalidArgument); efter `onExit` får objektet startas igen.
    Result<void> start(const ProcessStartInfo& info);

    bool         isRunning() const;
    // Slutkoden efter slutet, annars −1.
    int          exitCode() const;
    // OS:ets process-id, 0 före den första starten.
    std::int64_t processId() const;

    // Döda HELA kedjan, hårt (TerminateJobObject / SIGKILL till gruppen).
    // `onExit` kommer ändå. Ingenting när ingen process kör.
    void kill();

    // Blockera tills processen avslutats eller `timeout` gått: slutkoden
    // eller `Code::Timeout` (`Code::Closed` utan start). För verktyg och
    // grindar — ALDRIG på UI-tråden (hård regel 1).
    Result<int> waitForExit(std::chrono::milliseconds timeout = std::chrono::milliseconds::max());

    // Sätts före `start`.
    std::function<void(Process&, ExitArgs&)> onExit;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace glaze::ipc

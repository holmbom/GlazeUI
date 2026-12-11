#pragma once
#ifndef _WIN32
#include <signal.h>
#endif
#include <string>
#include <string_view>
#include <vector>

#include "glaze_ipc/environment.h"
#include "glaze_ipc/error.h"

// INTERN men EXPORTERAD — OS-hjälparna som processlagret och Terminalens
// pty-lager delar, så att de finns EN gång. Ingen del av appens API (MANUAL
// nämner dem inte); inget tillstånd (dll_gate).

namespace glaze::ipc::detail {

#ifdef _WIN32

std::wstring toWide(std::string_view utf8);
std::string  toUtf8(std::wstring_view utf16);
// "vad: systemets text (kod)" — FormatMessageW på OS:ets språk.
std::string systemErrorText(const char* what, unsigned long code);
// Miljön som CREATE_UNICODE_ENVIRONMENT vill ha den: SORTERAD
// skiftlägesokänsligt och ordinalt, "namn=värde\0…\0\0".
std::wstring environmentBlock(const EnvList& env);

// En startad process i ett jobbobjekt med KILL_ON_JOB_CLOSE — hela kedjan dör
// med jobbet. Handtagen ägs av anroparen (`CloseHandle`).
struct SpawnedProcess {
    void*         process = nullptr;
    void*         job     = nullptr;
    unsigned long id      = 0;
};

// Barnets standardhandtag. De ÄRVS, så anroparen begränsar arvet till dem med
// PROC_THREAD_ATTRIBUTE_HANDLE_LIST i `attributeList`.
struct StdHandles {
    void* input  = nullptr;
    void* output = nullptr;
    void* error  = nullptr;
};

// CreateProcessW SUSPENDERAD (med CREATE_UNICODE_ENVIRONMENT, och
// EXTENDED_STARTUPINFO_PRESENT när `attributeList` inte är null) → jobbet →
// ResumeThread. STARTF_USESTDHANDLES med `stdHandles`, eller utan dem TOMMA
// handtag och inga ärvda handtag (ett konsolprogram ärver annars förälderns
// omdirigerade standardhandtag). Går jobbet inte att skapa, ställa in eller
// tilldela termineras den suspenderade processen (den har inte kört en rad)
// och svaret är ett fel. `application` tom = programmet ur kommandoraden;
// `extraFlags` läggs till skaparflaggorna (CREATE_NO_WINDOW …). Felen:
// NotFound, InvalidArgument (inget program), Permission (också policy, 1260)
// eller Failed.
Result<SpawnedProcess> spawnInJob(const std::wstring& application,
                                  const std::wstring& commandLine,
                                  const std::wstring& environmentBlock,
                                  const std::wstring& workingDirectory,
                                  void* attributeList, unsigned long extraFlags,
                                  const StdHandles* stdHandles = nullptr);

#else

// Signalerna ett barn får i sitt förval (en GUI-app kan ignorera eller fånga
// dem, och ett barn ärver en ignorerad signal genom exec).
inline constexpr int kChildDefaultSignals[] = {SIGHUP,  SIGINT,  SIGQUIT, SIGPIPE, SIGCHLD,
                                               SIGTERM, SIGTSTP, SIGTTIN, SIGTTOU};

// "vad: systemets text (errno)".
std::string errnoText(const char* what, int error);
// Ett rör vars ändar inte ärvs av en exec. Linux atomiskt; macOS saknar pipe2,
// och en fork i en annan tråd emellan kan ärva en ände — skriven gräns.
bool cloexecPipe(int fds[2]);
void setCloexec(int fd);
void setNonblock(int fd);
// "namn=värde" per post — envp:s form.
std::vector<std::string> environmentStrings(const EnvList& env);

#endif

} // namespace glaze::ipc::detail

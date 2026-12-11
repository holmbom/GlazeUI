#pragma once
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

// CreateProcessW SUSPENDERAD (med CREATE_UNICODE_ENVIRONMENT, och
// EXTENDED_STARTUPINFO_PRESENT när `attributeList` inte är null),
// STARTF_USESTDHANDLES med TOMMA handtag (ett konsolprogram ärver annars
// förälderns omdirigerade standardhandtag), inga ärvda handtag → jobbet →
// ResumeThread. Går jobbet inte att skapa, ställa in eller tilldela
// termineras den suspenderade processen (den har inte kört en rad) och svaret
// är ett fel. `application` tom = programmet ur kommandoraden; `extraFlags`
// läggs till skaparflaggorna (CREATE_NO_WINDOW …). Felen: NotFound,
// Permission (också policy, 1260) eller Failed.
Result<SpawnedProcess> spawnInJob(const std::wstring& application,
                                  const std::wstring& commandLine,
                                  const std::wstring& environmentBlock,
                                  const std::wstring& workingDirectory,
                                  void* attributeList, unsigned long extraFlags);

#else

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

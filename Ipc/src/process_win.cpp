// Processen på Windows — CreateProcessW i ett jobbobjekt (detail/os.h,
// `spawnInJob`), argumentlistan citerad (command_line.h).

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <string>

#include "glaze_ipc/command_line.h"
#include "glaze_ipc/detail/os.h"
#include "process_sys.h"

namespace glaze::ipc::sys {
namespace {

// En kommandorad får vara högst så här lång i UTF-16-tecken (CreateProcessW).
constexpr std::size_t kMaxCommandLine = 32767;

bool slutarPå(const std::string& s, const char* ändelse)
{
    const std::size_t n = std::char_traits<char>::length(ändelse);
    if (s.size() < n)
        return false;
    for (std::size_t i = 0; i < n; ++i)
        if (std::tolower(static_cast<unsigned char>(s[s.size() - n + i])) != ändelse[i])
            return false;
    return true;
}

} // namespace

struct Child {
    HANDLE process = nullptr;
    HANDLE job     = nullptr;
    DWORD  id      = 0;
};

void ChildDeleter::operator()(Child* c) const
{
    if (!c)
        return;
    if (c->process)
        CloseHandle(c->process);
    if (c->job)
        CloseHandle(c->job);   // KILL_ON_JOB_CLOSE — något kvar i kedjan dör nu
    delete c;
}

Result<ChildPtr> spawn(const ProcessStartInfo& info)
{
    auto program = findProgram(info.program);
    if (!program)
        return program.failure();
    // cmd.exe tolkar .bat och .cmd med sina egna regler, och citeringen nedan
    // gäller inte där (BatBadBut) — ett argument hade kunnat bli ett kommando.
    if (slutarPå(*program, ".bat") || slutarPå(*program, ".cmd"))
        return Error{Code::InvalidArgument,
                     "'" + *program + "' är ett kommandoskript — starta cmd.exe med /c "
                     "uttryckligen om det är avsikten"};
    std::string cmd = quoteProgramName(*program);
    for (const std::string& a : info.arguments) {
        if (a.find('\0') != std::string::npos)
            return Error{Code::InvalidArgument, "ett argument innehåller NUL"};
        cmd += ' ';
        cmd += quoteArgument(a);
    }
    const std::wstring wcmd = detail::toWide(cmd);
    if (wcmd.size() > kMaxCommandLine)
        return Error{Code::InvalidArgument,
                     "kommandoraden är " + std::to_string(wcmd.size()) + " tecken, högst " +
                         std::to_string(kMaxCommandLine)};
    const std::wstring env =
        detail::environmentBlock(applyEnvironment(currentEnvironment(), info.environment));
    auto r = detail::spawnInJob(detail::toWide(*program), wcmd, env,
                                detail::toWide(info.workingDirectory), nullptr,
                                CREATE_NO_WINDOW);
    if (!r)
        return r.failure();
    ChildPtr c(new Child{static_cast<HANDLE>(r->process), static_cast<HANDLE>(r->job),
                         r->id});
    return c;
}

int waitExit(Child& c, std::string& notice)
{
    WaitForSingleObject(c.process, INFINITE);
    DWORD kod = 0;
    if (!GetExitCodeProcess(c.process, &kod)) {
        notice = detail::systemErrorText("GetExitCodeProcess", GetLastError());
        return -1;
    }
    return static_cast<int>(kod);
}

void killTree(Child& c)
{
    if (c.job)
        TerminateJobObject(c.job, 1);
}

std::int64_t processId(const Child& c)
{
    return static_cast<std::int64_t>(c.id);
}

} // namespace glaze::ipc::sys

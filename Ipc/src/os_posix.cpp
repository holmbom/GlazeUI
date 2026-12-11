// OS-lagret på macOS och Linux: errno-texter, CLOEXEC, miljön,
// programuppslaget och argumenten. Delat av processen och Terminalens
// pty-lager (detail/os.h).

#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __APPLE__
#include <crt_externs.h>   // _NSGetEnviron — `environ` når inte en dylib
#endif

#include "glaze_ipc/command_line.h"
#include "glaze_ipc/detail/os.h"
#include "glaze_ipc/environment.h"

#ifndef __APPLE__
extern char** environ;
#endif

namespace glaze::ipc {
namespace detail {

std::string errnoText(const char* vad, int e)
{
    return std::string(vad) + ": " + std::generic_category().message(e) + " (" +
           std::to_string(e) + ")";
}

void setCloexec(int fd) { fcntl(fd, F_SETFD, fcntl(fd, F_GETFD) | FD_CLOEXEC); }
void setNonblock(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK); }

bool cloexecPipe(int fds[2])
{
#ifdef __linux__
    return pipe2(fds, O_CLOEXEC) == 0;
#else
    if (pipe(fds) != 0)
        return false;
    setCloexec(fds[0]);
    setCloexec(fds[1]);
    return true;
#endif
}

std::vector<std::string> environmentStrings(const EnvList& env)
{
    std::vector<std::string> ut;
    ut.reserve(env.size());
    for (const auto& [namn, värde] : env)
        ut.push_back(namn + "=" + värde);
    return ut;
}

} // namespace detail

bool sameEnvironmentName(std::string_view a, std::string_view b) { return a == b; }

EnvList currentEnvironment()
{
#ifdef __APPLE__
    char** env = *_NSGetEnviron();
#else
    char** env = environ;
#endif
    EnvList ut;
    for (char** e = env; e && *e; ++e) {
        const std::string_view s(*e);
        const std::size_t      eq = s.find('=');
        if (eq != std::string_view::npos && eq > 0)
            ut.emplace_back(std::string(s.substr(0, eq)), std::string(s.substr(eq + 1)));
    }
    return ut;
}

namespace {

bool isExecutable(const std::string& p)
{
    struct stat st{};
    return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode) && access(p.c_str(), X_OK) == 0;
}

} // namespace

Result<std::string> findProgram(std::string_view program, std::string_view workingDirectory)
{
    if (program.empty())
        return Error{Code::InvalidArgument, "programmet saknar namn"};
    const std::string namn(program);
    if (namn.find('/') != std::string::npos) {
        // Ett relativt namn avser barnets arbetskatalog.
        const std::filesystem::path bas =
            workingDirectory.empty() || namn.front() == '/'
                ? std::filesystem::path(namn)
                : std::filesystem::path(std::string(workingDirectory)) / namn;
        std::error_code ec;
        std::string     abs = std::filesystem::absolute(bas, ec).string();
        if (ec)
            abs = namn;
        if (!isExecutable(abs))
            return Error{Code::NotFound, "programmet '" + namn + "' finns inte eller är inte körbart"};
        return abs;
    }
    const char*       path = std::getenv("PATH");
    const std::string p    = path && *path ? path : "/usr/bin:/bin";
    std::size_t       start = 0;
    while (start <= p.size()) {
        std::size_t slut = p.find(':', start);
        if (slut == std::string::npos)
            slut = p.size();
        const std::string dir = p.substr(start, slut - start);
        // Bara en absolut post: en tom, "." och en relativ avser arbetskatalogen.
        if (!dir.empty() && dir.front() == '/') {
            const std::string full = dir + "/" + namn;
            if (isExecutable(full))
                return full;
        }
        start = slut + 1;
    }
    return Error{Code::NotFound, "programmet '" + namn + "' hittades inte i PATH"};
}

std::vector<std::string> arguments(int argc, char** argv)
{
    std::vector<std::string> ut;
    for (int i = 1; i < argc && argv; ++i)
        if (argv[i])
            ut.emplace_back(argv[i]);
    return ut;
}

} // namespace glaze::ipc

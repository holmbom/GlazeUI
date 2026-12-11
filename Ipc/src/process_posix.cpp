// Processen på macOS och Linux — posix_spawn (ingen fork: en fork i en
// flertrådad process ärver lås som aldrig släpps), i en EGEN processgrupp så
// att kill() tar hela kedjan, med signalerna återställda och null-enheten på
// 0–2. Allt förbereds före anropet.

#include <atomic>
#include <cerrno>
#include <csignal>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __APPLE__
#include <sys/event.h>
#endif

#include "glaze_ipc/detail/os.h"
#include "process_sys.h"

namespace glaze::ipc::sys {
namespace {

Code codeOf(int e)
{
    switch (e) {
    case ENOENT:
    case ENOTDIR:
        return Code::NotFound;
    case EACCES:
    case EPERM:
        return Code::Permission;
    default:
        return Code::Failed;
    }
}

// Arbetskatalogen i barnet: posix_spawn_file_actions_addchdir_np finns i
// glibc 2.29 och macOS 10.15.
#if defined(__APPLE__) ||                                                              \
    (defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 29)))
#define GLAZE_IPC_SPAWN_CHDIR 1
#else
#define GLAZE_IPC_SPAWN_CHDIR 0
#endif

// Övriga handtag stängs i barnet: macOS med POSIX_SPAWN_CLOEXEC_DEFAULT, glibc
// 2.34 med addclosefrom_np. Annars förlitar sig paketet på CLOEXEC (alla
// handtag paketet själv öppnar har det).
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34))
#define GLAZE_IPC_SPAWN_CLOSEFROM 1
#else
#define GLAZE_IPC_SPAWN_CLOSEFROM 0
#endif

constexpr int kFörstaÖvrigaHandtag = 3;

} // namespace

struct Child {
    pid_t             pid = -1;
    std::atomic<bool> gone{false};   // skördad av någon annan (SIGCHLD = SIG_IGN)
};

void ChildDeleter::operator()(Child* c) const
{
    if (!c)
        return;
    // Zombien skördas först här: gruppens id kan då inte återanvändas medan
    // objektet kan döda gruppen.
    if (c->pid > 0 && !c->gone)
        while (waitpid(c->pid, nullptr, 0) < 0 && errno == EINTR) {
        }
    delete c;
}

Result<ChildPtr> spawn(const ProcessStartInfo& info)
{
    auto program = findProgram(info.program, info.workingDirectory);
    if (!program)
        return program.failure();
    std::vector<std::string> args;
    args.push_back(info.program);
    for (const std::string& a : info.arguments) {
        if (a.find('\0') != std::string::npos)
            return Error{Code::InvalidArgument, "ett argument innehåller NUL"};
        args.push_back(a);
    }
    std::vector<char*> argv;
    for (std::string& a : args)
        argv.push_back(a.data());
    argv.push_back(nullptr);
    std::vector<std::string> envStr =
        detail::environmentStrings(applyEnvironment(currentEnvironment(), info.environment));
    std::vector<char*> envp;
    for (std::string& e : envStr)
        envp.push_back(e.data());
    envp.push_back(nullptr);
    std::string cwd;
    if (!info.workingDirectory.empty()) {
#if GLAZE_IPC_SPAWN_CHDIR
        std::error_code ec;
        cwd = std::filesystem::absolute(info.workingDirectory, ec).string();
        if (ec)
            cwd = info.workingDirectory;
#else
        return Error{Code::InvalidArgument,
                     "en arbetskatalog kräver glibc 2.29 eller senare "
                     "(posix_spawn_file_actions_addchdir_np)"};
#endif
    }

    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
    short flaggor = POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
#ifdef __APPLE__
    flaggor |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#endif
    posix_spawnattr_setflags(&attr, flaggor);
    posix_spawnattr_setpgroup(&attr, 0);   // en egen grupp, med barnets pid som id
    sigset_t tom;
    sigemptyset(&tom);
    posix_spawnattr_setsigmask(&attr, &tom);
    sigset_t förval;
    sigemptyset(&förval);
    for (const int s : detail::kChildDefaultSignals)
        sigaddset(&förval, s);
    posix_spawnattr_setsigdefault(&attr, &förval);

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
#if GLAZE_IPC_SPAWN_CLOSEFROM
    posix_spawn_file_actions_addclosefrom_np(&fa, kFörstaÖvrigaHandtag);
#else
    (void)kFörstaÖvrigaHandtag;
#endif
#if GLAZE_IPC_SPAWN_CHDIR
    if (!cwd.empty())
        posix_spawn_file_actions_addchdir_np(&fa, cwd.c_str());
#endif

    pid_t     pid = -1;
    const int e   = posix_spawn(&pid, program->c_str(), &fa, &attr, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&attr);
    if (e != 0)
        return Error{codeOf(e), detail::errnoText(("posix_spawn " + *program).c_str(), e)};
    ChildPtr c(new Child);
    c->pid = pid;
    return c;
}

#ifdef __APPLE__
namespace {

// macOS `waitid` svarar också för ett STOPPAT barn (SIGTTIN, SIGTSTP) trots
// att bara WEXITED är begärt. Utgången väntas därför ut med kqueue först —
// NOTE_EXIT skördar inte, så zombien och gruppens id finns kvar. Går
// bevakningen inte att lägga (barnet redan borta) svarar `waitid` direkt.
void waitForExitEvent(pid_t pid)
{
    const int kq = kqueue();
    if (kq < 0)
        return;
    struct kevent in;
    EV_SET(&in, static_cast<uintptr_t>(pid), EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0,
           nullptr);
    struct kevent ut;
    int           n;
    do {
        n = kevent(kq, &in, 1, &ut, 1, nullptr);
    } while (n < 0 && errno == EINTR);
    close(kq);
}

} // namespace
#endif

int waitExit(Child& c, std::string& notice)
{
#ifdef __APPLE__
    waitForExitEvent(c.pid);
#endif
    siginfo_t si{};
    int       r;
    do {
        r = waitid(P_PID, static_cast<id_t>(c.pid), &si, WEXITED | WNOWAIT);
    } while (r < 0 && errno == EINTR);
    if (r < 0) {
        const int e = errno;
        if (e == ECHILD) {
            // Appen har satt SIGCHLD till SIG_IGN: OS:et skördade barnet, och
            // slutkoden finns inte längre.
            c.gone = true;
            notice = "slutkoden är okänd — appen ignorerar SIGCHLD (SIG_IGN)";
        } else {
            notice = detail::errnoText("waitid", e);
        }
        return -1;
    }
    if (si.si_code == CLD_EXITED)
        return si.si_status;
    return 128 + si.si_status;   // dödad: skalens konvention
}

void killTree(Child& c)
{
    // Gruppens id hålls av den oskördade zombien — det kan inte ha
    // återanvänts. Är barnet skördat av någon annan görs ingenting.
    if (c.pid > 0 && !c.gone)
        kill(-c.pid, SIGKILL);
}

std::int64_t processId(const Child& c)
{
    return static_cast<std::int64_t>(c.pid);
}

} // namespace glaze::ipc::sys

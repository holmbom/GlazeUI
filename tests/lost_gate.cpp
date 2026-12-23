// lost_gate — KOMPOSITÖREN FÖRSVINNER (utloggning, krasch): appen avslutas.
//
// Kör:  ./build/tests/lost_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll · 77 = ingen Wayland-session
//       (ctest räknar den som SKIPPED, aldrig grön)
//
// Varje fall är ett barn som talar med den riktiga kompositören genom en
// MELLANHAND (en socket som skickar byten och fd:er vidare). Grinden dödar
// mellanhanden, och barnet ser det en utloggning ger: en bruten anslutning.
//
//   L1  ett synligt fönster    L2  ett dolt fönster
//   L3  en app som alltid vetar stängningen
//   L4  en app som frågar i onClose — frågan kan inte visas
//   L5  en fråga som redan står öppen i onClose när anslutningen bryts
//   L6  två ÄGDA fönster, och det första frågar i sin onClose när krysset
//       stänger ägaren — varje fönster frågas EN gång, de ägda med OwnerClosing
//       (en flytande dockningspanel läser allt annat som "stäng panelen")
//   L7  samma fönster, men anslutningen bryts innan något frågats
//
// I varje fall: slutkod 0 inom en sekund, EN rad om display-felet, och
// onClose med AppQuit (L5, L6: krysset var före, så skälet är UserClosing).

#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <thread>

#include <glaze/glaze.h>

namespace {

int  g_fails   = 0;
int  g_cases   = 0;
bool g_verbose = false;

void check(bool ok, const std::string& what, const std::string& fick = "")
{
    ++g_cases;
    if (!ok)
        ++g_fails;
    if (!ok || g_verbose)
        std::printf("  %s  %s%s%s\n", ok ? "ok  " : "FEL ", what.c_str(),
                    fick.empty() ? "" : " — fick ", fick.c_str());
}

struct Fonster : glaze::AppWindow {
    using AppWindow::AppWindow;
};

int barn(const std::string& fall)
{
    Fonster      w("lost", 300, 200);
    glaze::Timer redo, kryss;
    w.onClose = [&](glaze::Widget*, glaze::CloseArgs& e) {
        std::fprintf(stderr, "GRIND onClose %s\n",
                     e.reason == glaze::CloseReason::AppQuit ? "AppQuit" : "annat");
        if (fall == "L4" || fall == "L5")
            glaze::messageBox(w, "Spara?", "lost", glaze::MessageBoxButtons::YesNo);
        e.cancel = fall != "L1" && fall != "L2";
    };
    Fonster c1("c1", 200, 120), c2("c2", 200, 120);
    if (fall == "L6" || fall == "L7") {
        const auto ägd = [](const char* namn, glaze::CloseReason r) {
            std::fprintf(stderr, "GRIND %s %s\n", namn,
                         r == glaze::CloseReason::OwnerClosing ? "OwnerClosing" : "annat");
        };
        c1.onClose = [&, ägd](glaze::Widget*, glaze::CloseArgs& e) {
            ägd("c1", e.reason);
            glaze::messageBox(w, "Spara?", "lost", glaze::MessageBoxButtons::YesNo);
        };
        c2.onClose = [ägd](glaze::Widget*, glaze::CloseArgs& e) { ägd("c2", e.reason); };
        w.onShow = [&] {
            c1.show(w);
            c2.show(w);
        };
    }
    redo.setInterval(300);
    redo.setSingleShot(true);
    redo.onTick = [] { std::fprintf(stderr, "GRIND redo\n"); };
    if (fall == "L5" || fall == "L6") {
        // Krysset FÖRST och signalen sedan, så att frågan står öppen när
        // anslutningen bryts också på en belastad maskin.
        kryss.setInterval(300);
        kryss.setSingleShot(true);
        kryss.onTick = [&] {
            w.close();
            redo.start();
        };
        kryss.start();
    } else {
        redo.start();
    }
    if (fall == "L2")
        w.hide();
    return w.run();
}

// En riktning av mellanhanden: byten OCH fd:er. false = förbindelsen är slut.
bool vidare(int från, int till)
{
    char    data[65536];
    alignas(cmsghdr) char ctl[CMSG_SPACE(sizeof(int) * 64)];
    iovec   iov{data, sizeof data};
    msghdr  m{};
    m.msg_iov        = &iov;
    m.msg_iovlen     = 1;
    m.msg_control    = ctl;
    m.msg_controllen = sizeof ctl;
    const ssize_t n = ::recvmsg(från, &m, MSG_CMSG_CLOEXEC);
    if (n <= 0)
        return false;

    iov.iov_len = static_cast<std::size_t>(n);
    ssize_t skickat = ::sendmsg(till, &m, MSG_NOSIGNAL);
    for (cmsghdr* c = CMSG_FIRSTHDR(&m); c; c = CMSG_NXTHDR(&m, c)) {
        if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS)
            continue;
        const std::size_t antal = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
        for (std::size_t i = 0; i < antal; ++i) {
            int fd = -1;
            std::memcpy(&fd, CMSG_DATA(c) + i * sizeof(int), sizeof fd);
            ::close(fd);
        }
    }
    while (skickat > 0 && skickat < n) {
        const ssize_t k = ::send(till, data + skickat,
                                 static_cast<std::size_t>(n - skickat), MSG_NOSIGNAL);
        if (k <= 0)
            return false;
        skickat += k;
    }
    return skickat == n;
}

int anslut(const std::string& väg)
{
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    if (väg.size() >= sizeof a.sun_path)
        return -1;
    std::memcpy(a.sun_path, väg.c_str(), väg.size() + 1);
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd >= 0 && ::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

[[noreturn]] void mellanhand(int lyssnar, const std::string& riktig)
{
    const int app = ::accept4(lyssnar, nullptr, nullptr, SOCK_CLOEXEC);
    const int srv = anslut(riktig);
    pollfd    p[2] = {{app, POLLIN, 0}, {srv, POLLIN, 0}};
    while (app >= 0 && srv >= 0 && ::poll(p, 2, -1) > 0) {
        if (p[0].revents && !vidare(app, srv))
            break;
        if (p[1].revents && !vidare(srv, app))
            break;
    }
    ::_exit(0);
}

std::string läs(const std::string& fil)
{
    std::ifstream in(fil, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

int antal(const std::string& s, const std::string& vad)
{
    int n = 0;
    for (std::size_t p = s.find(vad); p != std::string::npos;
         p = s.find(vad, p + vad.size()))
        ++n;
    return n;
}

void prova(const char* själv, const std::string& katalog, const std::string& riktig,
           const std::string& fall, const char* vad)
{
    using Klocka = std::chrono::steady_clock;
    const std::string väg  = katalog + "/" + fall;
    const std::string logg = väg + ".log";

    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::memcpy(a.sun_path, väg.c_str(), väg.size() + 1);
    const int lyssnar = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (::bind(lyssnar, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 ||
        ::listen(lyssnar, 1) != 0) {
        check(false, fall + ": mellanhandens socket");
        ::close(lyssnar);
        return;
    }
    const pid_t hand = ::fork();
    if (hand == 0)
        mellanhand(lyssnar, riktig);
    ::close(lyssnar);

    const pid_t app = ::fork();
    if (app == 0) {
        ::setenv("WAYLAND_DISPLAY", väg.c_str(), 1);
        ::setenv("GLAZE_LINUX_DRIVER", "wayland", 1);
        if (!std::freopen(logg.c_str(), "w", stderr))
            ::_exit(3);
        ::execl(själv, själv, "--barn", fall.c_str(), static_cast<char*>(nullptr));
        ::_exit(3);
    }

    // Väntar på `klart`, högst `ms`. Slutkoden i `kod`, -1 = lever.
    int        kod   = -1;
    const auto vänta = [&](int ms, auto klart) {
        const auto slut = Klocka::now() + std::chrono::milliseconds(ms);
        while (Klocka::now() < slut) {
            int s = 0;
            if (kod < 0 && ::waitpid(app, &s, WNOHANG) == app)
                kod = WIFEXITED(s) ? WEXITSTATUS(s) : 128 + WTERMSIG(s);
            if (klart())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return false;
    };
    const bool redo = vänta(8000, [&] {
        return kod >= 0 || läs(logg).find("GRIND redo") != std::string::npos;
    }) && kod < 0;
    ::kill(hand, SIGKILL);
    ::waitpid(hand, nullptr, 0);
    const auto bruten = Klocka::now();
    vänta(5000, [&] { return kod >= 0; });
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        Klocka::now() - bruten).count();
    if (kod < 0) {
        ::kill(app, SIGKILL);
        ::waitpid(app, nullptr, 0);
    }

    const std::string ut = läs(logg);
    check(redo, fall + ": appen kom igång");
    check(redo && kod == 0 && ms < 1000,
          fall + ": " + vad + " — processen slutar med 0 inom en sekund",
          "kod " + std::to_string(kod) + ", " + std::to_string(ms) + " ms");
    check(antal(ut, "display-fel") == 1, fall + ": …en rad om felet",
          std::to_string(antal(ut, "display-fel")));
    const bool kryssat = fall == "L5" || fall == "L6";
    check(antal(ut, "GRIND onClose") == 1 &&
              antal(ut, "GRIND onClose AppQuit") == (kryssat ? 0 : 1),
          fall + ": …och onClose en gång, med rätt skäl");
    if (fall == "L6" || fall == "L7") {
        std::string rader;
        std::istringstream in(ut);
        for (std::string r; std::getline(in, r);)
            if (r.rfind("GRIND ", 0) == 0)
                rader += r.substr(6) + " · ";
        check(antal(ut, "GRIND c1 ") == 1 && antal(ut, "GRIND c1 OwnerClosing") == 1 &&
                  antal(ut, "GRIND c2 ") == 1 && antal(ut, "GRIND c2 OwnerClosing") == 1,
              fall + ": …de ägda en gång var, som ägda", rader);
    }
    ::unlink(väg.c_str());
    ::unlink(logg.c_str());
}

} // namespace

int main(int argc, char** argv)
{
    if (argc > 2 && std::strcmp(argv[1], "--barn") == 0)
        return barn(argv[2]);
    g_verbose = argc > 1 && std::strcmp(argv[1], "-v") == 0;
    std::printf("lost_gate — kompositören försvinner\n");
    const char* namn = std::getenv("WAYLAND_DISPLAY");
    const char* rt   = std::getenv("XDG_RUNTIME_DIR");
    if (!namn || (*namn != '/' && !rt)) {
        std::printf("  --   ingen Wayland-session — hoppas över\n");
        return 77;
    }
    const std::string riktig = *namn == '/' ? namn : std::string(rt) + "/" + namn;
    char              mall[] = "/tmp/glaze-lost-XXXXXX";
    if (!::mkdtemp(mall)) {
        std::printf("FEL   ingen temporär katalog\n");
        return 1;
    }
    prova(argv[0], mall, riktig, "L1", "ett synligt fönster");
    prova(argv[0], mall, riktig, "L2", "ett dolt fönster");
    prova(argv[0], mall, riktig, "L3", "ett veto gäller inte");
    prova(argv[0], mall, riktig, "L4", "en fråga i onClose hänger inte");
    prova(argv[0], mall, riktig, "L5", "en redan öppen fråga stängs");
    prova(argv[0], mall, riktig, "L6", "ägda fönster under en öppen fråga");
    prova(argv[0], mall, riktig, "L7", "ägda fönster, frågan först efteråt");
    ::rmdir(mall);

    std::printf("%s  %d fall, %d fel\n", g_fails ? "FEL " : "OK  ", g_cases, g_fails);
    return g_fails ? 1 : 0;
}

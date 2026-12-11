// ipc_gate — SIDOPAKETET Ipc, headless.
//
// Kör:  ./build-test/tests/ipc_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll · 77 = något block kunde inte
//       köras (ingen process gick att starta) och resten var grönt
//
// Länkar BARA glaze_ipc — att den bygger är beviset för att paketet står utan
// glaze. Kontexten är `Manuell` (threads_gate:s form): grinden dränerar den
// själv, som UI-pumpen hade gjort.
//
//   C  kommandoraden mot Microsofts dokumenterade exempel, citeringen tillbaka
//      och programnamnet (C3)
//   E  miljön: E1 sätta, ta bort, den sista vinner · E2 namnen
//      (skiftlägesokänsligt på Windows) · E3 `findProgram` — absolut väg, ett
//      namn i PATH, ett som saknas, och en kopia i ARBETSKATALOGEN som inte
//      hittas
//   P  processen mot ipc_probe: P1 slutkod 7 · P2 argumenten fram och tillbaka
//      (tomt, blanksteg, citat, bakstreck, åäö, emoji) · P3 arbetskatalogen
//      med åäö · P4 miljön sätts och tas bort · P5 `kill()` tar barnbarnet ·
//      P6 destruktorn mitt i en körning, inom 2 s och utan `onExit` · P7
//      NotFound · P8 .bat vägras (Windows) · P9 `onExit` exakt en gång, i
//      dräneringens tråd, också efter `kill()`
//
// SABOTAGEN som ska fälla den: jobbet eller SETPGROUP borttaget (P5),
// `findProgram` som söker i arbetskatalogen (E3), .bat som släpps igenom
// (P8), citeringen borttagen ur argumentlistan (P2), `onExit` efter
// destruktorn (P6).
//
// VAD DEN INTE MÄTER: macOS och Linux (blinda — doc/os), gruppolicy och EDR
// (doc/os), den riktiga UI-bryggan (threads_ui_gate).

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <glaze_ipc/command_line.h>
#include <glaze_ipc/environment.h>
#include <glaze_ipc/process.h>
#include <glaze_threads/context.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <signal.h>
#endif

namespace {

namespace ipc = glaze::ipc;
namespace fs  = std::filesystem;
using Clock   = std::chrono::steady_clock;

int  g_fails = 0, g_cases = 0, g_skips = 0;
bool g_verbose = false;

void check(bool ok, const std::string& what, const std::string& fick = "")
{
    ++g_cases;
    if (ok) {
        if (g_verbose)
            std::printf("  ok   %s\n", what.c_str());
        return;
    }
    std::printf("  FEL  %s%s\n", what.c_str(), fick.empty() ? "" : (" — fick " + fick).c_str());
    ++g_fails;
}

void skip(const std::string& what)
{
    ++g_skips;
    std::printf("  --   %s\n", what.c_str());
}

std::string syns(const std::string& s)
{
    std::string ut;
    for (const unsigned char c : s) {
        if (c < 0x20 || c == 0x7F) {
            char b[8];
            std::snprintf(b, sizeof b, "\\x%02X", c);
            ut += b;
        } else {
            ut += static_cast<char>(c);
        }
    }
    return ut;
}

// En postande kontext som grinden dränerar själv — UI-pumpens form.
class Manuell final : public glaze::threads::Context {
public:
    void post(std::function<void()> fn) override
    {
        std::lock_guard<std::mutex> lås(m_);
        kö_.push_back(std::move(fn));
    }
    int dränera()
    {
        std::vector<std::function<void()>> nu;
        {
            std::lock_guard<std::mutex> lås(m_);
            nu.swap(kö_);
        }
        for (auto& fn : nu)
            fn();
        return static_cast<int>(nu.size());
    }

private:
    std::mutex                         m_;
    std::vector<std::function<void()>> kö_;
};

// Dränera tills `klart` svarar ja eller `ms` gått.
bool pumpUntil(Manuell& k, const std::function<bool()>& klart, int ms)
{
    const auto slut = Clock::now() + std::chrono::milliseconds(ms);
    while (Clock::now() < slut) {
        k.dränera();
        if (klart())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    k.dränera();
    return klart();
}

std::string läsFil(const fs::path& p)
{
    std::ifstream     f(p, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

std::vector<std::string> läsListan(const std::string& data)
{
    std::vector<std::string> ut;
    std::size_t              i = 0;
    while (i + 4 <= data.size()) {
        std::uint32_t n = 0;
        for (int b = 0; b < 4; ++b)
            n |= static_cast<std::uint32_t>(static_cast<unsigned char>(data[i + b])) << (8 * b);
        i += 4;
        if (i + n > data.size())
            break;
        ut.push_back(data.substr(i, n));
        i += n;
    }
    return ut;
}

std::string u8(const fs::path& p)
{
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

fs::path frånU8(const std::string& s)
{
    return fs::path(std::u8string(s.begin(), s.end()));
}

// Grindens egen katalog för filer och proben-kopior.
fs::path tempDir()
{
    static const fs::path d = [] {
        fs::path p = fs::temp_directory_path() / "glaze_ipc_gate";
        std::error_code ec;
        fs::remove_all(p, ec);
        fs::create_directories(p, ec);
        return p;
    }();
    return d;
}

bool lever(std::int64_t pid)
{
#ifdef _WIN32
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (!h)
        return false;
    const bool ut = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return ut;
#else
    return kill(static_cast<pid_t>(pid), 0) == 0;
#endif
}

// ================================================================== C

void fallKommandoraden()
{
    const struct {
        const char*              in;
        std::vector<std::string> ut;
    } fall[] = {
        {R"("a b c" d e)", {"a b c", "d", "e"}},
        {R"("ab\"c" "\\" d)", {"ab\"c", "\\", "d"}},
        {R"(a\\\b d"e f"g h)", {"a\\\\\\b", "de fg", "h"}},
        {R"(a\\\"b c d)", {"a\\\"b", "c", "d"}},
        {R"(a\\\\"b c" d e)", {"a\\\\b c", "d", "e"}},
        {R"(a"b"" c d)", {"ab\" c d"}},
        {R"(  "" x  )", {"", "x"}},
    };
    for (const auto& f : fall) {
        const std::vector<std::string> fick = ipc::splitCommandLine(f.in);
        std::string                    s;
        for (const auto& a : fick)
            s += "[" + a + "]";
        check(fick == f.ut, std::string("C1: ") + f.in, s);
    }
    for (const std::string a : {"enkel", "med blanksteg", "", "c\"itat", "slut\\", "a\\\"b",
                                "C:\\Program Files\\x\\"}) {
        const std::vector<std::string> åter = ipc::splitCommandLine(ipc::quoteArgument(a));
        check(åter.size() == 1 && åter[0] == a, "C2: citeringen tillbaka för " + syns(a),
              ipc::quoteArgument(a));
    }
    check(ipc::quoteProgramName("prog.exe") == "prog.exe" &&
              ipc::quoteProgramName("C:\\Program Files\\p.exe") == "\"C:\\Program Files\\p.exe\"" &&
              ipc::quoteProgramName("") == "\"\"",
          "C3: programnamnet citeras bara med blanksteg (eller tomt)");
}

// ================================================================== E

void fallMiljön()
{
    ipc::EnvList bas = {{"A", "1"}, {"B", "2"}};
    const ipc::EnvList ut = ipc::applyEnvironment(
        bas, {{"B", std::nullopt}, {"C", "3"}, {"A", "x"}, {"A", "y"}, {"D", std::nullopt}});
    check(ut == ipc::EnvList{{"A", "y"}, {"C", "3"}},
          "E1: sätta, ta bort, den sista vinner, att ta bort det som saknas är ingenting");
#ifdef _WIN32
    check(ipc::sameEnvironmentName("Path", "PATH") && !ipc::sameEnvironmentName("PATH", "PAT"),
          "E2: namnen jämförs skiftlägesokänsligt på Windows");
#else
    check(!ipc::sameEnvironmentName("Path", "PATH") && ipc::sameEnvironmentName("PATH", "PATH"),
          "E2: namnen jämförs exakt på POSIX");
#endif

    const auto själv = ipc::findProgram(IPC_PROBE);
    check(själv && fs::equivalent(frånU8(*själv), fs::path(IPC_PROBE)),
          "E3: en absolut väg tas som den är", själv ? *själv : själv.error());
#ifdef _WIN32
    const auto iPath = ipc::findProgram("cmd");
#else
    const auto iPath = ipc::findProgram("sh");
#endif
    check(iPath.ok() && frånU8(*iPath).is_absolute(), "E3: ett namn hittas i PATH",
          iPath ? *iPath : iPath.error());
    const auto saknas = ipc::findProgram("glaze-ipc-finns-inte");
    check(!saknas && saknas.code() == ipc::Code::NotFound, "E3: ett som saknas är NotFound");

    // En kopia av proben i ARBETSKATALOGEN, inte i PATH: söks aldrig.
    const fs::path kat  = tempDir() / "e3";
    std::error_code ec;
    fs::create_directories(kat, ec);
    const fs::path kopia = kat / fs::path(IPC_PROBE).filename();
    fs::copy_file(IPC_PROBE, kopia, fs::copy_options::overwrite_existing, ec);
    const fs::path förut = fs::current_path();
    fs::current_path(kat, ec);
    const auto iKat = ipc::findProgram(u8(kopia.stem()));
    fs::current_path(förut, ec);
    check(!iKat && iKat.code() == ipc::Code::NotFound,
          "E3: ett program i arbetskatalogen hittas inte", iKat ? *iKat : "");
}

// ================================================================== P

struct Körning {
    Manuell      k;
    ipc::Process p{k};
    int          antal = 0;
    int          kod   = -1;
    std::thread::id tråd;
    Körning()
    {
        p.onExit = [this](ipc::Process&, ipc::ExitArgs& e) {
            ++antal;
            kod  = e.exitCode;
            tråd = std::this_thread::get_id();
        };
    }
    bool vänta(int ms = 10000)
    {
        return pumpUntil(k, [this] { return antal > 0; }, ms);
    }
};

ipc::ProcessStartInfo probe(std::vector<std::string> args)
{
    ipc::ProcessStartInfo i;
    i.program   = IPC_PROBE;
    i.arguments = std::move(args);
    return i;
}

void fallProcessen()
{
    // ---- P1
    {
        Körning   r;
        const auto s = r.p.start(probe({"--exit", "7"}));
        if (!s) {
            skip("P: ingen process gick att starta — " + s.error());
            return;
        }
        check(r.vänta() && r.kod == 7 && r.p.exitCode() == 7 && !r.p.isRunning(),
              "P1: start och slutkod 7", std::to_string(r.kod));
        check(r.p.processId() > 0, "P1: processens id");
        check(r.antal == 1 && r.tråd == std::this_thread::get_id(),
              "P9: onExit exakt en gång, i dräneringens tråd");
    }
    // ---- P2
    {
        const std::vector<std::string> arg = {"",
                                              "a b",
                                              "\"",
                                              "slut\\",
                                              "a\\\"b",
                                              "C:\\Program Files\\x\\",
                                              "åäö",
                                              "\xF0\x9F\x98\x80"};
        const fs::path fil = tempDir() / "p2.bin";
        std::vector<std::string> a = {"--args-to", u8(fil)};
        a.insert(a.end(), arg.begin(), arg.end());
        Körning r;
        r.p.start(probe(a));
        r.vänta();
        const std::vector<std::string> fick = läsListan(läsFil(fil));
        std::string s;
        for (const auto& x : fick)
            s += "[" + syns(x) + "]";
        check(r.kod == 7 && fick == arg, "P2: argumenten fram och tillbaka", s);
    }
    // ---- P3
    {
        const fs::path kat = tempDir() / fs::path(u8"kåtaö");
        std::error_code ec;
        fs::create_directories(kat, ec);
        const fs::path fil = tempDir() / "p3.txt";
        Körning        r;
        auto           info  = probe({"--cwd-to", u8(fil)});
        info.workingDirectory = u8(kat);
        r.p.start(info);
        r.vänta();
        const std::string fick = läsFil(fil);
        check(r.kod == 7 && fs::equivalent(frånU8(fick), kat, ec),
              "P3: arbetskatalogen med åäö", fick);
    }
    // ---- P4
    {
        const fs::path fil = tempDir() / "p4.txt";
        Körning        r;
        auto           info = probe({"--env-to", u8(fil), "GLAZE_IPC_GATE"});
        info.environment    = {{"GLAZE_IPC_GATE", "värde"}};
        r.p.start(info);
        r.vänta();
        check(r.kod == 7 && läsFil(fil) == "värde", "P4: en variabel sätts", läsFil(fil));
        // En variabel som GRINDEN har — barnet ärver den utan ändringen.
#ifdef _WIN32
        SetEnvironmentVariableW(L"GLAZE_IPC_GATE_ARV", L"ärvd");
#else
        setenv("GLAZE_IPC_GATE_ARV", "ärvd", 1);
#endif
        Körning r2;
        auto    info2 = probe({"--env-to", u8(fil), "GLAZE_IPC_GATE_ARV"});
        info2.environment = {{"GLAZE_IPC_GATE_ARV", std::nullopt}};
        r2.p.start(info2);
        r2.vänta();
        check(r2.kod == 7 && läsFil(fil) == "\x01", "P4: en variabel tas bort",
              syns(läsFil(fil)));
    }
    // ---- P5
    {
        const fs::path fil = tempDir() / "p5.pid";
        std::error_code ec;
        fs::remove(fil, ec);
        Körning r;
        r.p.start(probe({"--tree", u8(fil)}));
        std::int64_t barnbarn = 0;
        pumpUntil(r.k, [&] {
            const std::string s = läsFil(fil);
            if (s.empty())
                return false;
            barnbarn = std::stoll(s);
            return true;
        }, 10000);
        check(barnbarn > 0 && lever(barnbarn), "P5: (riggen) barnbarnet lever");
        r.p.kill();
        const bool död = pumpUntil(r.k, [&] { return !lever(barnbarn); }, 2000);
        check(död, "P5: kill() tar barnbarnet inom 2 s");
        check(r.vänta() && r.antal == 1, "P9: onExit kommer också efter kill()");
#ifdef _WIN32
        check(r.kod == 1, "P9: slutkoden efter kill() är 1", std::to_string(r.kod));
#else
        check(r.kod == 128 + SIGKILL, "P9: slutkoden efter kill() är 137", std::to_string(r.kod));
#endif
    }
    // ---- P6
    {
        Manuell k;
        int     antal = 0;
        auto    start = Clock::now();
        {
            ipc::Process p(k);
            p.onExit = [&](ipc::Process&, ipc::ExitArgs&) { ++antal; };
            p.start(probe({"--sleep"}));
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            start = Clock::now();
        }
        const auto tid = Clock::now() - start;
        k.dränera();
        check(tid < std::chrono::seconds(2) && antal == 0,
              "P6: destruktorn mitt i en körning, inom 2 s och utan onExit");
    }
    // ---- P7
    {
        Manuell               k;
        ipc::Process          p(k);
        ipc::ProcessStartInfo info;
        info.program = "glaze-ipc-finns-inte";
        const auto s = p.start(info);
        check(!s && s.code() == ipc::Code::NotFound && !p.isRunning(),
              "P7: ett program som saknas", s.error());
    }
#ifdef _WIN32
    // ---- P8
    {
        const fs::path bat = tempDir() / "x.bat";
        std::ofstream(bat) << "@echo off\n";
        ipc::Process          p;
        ipc::ProcessStartInfo info;
        info.program = u8(bat);
        const auto s = p.start(info);
        check(!s && s.code() == ipc::Code::InvalidArgument, "P8: .bat vägras", s.error());
    }
#endif
}

} // namespace

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "-v") == 0)
            g_verbose = true;
    std::printf("ipc_gate — sidopaketet Ipc\n");
    fallKommandoraden();
    fallMiljön();
    fallProcessen();
    std::printf("\n%s — %d fall, %d fel, %d överhoppade block\n",
                g_fails == 0 ? "IPC_GATE GRÖN" : "IPC_GATE FÄLLD", g_cases, g_fails, g_skips);
    if (g_fails != 0)
        return 1;
    return g_skips == 0 ? 0 : 77;
}

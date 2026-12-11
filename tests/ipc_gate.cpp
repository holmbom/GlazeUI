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
//   N  namnen (N1) och kanalens väg med SID och session (N2)
//   F  formatet: F1/F5 tillbaka, F2 en byte i taget, F3 taket före
//      allokering, F4 magi/version/reserverat, F6 argumentpaketet
//   K  kanalen: K1 anslutning och meddelanden åt båda håll (också köat före
//      anslutningen) · K2 1000 i ordning · K3/K4 en rå klient med för stor
//      längd eller fel magi stängs, servern tjänar vidare · K5 tyst klient
//      stängs inom 3 s · K6 maxConnections · K7 AddressInUse · K8 NotFound
//      direkt · K9 väntar in en server · K10 inget efter stop(), namnet
//      ledigt · K11 mottrycket i kärnan · K12 en handler som river sin Server
//   S  säkerheten: Windows S1w ägaren och EN tillåt-ACE, S2w ingen
//      fjärrklient (överhoppat när SMB inte svarar), S4w ett kapat namn;
//      POSIX S1p katalogen 0700 och socketen 0600
//   I  en instans: I1 grinden primär och proben sekundär med argumenten och
//      arbetskatalogen · I2 fyra samtidiga ger exakt en primär · I3
//      felaktig nyttolast utan kvittens · I5 en primär som aldrig kvitterar
//
// SABOTAGEN som ska fälla den: jobbet eller SETPGROUP borttaget (P5),
// `findProgram` som söker i arbetskatalogen (E3), .bat som släpps igenom
// (P8), citeringen borttagen ur argumentlistan (P2), `onExit` efter
// destruktorn (P6), FILE_FLAG_FIRST_PIPE_INSTANCE borttagen (S4w),
// PIPE_REJECT_REMOTE_CLIENTS borttagen (S2w), Everyone i DACL:en (S1w),
// taket i läsaren borttaget (F3/K3), hello-tidsgränsen borttagen (K5),
// `flock` borttagen (I2), argumentvalideringen borttagen (I3/F6),
// inkorgens tak borttaget (K11), leverans efter stop (K10).
//
// VAD DEN INTE MÄTER: macOS och Linux (blinda — doc/os), en annan användare,
// en annan session och en annan integritetsnivå (doc/os), serverns
// personifieringsnivå (klientens SECURITY_IDENTIFICATION — doc/os), en
// primär som dödas och efterträds (doc/os), gruppolicy och EDR (doc/os), den
// riktiga UI-bryggan (threads_ui_gate).

#include <algorithm>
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

#include <glaze_ipc/channel.h>
#include <glaze_ipc/command_line.h>
#include <glaze_ipc/environment.h>
#include <glaze_ipc/process.h>
#include <glaze_ipc/single_instance.h>
#include <glaze_threads/context.h>

#include "channel_core.h"  // Ipc/src — kärnans mottryck (K11)
#include "channel_sys.h"   // Ipc/src — grindens råa klient och server
#include "frame.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <aclapi.h>
#else
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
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

// ================================================================== N

std::string nyttNamn()
{
    auto n = ipc::uniqueName("gate");
    return n ? *n : std::string("gate-fel");
}

void fallNamnen()
{
    check(ipc::isValidName("a") && ipc::isValidName("min-app.v2_x") &&
              ipc::isValidName(std::string(32, 'a')),
          "N1: giltiga namn");
    for (const char* fel : {"", "A", "a/b", "a\\b", "..", ".a", "-a", "a b", "å"})
        check(!ipc::isValidName(fel), std::string("N1: ogiltigt namn '") + fel + "'");
    check(!ipc::isValidName(std::string(33, 'a')), "N1: 33 tecken är för långt");
    const auto u = ipc::uniqueName("gate");
    check(u && ipc::isValidName(*u) && u->rfind("gate-", 0) == 0 && u->size() == 21,
          "N1: uniqueName", u ? *u : u.error());
    check(!ipc::uniqueName("ALDRIG"), "N1: uniqueName vägrar ett ogiltigt prefix");

    const auto väg = glaze::ipc::sys::channelPath("gate-n2");
    check(väg.ok(), "N2: vägen räknas", väg ? *väg : väg.error());
    if (!väg)
        return;
#ifdef _WIN32
    DWORD sess = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &sess);
    check(väg->rfind("\\\\.\\pipe\\glaze-ipc.S-1-", 0) == 0 &&
              väg->size() > 8 &&
              väg->compare(väg->size() - 8, 8, ".gate-n2") == 0 &&
              väg->find("." + std::to_string(sess) + ".gate-n2") != std::string::npos,
          "N2: pipe-namnet bär SID och session", *väg);
#else
    check(väg->find("/glaze-ipc/gate-n2.") != std::string::npos && (*väg)[0] == '/',
          "N2: socketen ligger i användarkatalogen med sessionen sist", *väg);
#endif
}

// ================================================================== F

void fallFormatet()
{
    namespace fr = glaze::ipc::frame;
    std::vector<std::string> ut;
    fr::Reader               r(16);
    const std::string        ström = fr::hello() + fr::encode("hej") + fr::encode("") +
                              fr::encode("världen");
    check(r.feed(ström, ut).ok() && ut == std::vector<std::string>{"hej", "", "världen"},
          "F1/F5: koda och avkoda tillbaka, noll byte är ett meddelande");
    fr::Reader               r2(16);
    std::vector<std::string> ut2;
    bool                     ok = true;
    for (const char c : ström)
        ok = ok && r2.feed(std::string_view(&c, 1), ut2).ok();
    check(ok && ut2 == ut, "F2: en byte i taget");
    fr::Reader               r3(16);
    std::vector<std::string> ut3;
    const auto               stor = r3.feed(fr::hello() + fr::encode(std::string(17, 'x')), ut3);
    check(!stor && stor.code() == ipc::Code::Protocol && ut3.empty(),
          "F3: maxMessage + 1 är Protocol, inget meddelande");
    fr::Reader r4(16);
    std::string felMagi = fr::hello();
    felMagi[0]          = 'X';
    check(!r4.feed(felMagi, ut3), "F4: fel magi");
    fr::Reader  r5(16);
    std::string felVer = fr::hello();
    felVer[4]          = 2;
    check(!r5.feed(felVer, ut3), "F4: fel version");
    fr::Reader  r6(16);
    std::string res = fr::hello();
    res[7]          = 1;
    check(!r6.feed(res, ut3), "F4: reserverade bitar");

    const fr::Arguments a{{"a", "", "åäö"}, "C:/x"};
    const auto          tillbaka = fr::decodeArguments(fr::encodeArguments(a));
    check(tillbaka && tillbaka->arguments == a.arguments &&
              tillbaka->workingDirectory == a.workingDirectory,
          "F6: argumentpaketet tillbaka");
    std::string skräp = fr::encodeArguments(a) + "x";
    check(!fr::decodeArguments(skräp), "F6: skräp efter slutet avvisas");
    std::string kort = fr::encodeArguments(a);
    kort.pop_back();
    check(!fr::decodeArguments(kort), "F6: en längd förbi slutet avvisas");
    std::string nul = fr::encodeArguments({{std::string("a\0b", 3)}, ""});
    check(!fr::decodeArguments(nul), "F6: NUL i ett argument avvisas");
    std::string många;
    for (std::uint32_t v : {1u, 0u, fr::kMaxArguments + 1})
        for (int i = 0; i < 4; ++i)
            många += static_cast<char>((v >> (8 * i)) & 0xFF);
    check(!fr::decodeArguments(många), "F6: för många argument avvisas");
}

// ================================================================== K

struct ServerRigg {
    Manuell                     k;
    ipc::Server                 s{k};
    std::vector<ipc::ConnectionId> anslutna;
    std::vector<std::string>    fick;
    std::vector<ipc::Error>     slut;
    ServerRigg()
    {
        s.onConnect    = [this](ipc::Server&, ipc::ConnectArgs& e) { anslutna.push_back(e.connection); };
        s.onMessage    = [this](ipc::Server&, ipc::MessageArgs& e) { fick.push_back(e.data); };
        s.onDisconnect = [this](ipc::Server&, ipc::DisconnectArgs& e) { slut.push_back(e.error); };
    }
};

struct KlientRigg {
    Manuell                  k;
    ipc::Client              c{k};
    bool                     ansluten = false;
    std::vector<std::string> fick;
    std::vector<ipc::Error>  slut;
    KlientRigg()
    {
        c.onConnect    = [this](ipc::Client&, ipc::ConnectArgs&) { ansluten = true; };
        c.onMessage    = [this](ipc::Client&, ipc::MessageArgs& e) { fick.push_back(e.data); };
        c.onDisconnect = [this](ipc::Client&, ipc::DisconnectArgs& e) { slut.push_back(e.error); };
    }
};

bool pumpBåda(Manuell& a, Manuell& b, const std::function<bool()>& klart, int ms)
{
    return pumpUntil(a, [&] { b.dränera(); return klart(); }, ms);
}

void fallKanalen()
{
    namespace sys = glaze::ipc::sys;
    namespace fr  = glaze::ipc::frame;
    // ---- K1, K2
    {
        ServerRigg      s;
        const std::string n = nyttNamn();
        const auto      l = s.s.listen(n);
        check(l.ok(), "K1: (riggen) servern lyssnar", l.error());
        if (!l)
            return;
        KlientRigg k;
        k.c.connect(n, std::chrono::seconds(2));
        k.c.send("före anslutningen");
        check(pumpBåda(s.k, k.k, [&] { return k.ansluten && !s.anslutna.empty(); }, 10000),
              "K1: anslutning och hello åt båda håll");
        check(k.c.serverProcessId() > 0, "K1: serverns process-id");
        s.s.send(s.anslutna.front(), "från servern");
        check(pumpBåda(s.k, k.k, [&] { return !s.fick.empty() && !k.fick.empty(); }, 10000) &&
                  s.fick.front() == "före anslutningen" && k.fick.front() == "från servern",
              "K1: ett meddelande åt båda håll (också köat före anslutningen)");
        for (int i = 0; i < 1000; ++i)
            k.c.send(std::to_string(i));
        pumpBåda(s.k, k.k, [&] { return s.fick.size() >= 1001; }, 10000);
        bool iOrdning = s.fick.size() == 1001;
        for (int i = 0; iOrdning && i < 1000; ++i)
            iOrdning = s.fick[static_cast<std::size_t>(i) + 1] == std::to_string(i);
        check(iOrdning, "K2: 1000 meddelanden i ordning", std::to_string(s.fick.size()));

        // ---- K7
        ipc::Server andra;
        const auto  upptagen = andra.listen(n);
        check(!upptagen && upptagen.code() == ipc::Code::AddressInUse,
              "K7: två listen på samma namn ger AddressInUse", upptagen.error());

        // ---- K10
        k.c.close();
        s.s.stop();
        const std::size_t före = s.fick.size();
        s.k.dränera();
        check(s.fick.size() == före && s.slut.empty(),
              "K10: efter stop() levereras ingenting");
        ipc::Server tredje;
        check(tredje.listen(n).ok(), "K10: namnet är ledigt efter stop()");
    }
    // ---- K3, K4: rå klient med för stor längd och fel magi; servern tjänar vidare
    {
        ServerRigg        s;
        const std::string n = nyttNamn();
        ipc::ChannelOptions o;
        o.maxMessage = 64;
        s.s.listen(n, o);
        const auto väg = sys::channelPath(n);
        auto       rå  = sys::connectOnce(*väg);
        check(rå.ok(), "K3: (riggen) rå klient", rå ? "" : rå.error());
        if (rå) {
            const auto slut = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            sys::writeAll(**rå, fr::hello() + fr::encode(std::string(65, 'x')), slut);
            pumpUntil(s.k, [&] { return !s.slut.empty(); }, 5000);
            check(s.slut.size() == 1 && s.slut.front().code == ipc::Code::Protocol &&
                      s.fick.empty(),
                  "K3: för stor längd stänger förbindelsen med Protocol");
        }
        auto rå2 = sys::connectOnce(*väg);
        if (rå2) {
            const auto slut = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            sys::writeAll(**rå2, "XXXXXXXX", slut);
            auto svar = sys::readSome(**rå2, slut);   // vårt hello
            auto eof  = sys::readSome(**rå2, slut);   // sedan stängt
            check(eof.ok() ? eof->empty() : eof.code() == ipc::Code::Closed,
                  "K4: fel magi stängs");
            (void)svar;
        }
        KlientRigg k;
        k.c.connect(n, std::chrono::seconds(2));
        k.c.send("ok");
        check(pumpBåda(s.k, k.k, [&] { return !s.fick.empty(); }, 10000) && s.fick.front() == "ok",
              "K3: servern tjänar en annan klient efteråt");
    }
    // ---- K5: en tyst klient stängs inom 3 s utan onConnect
    {
        ServerRigg        s;
        const std::string n = nyttNamn();
        s.s.listen(n);
        auto rå = sys::connectOnce(*sys::channelPath(n));
        if (rå) {
            const auto start = Clock::now();
            const auto slut  = start + std::chrono::seconds(5);
            std::string allt;
            for (;;) {
                auto b = sys::readSome(**rå, slut);
                if (!b || b->empty())
                    break;
                allt += *b;
            }
            const auto tid = Clock::now() - start;
            s.k.dränera();
            check(tid < std::chrono::seconds(3) && s.anslutna.empty(),
                  "K5: en tyst klient stängs inom 3 s, utan onConnect");
        }
    }
    // ---- K6: maxConnections = 2 → den tredje Refused
    {
        ServerRigg        s;
        const std::string n = nyttNamn();
        ipc::ChannelOptions o;
        o.maxConnections = 2;
        s.s.listen(n, o);
        KlientRigg a, b, c;
        a.c.connect(n, std::chrono::seconds(2));
        b.c.connect(n, std::chrono::seconds(2));
        pumpUntil(s.k, [&] { a.k.dränera(); b.k.dränera(); return a.ansluten && b.ansluten; }, 10000);
        c.c.connect(n, std::chrono::seconds(2));
        pumpUntil(s.k, [&] { c.k.dränera(); return !c.slut.empty() || c.ansluten; }, 10000);
        check(!c.ansluten && !c.slut.empty(), "K6: den tredje förbindelsen nekas");
    }
    // ---- K8, K9
    {
        KlientRigg k;
        const auto start = Clock::now();
        k.c.connect(nyttNamn());
        pumpUntil(k.k, [&] { return !k.slut.empty(); }, 5000);
        check(!k.slut.empty() && k.slut.front().code == ipc::Code::NotFound &&
                  Clock::now() - start < std::chrono::milliseconds(1000),
              "K8: connect utan tidsgräns till ett saknat namn ger NotFound direkt");
        const std::string n = nyttNamn();
        KlientRigg        k2;
        k2.c.connect(n, std::chrono::seconds(3));
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        ServerRigg s;
        s.s.listen(n);
        check(pumpBåda(s.k, k2.k, [&] { return k2.ansluten; }, 10000),
              "K9: connect med tidsgräns väntar in en server som startar senare");
    }
    // ---- K12: en handler som river sin Server
    {
        Manuell                      k;
        auto                         s = std::make_unique<ipc::Server>(k);
        const std::string            n = nyttNamn();
        int                          efter = 0;
        s->onMessage = [&](ipc::Server&, ipc::MessageArgs&) {
            ++efter;
            s.reset();
        };
        s->listen(n);
        KlientRigg kl;
        kl.c.connect(n, std::chrono::seconds(2));
        kl.c.send("1");
        kl.c.send("2");
        pumpUntil(k, [&] { kl.k.dränera(); return !s; }, 10000);
        k.dränera();
        check(!s && efter == 1, "K12: en handler som river sin Server levererar inget mer");
    }
}

// K11 — MOTTRYCKET i kärnan, utan OS: inkorgen stannar läsningen vid taket och
// väcker I/O-tråden när den tömts till hälften; utkön svarar Overflow.
void fallMottrycket()
{
    namespace d = glaze::ipc::detail;
    namespace fr = glaze::ipc::frame;
    ipc::ChannelOptions o;
    o.maxMessage = std::size_t{1} << 20;
    d::ChannelCore core(d::Mode::Server, o);
    int            väckt = 0, leveranser = 0;
    core.setWake([&] { ++väckt; });
    core.setDeliver([&] { ++leveranser; });
    const ipc::ConnectionId id = core.opened(1);
    core.received(id, fr::hello());
    const std::string mb(o.maxMessage, 'x');
    int               skickade = 0;
    while (core.wantsRead() && skickade < 100) {
        core.received(id, fr::encode(mb));
        ++skickade;
    }
    check(!core.wantsRead() && core.inboxHighWater() <= d::kInboxMax + o.maxMessage,
          "K11: läsningen stannar vid inkorgens tak",
          std::to_string(core.inboxHighWater()));
    check(leveranser == 1, "K11: en leverans åt gången", std::to_string(leveranser));
    std::size_t tagna = 0;
    bool        mer   = true;
    while (mer) {
        tagna += core.take(mer).size();
    }
    check(tagna == static_cast<std::size_t>(skickade) + 1 && väckt >= 1 && core.wantsRead(),
          "K11: allt kommer fram i ordning, och tömningen väcker läsningen");
    int köade = 0;
    while (core.queue(id, mb).ok() && köade < 100)
        ++köade;
    const auto full = core.queue(id, mb);
    check(!full && full.code() == ipc::Code::Overflow && köade > 0,
          "K11: en full utkö svarar Overflow", std::to_string(köade));
    check(!core.queue(id, std::string(o.maxMessage + 1, 'y')),
          "K11: ett meddelande över taket köas inte");
}

// ================================================================== S

void fallSäkerheten()
{
    namespace sys = glaze::ipc::sys;
#ifdef _WIN32
    const std::string n = nyttNamn();
    ipc::Server       s;
    s.listen(n);
    const auto   väg  = *sys::channelPath(n);
    std::wstring wväg(väg.begin(), väg.end());
    HANDLE       h = CreateFileW(wväg.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                 OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION,
                                 nullptr);
    check(h != INVALID_HANDLE_VALUE, "S1w: (riggen) pipen går att öppna");
    if (h != INVALID_HANDLE_VALUE) {
        PSID                 ägare = nullptr;
        PACL                 dacl  = nullptr;
        PSECURITY_DESCRIPTOR sd    = nullptr;
        GetSecurityInfo(h, SE_KERNEL_OBJECT,
                        OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &ägare, nullptr,
                        &dacl, nullptr, &sd);
        HANDLE tok = nullptr;
        OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok);
        DWORD n2 = 0;
        GetTokenInformation(tok, TokenUser, nullptr, 0, &n2);
        std::vector<BYTE> u(n2);
        GetTokenInformation(tok, TokenUser, u.data(), n2, &n2);
        CloseHandle(tok);
        PSID jag = reinterpret_cast<TOKEN_USER*>(u.data())->User.Sid;
        bool enAce = dacl && dacl->AceCount == 1;
        if (enAce) {
            void* ace = nullptr;
            GetAce(dacl, 0, &ace);
            auto* a = static_cast<ACCESS_ALLOWED_ACE*>(ace);
            enAce   = a->Header.AceType == ACCESS_ALLOWED_ACE_TYPE &&
                    EqualSid(reinterpret_cast<PSID>(&a->SidStart), jag);
        }
        check(ägare && EqualSid(ägare, jag) && enAce,
              "S1w: ägaren är vi och DACL:en har EN tillåt-ACE för vår SID");
        if (sd)
            LocalFree(sd);
        CloseHandle(h);
    }
    // S4w: namnet kapat FÖRE oss — listen ska svara AddressInUse.
    {
        const std::string  kap  = nyttNamn();
        const auto         kväg = *sys::channelPath(kap);
        std::wstring       w(kväg.begin(), kväg.end());
        HANDLE             rå = CreateNamedPipeW(w.c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE, 1,
                                                 0, 0, 0, nullptr);
        ipc::Server        s2;
        const auto         r = s2.listen(kap);
        check(!r && r.code() == ipc::Code::AddressInUse,
              "S4w: ett kapat namn ger AddressInUse (FILE_FLAG_FIRST_PIPE_INSTANCE)", r.error());
        if (rå != INVALID_HANDLE_VALUE)
            CloseHandle(rå);
    }
    // S2w: en fjärrklient (SMB-loopback) nekas.
    {
        std::wstring fjärr = L"\\\\127.0.0.1" + wväg.substr(3);
        HANDLE       f     = CreateFileW(fjärr.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                         OPEN_EXISTING, 0, nullptr);
        const DWORD  e     = GetLastError();
        if (f != INVALID_HANDLE_VALUE) {
            check(false, "S2w: en fjärrklient nekas (PIPE_REJECT_REMOTE_CLIENTS)");
            CloseHandle(f);
        } else if (e == ERROR_BAD_NETPATH || e == ERROR_BAD_NET_NAME ||
                   e == ERROR_NETWORK_UNREACHABLE) {
            skip("S2w: SMB svarar inte på loopback — fjärrfallet hoppas över");
        } else {
            check(true, "S2w: en fjärrklient nekas");
        }
    }
#else
    const std::string n = nyttNamn();
    ipc::Server       s;
    s.listen(n);
    const auto  väg = *sys::channelPath(n);
    struct stat kat{}, sock{};
    const std::string katalog = väg.substr(0, väg.rfind('/'));
    lstat(katalog.c_str(), &kat);
    lstat(väg.c_str(), &sock);
    check(S_ISDIR(kat.st_mode) && (kat.st_mode & 0777) == 0700 && kat.st_uid == geteuid() &&
              S_ISSOCK(sock.st_mode) && (sock.st_mode & 0777) == 0600 && väg[0] == '/',
          "S1p: katalogen 0700 och socketen 0600, vår, med en absolut väg");
#endif
}

// ================================================================== I

void fallEnInstans()
{
    // ---- I1: grinden är primär, proben sekundär
    {
        Manuell                    k;
        const std::string          n = nyttNamn();
        ipc::SingleInstance        en(n, k);
        std::vector<ipc::ArgumentsArgs> fick;
        en.onArguments = [&](ipc::SingleInstance&, ipc::ArgumentsArgs& e) { fick.push_back(e); };
        const auto roll = en.claim({}, std::chrono::seconds(2));
        check(roll && *roll == ipc::Role::Primary, "I1: (riggen) grinden blir primär");
        Körning r;
        auto    info = probe({"--claim", n, "0", "-", "a b", "åäö"});
        info.workingDirectory = u8(tempDir());
        r.p.start(info);
        check(r.vänta(20000) && r.kod == 0, "I1: proben blir sekundär", std::to_string(r.kod));
        pumpUntil(k, [&] { return !fick.empty(); }, 5000);
        std::error_code ec;
        check(fick.size() == 1 &&
                  fick.front().arguments == std::vector<std::string>{"a b", "åäö"} &&
                  fs::equivalent(frånU8(fick.front().workingDirectory), tempDir(), ec) &&
                  fick.front().processId > 0,
              "I1: den primära får exakt argumenten och arbetskatalogen");
    }
    // ---- I2: fyra samtidigt — exakt en primär
    {
        const std::string n   = nyttNamn();
        const fs::path    fil = tempDir() / "i2.bin";
        Manuell           k;
        std::vector<std::unique_ptr<ipc::Process>> p;
        std::vector<int>  koder;
        for (int i = 0; i < 4; ++i) {
            p.push_back(std::make_unique<ipc::Process>(k));
            p.back()->onExit = [&](ipc::Process&, ipc::ExitArgs& e) { koder.push_back(e.exitCode); };
            p.back()->start(probe({"--claim", n, "3", u8(fil), "x" + std::to_string(i)}));
        }
        pumpUntil(k, [&] { return koder.size() == 4; }, 30000);
        const auto primära  = std::count(koder.begin(), koder.end(), 10);
        const auto sekundära = std::count(koder.begin(), koder.end(), 0);
        std::string s;
        for (int c : koder)
            s += std::to_string(c) + " ";
        check(primära == 1 && sekundära == 3, "I2: exakt en primär av fyra samtidiga", s);
    }
    // ---- I3: felaktig nyttolast — ingen kvittens, inget onArguments, den primära lever
    {
        namespace sys = glaze::ipc::sys;
        namespace fr  = glaze::ipc::frame;
        Manuell             k;
        const std::string   n = nyttNamn();
        ipc::SingleInstance en(n, k);
        int                 antal = 0;
        en.onArguments = [&](ipc::SingleInstance&, ipc::ArgumentsArgs&) { ++antal; };
        en.claim({}, std::chrono::seconds(2));
        auto rå = sys::connectOnce(*sys::channelPath(n));
        if (rå) {
            const auto slut = Clock::now() + std::chrono::seconds(5);
            sys::writeAll(**rå, fr::hello() + fr::encode("skräp"), slut);
            std::string allt;
            for (;;) {
                auto b = sys::readSome(**rå, slut);
                if (!b || b->empty())
                    break;
                allt += *b;
            }
            k.dränera();
            check(allt.find(fr::kAck) == std::string::npos && antal == 0,
                  "I3: felaktig nyttolast får ingen kvittens och inget onArguments");
        }
        Körning r;
        r.p.start(probe({"--claim", n, "0", "-", "efter"}));
        r.vänta(20000);
        pumpUntil(k, [&] { return antal == 1; }, 5000);
        check(r.kod == 0 && antal == 1, "I3: den primära fungerar efteråt");
    }
    // ---- I5: en server som aldrig kvitterar ger Timeout inom tidsgränsen
    {
        namespace sys = glaze::ipc::sys;
        const std::string n   = nyttNamn();
        auto              lis = sys::openListener(*sys::channelPath(n));
        ipc::SingleInstance en(n);
        const auto start = Clock::now();
        const auto r     = en.claim({}, std::chrono::seconds(1));
        check(!r && r.code() == ipc::Code::Timeout &&
                  Clock::now() - start < std::chrono::seconds(3),
              "I5: en primär som inte kvitterar ger Timeout inom tidsgränsen", r ? "" : r.error());
    }
}

} // namespace

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "-v") == 0)
            g_verbose = true;
    std::printf("ipc_gate — sidopaketet Ipc\n");
#ifndef _WIN32
    {
        // En EGEN baskatalog (0700) — grinden rör inte användarens.
        const fs::path bas = tempDir() / "bas";
        std::error_code ec;
        fs::create_directories(bas, ec);
        fs::permissions(bas, fs::perms::owner_all, ec);
        glaze::ipc::sys::setBaseDirectory(u8(bas));
    }
#endif
    fallKommandoraden();
    fallMiljön();
    fallProcessen();
    fallNamnen();
    fallFormatet();
    fallKanalen();
    fallMottrycket();
    fallSäkerheten();
    fallEnInstans();
    std::printf("\n%s — %d fall, %d fel, %d överhoppade block\n",
                g_fails == 0 ? "IPC_GATE GRÖN" : "IPC_GATE FÄLLD", g_cases, g_fails, g_skips);
    if (g_fails != 0)
        return 1;
    return g_skips == 0 ? 0 : 77;
}

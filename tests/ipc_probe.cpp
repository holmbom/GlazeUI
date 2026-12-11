// ipc_probe — hjälpprogrammet ipc_gate startar (ingen grind själv). Läget är
// det första argumentet; resultatet skrivs till en fil grinden läser.
//
//   --exit N                 slutar med kod N
//   --args-to <fil> [arg…]   argumenten (glaze::ipc::arguments, UTF-8) med
//                            längdprefix, slutkod 7
//   --cwd-to <fil>           arbetskatalogen i UTF-8, slutkod 7
//   --env-to <fil> NAMN      variabelns värde, eller en enda byte 0x01 när den
//                            saknas, slutkod 7
//   --sleep                  sover (tills någon dödar den)
//   --stdout                 skriver en rad till stdout: slutkod 7 när det
//                            lyckas, 5 när det inte gör det
//   --tree <pidfil>          startar sig själv med --sleep som BARNBARN i samma
//                            jobb/grupp, skriver barnbarnets pid och sover
//   --claim <namn> <N> <fil> [arg…]
//                            glaze::ipc::SingleInstance: SEKUNDÄR ⇒ slutkod 0;
//                            PRIMÄR ⇒ tar emot N `onArguments`, skriver varje
//                            argumentlista (längdprefix, en per rad i filen
//                            efter varandra) och slutar med kod 10;
//                            tidsgränsen ⇒ 3, ett fel ⇒ 4

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include <condition_variable>
#include <mutex>

#include <glaze_ipc/command_line.h>
#include <glaze_ipc/single_instance.h>
#include <glaze_threads/context.h>

#include "channel_sys.h"   // Ipc/src — setBaseDirectory (POSIX)

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <spawn.h>
#include <unistd.h>
extern char** environ;
#endif

namespace {

constexpr int kKlar      = 7;
constexpr int kStdoutFel = 5;

void skrivFil(const std::string& fil, const std::string& data)
{
    std::ofstream f(fil, std::ios::binary);
    f << data;
}

std::string längdPrefix(const std::vector<std::string>& v)
{
    std::string ut;
    for (const std::string& s : v) {
        const auto n = static_cast<std::uint32_t>(s.size());
        for (int i = 0; i < 4; ++i)
            ut += static_cast<char>((n >> (8 * i)) & 0xFF);
        ut += s;
    }
    return ut;
}

[[noreturn]] void sov()
{
    for (;;)
        std::this_thread::sleep_for(std::chrono::seconds(1));
}

} // namespace

int main(int argc, char** argv)
{
    const std::vector<std::string> a = glaze::ipc::arguments(argc, argv);
    if (a.empty())
        return 2;
    const std::string& läge = a[0];
    if (läge == "--exit" && a.size() >= 2)
        return std::atoi(a[1].c_str());
    if (läge == "--args-to" && a.size() >= 2) {
        skrivFil(a[1], längdPrefix(std::vector<std::string>(a.begin() + 2, a.end())));
        return kKlar;
    }
    if (läge == "--cwd-to" && a.size() >= 2) {
        const auto p = std::filesystem::current_path().u8string();
        skrivFil(a[1], std::string(p.begin(), p.end()));
        return kKlar;
    }
    if (läge == "--env-to" && a.size() >= 3) {
#ifdef _WIN32
        // I UTF-8: getenv ger ANSI-teckentabellen på Windows.
        std::wstring namn(a[2].size(), L'\0');
        namn.resize(static_cast<std::size_t>(MultiByteToWideChar(
            CP_UTF8, 0, a[2].data(), static_cast<int>(a[2].size()), namn.data(),
            static_cast<int>(namn.size()))));
        const wchar_t* w = _wgetenv(namn.c_str());
        std::string    v;
        if (w) {
            const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
            v.resize(n > 0 ? static_cast<std::size_t>(n - 1) : 0);
            WideCharToMultiByte(CP_UTF8, 0, w, -1, v.data(), n, nullptr, nullptr);
        }
        skrivFil(a[1], w ? v : std::string(1, '\x01'));
#else
        const char* v = std::getenv(a[2].c_str());
        skrivFil(a[1], v ? std::string(v) : std::string(1, '\x01'));
#endif
        return kKlar;
    }
    if (läge == "--sleep")
        sov();
    if (läge == "--stdout") {
        const char data[] = "ipc_probe\n";
#ifdef _WIN32
        DWORD      n = 0;
        const bool ok = WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), data, sizeof data - 1, &n,
                                  nullptr) &&
                        n == sizeof data - 1;
#else
        const bool ok = write(1, data, sizeof data - 1) == static_cast<ssize_t>(sizeof data - 1);
#endif
        return ok ? kKlar : kStdoutFel;
    }
    if (läge == "--claim" && a.size() >= 4) {
#ifndef _WIN32
        // Grindens egen baskatalog, inte användarens.
        if (const char* bas = std::getenv("GLAZE_IPC_GATE_BASE"); bas && *bas)
            glaze::ipc::sys::setBaseDirectory(bas);
#endif
        const int               väntade = std::atoi(a[2].c_str());
        std::mutex              m;
        std::condition_variable cv;
        std::string             ut;
        int                     fick = 0;
        glaze::ipc::SingleInstance en(a[1], glaze::threads::workerContext());
        en.onArguments = [&](glaze::ipc::SingleInstance&, glaze::ipc::ArgumentsArgs& e) {
            std::lock_guard<std::mutex> l(m);
            ut += längdPrefix({längdPrefix(e.arguments)});
            ++fick;
            cv.notify_all();
        };
        const auto r = en.claim(std::vector<std::string>(a.begin() + 4, a.end()),
                                std::chrono::seconds(10));
        if (!r)
            return 4;
        if (*r == glaze::ipc::Role::Secondary)
            return 0;
        std::unique_lock<std::mutex> l(m);
        if (!cv.wait_for(l, std::chrono::seconds(20), [&] { return fick >= väntade; }))
            return 3;
        skrivFil(a[3], ut);
        return 10;
    }
    if (läge == "--tree" && a.size() >= 2) {
#ifdef _WIN32
        wchar_t själv[MAX_PATH];
        GetModuleFileNameW(nullptr, själv, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(själv) + L"\" --sleep";
        STARTUPINFOW         si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(själv, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                            nullptr, nullptr, &si, &pi))
            return 3;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        skrivFil(a[1], std::to_string(pi.dwProcessId));
#else
        char  sovArg[] = "--sleep";
        char* bv[]     = {argv[0], sovArg, nullptr};
        pid_t pid      = -1;
        if (posix_spawn(&pid, argv[0], nullptr, nullptr, bv, environ) != 0)
            return 3;
        skrivFil(a[1], std::to_string(pid));
#endif
        sov();
    }
    return 2;
}

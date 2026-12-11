// Pseudoterminalen på Windows — ConPTY. Kontraktet står i
// pty.h; Microsofts "Creating a Pseudoconsole session" är förlagan, med
// skälen till varje avsteg i kommentarerna.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cwchar>
#include <mutex>
#include <string>
#include <vector>

#include <glaze_ipc/command_line.h>
#include <glaze_ipc/detail/os.h>
#include <glaze_ipc/environment.h>

#include "pty_impl.h"

namespace glaze::term {
namespace {

// ConPTY:s tre funktioner slås upp i körtid: MinGW:s consoleapi.h deklarerar
// dem bara med NTDDI_VERSION >= NTDDI_WIN10_RS5, och repot sätter ingen
// _WIN32_WINNT — och en programfil som importerar dem startar inte alls på en
// Windows före 1809. Uppslaget ger i stället ett läsbart `start()`-fel.
using Hpcon    = void*;
using CreatePc = HRESULT(WINAPI*)(COORD, HANDLE, HANDLE, DWORD, Hpcon*);
using ResizePc = HRESULT(WINAPI*)(Hpcon, COORD);
using ClosePc  = void(WINAPI*)(Hpcon);

// PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE — samma NTDDI-vakt i winbase.h, så
// värdet står här: ProcThreadAttributeValue(22, FALSE, TRUE, FALSE).
constexpr DWORD_PTR kAttrPseudoConsole = 0x00020016;

struct ConPty {
    CreatePc create = nullptr;
    ResizePc resize = nullptr;
    ClosePc  close  = nullptr;
};

// kernel32 avlastas aldrig — pekarna gäller processens livstid.
const ConPty& conPty()
{
    static const ConPty api = [] {
        ConPty a;
        if (HMODULE k = GetModuleHandleW(L"kernel32.dll")) {
            a.create = reinterpret_cast<CreatePc>(GetProcAddress(k, "CreatePseudoConsole"));
            a.resize = reinterpret_cast<ResizePc>(GetProcAddress(k, "ResizePseudoConsole"));
            a.close  = reinterpret_cast<ClosePc>(GetProcAddress(k, "ClosePseudoConsole"));
        }
        return a;
    }();
    return api;
}

// UTF-16, systemets feltexter och miljöblocket är processlagrets
// (glaze_ipc/detail/os.h) — en gång för terminalen och `ipc::Process`.
using ipc::detail::systemErrorText;
using ipc::detail::toWide;

COORD coord(int columns, int rows)
{
    return COORD{static_cast<SHORT>(std::clamp(columns, 1, 32767)),
                 static_cast<SHORT>(std::clamp(rows, 1, 32767))};
}

} // namespace

struct Pty::Impl {
    Hpcon  hpc     = nullptr;
    HANDLE inWrite = nullptr;   // vår sida av programmets indata
    HANDLE outRead = nullptr;   // vår sida av programmets utdata
    HANDLE process = nullptr;
    HANDLE job     = nullptr;   // KILL_ON_JOB_CLOSE — hela processkedjan
    HANDLE stop    = nullptr;   // väcker väntaren

    std::mutex        m;   // hpc, stängningen och trådarnas handtag
    // STÄNGNINGEN i två steg: PÅBÖRJAD är inte
    // AVSLUTAD — `ClosePseudoConsole` väntar (före 24H2) tills läsaren tömt
    // utdatan, och läsaren får inte väckas förrän den returnerat.
    enum class Console : std::uint8_t { Open, Closing, Closed };
    Console                 console = Console::Open;
    std::condition_variable closed;
    HANDLE            reader = nullptr;   // för CancelSynchronousIo
    HANDLE            writer = nullptr;
    std::atomic<bool> woken{false};

    // Den anropande trådens handtag, en gång (GetCurrentThread är en
    // pseudo-handtag som bara gäller i tråden själv).
    void remember(HANDLE& h)
    {
        std::lock_guard<std::mutex> l(m);
        if (!h)
            DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(),
                            &h, 0, FALSE, DUPLICATE_SAME_ACCESS);
    }
};

Pty::Pty() : impl_(std::make_unique<Impl>()) {}

Pty::~Pty()
{
    Impl& p = *impl_;
    terminate(true);
    // Utan läsartråd (Pty ensam) tömmer ingen utdatan: vår läsände stängs
    // FÖRST, så att ConPTY:s skrivningar misslyckas i stället för att
    // stängningen väntar på en läsare som aldrig kommer.
    if (p.outRead)
        CloseHandle(p.outRead);
    p.outRead = nullptr;
    closeConsole();
    for (HANDLE h : {p.inWrite, p.process, p.job, p.stop, p.reader, p.writer})
        if (h)
            CloseHandle(h);
}

bool Pty::start(const StartInfo& info, std::string& error)
{
    Impl&         p   = *impl_;
    const ConPty& api = conPty();
    if (!api.create || !api.resize || !api.close) {
        error = "ConPTY (CreatePseudoConsole) saknas — terminalen kräver Windows 10 "
                "1809 eller senare";
        return false;
    }
    if (p.process) {
        error = "pty:n är redan startad";
        return false;
    }

    // Programmet och kommandoraden: programmet citerat, sedan ett blanksteg
    // och argumenten ORDAGRANT (.NET:s form).
    std::wstring program = toWide(info.program);
    if (program.empty()) {
        wchar_t buf[MAX_PATH];
        const DWORD n = GetEnvironmentVariableW(L"ComSpec", buf, MAX_PATH);
        program       = (n > 0 && n < MAX_PATH) ? std::wstring(buf, n) : L"cmd.exe";
    }
    std::wstring cmd = toWide(ipc::quoteProgramName(ipc::detail::toUtf8(program)));
    if (!info.arguments.empty())
        cmd += L" " + toWide(info.arguments);
    // Processens miljö med terminalens förval och appens ändringar.
    const std::wstring env = ipc::detail::environmentBlock(ipc::applyEnvironment(
        ipc::currentEnvironment(), detail::withTerminalDefaults(info.environment)));
    const std::wstring cwd = toWide(info.workingDirectory);

    HANDLE inRead = nullptr, outWrite = nullptr;
    if (!CreatePipe(&inRead, &p.inWrite, nullptr, 0) ||
        !CreatePipe(&p.outRead, &outWrite, nullptr, 0)) {
        error = systemErrorText("CreatePipe", GetLastError());
        for (HANDLE h : {inRead, p.inWrite, p.outRead, outWrite})
            if (h)
                CloseHandle(h);
        p.inWrite = p.outRead = nullptr;
        return false;
    }

    // PSEUDOCONSOLE_INHERIT_CURSOR används INTE: med den frågar ConPTY efter
    // markören vid starten och väntar på svaret, och en värd som inte hunnit
    // svara kan låsa stängningen (Microsoft Learn). Programmet börjar på en
    // tom skärm, som i Windows Terminal.
    const HRESULT hr =
        api.create(coord(info.columns, info.rows), inRead, outWrite, 0, &p.hpc);
    if (FAILED(hr)) {
        error = systemErrorText("CreatePseudoConsole", static_cast<DWORD>(hr));
        for (HANDLE h : {inRead, p.inWrite, p.outRead, outWrite})
            CloseHandle(h);
        p.inWrite = p.outRead = nullptr;
        p.hpc     = nullptr;
        return false;
    }

    SIZE_T storlek = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &storlek);
    std::vector<char> attrBuf(storlek);
    auto* attr = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuf.data());
    bool  ok   = InitializeProcThreadAttributeList(attr, 1, 0, &storlek) &&
              UpdateProcThreadAttribute(attr, 0, kAttrPseudoConsole, p.hpc, sizeof(p.hpc),
                                        nullptr, nullptr);

    // Processen startas SUSPENDERAD, läggs i ett jobb (kill() och rivningen
    // tar hela kedjan) och återupptas — processlagrets `spawnInJob`, med tomma
    // standardhandtag (annars ärver ett konsolprogram förälderns omdirigerade,
    // glaze-render är ett) och pseudokonsolen som attribut. Går jobbet inte
    // att skapa startar terminalen INTE.
    std::string fel;
    if (ok) {
        auto r = ipc::detail::spawnInJob(L"", cmd, env, cwd, attr, 0);
        DeleteProcThreadAttributeList(attr);
        if (r) {
            p.process = r->process;
            p.job     = r->job;
        } else {
            ok  = false;
            fel = r.error();
        }
    } else {
        fel = systemErrorText("InitializeProcThreadAttributeList", GetLastError());
    }
    // Pty-sidans handtag hör nu till pseudokonsolen.
    CloseHandle(inRead);
    CloseHandle(outWrite);
    if (!ok) {
        error = fel;
        // Vår läsände först, så att stängningen inte väntar på en läsare.
        CloseHandle(p.outRead);
        p.outRead = nullptr;
        api.close(p.hpc);
        p.hpc = nullptr;
        CloseHandle(p.inWrite);
        p.inWrite = nullptr;
        return false;
    }
    p.stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    return true;
}

std::ptrdiff_t Pty::read(char* buf, std::size_t n)
{
    Impl& p = *impl_;
    p.remember(p.reader);
    for (;;) {
        if (p.woken || !p.outRead)
            return 0;
        DWORD fick = 0;
        if (!ReadFile(p.outRead, buf, static_cast<DWORD>(std::min<std::size_t>(n, 1u << 30)),
                      &fick, nullptr)) {
            const DWORD e = GetLastError();
            return (e == ERROR_BROKEN_PIPE || e == ERROR_OPERATION_ABORTED) ? 0 : -1;
        }
        if (fick > 0)
            return static_cast<std::ptrdiff_t>(fick);
    }
}

bool Pty::write(const char* data, std::size_t n)
{
    Impl& p = *impl_;
    p.remember(p.writer);
    while (n > 0) {
        if (p.woken || !p.inWrite)
            return false;
        DWORD skrev = 0;
        if (!WriteFile(p.inWrite, data, static_cast<DWORD>(std::min<std::size_t>(n, 1u << 20)),
                       &skrev, nullptr))
            return false;
        data += skrev;
        n -= skrev;
    }
    return true;
}

int Pty::wait(std::string&)
{
    Impl& p = *impl_;
    if (!p.process)
        return -1;
    HANDLE hs[2] = {p.process, p.stop};
    if (WaitForMultipleObjects(2, hs, FALSE, INFINITE) != WAIT_OBJECT_0)
        return -1;
    DWORD kod = 0;
    if (!GetExitCodeProcess(p.process, &kod))
        return -1;
    return static_cast<int>(kod);
}

void Pty::resize(int columns, int rows)
{
    Impl&                       p = *impl_;
    std::lock_guard<std::mutex> l(p.m);
    if (p.hpc && p.console == Impl::Console::Open)
        conPty().resize(p.hpc, coord(columns, rows));
}

void Pty::terminate(bool)
{
    Impl& p = *impl_;
    if (p.job)
        TerminateJobObject(p.job, 1);
    else if (p.process)
        TerminateProcess(p.process, 1);
}

// Påbörjad under låset och utförd UTANFÖR det: stängningen väntar (före
// 24H2) tills läsaren tömt utdatan, och `resize` ska inte vänta med. Har en
// annan tråd redan påbörjat den väntar anroparen tills den AVSLUTATS — så att
// den som går vidare till `wakeAll` aldrig stoppar läsaren mitt i den.
void Pty::closeConsole()
{
    Impl&                        p = *impl_;
    std::unique_lock<std::mutex> l(p.m);
    if (!p.hpc || p.console == Impl::Console::Closed)
        return;
    if (p.console == Impl::Console::Closing) {
        p.closed.wait(l, [&] { return p.console == Impl::Console::Closed; });
        return;
    }
    p.console     = Impl::Console::Closing;
    const Hpcon h = p.hpc;
    l.unlock();
    conPty().close(h);
    l.lock();
    p.console = Impl::Console::Closed;
    p.closed.notify_all();
}

// Läsaren stoppas aldrig medan pseudokonsolen stängs: en påbörjad stängning
// väntas ut först (den behöver läsaren).
void Pty::wakeAll()
{
    Impl&                        p = *impl_;
    std::unique_lock<std::mutex> l(p.m);
    p.closed.wait(l, [&] { return p.console != Impl::Console::Closing; });
    p.woken = true;
    if (p.stop)
        SetEvent(p.stop);
    for (HANDLE t : {p.reader, p.writer})
        if (t)
            CancelSynchronousIo(t);
}

bool Pty::alive() const
{
    const Impl& p = *impl_;
    if (p.job) {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
        if (QueryInformationJobObject(p.job, JobObjectBasicAccountingInformation, &info,
                                      sizeof info, nullptr))
            return info.ActiveProcesses > 0;
    }
    return p.process && WaitForSingleObject(p.process, 0) == WAIT_TIMEOUT;
}

} // namespace glaze::term

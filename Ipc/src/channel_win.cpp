// Kanalen på Windows — named pipes med överlappad I/O och
// WaitForMultipleObjects (en synkron duplex-pipe serialiserar läsning och
// skrivning på samma handtag: en väntande ReadFile hade stoppat varje
// WriteFile).
//
// SÄKERHETEN, krav för krav:
//   · bara användaren: en EGEN säkerhetsbeskrivning — ägaren och EN tillåt-ACE
//     för användarens SID, skyddad mot arv, och integritetsetiketten på vår
//     nivå med NO_WRITE_UP (en process på lägre nivå, en sandlåda, når inte
//     in). Aldrig NULL-attribut: förvalet ger Everyone läsrätt.
//   · PIPE_REJECT_REMOTE_CLIENTS på varje instans — ingen fjärrklient.
//   · FILE_FLAG_FIRST_PIPE_INSTANCE på den första: vi går aldrig in som andra
//     instans av någon annans pipe (kapning av namnet).
//   · namnet bär SID och session, och servern kontrollerar klientens session.
//   · klienten öppnar med SECURITY_IDENTIFICATION (servern kan inte
//     personifiera den) och kontrollerar serverns ägare och session.
//
// OVERLAPPED-LIVSLÄNGDEN: varje OVERLAPPED och buffert lever tills dess
// operation är avslutad — vid stängning CancelIoEx och sedan
// GetOverlappedResult(…, TRUE) för varje pågående, FÖRST därefter CloseHandle.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include <algorithm>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "channel_sys.h"
#include "glaze_ipc/detail/os.h"

namespace glaze::ipc::sys {
namespace {

using detail::systemErrorText;
using detail::toUtf8;
using detail::toWide;

constexpr DWORD kPipeBuffer = 64 * 1024;
constexpr DWORD kReadChunk  = 64 * 1024;
constexpr DWORD kBusyWaitMs = 250;
using detail::kBackoffMax;
using detail::kBackoffStart;

// Användarens SID, session och integritetsnivå — en gång per process.
struct Identity {
    std::wstring      sid;
    std::vector<BYTE> sidBytes;
    DWORD             session = 0;
    std::wstring      integrity;
    DWORD             integrityRid = 0;
    std::string       error;
};

// Integritetsnivåns RID — den sista underauktoriteten i nivåns SID.
DWORD integrityRidOf(PSID s)
{
    if (!s || !IsValidSid(s) || *GetSidSubAuthorityCount(s) == 0)
        return 0;
    return *GetSidSubAuthority(s, static_cast<DWORD>(*GetSidSubAuthorityCount(s) - 1));
}

const Identity& identity()
{
    static const Identity id = [] {
        Identity ut;
        HANDLE   tok = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) {
            ut.error = systemErrorText("OpenProcessToken", GetLastError());
            return ut;
        }
        auto info = [&](TOKEN_INFORMATION_CLASS k) {
            DWORD n = 0;
            GetTokenInformation(tok, k, nullptr, 0, &n);
            std::vector<BYTE> b(n);
            if (n == 0 || !GetTokenInformation(tok, k, b.data(), n, &n))
                b.clear();
            return b;
        };
        auto text = [](PSID s) {
            LPWSTR       t = nullptr;
            std::wstring w;
            if (ConvertSidToStringSidW(s, &t)) {
                w = t;
                LocalFree(t);
            }
            return w;
        };
        const std::vector<BYTE> user = info(TokenUser);
        const std::vector<BYTE> il   = info(TokenIntegrityLevel);
        DWORD                   n    = 0;
        if (!user.empty()) {
            PSID s = reinterpret_cast<const TOKEN_USER*>(user.data())->User.Sid;
            ut.sid = text(s);
            ut.sidBytes.assign(static_cast<BYTE*>(s), static_cast<BYTE*>(s) + GetLengthSid(s));
        }
        if (!il.empty()) {
            PSID s           = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(il.data())->Label.Sid;
            ut.integrity    = text(s);
            ut.integrityRid = integrityRidOf(s);
        }
        if (!GetTokenInformation(tok, TokenSessionId, &ut.session, sizeof ut.session, &n))
            ut.session = 0;
        CloseHandle(tok);
        if (ut.sid.empty() || ut.integrity.empty())
            ut.error = "användarens SID eller integritetsnivå gick inte att läsa";
        return ut;
    }();
    return id;
}

Code codeOf(DWORD e)
{
    switch (e) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
        return Code::NotFound;
    case ERROR_ACCESS_DENIED:
        return Code::Permission;
    case ERROR_PIPE_BUSY:
    case ERROR_SEM_TIMEOUT:
        return Code::Timeout;
    default:
        return Code::Failed;
    }
}

// Säkerhetsbeskrivningen för varje instans (se filhuvudet).
struct Security {
    PSECURITY_DESCRIPTOR sd = nullptr;
    SECURITY_ATTRIBUTES  sa{};
    ~Security()
    {
        if (sd)
            LocalFree(sd);
    }
};

Result<std::unique_ptr<Security>> security()
{
    const Identity& id = identity();
    if (!id.error.empty())
        return Error{Code::Failed, id.error};
    const std::wstring sddl = L"O:" + id.sid + L"D:P(A;;GA;;;" + id.sid + L")S:(ML;;NW;;;" +
                              id.integrity + L")";
    auto s = std::make_unique<Security>();
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1,
                                                              &s->sd, nullptr))
        return Error{Code::Failed, systemErrorText("säkerhetsbeskrivningen", GetLastError())};
    s->sa.nLength              = sizeof s->sa;
    s->sa.lpSecurityDescriptor = s->sd;
    s->sa.bInheritHandle       = FALSE;
    return s;
}

Result<HANDLE> createInstance(const std::wstring& path, bool first)
{
    auto sec = security();
    if (!sec)
        return sec.failure();
    const HANDLE h = CreateNamedPipeW(
        path.c_str(),
        PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        PIPE_UNLIMITED_INSTANCES, kPipeBuffer, kPipeBuffer, 0, &(*sec)->sa);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD e = GetLastError();
        // Den första instansen finns redan: namnet är upptaget (en pipe med
        // FIRST-flaggan nekas; en med ett tak på instanserna är "upptagen").
        if (first && (e == ERROR_ACCESS_DENIED || e == ERROR_PIPE_BUSY))
            return Error{Code::AddressInUse, "kanalen " + toUtf8(path) + " är upptagen"};
        return Error{codeOf(e), systemErrorText(("pipen " + toUtf8(path)).c_str(), e)};
    }
    return h;
}

bool sameSid(PSID a)
{
    const Identity& id = identity();
    return a && IsValidSid(a) && !id.sidBytes.empty() &&
           EqualSid(a, const_cast<BYTE*>(id.sidBytes.data()));
}

// Serverns integritetsnivå ur pipens etikett (en pipe utan etikett är medel).
DWORD serverIntegrityRid(HANDLE h)
{
    PACL                 sacl = nullptr;
    PSECURITY_DESCRIPTOR sd   = nullptr;
    DWORD                rid  = SECURITY_MANDATORY_MEDIUM_RID;
    if (GetSecurityInfo(h, SE_KERNEL_OBJECT, LABEL_SECURITY_INFORMATION, nullptr, nullptr,
                        nullptr, &sacl, &sd) == ERROR_SUCCESS &&
        sacl) {
        for (DWORD i = 0; i < sacl->AceCount; ++i) {
            void* ace = nullptr;
            if (GetAce(sacl, i, &ace) &&
                static_cast<ACE_HEADER*>(ace)->AceType == SYSTEM_MANDATORY_LABEL_ACE_TYPE) {
                rid = integrityRidOf(
                    reinterpret_cast<PSID>(&static_cast<SYSTEM_MANDATORY_LABEL_ACE*>(ace)->SidStart));
                break;
            }
        }
    }
    if (sd)
        LocalFree(sd);
    return rid;
}

// Klientens kontroll av SERVERN: ägaren är vi, sessionen är vår, och nivån är
// inte lägre än vår (högst medel krävs) — en process på låg nivå hos samma
// användare som hunnit skapa namnet först får inte våra meddelanden.
Result<void> verifyServer(HANDLE h)
{
    PSID                 ägare = nullptr;
    PSECURITY_DESCRIPTOR sd    = nullptr;
    const DWORD r = GetSecurityInfo(h, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION, &ägare,
                                    nullptr, nullptr, nullptr, &sd);
    const bool  vår = r == ERROR_SUCCESS && sameSid(ägare);
    if (sd)
        LocalFree(sd);
    const DWORD krav = std::min<DWORD>(identity().integrityRid, SECURITY_MANDATORY_MEDIUM_RID);
    if (r == ERROR_SUCCESS && serverIntegrityRid(h) < krav)
        return Error{Code::Refused, "kanalens server har en lägre integritetsnivå än vår"};
    ULONG sess = 0;
    if (r != ERROR_SUCCESS || !GetNamedPipeServerSessionId(h, &sess))
        return Error{Code::Refused,
                     "servern stängde förbindelsen före hälsningen — den är full eller nekade oss"};
    if (!vår || sess != identity().session)
        return Error{Code::Refused, "kanalens server är inte vår användare i vår session"};
    return {};
}

HANDLE newEvent()
{
    return CreateEventW(nullptr, TRUE, FALSE, nullptr);
}

// Millisekunderna till `t` för en väntan: 0 när den passerats, INFINITE för
// "aldrig" och annars uppåt avrundat inom DWORD.
DWORD msUntil(detail::Clock::time_point t)
{
    if (t == detail::Clock::time_point::max())
        return INFINITE;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t - detail::Clock::now());
    if (ms.count() <= 0)
        return 0;
    return static_cast<DWORD>(std::min<long long>(ms.count() + 1, INFINITE - 1));
}

// Vänta på en överlappad operation till `deadline`; avbryt den vid tidsgränsen.
bool waitOverlapped(HANDLE h, OVERLAPPED& ov, detail::Clock::time_point deadline, DWORD& n)
{
    if (WaitForSingleObject(ov.hEvent, msUntil(deadline)) != WAIT_OBJECT_0) {
        CancelIoEx(h, &ov);
        // Blev den klar mellan väntan och avbrottet gäller den.
        if (GetOverlappedResult(h, &ov, &n, TRUE))
            return true;
        SetLastError(ERROR_SEM_TIMEOUT);
        return false;
    }
    return GetOverlappedResult(h, &ov, &n, FALSE) != 0;
}

struct ClientHandle {
    HANDLE       h   = INVALID_HANDLE_VALUE;
    std::int64_t pid = 0;
};

// Ett försök att öppna klientändan (väntar högst kBusyWaitMs på en ledig
// instans).
Result<ClientHandle> openClient(const std::wstring& path)
{
    for (int varv = 0; varv < 2; ++varv) {
        const HANDLE h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                     OPEN_EXISTING,
                                     FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT |
                                         SECURITY_IDENTIFICATION,
                                     nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            if (auto ok = verifyServer(h); !ok) {
                CloseHandle(h);
                return ok.failure();
            }
            ULONG pid = 0;
            GetNamedPipeServerProcessId(h, &pid);
            return ClientHandle{h, static_cast<std::int64_t>(pid)};
        }
        const DWORD e = GetLastError();
        if (e != ERROR_PIPE_BUSY || varv > 0)
            return Error{codeOf(e), systemErrorText(("kanalen " + toUtf8(path)).c_str(), e)};
        WaitNamedPipeW(path.c_str(), kBusyWaitMs);
    }
    return Error{Code::Timeout, "kanalen " + toUtf8(path) + " är upptagen"};
}

} // namespace

// ------------------------------------------------------------------ adress

Result<std::string> channelPath(std::string_view name)
{
    const Identity& id = identity();
    if (!id.error.empty())
        return Error{Code::Failed, id.error};
    return toUtf8(L"\\\\.\\pipe\\glaze-ipc." + id.sid + L"." + std::to_wstring(id.session) +
                  L"." + toWide(name));
}

void setBaseDirectory(std::string) {}

// ------------------------------------------------------------------ väckaren

struct Waker::Impl {
    HANDLE ev = nullptr;
};

Waker::Waker() : impl_(std::make_unique<Impl>()) { impl_->ev = newEvent(); }
Waker::~Waker()
{
    if (impl_->ev)
        CloseHandle(impl_->ev);
}
void Waker::wake() { SetEvent(impl_->ev); }

// ------------------------------------------------------------------ lyssnaren

struct Listener {
    std::wstring path;
    HANDLE       pending    = INVALID_HANDLE_VALUE;   // instansen som väntar på en klient
    HANDLE       event      = nullptr;
    OVERLAPPED   ov{};
    bool         connecting = false;
};

void ListenerDeleter::operator()(Listener* l) const
{
    if (!l)
        return;
    if (l->pending != INVALID_HANDLE_VALUE) {
        if (l->connecting) {
            DWORD n = 0;
            CancelIoEx(l->pending, &l->ov);
            GetOverlappedResult(l->pending, &l->ov, &n, TRUE);
        }
        CloseHandle(l->pending);
    }
    if (l->event)
        CloseHandle(l->event);
    delete l;
}

Result<ListenerPtr> openListener(const std::string& path)
{
    ListenerPtr l(new Listener);
    l->path   = toWide(path);
    auto h    = createInstance(l->path, true);
    if (!h)
        return h.failure();
    l->pending = *h;
    l->event   = newEvent();
    return l;
}

// ------------------------------------------------------------------ loopen

namespace {

struct Conn {
    HANDLE            h = INVALID_HANDLE_VALUE;
    ConnectionId      id = 0;
    OVERLAPPED        rov{}, wov{};
    bool              reading = false, writing = false;
    // Serverns förbindelser när servern stoppas: klientens ände tvingas
    // stängd, så att pipe-instansen — och namnet — försvinner med vår.
    bool              disconnectOnClose = false;
    std::vector<char> rbuf;
    std::string       wbuf;
    Conn()
    {
        rov.hEvent = newEvent();
        wov.hEvent = newEvent();
        rbuf.resize(kReadChunk);
    }
    ~Conn()
    {
        DWORD n = 0;
        if (reading || writing)
            CancelIoEx(h, nullptr);
        if (reading)
            GetOverlappedResult(h, &rov, &n, TRUE);
        if (writing)
            GetOverlappedResult(h, &wov, &n, TRUE);
        if (h != INVALID_HANDLE_VALUE && disconnectOnClose)
            DisconnectNamedPipe(h);
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
        CloseHandle(rov.hEvent);
        CloseHandle(wov.hEvent);
    }
};

bool brokenPipe(DWORD e)
{
    return e == ERROR_BROKEN_PIPE || e == ERROR_PIPE_NOT_CONNECTED || e == ERROR_NO_DATA;
}

} // namespace

void runLoop(detail::ChannelCore& core, Waker& waker, ListenerPtr listener,
             const std::string& clientPath, std::chrono::milliseconds connectTimeout,
             std::stop_token stop)
{
    std::stop_callback                 väck(stop, [&] { waker.wake(); });
    std::vector<std::unique_ptr<Conn>> conns;

    auto stäng = [&](std::size_t i, Error e) {
        const ConnectionId id = conns[i]->id;
        conns.erase(conns.begin() + static_cast<std::ptrdiff_t>(i));   // ~Conn väntar ut I/O
        core.closed(id, std::move(e));
    };
    auto öppna = [&](HANDLE h, std::int64_t pid) {
        auto c = std::make_unique<Conn>();
        c->h   = h;
        c->id  = core.opened(pid);
        conns.push_back(std::move(c));
    };

    // ---- klienten: anslut med backoff till tidsgränsen
    if (!listener) {
        const auto slut  = detail::deadlineAfter(connectTimeout);
        auto       paus  = kBackoffStart;
        for (;;) {
            auto r = openClient(toWide(clientPath));
            if (r) {
                öppna(r->h, r->pid);
                break;
            }
            const bool igen = detail::retriesConnect(r.code()) &&
                              detail::Clock::now() + paus < slut && !stop.stop_requested();
            if (!igen) {
                if (!stop.stop_requested())
                    core.connectFailed(r.failure());
                return;
            }
            WaitForSingleObject(waker.impl().ev, static_cast<DWORD>(paus.count()));
            ResetEvent(waker.impl().ev);
            paus = std::min(paus * 2, kBackoffMax);
        }
    }

    // ---- servern: ta emot en klient på den väntande instansen
    auto acceptera = [&] {
        HANDLE h      = listener->pending;
        listener->pending    = INVALID_HANDLE_VALUE;
        listener->connecting = false;
        ULONG sess = 0, pid = 0;
        if (!GetNamedPipeClientSessionId(h, &sess) || sess != identity().session ||
            core.full()) {
            DisconnectNamedPipe(h);
            CloseHandle(h);
            return;
        }
        GetNamedPipeClientProcessId(h, &pid);
        öppna(h, static_cast<std::int64_t>(pid));
    };
    // En instans som VÄNTAR på nästa klient (`connecting`) — en klient som redan
    // stod på tur tas emot och nästa instans skapas, tills en väntar. Utan en
    // väntande instans ingår lyssnarens händelse inte i väntan, och servern
    // vore döv.
    auto börjaVänta = [&]() -> bool {
        for (;;) {
            if (listener->pending == INVALID_HANDLE_VALUE) {
                auto h = createInstance(listener->path, false);
                if (!h) {
                    core.listenFailed(h.failure());
                    return false;
                }
                listener->pending = *h;
            }
            listener->ov        = OVERLAPPED{};
            listener->ov.hEvent = listener->event;
            ResetEvent(listener->event);
            if (ConnectNamedPipe(listener->pending, &listener->ov)) {
                acceptera();
                continue;
            }
            const DWORD e = GetLastError();
            if (e == ERROR_IO_PENDING) {
                listener->connecting = true;
                return true;
            }
            if (e == ERROR_PIPE_CONNECTED) {
                acceptera();
                continue;
            }
            CloseHandle(listener->pending);
            listener->pending = INVALID_HANDLE_VALUE;
            if (e != ERROR_NO_DATA) {   // NO_DATA: en klient som hann gå
                core.listenFailed(Error{Code::Failed, systemErrorText("ConnectNamedPipe", e)});
                return false;
            }
        }
    };

    bool lyssnar = static_cast<bool>(listener);
    for (;;) {
        if (stop.stop_requested())
            break;
        if (lyssnar && !listener->connecting && !börjaVänta())
            lyssnar = false;

        // Stäng det kontexten bett om (när utkön är skriven) och de vars hello
        // inte kom i tid.
        for (auto& [id, fel] : core.takeClosing(detail::Clock::now()))
            for (std::size_t i = 0; i < conns.size(); ++i)
                if (conns[i]->id == id && (!conns[i]->writing || fel.code)) {
                    stäng(i, std::move(fel));
                    break;
                }

        // Starta läsning och skrivning.
        for (std::size_t i = 0; i < conns.size();) {
            Conn& c   = *conns[i];
            bool  död = false;
            Error fel;
            if (!c.reading && core.wantsRead()) {
                ResetEvent(c.rov.hEvent);
                if (ReadFile(c.h, c.rbuf.data(), kReadChunk, nullptr, &c.rov) ||
                    GetLastError() == ERROR_IO_PENDING) {
                    c.reading = true;
                } else {
                    const DWORD e = GetLastError();
                    död           = true;
                    if (!brokenPipe(e))
                        fel = Error{Code::Failed, systemErrorText("ReadFile", e)};
                }
            }
            if (!död && !c.writing && core.takeOutgoing(c.id, c.wbuf)) {
                ResetEvent(c.wov.hEvent);
                if (WriteFile(c.h, c.wbuf.data(), static_cast<DWORD>(c.wbuf.size()), nullptr,
                              &c.wov) ||
                    GetLastError() == ERROR_IO_PENDING) {
                    c.writing = true;
                } else {
                    const DWORD e = GetLastError();
                    död           = true;
                    if (!brokenPipe(e))
                        fel = Error{Code::Failed, systemErrorText("WriteFile", e)};
                }
            }
            if (död)
                stäng(i, std::move(fel));
            else
                ++i;
        }
        if (!listener && conns.empty())
            break;   // klientens förbindelse är slut

        // Vänta på något.
        std::vector<HANDLE> h;
        h.push_back(waker.impl().ev);
        if (lyssnar && listener->connecting)
            h.push_back(listener->event);
        for (const auto& c : conns) {
            if (c->reading)
                h.push_back(c->rov.hEvent);
            if (c->writing)
                h.push_back(c->wov.hEvent);
        }
        const auto  d  = core.nextDeadline();
        const DWORD ms = d ? msUntil(*d) : INFINITE;
        WaitForMultipleObjects(static_cast<DWORD>(h.size()), h.data(), FALSE, ms);
        ResetEvent(waker.impl().ev);

        // Det som blev klart.
        if (lyssnar && listener->connecting && HasOverlappedIoCompleted(&listener->ov)) {
            DWORD n = 0;
            if (GetOverlappedResult(listener->pending, &listener->ov, &n, FALSE)) {
                acceptera();
            } else {
                listener->connecting = false;
                CloseHandle(listener->pending);
                listener->pending = INVALID_HANDLE_VALUE;
            }
        }
        for (std::size_t i = 0; i < conns.size();) {
            Conn& c   = *conns[i];
            bool  död = false;
            Error fel;
            DWORD n   = 0;
            if (c.reading && HasOverlappedIoCompleted(&c.rov)) {
                c.reading = false;
                if (GetOverlappedResult(c.h, &c.rov, &n, FALSE)) {
                    if (auto r = core.received(c.id, std::string_view(c.rbuf.data(), n)); !r) {
                        död = true;
                        fel = r.failure();
                    }
                } else {
                    const DWORD e = GetLastError();
                    död           = true;
                    if (!brokenPipe(e))
                        fel = Error{Code::Failed, systemErrorText("ReadFile", e)};
                }
            }
            if (!död && c.writing && HasOverlappedIoCompleted(&c.wov)) {
                c.writing = false;
                c.wbuf.clear();
                if (!GetOverlappedResult(c.h, &c.wov, &n, FALSE)) {
                    const DWORD e = GetLastError();
                    död           = true;
                    if (!brokenPipe(e))
                        fel = Error{Code::Failed, systemErrorText("WriteFile", e)};
                }
            }
            if (död)
                stäng(i, std::move(fel));
            else
                ++i;
        }
    }
    // Rivningen: ~Conn väntar ut varje pågående operation innan handtaget stängs.
    for (auto& c : conns)
        c->disconnectOnClose = static_cast<bool>(listener);
    conns.clear();
}

// ------------------------------------------------------------------ en instans

struct Stream {
    HANDLE       h   = INVALID_HANDLE_VALUE;
    HANDLE       ev  = nullptr;
    std::int64_t pid = 0;
};

void StreamDeleter::operator()(Stream* s) const
{
    if (!s)
        return;
    if (s->h != INVALID_HANDLE_VALUE)
        CloseHandle(s->h);
    if (s->ev)
        CloseHandle(s->ev);
    delete s;
}

Result<StreamPtr> connectOnce(const std::string& path)
{
    auto r = openClient(toWide(path));
    if (!r)
        return r.failure();
    StreamPtr s(new Stream);
    s->h   = r->h;
    s->pid = r->pid;
    s->ev  = newEvent();
    return s;
}

Result<void> writeAll(Stream& s, std::string_view data, detail::Clock::time_point deadline)
{
    OVERLAPPED ov{};
    ov.hEvent = s.ev;
    ResetEvent(s.ev);
    DWORD n = 0;
    if (!WriteFile(s.h, data.data(), static_cast<DWORD>(data.size()), nullptr, &ov) &&
        GetLastError() != ERROR_IO_PENDING)
        return Error{Code::Closed, systemErrorText("WriteFile", GetLastError())};
    if (!waitOverlapped(s.h, ov, deadline, n)) {
        const DWORD e = GetLastError();
        return Error{e == ERROR_SEM_TIMEOUT ? Code::Timeout : Code::Closed,
                     systemErrorText("WriteFile", e)};
    }
    return {};
}

Result<std::string> readSome(Stream& s, detail::Clock::time_point deadline)
{
    std::string buf(kReadChunk, '\0');
    OVERLAPPED  ov{};
    ov.hEvent = s.ev;
    ResetEvent(s.ev);
    DWORD n = 0;
    if (!ReadFile(s.h, buf.data(), kReadChunk, nullptr, &ov) && GetLastError() != ERROR_IO_PENDING)
        return Error{Code::Closed, systemErrorText("ReadFile", GetLastError())};
    if (!waitOverlapped(s.h, ov, deadline, n)) {
        const DWORD e = GetLastError();
        return Error{e == ERROR_SEM_TIMEOUT ? Code::Timeout : Code::Closed,
                     systemErrorText("ReadFile", e)};
    }
    buf.resize(n);
    return buf;
}

std::int64_t peerProcessId(Stream& s) { return s.pid; }

void allowForeground(std::int64_t pid)
{
    if (pid > 0)
        AllowSetForegroundWindow(static_cast<DWORD>(pid));
}

} // namespace glaze::ipc::sys

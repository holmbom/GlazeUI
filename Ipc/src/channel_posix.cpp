// Kanalen på macOS och Linux — Unix-socket (aldrig abstract namespace) och
// poll.
//
// SÄKERHETEN: katalogen `<användarkatalog>/glaze-ipc` skapas 0700 och
// kontrolleras med lstat före varje användning (en katalog, vår uid, inga
// rättigheter för andra, ingen symlänk); socketen får 0600 efter bind; låset
// öppnas med O_NOFOLLOW; motpartens uid jämförs på båda sidor (Linux
// SO_PEERCRED, macOS getpeereid). Användarkatalogen: Linux $XDG_RUNTIME_DIR
// (kontrollerad på samma sätt), annars /tmp/glaze-ipc-<uid>; macOS
// DARWIN_USER_CACHE_DIR (inte $TMPDIR, som dirhelper rensar).
//
// SESSIONEN: macOS säkerhetssessionen (SessionGetInfo); Linux 0 — en kanal per
// användare (en identitet som är lika för ett program startat från skalet och
// ett från en terminal finns inte utan libsystemd).
//
// EN INSTANS: `flock` på `<väg>.lock` avgör vem som lyssnar; en gammal socket
// raderas bara när låset hålls och den är en socket.

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#ifdef __APPLE__
#include <Security/AuthSession.h>
#include <sys/ucred.h>
#endif

#include "channel_sys.h"
#include "glaze_ipc/detail/os.h"

namespace glaze::ipc::sys {
namespace {

using detail::errnoText;

constexpr mode_t      kDirMode     = 0700;
constexpr mode_t      kFileMode    = 0600;
constexpr mode_t      kOthersMask  = 077;
constexpr int         kBacklog     = 16;
constexpr std::size_t kReadChunk   = 64 * 1024;
// Hur länge en anslutning som inte blivit klar direkt får ta (en kö som är
// full) innan försöket räknas som Timeout.
constexpr std::chrono::milliseconds kConnectWait{250};
// Paus för lyssnaren när accept saknar resurser (EMFILE …) — annars står
// lyssnaren läsbar och poll snurrar.
constexpr std::chrono::milliseconds kAcceptRetry{100};
using detail::kBackoffMax;
using detail::kBackoffStart;

#ifdef __linux__
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;   // SO_NOSIGPIPE per socket
#endif

std::mutex& baseMutex()
{
    static std::mutex m;
    return m;
}
std::string& baseDir()
{
    static std::string d;
    return d;
}

Code codeOf(int e)
{
    switch (e) {
    case ENOENT:
    case ECONNREFUSED:
        return Code::NotFound;
    case EAGAIN:        // Linux: serverns kö är full
    case ETIMEDOUT:
        return Code::Timeout;
    case EACCES:
    case EPERM:
        return Code::Permission;
    case EADDRINUSE:
        return Code::AddressInUse;
    default:
        return Code::Failed;
    }
}

// En katalog som är VÅR: finns (skapas annars med 0700), är en katalog och
// inte en symlänk, ägs av oss och ger andra inga rättigheter.
Result<void> ourDirectory(const std::string& dir, bool create)
{
    if (create && mkdir(dir.c_str(), kDirMode) != 0 && errno != EEXIST)
        return Error{codeOf(errno), errnoText(("katalogen " + dir).c_str(), errno)};
    struct stat st{};
    if (lstat(dir.c_str(), &st) != 0)
        return Error{codeOf(errno), errnoText(("katalogen " + dir).c_str(), errno)};
    if (!S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & kOthersMask) != 0)
        return Error{Code::Permission, "katalogen " + dir +
                                           " är inte vår (ägare, rättigheter 0700, ingen symlänk)"};
    return {};
}

Result<std::string> userDirectory()
{
    {
        std::lock_guard<std::mutex> l(baseMutex());
        if (!baseDir().empty())
            return baseDir();
    }
#ifdef __APPLE__
    char        buf[1024];
    const size_t n = confstr(_CS_DARWIN_USER_CACHE_DIR, buf, sizeof buf);
    if (n == 0 || n > sizeof buf)
        return Error{Code::Failed, errnoText("DARWIN_USER_CACHE_DIR", errno)};
    std::string d(buf);
    while (d.size() > 1 && d.back() == '/')
        d.pop_back();
    return d;
#else
    if (const char* x = std::getenv("XDG_RUNTIME_DIR"); x && *x) {
        if (auto ok = ourDirectory(x, false); ok)
            return std::string(x);
    }
    const std::string tmp = "/tmp/glaze-ipc-" + std::to_string(geteuid());
    if (auto ok = ourDirectory(tmp, true); !ok)
        return ok.failure();
    return tmp;
#endif
}

std::string session()
{
#ifdef __APPLE__
    SecuritySessionId id    = 0;
    SessionAttributeBits bitar = 0;
    if (SessionGetInfo(callerSecuritySession, &id, &bitar) == errSessionSuccess)
        return std::to_string(id);
#endif
    return "0";
}

void noSigpipe(int fd)
{
#ifdef SO_NOSIGPIPE
    int på = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &på, sizeof på);
#else
    (void)fd;
#endif
}

int newSocket()
{
#ifdef SOCK_CLOEXEC
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
#else
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd >= 0)
        detail::setCloexec(fd);
#endif
    if (fd >= 0)
        noSigpipe(fd);
    return fd;
}

bool address(const std::string& path, sockaddr_un& a)
{
    std::memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (path.empty() || path[0] != '/' || path.size() >= sizeof a.sun_path)
        return false;
    std::memcpy(a.sun_path, path.c_str(), path.size() + 1);
    return true;
}

// Motpartens uid och pid. false = det gick inte att läsa.
bool peer(int fd, uid_t& uid, std::int64_t& pid)
{
#ifdef __linux__
    ucred     c{};
    socklen_t n = sizeof c;
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &c, &n) != 0)
        return false;
    uid = c.uid;
    pid = c.pid;
    return true;
#else
    gid_t g = 0;
    if (getpeereid(fd, &uid, &g) != 0)
        return false;
    pid_t     p = 0;
    socklen_t n = sizeof p;
#ifdef LOCAL_PEERPID
    if (getsockopt(fd, SOL_LOCAL, LOCAL_PEERPID, &p, &n) == 0)
        pid = p;
#endif
    return true;
#endif
}

// Millisekunderna till `t` för poll: 0 när den passerats, −1 för "aldrig" och
// annars uppåt avrundat inom int.
int msUntil(detail::Clock::time_point t)
{
    if (t == detail::Clock::time_point::max())
        return -1;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t - detail::Clock::now());
    if (ms.count() <= 0)
        return 0;
    return static_cast<int>(std::min<long long>(ms.count() + 1, std::numeric_limits<int>::max()));
}

} // namespace

// ------------------------------------------------------------------ adress

Result<std::string> channelPath(std::string_view name)
{
    auto bas = userDirectory();
    if (!bas)
        return bas.failure();
    const std::string dir = *bas + "/glaze-ipc";
    if (auto ok = ourDirectory(dir, true); !ok)
        return ok.failure();
    const std::string väg = dir + "/" + std::string(name) + "." + session();
    sockaddr_un a{};
    if (!address(väg, a))
        return Error{Code::InvalidArgument, "kanalens väg " + väg + " ryms inte i sun_path (" +
                                                std::to_string(sizeof a.sun_path - 1) + " byte)"};
    return väg;
}

void setBaseDirectory(std::string dir)
{
    std::lock_guard<std::mutex> l(baseMutex());
    baseDir() = std::move(dir);
}

// ------------------------------------------------------------------ väckaren

struct Waker::Impl {
    int fds[2] = {-1, -1};
};

Waker::Waker() : impl_(std::make_unique<Impl>())
{
    if (detail::cloexecPipe(impl_->fds)) {
        detail::setNonblock(impl_->fds[0]);
        detail::setNonblock(impl_->fds[1]);
    }
}
Waker::~Waker()
{
    for (int fd : impl_->fds)
        if (fd >= 0)
            close(fd);
}
void Waker::wake()
{
    const char b = 1;
    while (write(impl_->fds[1], &b, 1) < 0 && errno == EINTR) {
    }
}

namespace {
void drain(Waker& w)
{
    char buf[64];
    while (read(w.impl().fds[0], buf, sizeof buf) > 0) {
    }
}
} // namespace

// ------------------------------------------------------------------ lyssnaren

struct Listener {
    int         fd   = -1;
    int         lock = -1;
    std::string path;
};

void ListenerDeleter::operator()(Listener* l) const
{
    if (!l)
        return;
    if (l->fd >= 0) {
        close(l->fd);
        unlink(l->path.c_str());   // låset hålls fortfarande
    }
    if (l->lock >= 0)
        close(l->lock);            // och släpps sist
    delete l;
}

Result<ListenerPtr> openListener(const std::string& path)
{
    ListenerPtr l(new Listener);
    l->path   = path;
    const std::string låsväg = path + ".lock";
    l->lock = open(låsväg.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, kFileMode);
    if (l->lock < 0)
        return Error{codeOf(errno), errnoText(("låset " + låsväg).c_str(), errno)};
    if (flock(l->lock, LOCK_EX | LOCK_NB) != 0) {
        if (errno == EWOULDBLOCK)
            return Error{Code::AddressInUse, "kanalen " + path + " är upptagen"};
        return Error{codeOf(errno), errnoText(("låset " + låsväg).c_str(), errno)};
    }
    // Låset hålls: en kvarlämnad socket är en död servers — men bara en socket.
    struct stat st{};
    if (lstat(path.c_str(), &st) == 0) {
        if (!S_ISSOCK(st.st_mode))
            return Error{Code::Permission, path + " finns och är ingen socket"};
        unlink(path.c_str());
    }
    sockaddr_un a{};
    if (!address(path, a))
        return Error{Code::InvalidArgument, "kanalens väg ryms inte i sun_path"};
    l->fd = newSocket();
    if (l->fd < 0)
        return Error{codeOf(errno), errnoText("socket", errno)};
    if (bind(l->fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        const int e = errno;
        close(l->fd);
        l->fd = -1;
        return Error{codeOf(e), errnoText(("bind " + path).c_str(), e)};
    }
    chmod(path.c_str(), kFileMode);
    if (listen(l->fd, kBacklog) != 0)
        return Error{codeOf(errno), errnoText("listen", errno)};
    detail::setNonblock(l->fd);
    return l;
}

// ------------------------------------------------------------------ klienten

namespace {

struct Ansluten {
    int          fd  = -1;
    std::int64_t pid = 0;
};

Result<Ansluten> connectTo(const std::string& path)
{
    sockaddr_un a{};
    if (!address(path, a))
        return Error{Code::InvalidArgument, "kanalens väg ryms inte i sun_path"};
    const int fd = newSocket();
    if (fd < 0)
        return Error{codeOf(errno), errnoText("socket", errno)};
    // ICKE-blockerande: en server som slutat ta emot (stoppad, i en debugger)
    // med full kö hade annars hållit connect — och därmed close() och
    // destruktorn — utan slut.
    detail::setNonblock(fd);
    int r = connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a);
    int e = r == 0 ? 0 : errno;
    if (e == EINPROGRESS || e == EINTR) {
        pollfd    p{fd, POLLOUT, 0};
        const int klar = poll(&p, 1, static_cast<int>(kConnectWait.count()));
        socklen_t n    = sizeof e;
        if (klar <= 0)
            e = ETIMEDOUT;
        else if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &n) != 0)
            e = errno;
    }
    if (e != 0) {
        close(fd);
        return Error{codeOf(e), errnoText(("kanalen " + path).c_str(), e)};
    }
    uid_t        uid = 0;
    std::int64_t pid = 0;
    if (!peer(fd, uid, pid) || uid != geteuid()) {
        close(fd);
        return Error{Code::Refused, "kanalens server är inte vår användare"};
    }
    return Ansluten{fd, pid};
}

} // namespace

// ------------------------------------------------------------------ loopen

namespace {

struct Conn {
    int          fd = -1;
    ConnectionId id = 0;
    std::string  wbuf;
    std::size_t  woff = 0;
    ~Conn()
    {
        if (fd >= 0)
            close(fd);
    }
};

} // namespace

void runLoop(detail::ChannelCore& core, Waker& waker, ListenerPtr listener,
             const std::string& clientPath, std::chrono::milliseconds connectTimeout,
             std::stop_token stop)
{
    std::stop_callback                 väck(stop, [&] { waker.wake(); });
    std::vector<std::unique_ptr<Conn>> conns;
    auto stäng = [&](std::size_t i, Error e) {
        const ConnectionId id = conns[i]->id;
        conns.erase(conns.begin() + static_cast<std::ptrdiff_t>(i));
        core.closed(id, std::move(e));
    };
    auto öppna = [&](int fd, std::int64_t pid) {
        detail::setNonblock(fd);
        auto c = std::make_unique<Conn>();
        c->fd  = fd;
        c->id  = core.opened(pid);
        conns.push_back(std::move(c));
    };

    if (!listener) {
        const auto slut = detail::deadlineAfter(connectTimeout);
        auto       paus = kBackoffStart;
        for (;;) {
            auto r = connectTo(clientPath);
            if (r) {
                öppna(r->fd, r->pid);
                break;
            }
            const bool igen = detail::retriesConnect(r.code()) &&
                              detail::Clock::now() + paus < slut && !stop.stop_requested();
            if (!igen) {
                if (!stop.stop_requested())
                    core.connectFailed(r.failure());
                return;
            }
            pollfd p{waker.impl().fds[0], POLLIN, 0};
            poll(&p, 1, static_cast<int>(paus.count()));
            drain(waker);
            paus = std::min(paus * 2, kBackoffMax);
        }
    }

    std::vector<char>                        rbuf(kReadChunk);
    std::optional<detail::Clock::time_point> acceptPaus;   // lyssnaren vilar till dess
    for (;;) {
        if (stop.stop_requested())
            break;
        for (auto& [id, fel] : core.takeClosing(detail::Clock::now()))
            for (std::size_t i = 0; i < conns.size(); ++i)
                if (conns[i]->id == id && (conns[i]->wbuf.empty() || fel.code)) {
                    stäng(i, std::move(fel));
                    break;
                }
        if (!listener && conns.empty())
            break;

        if (acceptPaus && detail::Clock::now() >= *acceptPaus)
            acceptPaus.reset();
        std::vector<pollfd> p;
        p.push_back({waker.impl().fds[0], POLLIN, 0});
        if (listener)
            p.push_back({listener->fd, static_cast<short>(acceptPaus ? 0 : POLLIN), 0});
        const bool läs = core.wantsRead();
        for (auto& c : conns) {
            if (c->wbuf.empty()) {
                c->woff = 0;
                core.takeOutgoing(c->id, c->wbuf);
            }
            short ev = läs ? POLLIN : 0;
            if (!c->wbuf.empty())
                ev |= POLLOUT;
            p.push_back({c->fd, ev, 0});
        }
        auto d = core.nextDeadline();
        if (acceptPaus && (!d || *acceptPaus < *d))
            d = acceptPaus;
        int r = poll(p.data(), static_cast<nfds_t>(p.size()), d ? msUntil(*d) : -1);
        if (r < 0 && errno != EINTR)
            break;
        drain(waker);

        std::size_t k = 1;
        if (listener) {
            if (p[k].revents & POLLIN) {
                for (;;) {
#ifdef __linux__
                    const int fd = accept4(listener->fd, nullptr, nullptr, SOCK_CLOEXEC);
#else
                    const int fd = accept(listener->fd, nullptr, nullptr);
                    if (fd >= 0)
                        detail::setCloexec(fd);
#endif
                    if (fd < 0) {
                        if (errno == EMFILE || errno == ENFILE || errno == ENOBUFS ||
                            errno == ENOMEM)
                            acceptPaus = detail::Clock::now() + kAcceptRetry;
                        break;
                    }
                    noSigpipe(fd);
                    uid_t        uid = 0;
                    std::int64_t pid = 0;
                    if (!peer(fd, uid, pid) || uid != geteuid() || core.full()) {
                        close(fd);
                        continue;
                    }
                    öppna(fd, pid);
                }
            }
            ++k;
        }
        // Samma ordning som pollfd-listan — en ny förbindelse ovan står sist och
        // har ingen post.
        const std::size_t antal = p.size() - k;
        for (std::size_t i = 0, j = 0; j < antal && i < conns.size(); ++j) {
            Conn&       c  = *conns[i];
            const short re = p[k + j].revents;
            bool        död = false;
            Error       fel;
            if (re & (POLLIN | POLLHUP | POLLERR)) {
                const ssize_t n = recv(c.fd, rbuf.data(), rbuf.size(), 0);
                if (n > 0) {
                    if (auto ok = core.received(c.id, std::string_view(rbuf.data(),
                                                                       static_cast<std::size_t>(n)));
                        !ok) {
                        död = true;
                        fel = ok.failure();
                    }
                } else if (n == 0) {
                    död = true;   // ordnat slut
                } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                    död = true;
                    if (errno != ECONNRESET)
                        fel = Error{Code::Failed, errnoText("recv", errno)};
                }
            }
            if (!död && (re & POLLOUT) && !c.wbuf.empty()) {
                const ssize_t n =
                    send(c.fd, c.wbuf.data() + c.woff, c.wbuf.size() - c.woff, kSendFlags);
                if (n > 0) {
                    c.woff += static_cast<std::size_t>(n);
                    if (c.woff >= c.wbuf.size()) {
                        c.wbuf.clear();
                        c.woff = 0;
                    }
                } else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                    död = true;
                    if (errno != EPIPE && errno != ECONNRESET)
                        fel = Error{Code::Failed, errnoText("send", errno)};
                }
            }
            if (död)
                stäng(i, std::move(fel));
            else
                ++i;
        }
    }
    conns.clear();
}

// ------------------------------------------------------------------ en instans

struct Stream {
    int          fd  = -1;
    std::int64_t pid = 0;
};

void StreamDeleter::operator()(Stream* s) const
{
    if (!s)
        return;
    if (s->fd >= 0)
        close(s->fd);
    delete s;
}

Result<StreamPtr> connectOnce(const std::string& path)
{
    auto r = connectTo(path);
    if (!r)
        return r.failure();
    detail::setNonblock(r->fd);
    StreamPtr s(new Stream);
    s->fd  = r->fd;
    s->pid = r->pid;
    return s;
}

Result<void> writeAll(Stream& s, std::string_view data, detail::Clock::time_point deadline)
{
    std::size_t off = 0;
    while (off < data.size()) {
        pollfd p{s.fd, POLLOUT, 0};
        if (poll(&p, 1, msUntil(deadline)) == 0)
            return Error{Code::Timeout, "skrivningen hann inte inom tidsgränsen"};
        const ssize_t n = send(s.fd, data.data() + off, data.size() - off, kSendFlags);
        if (n > 0)
            off += static_cast<std::size_t>(n);
        else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
            return Error{Code::Closed, errnoText("send", errno)};
    }
    return {};
}

Result<std::string> readSome(Stream& s, detail::Clock::time_point deadline)
{
    for (;;) {
        pollfd p{s.fd, POLLIN, 0};
        if (poll(&p, 1, msUntil(deadline)) == 0)
            return Error{Code::Timeout, "inget svar inom tidsgränsen"};
        std::string   buf(kReadChunk, '\0');
        const ssize_t n = recv(s.fd, buf.data(), buf.size(), 0);
        if (n >= 0) {
            buf.resize(static_cast<std::size_t>(n));
            return buf;
        }
        if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
            return Error{Code::Closed, errnoText("recv", errno)};
    }
}

std::int64_t peerProcessId(Stream& s) { return s.pid; }

void allowForeground(std::int64_t) {}

} // namespace glaze::ipc::sys

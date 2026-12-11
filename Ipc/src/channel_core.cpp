// Kanalens bokföring — se channel_core.h.

#include <algorithm>
#include <atomic>

#include "channel_core.h"

namespace glaze::ipc::detail {

namespace {

// Förbindelsernas id, unika i hela processen — så att en Server som stoppas
// och lyssnar igen aldrig ger ett gammalt id åt en ny förbindelse.
ConnectionId nextConnectionId()
{
    static std::atomic<ConnectionId> nästa{1};
    return nästa.fetch_add(1, std::memory_order_relaxed);
}

} // namespace

Clock::time_point deadlineAfter(std::chrono::milliseconds timeout)
{
    const Clock::time_point nu = Clock::now();
    if (timeout >= std::chrono::duration_cast<std::chrono::milliseconds>(Clock::time_point::max() - nu))
        return Clock::time_point::max();
    return nu + timeout;
}

Error invalidNameError(std::string_view name)
{
    return Error{Code::InvalidArgument,
                 "namnet '" + std::string(name) + "' följer inte [a-z0-9][a-z0-9._-]{0,31}"};
}

ChannelCore::ChannelCore(Mode mode, ChannelOptions options) : mode_(mode), options_(options) {}

void ChannelCore::setDeliver(std::function<void()> deliver)
{
    std::lock_guard<std::mutex> l(m_);
    deliver_ = std::move(deliver);
}

void ChannelCore::setWake(std::function<void()> wake)
{
    std::lock_guard<std::mutex> l(m_);
    wake_ = std::move(wake);
}

void ChannelCore::push(Event e, std::function<void()>& deliverNow)
{
    inboxBytes_ += e.data.size();
    highWater_ = std::max(highWater_, inboxBytes_);
    inbox_.push_back(std::move(e));
    if (!pending_) {
        pending_   = true;
        deliverNow = deliver_;
    }
}

ConnectionId ChannelCore::opened(std::int64_t peerPid)
{
    std::lock_guard<std::mutex> l(m_);
    const ConnectionId id = nextConnectionId();
    Conn&              c  = conns_.emplace(id, Conn(options_.maxMessage)).first->second;
    c.pid                 = peerPid;
    c.outbox              = frame::hello() + preOutbox_;
    preOutbox_.clear();
    c.deadline            = Clock::now() + kHandshakeTimeout;
    return id;
}

bool ChannelCore::full() const
{
    std::lock_guard<std::mutex> l(m_);
    return mode_ != Mode::Client && conns_.size() >= static_cast<std::size_t>(options_.maxConnections);
}

Result<void> ChannelCore::received(ConnectionId id, std::string_view bytes)
{
    std::function<void()>       deliverNow;
    Result<void>                ut;
    {
        std::lock_guard<std::mutex> l(m_);
        auto it = conns_.find(id);
        if (it == conns_.end())
            return {};
        Conn&                    c          = it->second;
        const bool               hadeHello  = c.reader.helloSeen();
        std::vector<std::string> meddelanden;
        // Ett fel stänger förbindelsen — men det som kom FÖRE felet (hello och
        // hela meddelanden) gäller: en förbindelse som hälsat och sedan bröt
        // formatet får sitt `onConnect` och sedan `onDisconnect` med felet.
        ut = c.reader.feed(bytes, meddelanden);
        if (!hadeHello && c.reader.helloSeen()) {
            c.helloSeen = true;
            c.deadline.reset();
            if (mode_ != Mode::SingleInstance) {
                Event e;
                e.kind       = EventKind::Connect;
                e.connection = id;
                e.pid        = c.pid;
                push(std::move(e), deliverNow);
            }
        }
        for (std::string& msg : meddelanden) {
            if (mode_ == Mode::SingleInstance) {
                // En instans lämnar ETT paket; det som kommer efter kvittensen
                // läses inte.
                if (c.closing)
                    break;
                // Argumenten valideras HÄR, i I/O-tråden, och kvitteras direkt —
                // också innan kontextens pump har startat.
                auto a = frame::decodeArguments(msg);
                if (!a) {
                    ut = a.failure();
                    break;
                }
                Event e;
                e.kind       = EventKind::Arguments;
                e.connection = id;
                e.pid        = c.pid;
                e.arguments  = std::move(*a);
                push(std::move(e), deliverNow);
                c.outbox += frame::encode(frame::kAck);
                c.closing = true;   // en instans säger sitt och går
                continue;
            }
            Event e;
            e.kind       = EventKind::Message;
            e.connection = id;
            e.data       = std::move(msg);
            push(std::move(e), deliverNow);
        }
        if (inboxBytes_ >= kInboxMax)
            paused_ = true;
    }
    if (deliverNow)
        deliverNow();
    return ut;   // ett fel här stänger förbindelsen (I/O-tråden)
}

bool ChannelCore::wantsRead() const
{
    std::lock_guard<std::mutex> l(m_);
    return !paused_;
}

bool ChannelCore::takeOutgoing(ConnectionId id, std::string& out)
{
    std::lock_guard<std::mutex> l(m_);
    auto it = conns_.find(id);
    if (it == conns_.end() || it->second.outbox.empty())
        return false;
    out.swap(it->second.outbox);
    it->second.outbox.clear();
    return true;
}

void ChannelCore::closed(ConnectionId id, Error error)
{
    std::function<void()> deliverNow;
    {
        std::lock_guard<std::mutex> l(m_);
        auto it = conns_.find(id);
        if (it == conns_.end())
            return;
        const bool kändes = it->second.helloSeen;
        if (!error.code) {
            // Ett "ordnat slut" som inte var det: servern stängde före sin
            // hälsning (full eller nekade oss), eller motparten försvann mitt
            // i ett meddelande.
            if (mode_ == Mode::Client && !kändes)
                error = Error{Code::Refused,
                              "servern stängde förbindelsen före hälsningen — den är full "
                              "eller nekade oss"};
            else if (kändes && it->second.reader.buffered() > 0)
                error = Error{Code::Closed, "förbindelsen bröts mitt i ett meddelande"};
        }
        conns_.erase(it);
        if (mode_ == Mode::Client)
            clientEnded_ = true;
        // En server berättar bara om en förbindelse som fått `onConnect`; en
        // klient alltid — också när den aldrig kom fram (nekad, fel format).
        if ((kändes && mode_ != Mode::SingleInstance) || mode_ == Mode::Client) {
            Event e;
            e.kind       = EventKind::Disconnect;
            e.connection = id;
            e.error      = std::move(error);
            push(std::move(e), deliverNow);
        }
    }
    if (deliverNow)
        deliverNow();
}

std::vector<std::pair<ConnectionId, Error>> ChannelCore::takeClosing(Clock::time_point now)
{
    std::lock_guard<std::mutex>                  l(m_);
    std::vector<std::pair<ConnectionId, Error>> ut;
    // Medan läsningen står still (inkorgen full) kan ingen hälsning komma fram.
    const bool läser = !paused_;
    for (auto& [id, c] : conns_) {
        if (läser && c.deadline && now >= *c.deadline)
            ut.emplace_back(id, Error{Code::Protocol, "motparten skickade inget hello inom " +
                                                          std::to_string(kHandshakeTimeout.count()) +
                                                          " ms"});
        else if (c.closing && c.outbox.empty())
            ut.emplace_back(id, Error{});
    }
    return ut;
}

std::optional<Clock::time_point> ChannelCore::nextDeadline() const
{
    std::lock_guard<std::mutex>     l(m_);
    std::optional<Clock::time_point> ut;
    if (paused_)
        return ut;   // inga tidsgränser medan läsningen står still
    for (const auto& [id, c] : conns_)
        if (c.deadline && (!ut || *c.deadline < *ut))
            ut = c.deadline;
    return ut;
}

void ChannelCore::connectFailed(Error error)
{
    std::function<void()> deliverNow;
    {
        std::lock_guard<std::mutex> l(m_);
        clientEnded_ = true;
        Event e;
        e.kind  = EventKind::Disconnect;
        e.error = std::move(error);
        push(std::move(e), deliverNow);
    }
    if (deliverNow)
        deliverNow();
}

void ChannelCore::listenFailed(Error error)
{
    std::function<void()> deliverNow;
    {
        std::lock_guard<std::mutex> l(m_);
        Event                       e;
        e.kind  = EventKind::ServerError;
        e.error = std::move(error);
        push(std::move(e), deliverNow);
    }
    if (deliverNow)
        deliverNow();
}

std::vector<Event> ChannelCore::take(bool& more)
{
    std::function<void()> wakeNow;
    std::vector<Event>    ut;
    {
        std::lock_guard<std::mutex> l(m_);
        while (!inbox_.empty() && ut.size() < kTakeBudget) {
            inboxBytes_ -= inbox_.front().data.size();
            ut.push_back(std::move(inbox_.front()));
            inbox_.pop_front();
        }
        more = !inbox_.empty();
        if (!more)
            pending_ = false;
        if (paused_ && inboxBytes_ < kInboxMax / 2) {
            paused_ = false;
            wakeNow = wake_;
            // Den som väntade på sin hälsning medan läsningen stod still får
            // hela tidsgränsen från nu.
            const Clock::time_point ny = Clock::now() + kHandshakeTimeout;
            for (auto& [id, c] : conns_)
                if (c.deadline && *c.deadline < ny)
                    c.deadline = ny;
        }
    }
    if (wakeNow)
        wakeNow();
    return ut;
}

Result<void> ChannelCore::queue(ConnectionId id, std::string_view message)
{
    std::function<void()> wakeNow;
    {
        std::lock_guard<std::mutex> l(m_);
        if (message.size() > options_.maxMessage)
            return Error{Code::Overflow, "meddelandet är " + std::to_string(message.size()) +
                                             " byte, taket är " +
                                             std::to_string(options_.maxMessage)};
        // Klienten har EN förbindelse — `id` gäller inte — och köar också
        // medan anslutningen pågår.
        if (mode_ == Mode::Client) {
            if (clientEnded_)
                return Error{Code::Closed, "förbindelsen är stängd"};
            if (conns_.empty()) {
                if (!preOutbox_.empty() &&
                    preOutbox_.size() + message.size() + frame::kLengthSize > kOutboxMax)
                    return Error{Code::Overflow, "utkön är full"};
                preOutbox_ += frame::encode(message);
                return {};
            }
            id = conns_.begin()->first;
        }
        auto it = conns_.find(id);
        if (it == conns_.end() || it->second.closing)
            return Error{Code::Closed, "förbindelsen " + std::to_string(id) + " är stängd"};
        if (!it->second.outbox.empty() &&
            it->second.outbox.size() + message.size() + frame::kLengthSize > kOutboxMax)
            return Error{Code::Overflow, "utkön är full"};
        it->second.outbox += frame::encode(message);
        wakeNow = wake_;
    }
    if (wakeNow)
        wakeNow();
    return {};
}

void ChannelCore::requestClose(ConnectionId id)
{
    std::function<void()> wakeNow;
    {
        std::lock_guard<std::mutex> l(m_);
        auto it = conns_.find(id);
        if (it == conns_.end())
            return;
        it->second.closing = true;
        wakeNow            = wake_;
    }
    if (wakeNow)
        wakeNow();
}

std::vector<ConnectionId> ChannelCore::connected() const
{
    std::lock_guard<std::mutex> l(m_);
    std::vector<ConnectionId>   ut;
    for (const auto& [id, c] : conns_)
        if (c.helloSeen)
            ut.push_back(id);
    return ut;
}

std::int64_t ChannelCore::peerPid(ConnectionId id) const
{
    std::lock_guard<std::mutex> l(m_);
    auto it = conns_.find(id);
    return it == conns_.end() ? 0 : it->second.pid;
}

std::size_t ChannelCore::inboxHighWater() const
{
    std::lock_guard<std::mutex> l(m_);
    return highWater_;
}

} // namespace glaze::ipc::detail

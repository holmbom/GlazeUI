// Kanalens fasader — Server och Client ovanpå en `detail::Runner`
// (channel_runner.h), och namnets regler.

#include <random>

#include "channel_runner.h"
#include "glaze_ipc/channel.h"

namespace glaze::ipc {
namespace {

constexpr std::size_t kMaxName       = 32;
constexpr std::size_t kMaxPrefix     = 15;
constexpr int         kUniqueHex     = 16;
constexpr int         kBitsPerHex    = 4;

bool namnTecken(char c, bool först)
{
    const bool alnum = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    return först ? alnum : (alnum || c == '.' || c == '_' || c == '-');
}

Result<void> giltigt(std::string_view name, const ChannelOptions& o, bool server)
{
    if (!isValidName(name))
        return Error{Code::InvalidArgument,
                     "namnet '" + std::string(name) +
                         "' följer inte [a-z0-9][a-z0-9._-]{0,31}"};
    if (o.maxMessage == 0 || o.maxMessage > kMaxMessageLimit)
        return Error{Code::InvalidArgument, "maxMessage ska vara 1 … " +
                                                std::to_string(kMaxMessageLimit)};
    if (server && (o.maxConnections < 1 || o.maxConnections > kMaxConnectionsLimit))
        return Error{Code::InvalidArgument, "maxConnections ska vara 1 … " +
                                                std::to_string(kMaxConnectionsLimit)};
    return {};
}

// EN väg från en händelse till ägarens handler — Server och Client har samma
// tre (ServerError är bara serverns och tas av den).
template <class Ägare>
void leverera(Ägare& ägare, detail::Event& e)
{
    switch (e.kind) {
    case detail::EventKind::Connect: {
        ConnectArgs a{e.connection, e.pid};
        if (ägare.onConnect)
            ägare.onConnect(ägare, a);
        break;
    }
    case detail::EventKind::Message: {
        MessageArgs a{e.connection, std::move(e.data)};
        if (ägare.onMessage)
            ägare.onMessage(ägare, a);
        break;
    }
    case detail::EventKind::Disconnect: {
        DisconnectArgs a{e.connection, std::move(e.error)};
        if (ägare.onDisconnect)
            ägare.onDisconnect(ägare, a);
        break;
    }
    default:
        break;
    }
}

} // namespace

bool isValidName(std::string_view name)
{
    if (name.empty() || name.size() > kMaxName)
        return false;
    for (std::size_t i = 0; i < name.size(); ++i)
        if (!namnTecken(name[i], i == 0))
            return false;
    return true;
}

Result<std::string> uniqueName(std::string_view prefix)
{
    if (prefix.empty() || prefix.size() > kMaxPrefix || !isValidName(prefix))
        return Error{Code::InvalidArgument, "prefixet ska vara 1 … " +
                                                std::to_string(kMaxPrefix) +
                                                " tecken ur namnets alfabet"};
    std::random_device              slump;
    const std::uint64_t             v = (static_cast<std::uint64_t>(slump()) << 32) ^ slump();
    static constexpr char           kHex[] = "0123456789abcdef";
    std::string                     ut(prefix);
    ut += '-';
    for (int i = kUniqueHex - 1; i >= 0; --i)
        ut += kHex[(v >> (kBitsPerHex * i)) & 0xFu];
    return ut;
}

// ================================================================== Server

struct Server::Impl {
    explicit Impl(threads::Context& c) : runner(c) {}
    detail::Runner runner;
};

Server::Server() : Server(threads::defaultContext()) {}
Server::Server(threads::Context& context) : impl_(std::make_unique<Impl>(context)) {}
Server::~Server() { stop(); }

Result<void> Server::listen(std::string_view name, ChannelOptions options)
{
    if (impl_->runner.running())
        return Error{Code::InvalidArgument, "servern lyssnar redan"};
    if (auto ok = giltigt(name, options, true); !ok)
        return ok;
    auto väg = sys::channelPath(name);
    if (!väg)
        return väg.failure();
    auto lyssnare = sys::openListener(*väg);
    if (!lyssnare)
        return lyssnare.failure();
    impl_->runner.start(detail::Mode::Server, options, std::move(*lyssnare), {}, {},
                        [this](detail::Event& e) {
                            if (e.kind != detail::EventKind::ServerError) {
                                leverera(*this, e);
                                return;
                            }
                            ServerErrorArgs a{std::move(e.error)};
                            if (onError)
                                onError(*this, a);
                        });
    return {};
}

void Server::stop() { impl_->runner.stop(); }
bool Server::isListening() const { return impl_->runner.running(); }

Result<void> Server::send(ConnectionId to, std::string_view data)
{
    detail::ChannelCore* c = impl_->runner.core();
    if (!c)
        return Error{Code::Closed, "servern lyssnar inte"};
    return c->queue(to, data);
}

void Server::disconnect(ConnectionId connection)
{
    if (detail::ChannelCore* c = impl_->runner.core())
        c->requestClose(connection);
}

std::vector<ConnectionId> Server::connections() const
{
    detail::ChannelCore* c = impl_->runner.core();
    return c ? c->connected() : std::vector<ConnectionId>{};
}

// ================================================================== Client

struct Client::Impl {
    explicit Impl(threads::Context& c) : runner(c) {}
    detail::Runner runner;
};

Client::Client() : Client(threads::defaultContext()) {}
Client::Client(threads::Context& context) : impl_(std::make_unique<Impl>(context)) {}
Client::~Client() { close(); }

Result<void> Client::connect(std::string_view name, std::chrono::milliseconds timeout,
                             ChannelOptions options)
{
    if (auto ok = giltigt(name, options, false); !ok)
        return ok;
    auto väg = sys::channelPath(name);
    if (!väg)
        return väg.failure();
    impl_->runner.start(detail::Mode::Client, options, nullptr, *väg, timeout,
                        [this](detail::Event& e) { leverera(*this, e); });
    return {};
}

void Client::close() { impl_->runner.stop(); }

bool Client::isConnected() const
{
    detail::ChannelCore* c = impl_->runner.core();
    return c && !c->connected().empty();
}

Result<void> Client::send(std::string_view data)
{
    detail::ChannelCore* c = impl_->runner.core();
    if (!c)
        return Error{Code::Closed, "klienten är inte ansluten"};
    return c->queue(0, data);
}

std::int64_t Client::serverProcessId() const
{
    detail::ChannelCore* c = impl_->runner.core();
    if (!c)
        return 0;
    const auto ids = c->connected();
    return ids.empty() ? 0 : c->peerPid(ids.front());
}

} // namespace glaze::ipc

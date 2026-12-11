#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "frame.h"
#include "glaze_ipc/channel.h"

// INTERN — kanalens bokföring mellan I/O-tråden och objektets kontext, utan
// OS-kod och under ETT lås (grindad i ipc_gate K). I/O-tråden (channel_win.cpp,
// channel_posix.cpp) berättar vad som hänt — öppnad, mottaget, skrivet, stängd
// — och frågar vad som ska göras; kontexten hämtar händelserna med `take` och
// köar meddelanden.
//
// MOTTRYCKET: inkorgen har taket `kInboxMax` byte — över det läser I/O-tråden
// inget (`wantsRead`) förrän kontexten tömt den till hälften, och då väcks
// tråden; medan läsningen står still löper ingen hälsnings tidsgräns. Utkön
// per förbindelse har taket `kOutboxMax` — `queue` svarar Overflow i stället
// för att växa, utom för ett meddelande till en TOM kö, som alltid ryms (det
// är redan prövat mot `maxMessage`).
//
// LEVERANSEN: en händelse åt gången på väg (`pending_`). När I/O-tråden lägger
// en händelse i en tom inkorg anropas `deliver` (utanför låset); kontexten tar
// högst `kTakeBudget` per varv och ber om ett varv till när något är kvar.

namespace glaze::ipc::detail {

using Clock = std::chrono::steady_clock;

constexpr std::size_t kInboxMax   = std::size_t{4} << 20;
constexpr std::size_t kOutboxMax  = std::size_t{8} << 20;
constexpr std::size_t kTakeBudget = 64;
constexpr std::chrono::milliseconds kHandshakeTimeout{2000};

// Klientens och den andra instansens nya försök medan servern inte finns eller
// är upptagen: pausen dubblas från start till tak.
constexpr std::chrono::milliseconds kBackoffStart{10};
constexpr std::chrono::milliseconds kBackoffMax{200};
inline bool retriesConnect(const std::error_code& c)
{
    return c == Code::NotFound || c == Code::Timeout;
}

// Tidpunkten `timeout` från nu, mättad: `milliseconds::max()` är "aldrig".
Clock::time_point deadlineAfter(std::chrono::milliseconds timeout);

// Felet för ett namn som inte följer regeln (channel.h).
Error invalidNameError(std::string_view name);

enum class EventKind { Connect, Message, Disconnect, Arguments, ServerError };

struct Event {
    EventKind        kind       = EventKind::Message;
    ConnectionId     connection = 0;
    std::int64_t     pid        = 0;
    std::string      data;
    Error            error;
    frame::Arguments arguments;
};

enum class Mode { Server, Client, SingleInstance };

class ChannelCore {
public:
    ChannelCore(Mode mode, ChannelOptions options);

    // Kontextens leverans (anropas utanför låset när en händelse lagts i en
    // tom inkorg) och I/O-trådens väckare (när kontexten köat eller tömt).
    void setDeliver(std::function<void()> deliver);
    void setWake(std::function<void()> wake);

    // ---- I/O-tråden
    // En förbindelse öppnades (hello köas, tidsgränsen för motpartens börjar).
    ConnectionId opened(std::int64_t peerPid);
    bool         full() const;   // en server med maxConnections förbindelser
    // Mottaget. Ett fel betyder att förbindelsen ska stängas med felet.
    Result<void> received(ConnectionId id, std::string_view bytes);
    bool         wantsRead() const;
    // Nästa byte att skriva till `id` (flyttade till `out`); false = inget.
    bool         takeOutgoing(ConnectionId id, std::string& out);
    // En förbindelse stängdes (av motparten, ett fel eller oss).
    void         closed(ConnectionId id, Error error);
    // Förbindelserna I/O-tråden ska stänga nu: de kontexten bett om (när
    // utkön är tom) och de vars hello inte kommit i tid.
    std::vector<std::pair<ConnectionId, Error>> takeClosing(Clock::time_point now);
    std::optional<Clock::time_point>           nextDeadline() const;
    // Klienten kom aldrig fram, eller serverns lyssnande föll.
    void         connectFailed(Error error);
    void         listenFailed(Error error);

    // ---- kontexten
    std::vector<Event>        take(bool& more);
    Result<void>              queue(ConnectionId id, std::string_view message);
    void                      requestClose(ConnectionId id);
    std::vector<ConnectionId> connected() const;
    std::int64_t              peerPid(ConnectionId id) const;

    // För grinden: inkorgens högsta nivå i byte.
    std::size_t inboxHighWater() const;

private:
    struct Conn {
        frame::Reader                    reader;
        std::string                      outbox;
        std::int64_t                     pid       = 0;
        bool                             helloSeen = false;
        bool                             closing   = false;
        std::optional<Clock::time_point> deadline;
        explicit Conn(std::size_t max) : reader(max) {}
    };

    void push(Event e, std::function<void()>& deliverNow);   // under låset

    const Mode           mode_;
    const ChannelOptions options_;

    mutable std::mutex           m_;
    std::map<ConnectionId, Conn> conns_;
    std::deque<Event>            inbox_;
    std::size_t                  inboxBytes_ = 0;
    std::size_t                  highWater_  = 0;
    bool                         pending_    = false;
    bool                         paused_     = false;   // läsningen stannade vid taket
    // KLIENTEN: det som köats innan anslutningen öppnats (skrivs efter hello),
    // och om förbindelsen redan tagit slut.
    std::string                  preOutbox_;
    bool                         clientEnded_ = false;
    std::function<void()>        deliver_;
    std::function<void()>        wake_;
};

} // namespace glaze::ipc::detail

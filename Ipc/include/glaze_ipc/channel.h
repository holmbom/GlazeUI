#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <glaze_threads/context.h>

#include "glaze_ipc/error.h"

// KANALEN — en namngiven LOKAL kanal mellan program med meddelanden (en named
// pipe på Windows, en Unix-socket på macOS och Linux):
//
//     glaze::ipc::Server server;   // MEDLEM i huvudprogrammets fönster
//     server.onMessage = [this](glaze::ipc::Server& s, glaze::ipc::MessageArgs& e) {
//         if (e.data == "ping") s.send(e.connection, "pong");   // e.data är INDATA
//     };
//     server.listen("minapp");
//
//     glaze::ipc::Client client;   // i hjälpprogrammet
//     client.onMessage = [this](glaze::ipc::Client&, glaze::ipc::MessageArgs& e) { … };
//     client.connect("minapp", std::chrono::seconds(2));
//     client.send("ping");
//
// Ett meddelande är en byteström av känd längd — typer, serialisering och
// protokoll är appens. Händelserna körs i objektets kontext (förval
// `threads::defaultContext()` — UI-tråden när `glaze_threads_ui` är länkat),
// aldrig efter objektet och aldrig efter `stop()`/`close()`. Ingen global eller
// statisk Server/Client: de ska dö före `glaze::App`, som en Worker.
//
// SÄKERHETEN (Ipc/CLAUDE.md): bara den egna användaren i den egna sessionen
// kommer åt kanalen — Windows: en egen DACL med användarens SID och
// integritetsnivå, PIPE_REJECT_REMOTE_CLIENTS, namnet bär SID och session,
// klienten kontrollerar serverns ägare och nivå och tillåter bara
// identifiering; POSIX:
// en katalog 0700 och en socket 0600 i användarens katalog, aldrig abstract
// namespace, motpartens uid jämförs. Allt som kommer in är INDATA: formatet
// valideras (längden före allokering, taket, hello inom 2 s), men innehållet
// valideras av appen.
//
// NAMNET: `[a-z0-9][a-z0-9._-]{0,31}` — gemener, för pipe-namn är
// skiftlägesokänsliga på Windows. Använd ett appeget prefix, och
// `uniqueName` för en privat kanal mellan ett program och dess hjälpprocesser.

namespace glaze::ipc {

using ConnectionId = std::uint64_t;   // unikt i processen — återanvänds aldrig

constexpr std::size_t kMaxMessageLimit     = std::size_t{64} << 20;   // 64 MiB
constexpr int         kMaxConnectionsLimit = 30;

struct ChannelOptions {
    std::size_t maxMessage     = std::size_t{1} << 20;   // ≤ kMaxMessageLimit
    int         maxConnections = 8;                      // Server: 1 … kMaxConnectionsLimit
};

struct ConnectArgs {
    ConnectionId connection    = 0;
    std::int64_t peerProcessId = 0;
};
struct MessageArgs {
    ConnectionId connection = 0;
    std::string  data;   // INDATA — validera innan det används
};
struct DisconnectArgs {
    ConnectionId connection = 0;
    // `code` tom = ordnat slut; Closed = avbrutet mitt i ett meddelande;
    // Refused = servern stängde före sin hälsning (full eller nekad).
    Error        error;
};
struct ServerErrorArgs {
    Error error;
};

bool isValidName(std::string_view name);
// `prefix` (högst 15 tecken ur namnets alfabet) + "-" + 16 hexsiffror.
Result<std::string> uniqueName(std::string_view prefix);

class Server {
public:
    Server();                                   // threads::defaultContext()
    explicit Server(threads::Context& context);
    ~Server();                                  // = stop()
    Server(const Server&)            = delete;
    Server& operator=(const Server&) = delete;

    // Lyssna. Synkront och snabbt: InvalidArgument (namnet, alternativen),
    // AddressInUse (namnet är upptaget — en annan server lyssnar redan) och
    // Permission svaras direkt.
    Result<void> listen(std::string_view name, ChannelOptions options = {});
    // Sluta lyssna och stäng varje förbindelse (också klientens ände). Väntar
    // in I/O-tråden; inga händelser efteråt. Namnet är ledigt när anropet
    // returnerat. Det klienterna inte hunnit läsa kan gå förlorat.
    void stop();
    bool isListening() const;

    // Köa ett meddelande. Overflow = meddelandet större än `maxMessage`, eller
    // förbindelsens utkö bär redan 8 MiB; Closed = okänd eller stängd
    // förbindelse.
    Result<void> send(ConnectionId to, std::string_view data);
    // Stäng en förbindelse — det som redan köats skrivs först.
    void disconnect(ConnectionId connection);
    // De förbindelser som hälsat och inte stängts, som I/O-tråden ser dem — en
    // `onConnect` eller `onDisconnect` kan fortfarande ligga i kön.
    std::vector<ConnectionId> connections() const;

    std::function<void(Server&, ConnectArgs&)>     onConnect;
    std::function<void(Server&, MessageArgs&)>     onMessage;
    std::function<void(Server&, DisconnectArgs&)>  onDisconnect;
    std::function<void(Server&, ServerErrorArgs&)> onError;   // lyssnandet föll

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

class Client {
public:
    Client();
    explicit Client(threads::Context& context);
    ~Client();   // = close()
    Client(const Client&)            = delete;
    Client& operator=(const Client&) = delete;

    // Anslut. Blockerar inte: InvalidArgument svaras direkt, utfallet kommer
    // som `onConnect` eller `onDisconnect` (NotFound, Timeout, Refused — också
    // en full server —, Permission). `timeout` 0 = ett försök; > 0 = vänta på
    // att servern dyker upp, med backoff; `milliseconds::max()` = utan gräns.
    Result<void> connect(std::string_view name,
                         std::chrono::milliseconds timeout = std::chrono::milliseconds::zero(),
                         ChannelOptions options = {});
    void close();
    bool isConnected() const;
    // Köa ett meddelande — också medan anslutningen pågår.
    Result<void> send(std::string_view data);
    std::int64_t serverProcessId() const;

    std::function<void(Client&, ConnectArgs&)>    onConnect;
    std::function<void(Client&, MessageArgs&)>    onMessage;
    std::function<void(Client&, DisconnectArgs&)> onDisconnect;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace glaze::ipc

#pragma once
#include <chrono>
#include <cstdint>
#include <memory>
#include <stop_token>
#include <string>
#include <string_view>

#include "channel_core.h"
#include "glaze_ipc/error.h"

// INTERNT OS-lager för kanalen — channel_win.cpp (named pipes, överlappad I/O
// och WaitForMultipleObjects) och channel_posix.cpp (Unix-socket och poll).
// En I/O-tråd per objekt kör `runLoop` över alla dess förbindelser.

namespace glaze::ipc::sys {

// Kanalens adress för `name` — Windows `\\.\pipe\glaze-ipc.<SID>.<session>.<namn>`,
// POSIX `<användarkatalog>/glaze-ipc/<namn>.<session>`. Katalogen skapas och
// kontrolleras här (POSIX): vår, 0700, ingen symlänk.
Result<std::string> channelPath(std::string_view name);

// GRINDENS KROK: en egen baskatalog i stället för användarens (POSIX; tom =
// OS:ets). Ingen effekt på Windows.
void setBaseDirectory(std::string dir);

// Väcker I/O-tråden (händelse på Windows, rör på POSIX). Trådsäker.
class Waker {
public:
    Waker();
    ~Waker();
    Waker(const Waker&)            = delete;
    Waker& operator=(const Waker&) = delete;
    void wake();
    struct Impl;
    Impl& impl() { return *impl_; }

private:
    std::unique_ptr<Impl> impl_;
};

// Den lyssnande ändan, öppnad SYNKRONT (så att AddressInUse och Permission
// svaras i `listen`). Windows: den första pipe-instansen med
// FILE_FLAG_FIRST_PIPE_INSTANCE; POSIX: låset (`flock`) och socketen.
struct Listener;
struct ListenerDeleter {
    void operator()(Listener* l) const;
};
using ListenerPtr = std::unique_ptr<Listener, ListenerDeleter>;
Result<ListenerPtr> openListener(const std::string& path);

// I/O-tråden: lyssna (`listener`) eller ansluta till `clientPath` (med
// backoff upp till `connectTimeout`) och sedan driva förbindelserna tills
// `stop` begärs. Ett fel i lyssnandet rapporteras genom kärnan.
void runLoop(detail::ChannelCore& core, Waker& waker, ListenerPtr listener,
             const std::string& clientPath, std::chrono::milliseconds connectTimeout,
             std::stop_token stop);

// EN INSTANS — den andra instansens blockerande väg: anslut, skicka, läs.
struct Stream;
struct StreamDeleter {
    void operator()(Stream* s) const;
};
using StreamPtr = std::unique_ptr<Stream, StreamDeleter>;
// Ett försök. NotFound = ingen lyssnar; Refused = inte vår användare/session.
Result<StreamPtr> connectOnce(const std::string& path);
Result<void>        writeAll(Stream& s, std::string_view data, detail::Clock::time_point deadline);
Result<std::string> readSome(Stream& s, detail::Clock::time_point deadline);
std::int64_t        peerProcessId(Stream& s);
// Ge den första instansen rätt att ta förgrunden (Windows; ingenting annars).
void allowForeground(std::int64_t pid);

} // namespace glaze::ipc::sys

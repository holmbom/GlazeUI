#pragma once
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>

#include <glaze_threads/context.h>
#include <glaze_threads/pool.h>
#include <glaze_threads/worker.h>

#include "channel_core.h"
#include "channel_sys.h"

// INTERN — EN körning av kanalen, delad av Server, Client och SingleInstance:
// kärnan, väckaren, I/O-tråden (`Pool{1}` + en `Worker`, trådpaketets form för
// en långlivad loop) och leveransen till kontexten genom Workerns mellanbesked
// med körningens egen token — så att ett `stop()` (Workerns `cancel`) gör att
// inget levereras efteråt.
//
// LIVSTECKNET: `dispatch` får riva ägaren (en handler som förstör sin
// Server). Efter varje händelse prövas livstecknet och generationen, och
// leveransen rör ingenting mer när någon av dem ändrats.

namespace glaze::ipc::detail {

class Runner {
public:
    explicit Runner(threads::Context& context);
    ~Runner();   // = stop()
    Runner(const Runner&)            = delete;
    Runner& operator=(const Runner&) = delete;

    // Starta I/O-tråden. `listener` för en server, annars ansluter den till
    // `clientPath` inom `timeout`. `dispatch` körs i kontexten per händelse.
    void start(Mode mode, ChannelOptions options, sys::ListenerPtr listener,
               std::string clientPath, std::chrono::milliseconds timeout,
               std::function<void(Event&)> dispatch);
    // Stoppa och vänta in I/O-tråden; inga händelser efteråt.
    void stop();
    bool running() const { return running_; }
    // Kärnan medan körningen lever, annars nullptr.
    ChannelCore* core() { return core_.get(); }

private:
    void deliver();

    std::shared_ptr<char>        life_ = std::make_shared<char>();
    std::uint64_t                gen_  = 0;
    bool                         running_ = false;
    std::function<void(Event&)>  dispatch_;
    std::unique_ptr<ChannelCore> core_;
    // Lyssnaren tills I/O-tråden tagit den. Ett jobb som stoppas innan det
    // börjat rivs i pooltråden EFTER `wait`; `stop` släpper lyssnaren själv, så
    // att namnet är ledigt när den returnerat.
    std::shared_ptr<sys::ListenerPtr> listener_;
    std::mutex                   m_;
    std::stop_token              token_;
    sys::Waker                   waker_;
    threads::Pool                pool_{1};
    threads::Worker              worker_;
};

} // namespace glaze::ipc::detail

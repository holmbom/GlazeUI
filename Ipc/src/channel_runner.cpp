// En körning av kanalen — se channel_runner.h.

#include "channel_runner.h"

namespace glaze::ipc::detail {

Runner::Runner(threads::Context& context) : worker_(pool_, context) {}

Runner::~Runner()
{
    stop();
}

void Runner::start(Mode mode, ChannelOptions options, sys::ListenerPtr listener,
                   std::string clientPath, std::chrono::milliseconds timeout,
                   std::function<void(Event&)> dispatch)
{
    stop();
    core_     = std::make_unique<ChannelCore>(mode, options);
    dispatch_ = std::move(dispatch);
    running_  = true;
    ++gen_;
    core_->setWake([this] { waker_.wake(); });
    auto lyssnare = std::make_shared<sys::ListenerPtr>(std::move(listener));
    listener_     = lyssnare;
    worker_.run(
        [this, lyssnare, clientPath = std::move(clientPath), timeout](std::stop_token stop) {
            {
                std::lock_guard<std::mutex> l(m_);
                token_ = stop;
            }
            core_->setDeliver([this, stop] { worker_.post(stop, [this] { deliver(); }); });
            sys::runLoop(*core_, waker_, std::move(*lyssnare), clientPath, timeout, stop);
        },
        [](threads::Result<void>&) {});
}

void Runner::stop()
{
    if (!running_)
        return;
    running_ = false;
    ++gen_;
    worker_.cancel();   // inga mellanbesked efteråt, och loopens token stoppas
    waker_.wake();
    worker_.wait();     // I/O-tråden har lämnat loopen
    if (listener_) {
        listener_->reset();   // ett jobb som aldrig började håller den annars
        listener_.reset();
    }
    core_.reset();
}

void Runner::deliver()
{
    if (!core_)
        return;
    const std::weak_ptr<char> liv = life_;
    const std::uint64_t       gen = gen_;
    bool                      mer = false;
    std::vector<Event>        händelser = core_->take(mer);
    // En KOPIA: en handler som startar om sitt objekt byter `dispatch_`.
    const std::function<void(Event&)> dispatch = dispatch_;
    for (Event& e : händelser) {
        dispatch(e);
        if (liv.expired() || gen != gen_)
            return;   // ägaren revs eller stoppades i handlern
    }
    if (mer) {
        std::stop_token t;
        {
            std::lock_guard<std::mutex> l(m_);
            t = token_;
        }
        worker_.post(t, [this] { deliver(); });
    }
}

} // namespace glaze::ipc::detail

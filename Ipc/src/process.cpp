// Processen — fasaden. OS-lagret står i process_sys.h; väntan sker i en egen
// tråd (`Pool{1}` + en `Worker`, trådpaketets form för en långlivad
// blockering), och slutet levereras som Workerns fortsättning i objektets
// kontext — aldrig efter objektet, aldrig för en avbruten körning.

#include <condition_variable>
#include <mutex>
#include <string>

#include <glaze_threads/pool.h>
#include <glaze_threads/worker.h>

#include "glaze_ipc/process.h"
#include "process_sys.h"

namespace glaze::ipc {

// MEDLEMSORDNINGEN ÄR RIVNINGSORDNINGEN (omvänd): workern dör först och väntar
// in väntaren — som återvänder, för ~Process har dödat kedjan —, sedan poolen,
// sist barnet (handtagen, zombien).
struct Process::Impl {
    sys::ChildPtr child;

    mutable std::mutex      m;
    std::condition_variable cv;
    bool                    running = false;   // startad och inte avslutad
    bool                    exited  = false;   // väntaren har svarat
    int                     code    = -1;
    std::string             notice;
    std::int64_t            pid = 0;

    threads::Pool   pool{1};
    threads::Worker worker;

    explicit Impl(threads::Context& c) : worker(pool, c) {}
};

Process::Process() : Process(threads::defaultContext()) {}

Process::Process(threads::Context& context) : impl_(std::make_unique<Impl>(context)) {}

Process::~Process()
{
    if (impl_->child)
        sys::killTree(*impl_->child);
    // `impl_` rivs nu i medlemsordningen ovan.
}

Result<void> Process::start(const ProcessStartInfo& info)
{
    Impl& p = *impl_;
    {
        std::lock_guard<std::mutex> l(p.m);
        if (p.running)
            return Error{Code::InvalidArgument, "processen kör redan"};
    }
    auto barn = sys::spawn(info);
    if (!barn)
        return barn.failure();

    // Den förra körningens barn: väntaren har svarat (annars vore den
    // `running`) — det släpps nu, med sin zombie.
    p.child = std::move(*barn);
    {
        std::lock_guard<std::mutex> l(p.m);
        p.running = true;
        p.exited  = false;
        p.code    = -1;
        p.notice.clear();
        p.pid = sys::processId(*p.child);
    }
    sys::Child* c = p.child.get();
    p.worker.run(
        [&p, c](std::stop_token) {
            std::string notis;
            const int   kod = sys::waitExit(*c, notis);
            {
                std::lock_guard<std::mutex> l(p.m);
                p.exited = true;
                p.code   = kod;
                p.notice = std::move(notis);
            }
            p.cv.notify_all();
            return kod;
        },
        [this](threads::Result<int>&) {
            ExitArgs args;
            {
                std::lock_guard<std::mutex> l(impl_->m);
                impl_->running = false;
                args.exitCode  = impl_->code;
                args.notice    = impl_->notice;
            }
            if (onExit)
                onExit(*this, args);
        });
    return {};
}

bool Process::isRunning() const
{
    std::lock_guard<std::mutex> l(impl_->m);
    return impl_->running && !impl_->exited;
}

int Process::exitCode() const
{
    std::lock_guard<std::mutex> l(impl_->m);
    return impl_->exited ? impl_->code : -1;
}

std::int64_t Process::processId() const
{
    std::lock_guard<std::mutex> l(impl_->m);
    return impl_->pid;
}

void Process::kill()
{
    Impl& p = *impl_;
    {
        std::lock_guard<std::mutex> l(p.m);
        if (!p.running || p.exited)
            return;
    }
    if (p.child)
        sys::killTree(*p.child);
}

Result<int> Process::waitForExit(std::chrono::milliseconds timeout)
{
    Impl&                        p = *impl_;
    std::unique_lock<std::mutex> l(p.m);
    if (!p.running && !p.exited)
        return Error{Code::Closed, "processen är inte startad"};
    const auto klar = [&] { return p.exited; };
    if (timeout == std::chrono::milliseconds::max())
        p.cv.wait(l, klar);
    else if (!p.cv.wait_for(l, timeout, klar))
        return Error{Code::Timeout, "processen avslutades inte inom tidsgränsen"};
    return p.code;
}

} // namespace glaze::ipc

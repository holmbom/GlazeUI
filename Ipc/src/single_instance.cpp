// En instans — tävlingen när två startar samtidigt:
//
//   1. Lyssna (`openListener`): Windows den första pipe-instansen
//      (FILE_FLAG_FIRST_PIPE_INSTANCE), POSIX låset (`flock`). Lyckas det är
//      den här PRIMÄR.
//   2. Namnet är upptaget: anslut, skicka hello och argumenten, läs hello och
//      kvittensen — SEKUNDÄR.
//   3. Den primära försvann eller är mitt i sin start (NotFound, Timeout):
//      vänta med backoff och börja om, inom tidsgränsen.

#include <algorithm>
#include <filesystem>
#include <thread>

#include "channel_runner.h"
#include "frame.h"
#include "glaze_ipc/channel.h"
#include "glaze_ipc/single_instance.h"

namespace glaze::ipc {

struct SingleInstance::Impl {
    Impl(std::string n, threads::Context& c) : name(std::move(n)), runner(c) {}
    std::string    name;
    detail::Runner runner;
};

SingleInstance::SingleInstance(std::string name)
    : SingleInstance(std::move(name), threads::defaultContext())
{}

SingleInstance::SingleInstance(std::string name, threads::Context& context)
    : impl_(std::make_unique<Impl>(std::move(name), context))
{}

SingleInstance::~SingleInstance() = default;

Result<Role> SingleInstance::claim(const std::vector<std::string>& arguments,
                                   std::chrono::milliseconds timeout)
{
    if (impl_->runner.running())
        return Role::Primary;
    if (!isValidName(impl_->name))
        return detail::invalidNameError(impl_->name);
    auto väg = sys::channelPath(impl_->name);
    if (!väg)
        return väg.failure();

    std::error_code     ec;
    const auto          kat = std::filesystem::current_path(ec).u8string();
    frame::Arguments    paket{arguments, std::string(kat.begin(), kat.end())};
    const std::string   ut = frame::hello() + frame::encode(frame::encodeArguments(paket));
    if (ut.size() > ChannelOptions{}.maxMessage)
        return Error{Code::InvalidArgument, "argumenten är för stora för kanalen"};

    const auto slut = detail::deadlineAfter(timeout);
    auto       paus = detail::kBackoffStart;
    for (;;) {
        // ---- 1. primär?
        auto lyssnare = sys::openListener(*väg);
        if (lyssnare) {
            ChannelOptions o;
            o.maxConnections = kMaxConnectionsLimit;
            impl_->runner.start(detail::Mode::SingleInstance, o, std::move(*lyssnare), {}, {},
                                [this](detail::Event& e) {
                                    if (e.kind != detail::EventKind::Arguments)
                                        return;
                                    ArgumentsArgs a{std::move(e.arguments.arguments),
                                                    std::move(e.arguments.workingDirectory),
                                                    e.pid};
                                    if (onArguments)
                                        onArguments(*this, a);
                                });
            return Role::Primary;
        }
        if (lyssnare.code() != Code::AddressInUse)
            return lyssnare.failure();

        // ---- 2. sekundär
        Error fel;
        auto  s = sys::connectOnce(*väg);
        if (s) {
            // Framme: tidsgränsen gällde att NÅ den första. Kvittensen kommer
            // från dess I/O-tråd och får hälsningens tid också när tidsgränsen
            // är kort (0 = ett försök) — annars hade argumenten kunnat komma
            // fram utan att den här fick veta det.
            const auto svarsslut =
                std::max(slut, detail::Clock::now() + detail::kHandshakeTimeout);
            auto skrivet = sys::writeAll(**s, ut, svarsslut);
            if (!skrivet)
                return skrivet.failure();
            frame::Reader            läsare(ChannelOptions{}.maxMessage);
            std::vector<std::string> svar;
            for (;;) {
                auto bit = sys::readSome(**s, svarsslut);
                if (!bit)
                    return bit.failure().code == Code::Timeout
                               ? Error{Code::Timeout, "den första instansen kvitterade inte"}
                               : bit.failure();
                if (bit->empty())
                    return Error{Code::Closed, "den första instansen stängde utan kvittens"};
                if (auto ok = läsare.feed(*bit, svar); !ok)
                    return ok.failure();
                if (!svar.empty()) {
                    if (svar.front() != frame::kAck)
                        return Error{Code::Protocol, "den första instansen svarade fel"};
                    sys::allowForeground(sys::peerProcessId(**s));
                    return Role::Secondary;
                }
            }
        }
        fel = s.failure();
        // ---- 3. igen?
        const bool igen = detail::retriesConnect(fel.code) && detail::Clock::now() + paus < slut;
        if (!igen)
            return fel.code == Code::NotFound
                       ? Error{Code::Timeout, "ingen instans blev primär inom tidsgränsen"}
                       : fel;
        std::this_thread::sleep_for(paus);
        paus = std::min(paus * 2, detail::kBackoffMax);
    }
}

} // namespace glaze::ipc

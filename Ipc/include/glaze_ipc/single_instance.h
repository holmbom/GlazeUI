#pragma once
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <glaze_threads/context.h>

#include "glaze_ipc/error.h"

// EN INSTANS — den första som startar blir den PRIMÄRA; en andra lämnar sina
// argument och sin arbetskatalog till den och avslutar (öppna en fil i det
// program som redan kör):
//
//     int main(int argc, char** argv)
//     {
//         StartWindow win;
//         glaze::ipc::SingleInstance en("minapp");
//         en.onArguments = [&](glaze::ipc::SingleInstance&, glaze::ipc::ArgumentsArgs& e) {
//             win.öppna(e.arguments, e.workingDirectory);   // INDATA
//         };
//         auto r = en.claim(glaze::ipc::arguments(argc, argv));
//         if (r && *r == glaze::ipc::Role::Secondary)
//             return 0;                                   // den första tog över
//         return win.run();
//     }
//
// `claim` anropas i `main` FÖRE pumpen. Tidsgränsen gäller att bli primär
// eller nå den primära; när den är nådd väntas kvittensen ut i högst 2 s till,
// så att argumenten aldrig kommer fram utan att den andra vet det.
// Den primära kvitterar från sin I/O-tråd efter valideringen — också innan
// pumpen startat —, och `onArguments` kommer i kontexten när den kör (sätt
// handlern före `claim`). Den andra ger den primära rätt att ta förgrunden
// (Windows) innan den avslutar. Kanalen är en vanlig glaze-ipc-kanal med
// samma säkerhet (channel.h); på Linux är den per användare, inte per session.

namespace glaze::ipc {

enum class Role { Primary, Secondary };

struct ArgumentsArgs {
    std::vector<std::string> arguments;          // den andras, utan programnamnet
    std::string              workingDirectory;   // relativa sökvägar avser den
    std::int64_t             processId = 0;      // den andras
};

class SingleInstance {
public:
    explicit SingleInstance(std::string name);
    SingleInstance(std::string name, threads::Context& context);
    ~SingleInstance();
    SingleInstance(const SingleInstance&)            = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;

    // Primary = den här lyssnar nu; Secondary = argumenten är kvitterade av
    // den primära — avsluta. Fel: InvalidArgument (namnet), Timeout (den
    // primära svarade inte), Refused/Permission (en annan användare, eller en
    // primär på en HÖGRE integritetsnivå — en upphöjd når en vanlig).
    Result<Role> claim(const std::vector<std::string>& arguments,
                       std::chrono::milliseconds timeout = std::chrono::seconds{5});

    // I den primära, i kontexten — också med en tom lista.
    std::function<void(SingleInstance&, ArgumentsArgs&)> onArguments;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace glaze::ipc

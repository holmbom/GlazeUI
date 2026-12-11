#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "glaze_ipc/error.h"

// INTERN — formatet på ledningen, ren std (grindat i ipc_gate F).
//
//   hello  8 byte: 'G' 'L' 'Z' 'I', u16 LE version (1), u16 0 (reserverat)
//   ram    u32 LE längd + så många byte (noll är tillåtet)
//
// Båda sidor skickar sitt hello direkt. Längden jämförs mot taket INNAN något
// allokeras; ett för stort meddelande, fel magi, fel version eller reserverade
// bitar som inte är noll stänger förbindelsen (`Code::Protocol`).

namespace glaze::ipc::frame {

constexpr std::size_t   kHelloSize = 8;
constexpr std::uint16_t kVersion   = 1;
constexpr std::size_t   kLengthSize = 4;

std::string  hello();
std::string  encode(std::string_view data);   // längd + data

// Läsaren: hello först, sedan ramar. `feed` lägger det som blev hela
// meddelanden i `out`; ett fel betyder att förbindelsen ska stängas.
class Reader {
public:
    explicit Reader(std::size_t maxMessage) : max_(maxMessage) {}
    Result<void> feed(std::string_view bytes, std::vector<std::string>& out);
    bool         helloSeen() const { return helloSeen_; }
    std::size_t  buffered() const { return buf_.size(); }

private:
    std::size_t max_;
    bool        helloSeen_ = false;
    std::string buf_;
};

// EN INSTANS — den andras argument och arbetskatalog till den första:
//   u32 version (1) · u32 cwd-längd · cwd · u32 antal (≤ kMaxArguments) ·
//   per argument u32 längd + byte. Ingen NUL, ingenting kvar efter slutet.
constexpr std::uint32_t kMaxArguments = 4096;
struct Arguments {
    std::vector<std::string> arguments;
    std::string              workingDirectory;
};
std::string         encodeArguments(const Arguments& a);
Result<Arguments>   decodeArguments(std::string_view data);

// Den första instansens kvittens, när argumenten är mottagna och giltiga.
inline constexpr std::string_view kAck = "GLZI-ACK";

} // namespace glaze::ipc::frame

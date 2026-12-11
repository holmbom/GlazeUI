// Formatet på ledningen — se frame.h.

#include "frame.h"

namespace glaze::ipc::frame {
namespace {

constexpr char kMagic[4] = {'G', 'L', 'Z', 'I'};
constexpr int  kBitsPerByte = 8;

void putU32(std::string& s, std::uint32_t v)
{
    for (std::size_t i = 0; i < kLengthSize; ++i)
        s += static_cast<char>((v >> (kBitsPerByte * i)) & 0xFFu);
}

std::uint32_t getU32(std::string_view s, std::size_t at)
{
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < kLengthSize; ++i)
        v |= static_cast<std::uint32_t>(static_cast<unsigned char>(s[at + i]))
             << (kBitsPerByte * i);
    return v;
}

Error protocol(const std::string& vad)
{
    return Error{Code::Protocol, vad};
}

} // namespace

std::string hello()
{
    std::string s(kMagic, sizeof kMagic);
    s += static_cast<char>(kVersion & 0xFFu);
    s += static_cast<char>((kVersion >> kBitsPerByte) & 0xFFu);
    s += '\0';
    s += '\0';
    return s;
}

std::string encode(std::string_view data)
{
    std::string s;
    s.reserve(kLengthSize + data.size());
    putU32(s, static_cast<std::uint32_t>(data.size()));
    s.append(data);
    return s;
}

Result<void> Reader::feed(std::string_view bytes, std::vector<std::string>& out)
{
    buf_.append(bytes);
    std::size_t i = 0;
    if (!helloSeen_) {
        if (buf_.size() < kHelloSize)
            return {};
        if (buf_.compare(0, sizeof kMagic, std::string_view(kMagic, sizeof kMagic)) != 0)
            return protocol("motparten är inte en glaze-ipc-kanal (fel magi)");
        const unsigned v = static_cast<unsigned char>(buf_[4]) |
                           (static_cast<unsigned>(static_cast<unsigned char>(buf_[5]))
                            << kBitsPerByte);
        if (v != kVersion)
            return protocol("motparten talar version " + std::to_string(v) + ", vi " +
                            std::to_string(kVersion));
        if (buf_[6] != '\0' || buf_[7] != '\0')
            return protocol("reserverade bitar i hello är satta");
        helloSeen_ = true;
        i          = kHelloSize;
    }
    while (buf_.size() - i >= kLengthSize) {
        const std::uint32_t n = getU32(buf_, i);
        if (n > max_)
            return protocol("ett meddelande på " + std::to_string(n) + " byte, taket är " +
                            std::to_string(max_));
        if (buf_.size() - i - kLengthSize < n)
            break;
        out.emplace_back(buf_, i + kLengthSize, n);
        i += kLengthSize + n;
    }
    buf_.erase(0, i);
    return {};
}

std::string encodeArguments(const Arguments& a)
{
    std::string s;
    putU32(s, kVersion);
    putU32(s, static_cast<std::uint32_t>(a.workingDirectory.size()));
    s += a.workingDirectory;
    putU32(s, static_cast<std::uint32_t>(a.arguments.size()));
    for (const std::string& x : a.arguments) {
        putU32(s, static_cast<std::uint32_t>(x.size()));
        s += x;
    }
    return s;
}

Result<Arguments> decodeArguments(std::string_view d)
{
    std::size_t i    = 0;
    auto        u32  = [&](std::uint32_t& v) {
        if (d.size() - i < kLengthSize)
            return false;
        v = getU32(d, i);
        i += kLengthSize;
        return true;
    };
    auto str = [&](std::string& ut) {
        std::uint32_t n = 0;
        if (!u32(n) || d.size() - i < n)
            return false;
        ut.assign(d.substr(i, n));
        i += n;
        return ut.find('\0') == std::string::npos;
    };
    std::uint32_t version = 0, antal = 0;
    Arguments     a;
    if (!u32(version) || version != kVersion)
        return protocol("argumentpaketets version");
    if (!str(a.workingDirectory))
        return protocol("argumentpaketets arbetskatalog");
    if (!u32(antal) || antal > kMaxArguments)
        return protocol("argumentpaketets antal");
    a.arguments.resize(antal);
    for (std::string& x : a.arguments)
        if (!str(x))
            return protocol("ett argument i paketet");
    if (i != d.size())
        return protocol("skräp efter argumentpaketet");
    return a;
}

} // namespace glaze::ipc::frame

// drop.cpp — backend-neutralt: drophandlern, besökens last och
// `text/uri-list` åt båda hållen (gfx/drop.h, src/drop_util.h).

#include "drop_util.h"

#include <array>

namespace gfx {

namespace {

DropHandler g_handler = nullptr;

// De två senaste besöken: det aktuella och det senast släppta, vars Drop
// kan ligga i kön när nästa besök börjar.
struct Visit {
    std::uint32_t id = 0;
    DropPayload   payload;
};
constexpr std::size_t       kVisits = 2;
std::array<Visit, kVisits>  g_visits;
std::uint32_t               g_nextId = 0;

#ifdef _WIN32
constexpr bool kWindowsForm = true;
#else
constexpr bool kWindowsForm = false;
#endif

constexpr char kHexDigits[] = "0123456789ABCDEF";

// RFC 3986:s oreserverade tecken och avskiljaren — allt annat kodas.
bool unreserved(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' ||
           c == '~' || c == '/';
}

void appendEncoded(std::string& out, std::string_view s)
{
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (unreserved(c)) {
            out += ch;
        } else {
            out += '%';
            out += kHexDigits[c >> 4];
            out += kHexDigits[c & 0x0F];
        }
    }
}

int hexValue(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

// Procentkodningen tillbaka; false för en ofullständig eller ogiltig följd.
// Annat — också rå UTF-8 — släpps igenom.
bool decode(std::string_view s, std::string& out)
{
    out.clear();
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '%') {
            out += s[i];
            continue;
        }
        if (i + 2 >= s.size())
            return false;
        const int hi = hexValue(s[i + 1]);
        const int lo = hexValue(s[i + 2]);
        if (hi < 0 || lo < 0)
            return false;
        out += static_cast<char>((hi << 4) | lo);
        i += 2;
    }
    return true;
}

bool equalsNoCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z')
            x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z')
            y = static_cast<char>(y - 'A' + 'a');
        if (x != y)
            return false;
    }
    return true;
}

bool isDriveLetter(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

// `C:` i början av en sökväg.
bool startsWithDrive(std::string_view p)
{
    return p.size() >= 2 && isDriveLetter(p[0]) && p[1] == ':';
}

// En rad i listan som sökväg; false när raden inte är en lokal fil.
bool pathFromUri(std::string_view uri, bool windowsForm, std::string& out)
{
    constexpr std::string_view kScheme = "file:";
    if (uri.size() < kScheme.size() ||
        !equalsNoCase(uri.substr(0, kScheme.size()), kScheme))
        return false;
    std::string_view rest = uri.substr(kScheme.size());

    std::string_view host;
    if (rest.size() >= 2 && rest[0] == '/' && rest[1] == '/') {
        rest = rest.substr(2);
        const std::size_t slash = rest.find('/');
        host = rest.substr(0, slash);
        rest = slash == std::string_view::npos ? std::string_view{}
                                               : rest.substr(slash);
    }
    if (rest.empty() || rest[0] != '/')
        return false;

    std::string värd, väg;
    if (!decode(host, värd) || !decode(rest, väg))
        return false;
    const bool lokal = värd.empty() || equalsNoCase(värd, "localhost");

    if (!windowsForm) {
        if (!lokal)
            return false;
        out = std::move(väg);
        return true;
    }

    // Windows: `/C:/…` → `C:\…`, värden → `\\värd\…`.
    std::string w;
    if (lokal) {
        std::string_view v = väg;
        v.remove_prefix(1);   // det inledande snedstrecket
        if (!startsWithDrive(v))
            return false;
        w.assign(v);
    } else {
        w = "\\\\";
        w += värd;
        w += väg;
    }
    for (char& c : w)
        if (c == '/')
            c = '\\';
    out = std::move(w);
    return true;
}

} // namespace

// ================================================================ FASADEN

void setDropHandler(DropHandler handler)
{
    g_handler = handler;
}

bool dropPayload(std::uint32_t dropId, DropPayload& out)
{
    if (dropId == 0)
        return false;
    for (const Visit& v : g_visits)
        if (v.id == dropId) {
            out = v.payload;
            return true;
        }
    return false;
}

std::string fileUriList(const std::vector<std::string>& utf8Paths)
{
    return drop::uriListFromPaths(utf8Paths, kWindowsForm);
}

std::vector<std::string> filesFromUriList(std::string_view uriList)
{
    return drop::pathsFromUriList(uriList, kWindowsForm);
}

// ================================================================ INTERNT

namespace drop {

std::uint32_t nextId()
{
    if (++g_nextId == 0)
        ++g_nextId;
    return g_nextId;
}

void publish(std::uint32_t id, DropPayload payload)
{
    // Samma besök ersätts på sin plats; ett nytt tar det äldsta.
    Visit* plats = nullptr;
    for (Visit& v : g_visits)
        if (v.id == id)
            plats = &v;
    if (!plats) {
        plats = &g_visits[0];
        for (Visit& v : g_visits)
            if (v.id < plats->id)   // id:n växer — det minsta är äldst
                plats = &v;
    }
    plats->id      = id;
    plats->payload = std::move(payload);
}

std::uint8_t dispatch(const Event& e)
{
    return g_handler ? g_handler(e) : std::uint8_t{0};
}

std::string uriFromPath(std::string_view p, bool windowsForm)
{
    std::string out = "file://";
    if (!windowsForm) {
        appendEncoded(out, p);
        return out;
    }
    std::string v(p);
    for (char& c : v)
        if (c == '\\')
            c = '/';
    if (v.size() >= 2 && v[0] == '/' && v[1] == '/') {
        // \\server\resurs\… → file://server/resurs/…
        std::string_view rest = std::string_view(v).substr(2);
        const std::size_t slash = rest.find('/');
        appendEncoded(out, rest.substr(0, slash));
        if (slash != std::string_view::npos)
            appendEncoded(out, rest.substr(slash));
        return out;
    }
    // C:/… → file:///C:/… — kolonet efter enhetsbokstaven står kvar.
    out += '/';
    if (startsWithDrive(v)) {
        out += v[0];
        out += ':';
        appendEncoded(out, std::string_view(v).substr(2));
    } else {
        appendEncoded(out, v);
    }
    return out;
}

std::string uriListFromPaths(const std::vector<std::string>& utf8Paths,
                             bool windowsForm)
{
    std::string out;
    for (const std::string& p : utf8Paths) {
        if (p.empty())
            continue;
        out += uriFromPath(p, windowsForm);
        out += "\r\n";
    }
    return out;
}

std::vector<std::string> pathsFromUriList(std::string_view list,
                                          bool windowsForm)
{
    std::vector<std::string> ut;
    std::size_t start = 0;
    while (start <= list.size()) {
        std::size_t slut = list.find('\n', start);
        if (slut == std::string_view::npos)
            slut = list.size();
        std::string_view rad = list.substr(start, slut - start);
        if (!rad.empty() && rad.back() == '\r')
            rad.remove_suffix(1);
        if (!rad.empty() && rad[0] != '#') {
            std::string väg;
            if (pathFromUri(rad, windowsForm, väg))
                ut.push_back(std::move(väg));
        }
        start = slut + 1;
    }
    return ut;
}

} // namespace drop

} // namespace gfx

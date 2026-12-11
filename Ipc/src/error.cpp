// glaze_ipc — paketets felkategori. Texterna är den GENERISKA beskrivningen
// av en kod; det specifika (vilket program, vilken kanal, vilket systemfel)
// bärs av `Error::message`.

#include <string>

#include "glaze_ipc/error.h"

namespace glaze::ipc {
namespace {

class Kategori final : public std::error_category {
public:
    const char* name() const noexcept override { return "glaze::ipc"; }

    std::string message(int kod) const override
    {
        switch (static_cast<Code>(kod)) {
        case Code::Ok:              return "inget fel";
        case Code::InvalidArgument: return "ogiltigt argument";
        case Code::NotFound:        return "finns inte";
        case Code::AddressInUse:    return "namnet är upptaget";
        case Code::Refused:         return "motparten nekade";
        case Code::Closed:          return "förbindelsen är stängd";
        case Code::Protocol:        return "motparten följde inte formatet";
        case Code::Timeout:         return "tidsgränsen passerades";
        case Code::Overflow:        return "kön är full";
        case Code::Permission:      return "operativsystemet nekade";
        case Code::Failed:          return "systemfel";
        }
        return "okänd glaze::ipc-kod " + std::to_string(kod);
    }
};

} // namespace

const std::error_category& category()
{
    static const Kategori kategori;
    return kategori;
}

std::error_code make_error_code(Code c)
{
    return {static_cast<int>(c), category()};
}

} // namespace glaze::ipc

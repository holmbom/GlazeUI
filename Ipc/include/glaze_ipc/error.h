#pragma once
#include <system_error>

#include <glaze_threads/result.h>

// glaze_ipc — FELEN.
//
// Varje anrop svarar med ett `Result<T>` — samma typ som `glaze::threads`
// levererar till en fortsättning. Ett fel är ALDRIG tyst: en kod ur `Code`
// (vad — jämförbar) plus en text (var och varför, med systemets egen
// felbeskrivning och felnummer — för loggen):
//
//     auto r = server.listen("minapp");
//     if (!r && r.code() == glaze::ipc::Code::AddressInUse) …
//
// Avbrytning är trådpaketets `glaze::threads::Code::Cancelled`, som i resten
// av sidopaketen.

namespace glaze::ipc {

enum class Code {
    Ok = 0,
    InvalidArgument,   // ogiltigt namn, program, argument eller storlek
    NotFound,          // programmet eller kanalen finns inte
    AddressInUse,      // kanalens namn är upptaget
    Refused,           // motparten nekade, eller den är inte vår användare
    Closed,            // förbindelsen är stängd
    Protocol,          // motparten skickade något som inte följer formatet
    Timeout,           // tidsgränsen passerades
    Overflow,          // en kö är full — meddelandet köades inte
    Permission,        // OS:et nekade (rättigheter, policy)
    Failed,            // övrigt systemfel — texten säger vad
};

const std::error_category& category();
std::error_code make_error_code(Code c);

} // namespace glaze::ipc

template <>
struct std::is_error_code_enum<glaze::ipc::Code> : std::true_type {};

namespace glaze::ipc {

template <class T>
using Result = threads::Result<T>;
using Error  = threads::Error;

} // namespace glaze::ipc

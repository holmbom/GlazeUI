// x11_drop.cpp — SLÄPPMÅLET på X11: XDND version 5 (freedesktop.org) för ett
// drag från ett annat program (gfx/drop.h).
//
// Fönstren bär `XdndAware` (x11_window.cpp). Källan skickar XdndEnter,
// XdndPosition, XdndLeave och XdndDrop som klientmeddelanden; vi levererar
// dem SYNKRONT genom drophandlern i `translate` och svarar ALLTID — en
// XdndStatus för varje position (också nej, också till ett okänt fönster)
// och en XdndFinished för varje drop — annars väntar källan.
//
// Före släppet känner vi bara FORMATEN (typlistan): lasten publiceras
// OFULLSTÄNDIG, och värdena läses ur XdndSelection vid släppet med
// släppets tidsstämpel (`readSelection`).

#include <X11/Xatom.h>

#include "../drop_util.h"
#include "x11_backend.h"

namespace gfx {

namespace {

// XdndEnter: bit 0 i l[1] = fler än tre typer (läs XdndTypeList), versionen
// i de översta åtta bitarna.
constexpr long kMoreTypes    = 1;
constexpr int  kVersionShift = 24;
// XdndStatus: bit 0 = målet tar emot, bit 1 = skicka varje position (en
// tom rektangel — vi vill ha alla).
constexpr long kStatusAccept   = 1;
constexpr long kStatusAllMoves = 2;
// XdndFinished (version 5): bit 0 = släppet togs emot.
constexpr long kFinishedAccepted = 1;
// Positionen i XdndPosition: x i de övre 16 bitarna, y i de nedre.
constexpr int  kCoordShift = 16;
constexpr long kCoordMask  = 0xFFFF;
// En källa före version 2 bär ingen åtgärd — då är det en kopia.
constexpr int kActionSinceVersion = 2;
// XdndEnter bär upp till tre typer i l[2]–l[4].
constexpr int kFirstType = 2;
constexpr int kLastType  = 4;
// Klientmeddelanden och atomlistor är 32-bitarsformat.
constexpr int kFormat32 = 32;
// XdndTypeList läses i 32-bitarsenheter — långt mer än en källa erbjuder.
constexpr long kMaxTypeWords = 1024;

} // namespace

// Svaret till källan `to` från vårt fönster `from` (det källan skickade till).
void X11Display::xdndSend(::Window to, ::Window from, Atom type, long l1,
                          long l2, long l3, long l4)
{
    XEvent ev{};
    ev.xclient.type         = ClientMessage;
    ev.xclient.display      = dpy_;
    ev.xclient.window       = to;
    ev.xclient.message_type = type;
    ev.xclient.format       = kFormat32;
    ev.xclient.data.l[0]    = static_cast<long>(from);
    ev.xclient.data.l[1]    = l1;
    ev.xclient.data.l[2]    = l2;
    ev.xclient.data.l[3]    = l3;
    ev.xclient.data.l[4]    = l4;
    XSendEvent(dpy_, to, kX11False, NoEventMask, &ev);
    XFlush(dpy_);
}

bool X11Display::xdndMessage(const XClientMessageEvent& m)
{
    const Atom t = m.message_type;
    if (t == aXdndEnter_)
        xdndEnter(m);
    else if (t == aXdndPosition_)
        xdndPosition(m);
    else if (t == aXdndLeave_)
        xdndLeave(m);
    else if (t == aXdndDrop_)
        xdndDrop(m);
    else
        return false;
    return true;
}

void X11Display::xdndEnter(const XClientMessageEvent& m)
{
    // Ett besök vars leave aldrig kom avslutas — med ett leave till sitt
    // fönster, som kan vara ett annat än nästa inträdes.
    if (xdnd_.win && xdnd_.entered) {
        Event e;
        e.type     = EventType::DragLeave;
        e.windowId = xdnd_.win->id();
        e.dropId   = xdnd_.id;
        drop::dispatch(e);
    }
    xdnd_         = XdndVisit{};
    xdnd_.source  = static_cast<::Window>(m.data.l[0]);
    xdnd_.win     = windowFor(m.window);
    xdnd_.version = static_cast<int>(static_cast<unsigned long>(m.data.l[1]) >>
                                     kVersionShift);
    xdnd_.id      = drop::nextId();

    // Typerna: tre i meddelandet, annars källans XdndTypeList.
    std::vector<Atom> typer;
    if (m.data.l[1] & kMoreTypes) {
        Atom           typ  = 0;
        int            fmt  = 0;
        unsigned long  n    = 0, efter = 0;
        unsigned char* data = nullptr;
        if (XGetWindowProperty(dpy_, xdnd_.source, aXdndTypeList_, 0,
                               kMaxTypeWords, kX11False, XA_ATOM, &typ, &fmt,
                               &n, &efter, &data) == Success &&
            data && fmt == kFormat32) {
            const auto* a = reinterpret_cast<const Atom*>(data);
            typer.assign(a, a + n);
        }
        if (data)
            XFree(data);
    } else {
        for (int i = kFirstType; i <= kLastType; ++i)
            if (m.data.l[i])
                typer.push_back(static_cast<Atom>(m.data.l[i]));
    }

    DropPayload p;
    for (Atom a : typer)
        if (a == aUriList_)
            xdnd_.uriList = a;
    // Textens form: UTF-8 först.
    for (Atom föredragen : {aTextPlainUtf8_, aUtf8_, aTextPlain_})
        for (Atom a : typer)
            if (!xdnd_.text && a == föredragen)
                xdnd_.text = a;
    if (xdnd_.uriList)
        p.formats.emplace_back(kMimeUriList, std::string{});
    if (xdnd_.text)
        p.formats.emplace_back(kMimeText, std::string{});
    drop::publish(xdnd_.id, std::move(p));
}

void X11Display::xdndPosition(const XClientMessageEvent& m)
{
    const auto källa = static_cast<::Window>(m.data.l[0]);
    // Ett okänt besök eller fönster får ändå ett svar: nej.
    if (källa != xdnd_.source || !xdnd_.win || xdnd_.id == 0) {
        xdndSend(källa, m.window, aXdndStatus_, kStatusAllMoves, 0, 0,
                 kX11None);
        return;
    }
    const int rx = static_cast<int>((m.data.l[2] >> kCoordShift) & kCoordMask);
    const int ry = static_cast<int>(m.data.l[2] & kCoordMask);
    int      wx = 0, wy = 0;
    ::Window barn = 0;
    XTranslateCoordinates(dpy_, root_, xdnd_.win->xwindow(), rx, ry, &wx, &wy,
                          &barn);
    // Klientens px — storleksmarginalen dras av som i varje pekarväg.
    xdnd_.x = static_cast<float>(wx - xdnd_.win->frameMargin());
    xdnd_.y = static_cast<float>(wy - xdnd_.win->frameMargin());

    // Källans åtgärd; Copy erbjuds alltid (specen tillåter målet att välja
    // XdndActionCopy).
    std::uint8_t mask = kDropCopy;
    if (xdnd_.version >= kActionSinceVersion) {
        const auto åtgärd = static_cast<Atom>(m.data.l[4]);
        if (åtgärd != aXdndActionCopy_ && åtgärd != static_cast<Atom>(kX11None))
            mask |= kDropMove;   // Move eller Link — glaze tar bara Copy
    }
    const bool format = xdnd_.uriList || xdnd_.text;

    // XdndEnter bär ingen position, så det FÖRSTA beskedet med en punkt är
    // inträdet, och resten rörelser.
    Event e;
    e.type        = xdnd_.entered ? EventType::DragOver : EventType::DragEnter;
    e.windowId    = xdnd_.win->id();
    e.mouseX      = xdnd_.x;
    e.mouseY      = xdnd_.y;
    e.dropId      = xdnd_.id;
    e.dropActions = format ? mask : 0;
    xdnd_.entered = true;
    const std::uint8_t svar = drop::dispatch(e);
    // `dispatch` kan ha kört appens kod som stängde fönstret.
    xdnd_.reply = xdnd_.win ? (svar & kDropCopy) : 0;
    if (xdnd_.reply)
        xdndSend(källa, m.window, aXdndStatus_, kStatusAccept | kStatusAllMoves,
                 0, 0, static_cast<long>(aXdndActionCopy_));
    else
        xdndSend(källa, m.window, aXdndStatus_, kStatusAllMoves, 0, 0,
                 kX11None);
}

void X11Display::xdndLeave(const XClientMessageEvent& m)
{
    if (static_cast<::Window>(m.data.l[0]) != xdnd_.source)
        return;
    if (xdnd_.win && xdnd_.entered) {
        Event e;
        e.type     = EventType::DragLeave;
        e.windowId = xdnd_.win->id();
        e.dropId   = xdnd_.id;
        drop::dispatch(e);
    }
    xdnd_ = XdndVisit{};
}

void X11Display::xdndDrop(const XClientMessageEvent& m)
{
    const auto källa = static_cast<::Window>(m.data.l[0]);
    const bool tar   = källa == xdnd_.source && xdnd_.win && xdnd_.reply;
    if (tar) {
        // VÄRDENA nu, med släppets tidsstämpel.
        const auto tid = static_cast<Time>(m.data.l[2]);
        DropPayload p;
        p.complete = true;
        if (xdnd_.uriList)
            p.formats.emplace_back(kMimeUriList,
                                   readSelection(aXdndSelection_, xdnd_.uriList, tid));
        if (xdnd_.text)
            p.formats.emplace_back(kMimeText,
                                   readSelection(aXdndSelection_, xdnd_.text, tid));
        drop::publish(xdnd_.id, std::move(p));
    }
    if (källa == xdnd_.source && xdnd_.win) {
        Event e;
        e.type        = EventType::Drop;
        e.windowId    = xdnd_.win->id();
        e.mouseX      = xdnd_.x;
        e.mouseY      = xdnd_.y;
        e.dropId      = xdnd_.id;
        e.dropActions = tar ? kDropCopy : 0;
        pushEvent(e);
    }
    // ALLTID ett besked, också vid nej — källan väntar på det.
    xdndSend(källa, m.window, aXdndFinished_, tar ? kFinishedAccepted : 0,
             tar ? static_cast<long>(aXdndActionCopy_) : kX11None, 0, 0);
    xdnd_ = XdndVisit{};
}

} // namespace gfx

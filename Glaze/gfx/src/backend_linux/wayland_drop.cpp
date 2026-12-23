// wayland_drop.cpp — SLÄPPMÅLET på Wayland: wl_data_device som mål för ett
// drag från ett annat program (gfx/drop.h).
//
// Lyssnarna (wayland_display.cpp) PARKERAR enter, motion, leave och drop i
// `dndQueue_`, och `flushPendingDnd` levererar dem i pumpen — prepoll med
// läslåset släppt, och postpoll — genom drophandlern. Svaret går tillbaka
// till kompositören med `wl_data_offer_accept` och `set_actions`.
//
// Före släppet känner vi bara FORMATEN (offrets mime-typer): lasten
// publiceras OFULLSTÄNDIG, och värdena läses genom ett rör vid släppet
// (`readOffer`), varefter Drop köas och kompositören får `finish`. En leave
// efter ett drop (kompositörens) hör till samma besök och sväljs.

#include <cmath>
#include <cstring>

#include <unistd.h>

#include "../drop_util.h"
#include "wayland_backend.h"

namespace gfx {

namespace {

// Appens eget drag — typen säger bara att det är vårt; lasten är tom.
constexpr const char* kMimeAppDrag = "application/x-glazeui-window-drag";

OfferData* offerData(wl_data_offer* offer)
{
    return offer ? static_cast<OfferData*>(wl_data_offer_get_user_data(offer))
                 : nullptr;
}

bool offers(const OfferData* od, const char* mime)
{
    if (!od)
        return false;
    for (const std::string& m : od->mimes)
        if (m == mime)
            return true;
    return false;
}

// Version 3 bär åtgärderna (source_actions, set_actions, finish).
bool hasActions(wl_data_offer* offer)
{
    return wl_data_offer_get_version(offer) >=
           WL_DATA_OFFER_SET_ACTIONS_SINCE_VERSION;
}

} // namespace

// ------------------------------------------------------------ lyssnarna

void WaylandDisplay::dndEnter(std::uint32_t serial, wl_surface* s,
                              wl_fixed_t x, wl_fixed_t y, wl_data_offer* offer)
{
    // Ett besök vars leave aldrig kom avslutas — med ett leave i kön till
    // sitt fönster, som kan vara ett annat än nästa inträdes.
    if (dnd_.id != 0) {
        DndEvent lämna;
        lämna.type = EventType::DragLeave;
        lämna.id   = dnd_.id;
        lämna.win  = dnd_.win;
        lämna.own  = dnd_.own;
        dndQueue_.push_back(lämna);
    }
    dndEndVisit();
    dnd_.offer  = offer;
    dnd_.win    = windowFor(s);
    dnd_.serial = serial;
    dnd_.id     = drop::nextId();
    dnd_.x      = wl_fixed_to_double(x);
    dnd_.y      = wl_fixed_to_double(y);

    // Formaten nu, värdena vid släppet.
    DropPayload p;
    if (const OfferData* od = offerData(offer)) {
        if (offers(od, kMimeUriList)) {
            p.formats.emplace_back(kMimeUriList, std::string{});
            dnd_.mime = kMimeUriList;
        }
        if (!od->mime.empty()) {
            p.formats.emplace_back(kMimeText, std::string{});
            if (dnd_.mime.empty())
                dnd_.mime = od->mime;
        }
    }
    // Ett annat GlazeUI-programs drag bär samma typ — vårt är det bara medan vår
    // källa lever.
    dnd_.own = appDragSource_ && offers(offerData(offer), kMimeAppDrag);
    if (!dnd_.own)
        drop::publish(dnd_.id, std::move(p));

    DndEvent h;
    h.own  = dnd_.own;
    h.type = EventType::DragEnter;
    h.id   = dnd_.id;
    h.win  = dnd_.win;
    h.x    = wl_fixed_to_double(x);
    h.y    = wl_fixed_to_double(y);
    dndQueue_.push_back(h);
}

void WaylandDisplay::dndMotion(wl_fixed_t x, wl_fixed_t y)
{
    if (dnd_.id == 0)
        return;
    dnd_.x = wl_fixed_to_double(x);
    dnd_.y = wl_fixed_to_double(y);
    // Rörelserna i samma omgång slås ihop — bara den sista räknas.
    if (!dndQueue_.empty() && dndQueue_.back().type == EventType::DragOver &&
        dndQueue_.back().id == dnd_.id) {
        dndQueue_.back().x = wl_fixed_to_double(x);
        dndQueue_.back().y = wl_fixed_to_double(y);
        return;
    }
    DndEvent h;
    h.own  = dnd_.own;
    h.type = EventType::DragOver;
    h.id   = dnd_.id;
    h.win  = dnd_.win;
    h.x    = wl_fixed_to_double(x);
    h.y    = wl_fixed_to_double(y);
    dndQueue_.push_back(h);
}

void WaylandDisplay::dndLeave()
{
    if (dnd_.id == 0)
        return;
    DndEvent h;
    h.own  = dnd_.own;
    h.type = EventType::DragLeave;
    h.id   = dnd_.id;
    h.win  = dnd_.win;
    dndQueue_.push_back(h);
}

void WaylandDisplay::dndDrop()
{
    if (dnd_.id == 0)
        return;
    DndEvent h;
    h.own  = dnd_.own;
    h.type = EventType::Drop;
    h.id   = dnd_.id;
    h.win  = dnd_.win;
    h.x  = dnd_.x;   // släppet sker där pekaren senast var
    h.y  = dnd_.y;
    dndQueue_.push_back(h);
}

// ------------------------------------------------------------ leveransen

std::uint8_t WaylandDisplay::dndActions() const
{
    const OfferData* od = offerData(dnd_.offer);
    if (!od || dnd_.mime.empty())
        return 0;
    // En källa före version 3 bär inga åtgärder — då är det en kopia.
    const std::uint32_t src =
        od->sourceActions ? od->sourceActions
                          : WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY;
    std::uint8_t a = 0;
    if (src & WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY)
        a |= kDropCopy;
    if (src & WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE)
        a |= kDropMove;
    return a;
}

void WaylandDisplay::dndAccept()
{
    if (!dnd_.offer)
        return;
    if ((dnd_.reply & kDropCopy) && !dnd_.mime.empty()) {
        wl_data_offer_accept(dnd_.offer, dnd_.serial, dnd_.mime.c_str());
        // Copy är med i källans mask (annars hade svaret varit nej), så
        // valet är tillåtet — en åtgärd utanför masken är ett protokollfel.
        if (hasActions(dnd_.offer))
            wl_data_offer_set_actions(dnd_.offer,
                                      WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY,
                                      WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY);
    } else {
        wl_data_offer_accept(dnd_.offer, dnd_.serial, nullptr);
    }
    wl_display_flush(display_);
}

void WaylandDisplay::dndEndVisit()
{
    if (dnd_.offer) {
        delete offerData(dnd_.offer);
        wl_data_offer_destroy(dnd_.offer);
    }
    dnd_ = DndVisit{};
}

// ------------------------------------------------------------ appens eget drag

bool WaylandDisplay::beginAppDrag(LinuxWindow& from, LinuxWindow* carried,
                                  float gripX, float gripY)
{
    auto&               w      = static_cast<WaylandWindow&>(from);
    auto* const         buret  = static_cast<WaylandWindow*>(carried);
    const std::uint32_t serial = grabSerialFor(&w);
    if (buret && serial && !toplevelDragManager_) {
        if (!buret->toplevel())
            return false;
        xdg_toplevel_move(buret->toplevel(), seat_, serial);
        grabSerial_ = 0;
        wl_display_flush(display_);
        pushAppDragEnd();
        return true;
    }
    if (!dataDevice_ || !dataDeviceManager_ || !serial || appDragSource_ ||
        wl_data_device_manager_get_version(dataDeviceManager_) <
            WL_DATA_SOURCE_SET_ACTIONS_SINCE_VERSION)
        return false;
    appDragSource_ = wl_data_device_manager_create_data_source(dataDeviceManager_);
    static const wl_data_source_listener lyssnare = {
        [](void*, wl_data_source*, const char*) {},   // target
        [](void*, wl_data_source*, const char*, int fd) { ::close(fd); },
        [](void* d, wl_data_source*) {   // cancelled: inget mål
            static_cast<WaylandDisplay*>(d)->endAppDrag();
        },
        [](void*, wl_data_source*) {},   // dnd_drop_performed
        [](void* d, wl_data_source*) {   // dnd_finished
            static_cast<WaylandDisplay*>(d)->endAppDrag();
        },
        [](void*, wl_data_source*, std::uint32_t) {},   // action
    };
    wl_data_source_add_listener(appDragSource_, &lyssnare, this);
    wl_data_source_offer(appDragSource_, kMimeAppDrag);
    wl_data_source_set_actions(appDragSource_,
                               WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE);
    if (toplevelDragManager_)   // protokollet: före start_drag
        toplevelDrag_ = xdg_toplevel_drag_manager_v1_get_xdg_toplevel_drag(
            toplevelDragManager_, appDragSource_);
    wl_data_device_start_drag(dataDevice_, appDragSource_, w.surface(), nullptr,
                              serial);
    // Efter start_drag: Mutter flyttar inte ett synligt fönster som fästs före.
    if (buret)
        carryInAppDrag(*buret, gripX, gripY);
    grabSerial_ = 0;   // släppet kommer inte till pekaren
    wl_display_flush(display_);
    return true;
}

void WaylandDisplay::carryInAppDrag(LinuxWindow& w, float gripX, float gripY)
{
    if (!toplevelDrag_)
        return;
    carriedWin_  = static_cast<WaylandWindow*>(&w);
    carriedGrip_ = Pointf{gripX, gripY};
    attachAppDrag(*carriedWin_);
}

// Ett dolt fönster har ingen roll att fästa — det görs när rollen skapas.
void WaylandDisplay::attachAppDrag(WaylandWindow& w)
{
    if (!toplevelDrag_ || carriedWin_ != &w || !w.toplevel())
        return;
    xdg_toplevel_drag_v1_attach(
        toplevelDrag_, w.toplevel(),
        static_cast<int>(std::lround(w.toSurface(carriedGrip_.x))),
        static_cast<int>(std::lround(w.toSurface(carriedGrip_.y))));
    wl_display_flush(display_);
}

void WaylandDisplay::endAppDrag()
{
    if (!appDragSource_)
        return;
    if (toplevelDrag_)
        xdg_toplevel_drag_v1_destroy(toplevelDrag_);
    toplevelDrag_ = nullptr;
    carriedWin_   = nullptr;
    wl_data_source_destroy(appDragSource_);
    appDragSource_ = nullptr;
    pushAppDragEnd();
}

void WaylandDisplay::pushAppDragEnd()
{
    Event e;
    e.type    = EventType::AppDrag;
    e.appDrag = AppDragStep::End;
    pushEvent(e);
}

// Varje fönster i appen tar emot draget, så släppet kommer fram; om det är ett
// mål avgör mottagaren.
void WaylandDisplay::deliverAppDrag(const DndEvent& h, bool current)
{
    Event e;
    e.type     = EventType::AppDrag;
    e.windowId = h.win->id();
    e.mouseX   = h.win->clientX(h.x);
    e.mouseY   = h.win->clientY(h.y);
    switch (h.type) {
    case EventType::DragEnter:
        if (current) {
            wl_data_offer_accept(dnd_.offer, dnd_.serial, kMimeAppDrag);
            wl_data_offer_set_actions(dnd_.offer,
                                      WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE,
                                      WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE);
            wl_display_flush(display_);
        }
        [[fallthrough]];
    case EventType::DragOver:
        e.appDrag = AppDragStep::Over;
        break;
    case EventType::Drop: {
        dndDropped_         = h.id;
        e.appDrag           = AppDragStep::Drop;
        const OfferData* od = current ? offerData(dnd_.offer) : nullptr;
        if (od && od->action == WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE)
            wl_data_offer_finish(dnd_.offer);
        if (current)
            dndEndVisit();
        break;
    }
    default:   // DragLeave
        if (h.id == dndDropped_)
            return;
        e.appDrag = AppDragStep::Leave;
        if (current)
            dndEndVisit();
        break;
    }
    pushEvent(e);
}

void WaylandDisplay::flushPendingDnd()
{
    while (!dndQueue_.empty()) {
        const DndEvent h = dndQueue_.front();
        dndQueue_.erase(dndQueue_.begin());
        const bool aktuell = dnd_.id != 0 && dnd_.id == h.id;

        if (!h.win) {
            // Fönstret rivet: ett avslutande besked städar bara.
            if (aktuell && (h.type == EventType::DragLeave ||
                            h.type == EventType::Drop))
                dndEndVisit();
            continue;
        }
        if (h.own) {
            deliverAppDrag(h, aktuell);
            continue;
        }

        Event e;
        e.type     = h.type;
        e.windowId = h.win->id();
        e.mouseX   = h.win->clientX(h.x);
        e.mouseY   = h.win->clientY(h.y);
        e.mods     = mods_;
        e.dropId   = h.id;

        switch (h.type) {
        case EventType::DragEnter:
        case EventType::DragOver: {
            e.dropActions          = aktuell ? dndActions() : 0;
            const std::uint8_t svar = drop::dispatch(e);
            if (aktuell && dnd_.id == h.id) {   // handlern kan ha avslutat
                dnd_.reply = svar;
                dndAccept();
            }
            break;
        }
        case EventType::Drop: {
            dndDropped_   = h.id;
            e.dropActions = 0;
            if (aktuell && (dnd_.reply & kDropCopy)) {
                // VÄRDENA nu: filerna och texten, var för sig.
                DropPayload p;
                p.complete          = true;
                const OfferData* od = offerData(dnd_.offer);
                if (offers(od, kMimeUriList))
                    p.formats.emplace_back(kMimeUriList,
                                           readOffer(dnd_.offer, kMimeUriList));
                if (od && !od->mime.empty())
                    p.formats.emplace_back(kMimeText,
                                           readOffer(dnd_.offer, od->mime));
                drop::publish(h.id, std::move(p));
                e.dropActions = kDropCopy;
                // finish bara med en accepterad mime-typ och kompositörens
                // val Copy — annars är det ett protokollfel.
                if (hasActions(dnd_.offer) && od &&
                    od->action == WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY)
                    wl_data_offer_finish(dnd_.offer);
            }
            pushEvent(e);
            if (aktuell)
                dndEndVisit();
            break;
        }
        case EventType::DragLeave:
            // Leave efter ett släpp hör till samma besök — Drop ligger redan
            // i kön och avslutar det.
            if (h.id == dndDropped_)
                break;
            drop::dispatch(e);
            if (aktuell)
                dndEndVisit();
            break;
        default:
            break;
        }
    }
}

} // namespace gfx

// Systemfältet på Linux — STATUSNOTIFIERITEM över D-Bus (gfx/tray.h).
//
// Skrivbordet har en VÄKTARE, `org.kde.StatusNotifierWatcher`: KDE har den
// inbyggd, GNOME får den av tillägget AppIndicator. Vi anmäler ikonen där, och
// skrivbordet läser sedan ikonen, tooltipen och menyn ur våra objekt och ropar
// tillbaka vid klick. Ingenting ritas av oss.
//
//   /StatusNotifierItem   org.kde.StatusNotifierItem — bilden, tooltipen, klicken
//   /MenuBar              com.canonical.dbusmenu — menyn som ett träd av poster.
//                         GNOME:s tillägg visar ingen ikon alls utan den
//
// EN BUSSFÖRBINDELSE PER IKON. Protokollet har inget "ta bort": väktaren släpper
// en ikon när dess namn försvinner från bussen, så att stänga förbindelsen är
// enda sättet att ta bort EN av flera — och en kraschad app lämnar ingen
// spökikon. Namnet är protokollets `org.kde.StatusNotifierItem-<pid>-<id>`.
//
// VÄKTAREN KOMMER OCH GÅR: tillägget kan slås på efter att appen startat, och
// panelen kan starta om. Varje förbindelse lyssnar på vem som äger namnet och
// anmäler sig igen.
//
// Allt sker på UI-tråden, i pumpen. Det som svarar skrivbordet kör aldrig
// användarkod: klicken KÖAS som `EventType::Tray`, och menyn hämtas ur glaze:s
// källa.
//
// XEmbed (`_NET_SYSTEM_TRAY_S0`) är inte byggt: X11-only och utgående.

#include <dbus/dbus.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../icon_util.h"   // applyShowInDock, iconImageValid
#include "gfx/platform.h"
#include "gfx/tray.h"
#include "linux_backend.h"

namespace gfx {

namespace {

constexpr const char* kWatcher     = "org.kde.StatusNotifierWatcher";
constexpr const char* kWatcherPath = "/StatusNotifierWatcher";
constexpr const char* kItemIface   = "org.kde.StatusNotifierItem";
constexpr const char* kItemPath    = "/StatusNotifierItem";
constexpr const char* kMenuIface   = "com.canonical.dbusmenu";
constexpr const char* kMenuPath    = "/MenuBar";
constexpr const char* kProps       = "org.freedesktop.DBus.Properties";

struct TrayEntry {
    TrayId          id   = 0;
    DBusConnection* conn = nullptr;
    PollSource      src;
    bool            polled = false;
    std::string     name;   // bussnamnet väktaren får
    TrayIconDesc    desc;
    // Menyn som skrivbordet fick den senast, och dess nummer.
    std::vector<TrayMenuItem>    menu;
    dbus_uint32_t                revision = 1;
    std::unique_ptr<TimerSource> timer;

    ~TrayEntry()
    {
        timer.reset();
        if (!conn)
            return;
        if (polled)
            removePollSource(&src);
        dbus_connection_close(conn);   // namnet försvinner — ikonen med det
        dbus_connection_unref(conn);
    }
};

// I NAMNRYMDEN: rivs efter `glaze::App`, vars destruktor kör `gfx::shutdown`.
std::map<TrayId, std::unique_ptr<TrayEntry>> g_entries;
TrayMenuSource                               g_source;

void pushTray(TrayId id, TrayAction a, float x = 0.0f, float y = 0.0f,
              std::int32_t item = 0)
{
    Event e;
    e.type       = EventType::Tray;
    e.trayId     = id;
    e.trayAction = a;
    e.trayItem   = item;
    e.mouseX     = x;
    e.mouseY     = y;
    pushEvent(e);
}

// ------------------------------------------------------- D-Bus-värdena
//
// Små byggstenar: ett värde i en variant, och en post {namn: variant}.

void putBasic(DBusMessageIter* it, int type, const void* v)
{
    dbus_message_iter_append_basic(it, type, v);
}

void putString(DBusMessageIter* it, const std::string& s)
{
    // En ogiltig UTF-8-sträng får libdbus att stänga förbindelsen.
    const char* p = dbus_validate_utf8(s.c_str(), nullptr) ? s.c_str() : "?";
    putBasic(it, DBUS_TYPE_STRING, &p);
}

template <class Fyll>
void putVariant(DBusMessageIter* it, const char* sig, Fyll fyll)
{
    DBusMessageIter v;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, sig, &v);
    fyll(&v);
    dbus_message_iter_close_container(it, &v);
}

template <class Fyll>
void putArray(DBusMessageIter* it, const char* sig, Fyll fyll)
{
    DBusMessageIter a;
    dbus_message_iter_open_container(it, DBUS_TYPE_ARRAY, sig, &a);
    fyll(&a);
    dbus_message_iter_close_container(it, &a);
}

template <class Fyll>
void putStruct(DBusMessageIter* it, Fyll fyll)
{
    DBusMessageIter s;
    dbus_message_iter_open_container(it, DBUS_TYPE_STRUCT, nullptr, &s);
    fyll(&s);
    dbus_message_iter_close_container(it, &s);
}

template <class Fyll>
void putEntry(DBusMessageIter* dict, const char* key, const char* sig, Fyll fyll)
{
    DBusMessageIter e;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &e);
    putBasic(&e, DBUS_TYPE_STRING, &key);
    putVariant(&e, sig, fyll);
    dbus_message_iter_close_container(dict, &e);
}

void putBool(DBusMessageIter* it, bool on)
{
    const dbus_bool_t b = on ? TRUE : FALSE;
    putBasic(it, DBUS_TYPE_BOOLEAN, &b);
}

// BILDEN: a(iiay) — bredd, höjd och ARGB32 i nätverksordning (A, R, G, B) med
// rak alfa. Varje giltig ram skickas, och skrivbordet väljer.
void putPixmaps(DBusMessageIter* it, const WindowIcon& icon)
{
    putArray(it, "(iiay)", [&](DBusMessageIter* a) {
        for (const IconImage& im : icon.images) {
            if (!iconImageValid(im))
                continue;
            std::vector<std::uint8_t> argb(im.rgba.size());
            for (std::size_t i = 0; i + 3 < argb.size(); i += 4) {
                argb[i]     = im.rgba[i + 3];
                argb[i + 1] = im.rgba[i];
                argb[i + 2] = im.rgba[i + 1];
                argb[i + 3] = im.rgba[i + 2];
            }
            putStruct(a, [&](DBusMessageIter* s) {
                const dbus_int32_t w = im.width, h = im.height;
                putBasic(s, DBUS_TYPE_INT32, &w);
                putBasic(s, DBUS_TYPE_INT32, &h);
                putArray(s, "y", [&](DBusMessageIter* b) {
                    const std::uint8_t* p = argb.data();
                    dbus_message_iter_append_fixed_array(
                        b, DBUS_TYPE_BYTE, &p, static_cast<int>(argb.size()));
                });
            });
        }
    });
}

// --------------------------------------------------------- EGENSKAPERNA

struct Prop {
    const char* name;
    const char* sig;
    void (*put)(DBusMessageIter*, const TrayEntry&);
};

const Prop kItemProps[] = {
    {"Category", "s", [](DBusMessageIter* it, const TrayEntry&) {
         putString(it, "ApplicationStatus");
     }},
    {"Id", "s", [](DBusMessageIter* it, const TrayEntry&) {
         putString(it, appId());
     }},
    {"Title", "s", [](DBusMessageIter* it, const TrayEntry& e) {
         putString(it, e.desc.toolTip.empty() ? appId() : e.desc.toolTip);
     }},
    {"Status", "s", [](DBusMessageIter* it, const TrayEntry&) {
         putString(it, "Active");
     }},
    {"WindowId", "i", [](DBusMessageIter* it, const TrayEntry&) {
         const dbus_int32_t noll = 0;
         putBasic(it, DBUS_TYPE_INT32, &noll);
     }},
    {"IconName", "s", [](DBusMessageIter* it, const TrayEntry&) {
         putString(it, "");
     }},
    {"IconPixmap", "a(iiay)", [](DBusMessageIter* it, const TrayEntry& e) {
         putPixmaps(it, e.desc.image);
     }},
    // (ikonnamn, ikonbild, rubrik, text)
    {"ToolTip", "(sa(iiay)ss)", [](DBusMessageIter* it, const TrayEntry& e) {
         putStruct(it, [&](DBusMessageIter* s) {
             putString(s, "");
             putPixmaps(s, WindowIcon{});
             putString(s, e.desc.toolTip);
             putString(s, "");
         });
     }},
    // false: vänsterklick är "aktivera" och inte menyn.
    {"ItemIsMenu", "b", [](DBusMessageIter* it, const TrayEntry&) {
         putBool(it, false);
     }},
    {"Menu", "o", [](DBusMessageIter* it, const TrayEntry&) {
         putBasic(it, DBUS_TYPE_OBJECT_PATH, &kMenuPath);
     }},
};

const Prop kMenuProps[] = {
    {"Version", "u", [](DBusMessageIter* it, const TrayEntry&) {
         const dbus_uint32_t v = 3;
         putBasic(it, DBUS_TYPE_UINT32, &v);
     }},
    {"TextDirection", "s", [](DBusMessageIter* it, const TrayEntry&) {
         putString(it, "ltr");
     }},
    {"Status", "s", [](DBusMessageIter* it, const TrayEntry&) {
         putString(it, "normal");
     }},
    {"IconThemePath", "as", [](DBusMessageIter* it, const TrayEntry&) {
         putArray(it, "s", [](DBusMessageIter*) {});
     }},
};

DBusMessage* fel(DBusMessage* m, const char* namn, const char* text)
{
    return dbus_message_new_error(m, namn, text);
}

// org.freedesktop.DBus.Properties för ett av objekten.
template <std::size_t N>
DBusMessage* properties(DBusMessage* m, const TrayEntry& e, const Prop (&lista)[N])
{
    const char* iface = nullptr;
    const char* namn  = nullptr;
    if (dbus_message_is_method_call(m, kProps, "GetAll")) {
        DBusMessage*    r = dbus_message_new_method_return(m);
        DBusMessageIter it;
        dbus_message_iter_init_append(r, &it);
        putArray(&it, "{sv}", [&](DBusMessageIter* d) {
            for (const Prop& p : lista)
                putEntry(d, p.name, p.sig,
                         [&](DBusMessageIter* v) { p.put(v, e); });
        });
        return r;
    }
    if (dbus_message_is_method_call(m, kProps, "Get") &&
        dbus_message_get_args(m, nullptr, DBUS_TYPE_STRING, &iface,
                              DBUS_TYPE_STRING, &namn, DBUS_TYPE_INVALID)) {
        for (const Prop& p : lista)
            if (std::strcmp(p.name, namn) == 0) {
                DBusMessage*    r = dbus_message_new_method_return(m);
                DBusMessageIter it;
                dbus_message_iter_init_append(r, &it);
                putVariant(&it, p.sig, [&](DBusMessageIter* v) { p.put(v, e); });
                return r;
            }
        return fel(m, DBUS_ERROR_UNKNOWN_PROPERTY, "okänd egenskap");
    }
    return fel(m, DBUS_ERROR_PROPERTY_READ_ONLY, "egenskaperna är skrivskyddade");
}

// ---------------------------------------------------------------- MENYN

const TrayMenuItem* findItem(const std::vector<TrayMenuItem>& v, std::int32_t id)
{
    for (const TrayMenuItem& i : v) {
        if (i.id == id)
            return &i;
        if (const TrayMenuItem* u = findItem(i.submenu, id))
            return u;
    }
    return nullptr;
}

// En posts egenskaper; `i` nullptr är roten. Bara det som skiljer från
// protokollets förval.
void putItemProps(DBusMessageIter* it, const TrayMenuItem* i, bool harBarn)
{
    putArray(it, "{sv}", [&](DBusMessageIter* d) {
        const auto text = [d](const char* key, const std::string& v) {
            putEntry(d, key, "s", [&](DBusMessageIter* x) { putString(x, v); });
        };
        if (harBarn)
            text("children-display", "submenu");
        if (!i)
            return;
        if (i->separator) {
            text("type", "separator");
            return;
        }
        // `_` är protokollets tecken för ett snabbval — dubblat är det sig
        // självt.
        std::string etikett;
        for (const char ch : i->text) {
            etikett += ch;
            if (ch == '_')
                etikett += '_';
        }
        text("label", etikett);
        if (!i->enabled)
            putEntry(d, "enabled", "b",
                     [](DBusMessageIter* x) { putBool(x, false); });
        if (i->toggle != TrayMenuItem::Toggle::None) {
            text("toggle-type", i->toggle == TrayMenuItem::Toggle::Radio
                                    ? "radio" : "checkmark");
            putEntry(d, "toggle-state", "i", [&](DBusMessageIter* x) {
                const dbus_int32_t på = i->checked ? 1 : 0;
                putBasic(x, DBUS_TYPE_INT32, &på);
            });
        }
    });
}

// (ia{sv}av): id:t, egenskaperna och barnen, varje barn i en variant.
void putLayout(DBusMessageIter* it, std::int32_t id, const TrayMenuItem* i,
               const std::vector<TrayMenuItem>& barn, int djup)
{
    putStruct(it, [&](DBusMessageIter* s) {
        const dbus_int32_t v = id;
        putBasic(s, DBUS_TYPE_INT32, &v);
        putItemProps(s, i, !i || !barn.empty());
        putArray(s, "v", [&](DBusMessageIter* a) {
            if (djup == 0)
                return;
            for (const TrayMenuItem& b : barn)
                putVariant(a, "(ia{sv}av)", [&](DBusMessageIter* x) {
                    putLayout(x, b.id, &b, b.submenu, djup - 1);
                });
        });
    });
}

// Hämtar menyn ur glaze — true när den är en annan än skrivbordets.
bool refreshMenu(TrayEntry& e)
{
    std::vector<TrayMenuItem> ny =
        g_source ? g_source(e.id) : std::vector<TrayMenuItem>{};
    if (ny == e.menu)
        return false;
    e.menu = std::move(ny);
    ++e.revision;
    return true;
}

// Posten valdes eller menyn öppnades (roten "opened"). Ett id skrivbordet
// minns ur en äldre meny finns inte längre, och då händer ingenting.
bool menuEvent(TrayEntry& e, std::int32_t id, const char* vad)
{
    if (id == 0) {
        if (std::strcmp(vad, "opened") == 0)
            pushTray(e.id, TrayAction::ContextMenu);
        return true;
    }
    const TrayMenuItem* i = findItem(e.menu, id);
    if (!i)
        return false;
    if (std::strcmp(vad, "clicked") == 0 && i->enabled && !i->separator &&
        i->submenu.empty())
        pushTray(e.id, TrayAction::MenuItem, 0.0f, 0.0f, id);
    return true;
}

// Heltalen i en `ai`, eller fälten 0 och 1 i en `a(isvu)`.
std::vector<dbus_int32_t> intArray(DBusMessageIter* it)
{
    std::vector<dbus_int32_t> ut;
    if (dbus_message_iter_get_arg_type(it) != DBUS_TYPE_ARRAY)
        return ut;
    DBusMessageIter a;
    for (dbus_message_iter_recurse(it, &a);
         dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_INT32;
         dbus_message_iter_next(&a)) {
        dbus_int32_t v = 0;
        dbus_message_iter_get_basic(&a, &v);
        ut.push_back(v);
    }
    return ut;
}

void putInts(DBusMessageIter* it, const std::vector<dbus_int32_t>& v)
{
    putArray(it, "i", [&](DBusMessageIter* a) {
        for (const dbus_int32_t x : v)
            putBasic(a, DBUS_TYPE_INT32, &x);
    });
}

DBusMessage* menuCall(DBusMessage* m, TrayEntry& e)
{
    const std::string metod = dbus_message_get_member(m);
    DBusMessageIter   in;
    const bool        harArg = dbus_message_iter_init(m, &in);
    DBusMessageIter   ut;
    const auto        svar = [&] {
        DBusMessage* r = dbus_message_new_method_return(m);
        dbus_message_iter_init_append(r, &ut);
        return r;
    };
    const auto ogiltigt = [&] {
        return fel(m, DBUS_ERROR_INVALID_ARGS, "ogiltiga argument");
    };

    if (metod == "GetLayout") {
        dbus_int32_t id = 0, djup = -1;
        if (!harArg || dbus_message_iter_get_arg_type(&in) != DBUS_TYPE_INT32)
            return ogiltigt();
        dbus_message_iter_get_basic(&in, &id);
        if (dbus_message_iter_next(&in) &&
            dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_INT32)
            dbus_message_iter_get_basic(&in, &djup);
        refreshMenu(e);
        const TrayMenuItem* i = id == 0 ? nullptr : findItem(e.menu, id);
        if (id != 0 && !i)
            return fel(m, DBUS_ERROR_INVALID_ARGS, "okänd menypost");
        DBusMessage* r = svar();
        putBasic(&ut, DBUS_TYPE_UINT32, &e.revision);
        putLayout(&ut, id, i, i ? i->submenu : e.menu, djup);
        return r;
    }
    if (metod == "GetGroupProperties") {
        std::vector<dbus_int32_t> ids = harArg ? intArray(&in)
                                               : std::vector<dbus_int32_t>{};
        if (ids.empty()) {   // tomt = alla
            ids.push_back(0);
            const auto samla = [&ids](const auto& själv,
                                      const std::vector<TrayMenuItem>& v) -> void {
                for (const TrayMenuItem& i : v) {
                    ids.push_back(i.id);
                    själv(själv, i.submenu);
                }
            };
            samla(samla, e.menu);
        }
        DBusMessage* r = svar();
        putArray(&ut, "(ia{sv})", [&](DBusMessageIter* a) {
            for (const dbus_int32_t id : ids) {
                const TrayMenuItem* i = findItem(e.menu, id);
                if (id != 0 && !i)
                    continue;
                putStruct(a, [&](DBusMessageIter* s) {
                    putBasic(s, DBUS_TYPE_INT32, &id);
                    putItemProps(s, i, !i || !i->submenu.empty());
                });
            }
        });
        return r;
    }
    if (metod == "Event") {
        dbus_int32_t id  = 0;
        const char*  vad = nullptr;
        if (!harArg || dbus_message_iter_get_arg_type(&in) != DBUS_TYPE_INT32)
            return ogiltigt();
        dbus_message_iter_get_basic(&in, &id);
        if (!dbus_message_iter_next(&in) ||
            dbus_message_iter_get_arg_type(&in) != DBUS_TYPE_STRING)
            return ogiltigt();
        dbus_message_iter_get_basic(&in, &vad);
        menuEvent(e, id, vad);
        return svar();
    }
    if (metod == "EventGroup") {
        std::vector<dbus_int32_t> okända;
        if (harArg && dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_ARRAY) {
            DBusMessageIter a;
            for (dbus_message_iter_recurse(&in, &a);
                 dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_STRUCT;
                 dbus_message_iter_next(&a)) {
                DBusMessageIter s;
                dbus_int32_t    id  = 0;
                const char*     vad = nullptr;
                dbus_message_iter_recurse(&a, &s);
                if (dbus_message_iter_get_arg_type(&s) != DBUS_TYPE_INT32)
                    continue;
                dbus_message_iter_get_basic(&s, &id);
                if (!dbus_message_iter_next(&s) ||
                    dbus_message_iter_get_arg_type(&s) != DBUS_TYPE_STRING)
                    continue;
                dbus_message_iter_get_basic(&s, &vad);
                if (!menuEvent(e, id, vad))
                    okända.push_back(id);
            }
        }
        DBusMessage* r = svar();
        putInts(&ut, okända);
        return r;
    }
    // "Menyn ska strax visas": här hämtas den färsk, och svaret säger om
    // skrivbordet måste läsa om den.
    if (metod == "AboutToShow") {
        const bool   ändrad = refreshMenu(e);
        DBusMessage* r      = svar();
        putBool(&ut, ändrad);
        return r;
    }
    if (metod == "AboutToShowGroup") {
        std::vector<dbus_int32_t> ids = harArg ? intArray(&in)
                                               : std::vector<dbus_int32_t>{};
        if (!refreshMenu(e))
            ids.clear();
        DBusMessage* r = svar();
        putInts(&ut, ids);
        putInts(&ut, {});
        return r;
    }
    return fel(m, DBUS_ERROR_UNKNOWN_METHOD, "okänd metod");
}

// ---------------------------------------------------------------- IKONEN

DBusMessage* itemCall(DBusMessage* m, TrayEntry& e)
{
    const std::string metod = dbus_message_get_member(m);
    if (metod == "Activate" || metod == "ContextMenu") {
        dbus_int32_t x = 0, y = 0;
        dbus_message_get_args(m, nullptr, DBUS_TYPE_INT32, &x, DBUS_TYPE_INT32,
                              &y, DBUS_TYPE_INVALID);
        pushTray(e.id, metod == "Activate" ? TrayAction::Click
                                           : TrayAction::ContextMenu,
                 static_cast<float>(x), static_cast<float>(y));
        return dbus_message_new_method_return(m);
    }
    if (metod == "ProvideXdgActivationToken") {
        const char* t = nullptr;
        if (dbus_message_get_args(m, nullptr, DBUS_TYPE_STRING, &t,
                                  DBUS_TYPE_INVALID))
            setActivationToken(t);
        return dbus_message_new_method_return(m);
    }
    // Mittenklick och hjul: tagna emot, utan händelse i glaze.
    if (metod == "SecondaryActivate" || metod == "Scroll")
        return dbus_message_new_method_return(m);
    return fel(m, DBUS_ERROR_UNKNOWN_METHOD, "okänd metod");
}

// Beskrivningen av gränssnitten — Qt-baserade paneler läser den.
constexpr const char* kItemXml =
    "<node><interface name='org.kde.StatusNotifierItem'>"
    "<property name='Category' type='s' access='read'/>"
    "<property name='Id' type='s' access='read'/>"
    "<property name='Title' type='s' access='read'/>"
    "<property name='Status' type='s' access='read'/>"
    "<property name='WindowId' type='i' access='read'/>"
    "<property name='IconName' type='s' access='read'/>"
    "<property name='IconPixmap' type='a(iiay)' access='read'/>"
    "<property name='ToolTip' type='(sa(iiay)ss)' access='read'/>"
    "<property name='ItemIsMenu' type='b' access='read'/>"
    "<property name='Menu' type='o' access='read'/>"
    "<method name='Activate'><arg type='i' direction='in'/>"
    "<arg type='i' direction='in'/></method>"
    "<method name='SecondaryActivate'><arg type='i' direction='in'/>"
    "<arg type='i' direction='in'/></method>"
    "<method name='ContextMenu'><arg type='i' direction='in'/>"
    "<arg type='i' direction='in'/></method>"
    "<method name='Scroll'><arg type='i' direction='in'/>"
    "<arg type='s' direction='in'/></method>"
    "<method name='ProvideXdgActivationToken'>"
    "<arg type='s' direction='in'/></method>"
    "<signal name='NewIcon'/><signal name='NewTitle'/>"
    "<signal name='NewToolTip'/></interface></node>";

constexpr const char* kMenuXml =
    "<node><interface name='com.canonical.dbusmenu'>"
    "<property name='Version' type='u' access='read'/>"
    "<property name='TextDirection' type='s' access='read'/>"
    "<property name='Status' type='s' access='read'/>"
    "<property name='IconThemePath' type='as' access='read'/>"
    "<method name='GetLayout'><arg type='i' direction='in'/>"
    "<arg type='i' direction='in'/><arg type='as' direction='in'/>"
    "<arg type='u' direction='out'/><arg type='(ia{sv}av)' direction='out'/>"
    "</method>"
    "<method name='GetGroupProperties'><arg type='ai' direction='in'/>"
    "<arg type='as' direction='in'/><arg type='a(ia{sv})' direction='out'/>"
    "</method>"
    "<method name='Event'><arg type='i' direction='in'/>"
    "<arg type='s' direction='in'/><arg type='v' direction='in'/>"
    "<arg type='u' direction='in'/></method>"
    "<method name='EventGroup'><arg type='a(isvu)' direction='in'/>"
    "<arg type='ai' direction='out'/></method>"
    "<method name='AboutToShow'><arg type='i' direction='in'/>"
    "<arg type='b' direction='out'/></method>"
    "<method name='AboutToShowGroup'><arg type='ai' direction='in'/>"
    "<arg type='ai' direction='out'/><arg type='ai' direction='out'/></method>"
    "<signal name='LayoutUpdated'><arg type='u'/><arg type='i'/></signal>"
    "<signal name='ItemsPropertiesUpdated'><arg type='a(ia{sv})'/>"
    "<arg type='a(ias)'/></signal></interface></node>";

// Varje metodanrop till våra två objekt.
DBusHandlerResult onCall(DBusConnection* c, DBusMessage* m, void* data)
{
    if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL)
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    TrayEntry& e    = *static_cast<TrayEntry*>(data);
    const bool meny = dbus_message_has_path(m, kMenuPath);
    DBusMessage* r  = nullptr;
    if (dbus_message_is_method_call(m, "org.freedesktop.DBus.Introspectable",
                                    "Introspect")) {
        const char* xml = meny ? kMenuXml : kItemXml;
        r               = dbus_message_new_method_return(m);
        dbus_message_append_args(r, DBUS_TYPE_STRING, &xml, DBUS_TYPE_INVALID);
    } else if (dbus_message_has_interface(m, kProps)) {
        r = meny ? properties(m, e, kMenuProps) : properties(m, e, kItemProps);
    } else if (dbus_message_has_interface(m, meny ? kMenuIface : kItemIface)) {
        r = meny ? menuCall(m, e) : itemCall(m, e);
    } else {
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }
    if (r) {
        if (!dbus_message_get_no_reply(m))
            dbus_connection_send(c, r, nullptr);
        dbus_message_unref(r);
    }
    return DBUS_HANDLER_RESULT_HANDLED;
}

void emitSignal(TrayEntry& e, const char* path, const char* iface,
                const char* namn, bool layout = false)
{
    DBusMessage* m = dbus_message_new_signal(path, iface, namn);
    if (layout) {
        const dbus_int32_t rot = 0;
        dbus_message_append_args(m, DBUS_TYPE_UINT32, &e.revision,
                                 DBUS_TYPE_INT32, &rot, DBUS_TYPE_INVALID);
    }
    dbus_connection_send(e.conn, m, nullptr);
    dbus_message_unref(m);
    dbus_connection_flush(e.conn);
}

// ------------------------------------------------------------- VÄKTAREN

void registerItem(TrayEntry& e)
{
    DBusMessage* m = dbus_message_new_method_call(
        kWatcher, kWatcherPath, kWatcher, "RegisterStatusNotifierItem");
    const char* namn = e.name.c_str();
    dbus_message_append_args(m, DBUS_TYPE_STRING, &namn, DBUS_TYPE_INVALID);
    dbus_message_set_no_reply(m, TRUE);
    dbus_message_set_auto_start(m, FALSE);
    dbus_connection_send(e.conn, m, nullptr);
    dbus_message_unref(m);
}

// En ny väktare (tillägget slogs på, panelen startade om) känner oss inte.
DBusHandlerResult onSignal(DBusConnection*, DBusMessage* m, void* data)
{
    const char *namn = nullptr, *förra = nullptr, *ny = nullptr;
    if (dbus_message_is_signal(m, DBUS_INTERFACE_DBUS, "NameOwnerChanged") &&
        dbus_message_get_args(m, nullptr, DBUS_TYPE_STRING, &namn,
                              DBUS_TYPE_STRING, &förra, DBUS_TYPE_STRING, &ny,
                              DBUS_TYPE_INVALID) &&
        std::strcmp(namn, kWatcher) == 0 && *ny)
        registerItem(*static_cast<TrayEntry*>(data));
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

std::unique_ptr<TrayEntry> connectEntry(TrayId id)
{
    auto            e = std::make_unique<TrayEntry>();
    DBusConnection* c = dbus_bus_get_private(DBUS_BUS_SESSION, nullptr);
    if (!c)
        return nullptr;   // ingen sessionsbuss — inget fält
    dbus_connection_set_exit_on_disconnect(c, FALSE);
    e->id   = id;
    e->conn = c;
    e->name = "org.kde.StatusNotifierItem-" + std::to_string(::getpid()) + "-" +
              std::to_string(id);
    if (dbus_bus_request_name(c, e->name.c_str(), DBUS_NAME_FLAG_DO_NOT_QUEUE,
                              nullptr) != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER)
        e->name = dbus_bus_get_unique_name(c);   // en sandlåda utan namnrätt
    static const DBusObjectPathVTable vt{nullptr, &onCall, nullptr, nullptr,
                                         nullptr, nullptr};
    if (!dbus_connection_register_object_path(c, kItemPath, &vt, e.get()) ||
        !dbus_connection_register_object_path(c, kMenuPath, &vt, e.get()) ||
        !dbus_connection_add_filter(c, &onSignal, e.get(), nullptr))
        return nullptr;
    dbus_bus_add_match(c,
                       "type='signal',sender='org.freedesktop.DBus',"
                       "interface='org.freedesktop.DBus',"
                       "member='NameOwnerChanged',"
                       "arg0='org.kde.StatusNotifierWatcher'",
                       nullptr);
    int fd = -1;
    if (!dbus_connection_get_unix_fd(c, &fd) || fd < 0)
        return nullptr;
    e->src.fd      = fd;
    e->src.onReady = [p = e.get()] {
        // Hålls vid liv medan anropen körs. En buss som dött gör fd:n läsbar
        // för alltid — källan måste ur epollen, annars snurrar pumpen.
        dbus_connection_ref(p->conn);
        DBusConnection* c2 = p->conn;
        if (!dbus_connection_read_write(c2, 0) && p->polled) {
            removePollSource(&p->src);
            p->polled = false;
            log("systemfältet: sessionsbussen försvann");
        }
        while (dbus_connection_dispatch(c2) == DBUS_DISPATCH_DATA_REMAINS) {
        }
        dbus_connection_flush(c2);
        dbus_connection_unref(c2);
    };
    e->polled = addPollSource(&e->src);
    return e->polled ? std::move(e) : nullptr;
}

} // namespace

// ================================================================ fasaden

bool trayAvailable()
{
    // En egen kort förbindelse till sessionsbussen som libdbus delar i hela
    // processen; frågan är ett lokalt anrop.
    DBusConnection* c = dbus_bus_get(DBUS_BUS_SESSION, nullptr);
    if (!c)
        return false;
    dbus_connection_set_exit_on_disconnect(c, FALSE);
    const bool finns = dbus_bus_name_has_owner(c, kWatcher, nullptr) == TRUE;
    dbus_connection_unref(c);
    return finns;
}

bool setTrayIcon(TrayId id, const TrayIconDesc& d)
{
    if (!LinuxDisplay::current())
        return false;   // före init, efter shutdown: ingen pump
    const bool bild = std::any_of(d.image.images.begin(), d.image.images.end(),
                                  [](const IconImage& i) { return iconImageValid(i); });
    if (id == 0 || id > kTrayIdMax || !bild) {
        log("setTrayIcon(%u): %s", static_cast<unsigned>(id),
            bild ? "ogiltigt id" : "ingen giltig bild");
        removeTrayIcon(id);
        return false;
    }
    auto it = g_entries.find(id);
    if (it != g_entries.end()) {
        TrayEntry& e    = *it->second;
        const bool tips = e.desc.toolTip != d.toolTip;
        e.desc          = d;
        emitSignal(e, kItemPath, kItemIface, "NewIcon");
        if (tips) {
            emitSignal(e, kItemPath, kItemIface, "NewToolTip");
            emitSignal(e, kItemPath, kItemIface, "NewTitle");
        }
        return true;
    }
    std::unique_ptr<TrayEntry> e = connectEntry(id);
    if (!e)
        return false;
    e->desc = d;
    refreshMenu(*e);
    registerItem(*e);
    dbus_connection_flush(e->conn);
    g_entries.emplace(id, std::move(e));

    static bool loggat = false;
    if (!loggat && !trayAvailable()) {
        loggat = true;
        log("systemfältet: skrivbordet visar inga ikoner just nu — GNOME "
            "behöver tillägget AppIndicator (paketet "
            "gnome-shell-extension-appindicator). Ikonen visas när det kommer");
    }
    return true;
}

void removeTrayIcon(TrayId id)
{
    g_entries.erase(id);
}

// Protokollet säger inte var ikonen står.
bool trayIconRect(TrayId, Rectf&, Rectf&)
{
    return false;
}

void setTrayTimer(TrayId id, std::uint32_t ms)
{
    const auto it = g_entries.find(id);
    if (it == g_entries.end())
        return;
    it->second->timer.reset();
    if (ms == 0)
        return;
    Event e;
    e.type            = EventType::Tray;
    e.trayId          = id;
    e.trayAction      = TrayAction::Tick;
    it->second->timer = TimerSource::make(e, ms);
}

bool trayMenuNative()
{
    return true;
}

void setTrayMenuSource(TrayMenuSource source)
{
    g_source = std::move(source);
}

void trayMenuChanged(TrayId id)
{
    const auto it = g_entries.find(id);
    if (it != g_entries.end() && refreshMenu(*it->second))
        emitSignal(*it->second, kMenuPath, kMenuIface, "LayoutUpdated", true);
}

void trayShutdown()
{
    g_entries.clear();
}

// ---------------------------------------------------- aktiveringstokenet

namespace {
std::string   g_token;
std::uint64_t g_tokenTid = 0;
} // namespace

void setActivationToken(std::string token)
{
    g_token    = std::move(token);
    g_tokenTid = ticksMs();
}

std::string takeActivationToken()
{
    // Ett gammalt token hör till ett klick som inte visade något fönster.
    std::string t = ticksMs() - g_tokenTid < 5000 ? std::move(g_token)
                                                  : std::string();
    g_token.clear();
    return t;
}

// Loggen går bara vid false — det är BEGÄRAN som inte kan uppfyllas, och en
// rad varje gång någon bekräftar förvalet vore brus. En rad per process.
void applyShowInDock(bool show)
{
    static bool loggat = false;
    if (!show && !loggat) {
        loggat = true;
        log("setShowInDock(false): Linux har ingen docka i protokollen vi "
            "talar — begäran lagras men ändrar ingenting");
    }
}

} // namespace gfx

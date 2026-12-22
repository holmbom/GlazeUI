// tray_dbus_gate — SYSTEMFÄLTET PÅ LINUX: StatusNotifierItem och dbusmenu över
// en riktig D-Bus, mot en LÅTSASPANEL i grinden.
//
// Kör:  ./build/tests/tray_dbus_gate [-v]
// Exit: 0 = alla fall gröna · 1 = minst ett föll · 77 = dbus-run-session saknas
//       (ctest räknar den som SKIPPED, aldrig grön)
//
// Grinden startar sig själv i `dbus-run-session` — en EGEN sessionsbuss, så
// ingen ikon hamnar i utvecklarens panel. Panelen är en egen tråd med en egen
// förbindelse: den är väktaren (`org.kde.StatusNotifierWatcher`), läser ikonen
// och menyn och klickar, som KDE och GNOME:s tillägg gör.
//
//   B1  utan väktare: isSupported() false, men show() registrerar — och när
//       väktaren kommer anmäler sig ikonen själv
//   B2  egenskaperna: Id, bilden (ARGB i nätverksordning), tooltipen, Menu
//   B3  menyn: texterna, `_` dubblat, kryss, radio, separator, inaktiv,
//       undermeny; nytt nummer när den ändras, samma när den inte gör det
//   B4  klick på en post kör dess handler (också i en undermeny) och bockar ett
//       kryss; en inaktiv post och ett id ur en gammal meny gör ingenting
//   B5  Activate → onClick; "opened" → onContextMenu, och det handlern ändrade
//       når panelen
//   B6  under en modal körs ingen handler
//   B7  två ikoner har var sitt namn; hide() tar bort den ENAS namn från bussen

#include <dbus/dbus.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

#include <glaze/glaze.h>

namespace {

int  g_fails   = 0;
int  g_cases   = 0;
bool g_verbose = false;

void check(bool ok, const std::string& what, const std::string& fick = "")
{
    ++g_cases;
    if (!ok)
        ++g_fails;
    if (!ok || g_verbose)
        std::printf("  %s  %s%s%s\n", ok ? "ok  " : "FEL ", what.c_str(),
                    fick.empty() ? "" : " — fick ", fick.c_str());
}

// Ett svar som TEXT: "i:3", "s:Hej", "[…]" — så ett helt träd jämförs med en
// sträng i stället för med en egen avkodare.
std::string text(DBusMessageIter* it)
{
    std::string ut;
    for (int typ; (typ = dbus_message_iter_get_arg_type(it)) != DBUS_TYPE_INVALID;
         dbus_message_iter_next(it)) {
        if (!ut.empty())
            ut += ' ';
        DBusMessageIter u;
        switch (typ) {
        case DBUS_TYPE_STRING:
        case DBUS_TYPE_OBJECT_PATH: {
            const char* s = nullptr;
            dbus_message_iter_get_basic(it, &s);
            ut += std::string("'") + s + "'";
            break;
        }
        case DBUS_TYPE_INT32: {
            dbus_int32_t v = 0;
            dbus_message_iter_get_basic(it, &v);
            ut += std::to_string(v);
            break;
        }
        case DBUS_TYPE_UINT32: {
            dbus_uint32_t v = 0;
            dbus_message_iter_get_basic(it, &v);
            ut += "u" + std::to_string(v);
            break;
        }
        case DBUS_TYPE_BYTE: {
            unsigned char v = 0;
            dbus_message_iter_get_basic(it, &v);
            ut += std::to_string(v);
            break;
        }
        case DBUS_TYPE_BOOLEAN: {
            dbus_bool_t v = FALSE;
            dbus_message_iter_get_basic(it, &v);
            ut += v ? "sant" : "falskt";
            break;
        }
        case DBUS_TYPE_VARIANT:
            dbus_message_iter_recurse(it, &u);
            ut += text(&u);
            break;
        case DBUS_TYPE_DICT_ENTRY:
            dbus_message_iter_recurse(it, &u);
            ut += text(&u);
            break;
        default:   // ARRAY, STRUCT
            dbus_message_iter_recurse(it, &u);
            ut += (typ == DBUS_TYPE_STRUCT ? "(" : "[") + text(&u) +
                  (typ == DBUS_TYPE_STRUCT ? ")" : "]");
        }
    }
    return ut;
}

// LÅTSASPANELEN. Allt på dess förbindelse sker i dess tråd; grindens steg
// lämnar över ett arbete och pumpar själv vidare — ikonen svarar i UI-tråden.
class Panel {
public:
    void start()
    {
        tråd_ = std::thread([this] { kör(); });
        gör([](Panel&) {});
    }
    ~Panel()
    {
        slut_ = true;
        if (tråd_.joinable())
            tråd_.join();
    }

    // Kör `f` i panelens tråd och pumpar appen tills den är klar.
    void gör(std::function<void(Panel&)> f)
    {
        std::atomic<bool> klar{false};
        {
            std::lock_guard<std::mutex> l(lås_);
            arbete_.push_back([this, f, &klar] {
                f(*this);
                klar = true;
                glaze::app().post([] {});   // väck pumpen
            });
        }
        pumpa([&] { return klar.load(); });
    }

    // Pumpar appen tills villkoret håller (högst 3 s).
    static bool pumpa(const std::function<bool()>& villkor)
    {
        const auto slut = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (!villkor()) {
            if (std::chrono::steady_clock::now() > slut)
                return false;
            varv_();
        }
        return true;
    }
    static std::function<void()> varv_;

    // --- i panelens tråd
    void bliVäktare()
    {
        dbus_bus_request_name(c_, "org.kde.StatusNotifierWatcher", 0, nullptr);
    }
    std::string fråga(const std::string& namn, const char* path, const char* iface,
                      const char* metod, const std::function<void(DBusMessage*)>& arg)
    {
        DBusMessage* m = dbus_message_new_method_call(namn.c_str(), path, iface, metod);
        if (arg)
            arg(m);
        DBusError e;
        dbus_error_init(&e);
        DBusMessage* r = dbus_connection_send_with_reply_and_block(c_, m, 2000, &e);
        dbus_message_unref(m);
        if (!r) {
            const std::string s = std::string("FEL ") + (e.name ? e.name : "?");
            dbus_error_free(&e);
            return s;
        }
        DBusMessageIter it;
        std::string     s = dbus_message_iter_init(r, &it) ? text(&it) : "";
        dbus_message_unref(r);
        return s;
    }
    bool finns(const std::string& namn)
    {
        return dbus_bus_name_has_owner(c_, namn.c_str(), nullptr) == TRUE;
    }

    std::vector<std::string> anmälda()
    {
        std::lock_guard<std::mutex> l(lås_);
        return anmälda_;
    }
    int signaler(const std::string& namn)
    {
        std::lock_guard<std::mutex> l(lås_);
        int n = 0;
        for (const std::string& s : signaler_)
            n += s == namn;
        return n;
    }

private:
    static DBusHandlerResult filter(DBusConnection* c, DBusMessage* m, void* d)
    {
        Panel& p = *static_cast<Panel*>(d);
        if (dbus_message_is_method_call(m, "org.kde.StatusNotifierWatcher",
                                        "RegisterStatusNotifierItem")) {
            const char* s = nullptr;
            dbus_message_get_args(m, nullptr, DBUS_TYPE_STRING, &s, DBUS_TYPE_INVALID);
            std::lock_guard<std::mutex> l(p.lås_);
            p.anmälda_.push_back(s ? s : "");
            return DBUS_HANDLER_RESULT_HANDLED;
        }
        if (dbus_message_get_type(m) == DBUS_MESSAGE_TYPE_SIGNAL) {
            std::lock_guard<std::mutex> l(p.lås_);
            p.signaler_.push_back(dbus_message_get_member(m));
        }
        (void)c;
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }
    void kör()
    {
        c_ = dbus_bus_get_private(DBUS_BUS_SESSION, nullptr);
        if (!c_)
            return;
        dbus_connection_set_exit_on_disconnect(c_, FALSE);
        dbus_connection_add_filter(c_, &filter, this, nullptr);
        dbus_bus_add_match(c_, "type='signal',interface='org.kde.StatusNotifierItem'",
                           nullptr);
        dbus_bus_add_match(c_, "type='signal',interface='com.canonical.dbusmenu'",
                           nullptr);
        while (!slut_) {
            dbus_connection_read_write_dispatch(c_, 5);
            std::function<void()> f;
            {
                std::lock_guard<std::mutex> l(lås_);
                if (!arbete_.empty()) {
                    f = std::move(arbete_.front());
                    arbete_.pop_front();
                }
            }
            if (f)
                f();
        }
        dbus_connection_close(c_);
        dbus_connection_unref(c_);
    }

    DBusConnection*                    c_ = nullptr;
    std::thread                        tråd_;
    std::atomic<bool>                  slut_{false};
    std::mutex                         lås_;
    std::deque<std::function<void()>>  arbete_;
    std::vector<std::string>           anmälda_, signaler_;
};
std::function<void()> Panel::varv_;

struct Fonster : glaze::AppWindow {
    using AppWindow::AppWindow;
};

// Id:t framför etiketten i menyns text: "(7 ['label' 'Avsluta'…".
int idFör(const std::string& layout, const std::string& etikett)
{
    const std::size_t e = layout.find("'label' '" + etikett + "'");
    if (e == std::string::npos)
        return -1;
    const std::size_t p = layout.rfind('(', e);
    return std::atoi(layout.c_str() + p + 1);
}

void grinden()
{
    Panel panel;
    panel.start();
    const std::string pid = std::to_string(::getpid());
    const std::string ett = "org.kde.StatusNotifierItem-" + pid + "-1";
    const std::string två = "org.kde.StatusNotifierItem-" + pid + "-2";

    int                   klick = 0, meny = 0, avsluta = 0, inre = 0, spärrad = 0;
    glaze::TrayIcon       t;
    const std::uint8_t    px[] = {10, 20, 30, 40};
    std::vector<std::uint8_t> rgba;
    for (int i = 0; i < 16 * 16; ++i)
        rgba.insert(rgba.end(), px, px + 4);
    t.setIcon(glaze::Bitmap(16, 16, rgba.data()));
    t.setToolTip("Mätaren");
    t.addItem({}, "Visa fil_namn");
    t.addCheck({}, "Ljud", false);
    t.addRadio({}, "Snabb", true);
    t.addSeparator({});
    t.addSubmenu({}, "Mer");
    t.addItem("Mer", "Djup");
    t.addItem({}, "Spärrad");
    t.setItemEnabled("Spärrad", false);
    t.addItem({}, "Avsluta");
    t.onClick       = [&] { ++klick; };
    t.onContextMenu = [&] {
        ++meny;
        t.setItemEnabled("Spärrad", meny == 2);
    };
    t.itemAtPath("Avsluta")->onClick                 = [&] { ++avsluta; };
    t.itemAtPath("Spärrad")->onClick                 = [&] { ++spärrad; };
    t.itemAtPath(glaze::MenuPath{"Mer", "Djup"})->onClick = [&] { ++inre; };

    // ---- B1
    check(!glaze::TrayIcon::isSupported(), "B1: utan väktare — isSupported() false");
    t.show();
    panel.gör([](Panel& p) { p.bliVäktare(); });
    Panel::pumpa([&] { return !panel.anmälda().empty(); });
    check(panel.anmälda() == std::vector<std::string>{ett} &&
              glaze::TrayIcon::isSupported(),
          "B1: när väktaren kommer anmäler sig ikonen själv",
          panel.anmälda().empty() ? "inget" : panel.anmälda().front());

    // ---- B2
    const auto egenskap = [&](const std::string& namn, const char* path,
                              const char* iface, const char* prop) {
        std::string s;
        panel.gör([&](Panel& p) {
            s = p.fråga(namn, path, "org.freedesktop.DBus.Properties", "Get",
                        [&](DBusMessage* m) {
                            dbus_message_append_args(m, DBUS_TYPE_STRING, &iface,
                                                     DBUS_TYPE_STRING, &prop,
                                                     DBUS_TYPE_INVALID);
                        });
        });
        return s;
    };
    const char* kItem = "org.kde.StatusNotifierItem";
    const std::string id = egenskap(ett, "/StatusNotifierItem", kItem, "Id");
    check(id == "'tray_dbus_gate'", "B2: Id är appens id", id);
    const std::string bild = egenskap(ett, "/StatusNotifierItem", kItem, "IconPixmap");
    check(bild.find("(16 16 [40 10 20 30 40 10 20 30 ") != std::string::npos,
          "B2: bilden — A, R, G, B med rak alfa", bild.substr(0, 60));
    const std::string tips = egenskap(ett, "/StatusNotifierItem", kItem, "ToolTip");
    check(tips == "('' [] 'Mätaren' '')", "B2: tooltipen", tips);
    check(egenskap(ett, "/StatusNotifierItem", kItem, "Menu") == "'/MenuBar'" &&
              egenskap(ett, "/StatusNotifierItem", kItem, "Finnsinte").rfind("FEL", 0) == 0,
          "B2: menyns plats, och en okänd egenskap är ett fel");

    // ---- B3
    const char* kMeny = "com.canonical.dbusmenu";
    const auto layout = [&] {
        std::string s;
        panel.gör([&](Panel& p) {
            s = p.fråga(ett, "/MenuBar", kMeny, "GetLayout", [](DBusMessage* m) {
                dbus_int32_t rot = 0, djup = -1;
                const char** inga = nullptr;
                dbus_message_append_args(m, DBUS_TYPE_INT32, &rot, DBUS_TYPE_INT32,
                                         &djup, DBUS_TYPE_ARRAY, DBUS_TYPE_STRING,
                                         &inga, 0, DBUS_TYPE_INVALID);
            });
        });
        return s;
    };
    const std::string m1 = layout();
    check(m1.find("'label' 'Visa fil__namn'") != std::string::npos &&
              m1.find("'label' 'Ljud' 'toggle-type' 'checkmark' 'toggle-state' 0") !=
                  std::string::npos &&
              m1.find("'label' 'Snabb' 'toggle-type' 'radio' 'toggle-state' 1") !=
                  std::string::npos &&
              m1.find("'type' 'separator'") != std::string::npos &&
              m1.find("'children-display' 'submenu' 'label' 'Mer'") !=
                  std::string::npos &&
              m1.find("'label' 'Spärrad' 'enabled' falskt") != std::string::npos,
          "B3: menyn med alla posttyper", m1);
    check(layout() == m1, "B3: en oförändrad meny behåller nummer och id");
    const int före = panel.signaler("LayoutUpdated");
    t.addItem({}, "Ny post");
    Panel::pumpa([&] { return panel.signaler("LayoutUpdated") > före; });
    const std::string m2 = layout();
    check(panel.signaler("LayoutUpdated") > före &&
              m2.find("'Ny post'") != std::string::npos &&
              m2.substr(0, m2.find(' ')) != m1.substr(0, m1.find(' ')),
          "B3: en ändrad meny säger till och får ett nytt nummer");

    // ---- B4
    const auto händelse = [&](int post, const char* vad) {
        std::string s;
        panel.gör([&](Panel& p) {
            s = p.fråga(ett, "/MenuBar", kMeny, "Event", [&](DBusMessage* m) {
                DBusMessageIter it, v;
                dbus_int32_t    i = post;
                dbus_uint32_t   tid = 0;
                dbus_message_iter_init_append(m, &it);
                dbus_message_iter_append_basic(&it, DBUS_TYPE_INT32, &i);
                dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &vad);
                dbus_message_iter_open_container(&it, DBUS_TYPE_VARIANT, "i", &v);
                dbus_message_iter_append_basic(&v, DBUS_TYPE_INT32, &i);
                dbus_message_iter_close_container(&it, &v);
                dbus_message_iter_append_basic(&it, DBUS_TYPE_UINT32, &tid);
            });
        });
        for (int i = 0; i < 3; ++i)   // den köade händelsen hinner fram
            panel.gör([](Panel&) {});
        return s;
    };
    händelse(idFör(m2, "Avsluta"), "clicked");
    händelse(idFör(m2, "Djup"), "clicked");
    check(avsluta == 1 && inre == 1,
          "B4: ett klick kör postens handler, också i en undermeny",
          std::to_string(avsluta) + " " + std::to_string(inre));
    händelse(idFör(m2, "Avsluta"), "hovered");
    händelse(idFör(m2, "Spärrad"), "clicked");
    check(avsluta == 1 && spärrad == 0,
          "B4: hovern och en inaktiv post kör ingenting");
    händelse(idFör(m2, "Ljud"), "clicked");
    const std::string m3 = layout();
    check(t.itemAtPath("Ljud")->checked &&
              m3.find("'label' 'Ljud' 'toggle-type' 'checkmark' 'toggle-state' 1") !=
                  std::string::npos,
          "B4: krysset bockas, och panelen ser det", m3);
    händelse(idFör(m2, "Avsluta"), "clicked");   // id ur den FÖRRA menyn
    check(avsluta == 1, "B4: ett id ur en gammal meny träffar ingen post");

    // ---- B5
    panel.gör([&](Panel& p) {
        p.fråga(ett, "/StatusNotifierItem", kItem, "Activate", [](DBusMessage* m) {
            dbus_int32_t x = 5, y = 6;
            dbus_message_append_args(m, DBUS_TYPE_INT32, &x, DBUS_TYPE_INT32, &y,
                                     DBUS_TYPE_INVALID);
        });
    });
    Panel::pumpa([&] { return klick > 0; });
    check(klick == 1, "B5: Activate är onClick", std::to_string(klick));
    händelse(0, "opened");
    händelse(0, "opened");
    check(meny == 2 && layout().find("'label' 'Spärrad' 'enabled' falskt") ==
                           std::string::npos,
          "B5: menyn öppnas → onContextMenu, och ändringen når panelen",
          std::to_string(meny));

    // ---- B6
    {
        Fonster modal("modal", 200, 120);
        modal.setModal(true);
        modal.setOffscreen(true);
        glaze::app().post([&] {
            händelse(idFör(layout(), "Avsluta"), "clicked");
            modal.close();
        });
        modal.run();
        check(avsluta == 1, "B6: under en modal körs ingen handler",
              std::to_string(avsluta));
    }

    // ---- B7
    glaze::TrayIcon u;
    u.show();
    Panel::pumpa([&] { return panel.anmälda().size() > 1; });
    bool ettFinns = false, tvåFinns = false;
    panel.gör([&](Panel& p) { tvåFinns = p.finns(två); });
    u.hide();
    bool tvåBorta = false;
    panel.gör([&](Panel& p) {
        for (int i = 0; i < 50 && p.finns(två); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        tvåBorta = !p.finns(två);
        ettFinns = p.finns(ett);
    });
    check(tvåFinns && tvåBorta && ettFinns,
          "B7: två namn, och hide() tar bort bara den enas");
    t.hide();
}

} // namespace

int main(int argc, char** argv)
{
    const bool inne = argc > 1 && std::strcmp(argv[1], "--inne") == 0;
    if (!inne) {
        if (std::system("command -v dbus-run-session >/dev/null 2>&1") != 0) {
            std::printf("tray_dbus_gate — dbus-run-session saknas, hoppas över\n");
            return 77;
        }
        // EN BUSS UTAN TJÄNSTER. Standardkonfigurationen startar skrivbordets
        // (portalen, gvfs, nyckelringen) så fort någon frågar efter dem, och
        // de monterar i användarens RIKTIGA $XDG_RUNTIME_DIR.
        char fil[] = "/tmp/tray_dbus_gate_XXXXXX";
        const int fd = ::mkstemp(fil);
        const std::string konf =
            "<!DOCTYPE busconfig PUBLIC '-//freedesktop//DTD D-Bus Bus "
            "Configuration 1.0//EN' 'http://www.freedesktop.org/standards/dbus/"
            "1.0/busconfig.dtd'><busconfig><type>session</type>"
            "<listen>unix:tmpdir=/tmp</listen><auth>EXTERNAL</auth>"
            "<policy context='default'><allow send_destination='*' "
            "eavesdrop='true'/><allow eavesdrop='true'/><allow own='*'/>"
            "</policy></busconfig>";
        if (fd < 0 ||
            ::write(fd, konf.data(), konf.size()) != ssize_t(konf.size()))
            return 1;
        ::close(fd);
        const std::string cmd = "dbus-run-session --config-file='" +
                                std::string(fil) + "' -- '" + argv[0] +
                                "' --inne " + (argc > 1 ? argv[1] : "");
        const int kod = std::system(cmd.c_str());
        ::unlink(fil);
        return kod == 0 ? 0 : 1;
    }
    g_verbose = argc > 2 && std::strcmp(argv[2], "-v") == 0;
    std::printf("tray_dbus_gate — systemfältet på Linux\n");
    dbus_threads_init_default();

    // Ett DOLT fönster pumpar; grinden körs inne i pumpen och pumpar vidare med
    // ett nästlat varv när den väntar på panelen.
    Fonster w("tray_dbus_gate", 200, 120);
    w.setOffscreen(true);
    Panel::varv_ = [] {
        Fonster      varv("varv", 50, 50);
        glaze::Timer t;
        varv.setOffscreen(true);
        t.setInterval(10);
        t.setSingleShot(true);
        t.onTick = [&] { varv.close(); };
        t.start();
        varv.run();
    };
    glaze::app().post([&] {
        grinden();
        w.close();
    });
    w.run();
    std::printf("%s  %d fall, %d fel\n", g_fails ? "FEL " : "OK  ", g_cases, g_fails);
    return g_fails ? 1 : 0;
}

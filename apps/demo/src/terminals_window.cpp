#include "terminals_window.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "demo_strings.h"
#include "demo_text.h"

namespace {

namespace str = demo::str;
using glaze::tr;

constexpr int   kFonsterB    = 1100;
constexpr int   kFonsterH    = 720;
constexpr int   kFonsterMinB = 480;
constexpr int   kFonsterMinH = 320;
constexpr int   kGlyf        = 16;

const char* const kNamnPrefix = "terminal";

std::filesystem::path env(const char* namn)
{
    const char* v = std::getenv(namn);
    return v && *v ? std::filesystem::path(v) : std::filesystem::path();
}

// Där den sparade layouten ligger, per användare.
std::filesystem::path layoutFil()
{
    std::filesystem::path rot;
#if defined(_WIN32)
    rot = env("APPDATA");
#elif defined(__APPLE__)
    if (const auto hem = env("HOME"); !hem.empty())
        rot = hem / "Library" / "Application Support";
#else
    rot = env("XDG_STATE_HOME");
    if (const auto hem = env("HOME"); rot.empty() && !hem.empty())
        rot = hem / ".local" / "state";
#endif
    if (rot.empty())
        rot = std::filesystem::temp_directory_path();
    return rot / "glazeui-demo" / "terminals.layout";
}

// En cell med en panel, i layoutsträngens form: lika vikt, aktiv, nålad, öppen
// och utan eget mått — så delas ytan lika.
std::string cell(const std::string& namn)
{
    return ";c=1;p=" + namn + ",1,0,1,0,0,0";
}

// Panelernas namn ur en layoutsträng, i strängens ordning.
std::vector<std::string> panelnamn(const std::string& layout)
{
    std::vector<std::string> ut;
    for (std::size_t i = 0; i < layout.size();) {
        const std::size_t slut = std::min(layout.find(';', i), layout.size());
        const std::string post = layout.substr(i, slut - i);
        if (post.rfind("p=", 0) == 0 || post.rfind("f=", 0) == 0)
            ut.push_back(post.substr(2, post.find(',') - 2));
        i = slut + 1;
    }
    return ut;
}

} // namespace

TerminalsWindow::TerminalsWindow()
{
    setTitle(tr(str::TermfTitel));
    setContentSize(kFonsterB, kFonsterH);
    setMinimumContentSize(kFonsterMinB, kFonsterMinH);
    byggMenyer();

    auto* full = topBar.addEnd<glaze::ToolButton>();
    full->name = "helskarm";
    full->setGlyphOnly(true);
    full->setImg(glaze::stockIcon(glaze::StockIcon::FullScreen, kGlyf,
                                  glaze::IconStyle::Mono));
    full->setToolTip(tr(str::TermfHelskarm));
    full->onClick = [this] { setFullscreen(true); };

    aterstallFull_       = menuBar.add<glaze::ToolButton>();
    aterstallFull_->name = "aterstallFull";
    aterstallFull_->setGlyphOnly(true);
    aterstallFull_->setImg(glaze::stockIcon(glaze::StockIcon::ExitFullScreen,
                                            kGlyf, glaze::IconStyle::Mono));
    aterstallFull_->setToolTip(tr(str::TermfUrHelskarm));
    aterstallFull_->onClick = [this] { setFullscreen(false); };
    aterstallFull_->hide();

    dock_       = add<glaze::DockHost>();
    dock_->name = "dock";
    dock_->dock = glaze::Dock::Fill;
    dock_->setShowCenter(false);
    dock_->onChange = [this] { stangStangda(); };

    auto* mitt = dock_->add<glaze::Panel>();
    auto* start = mitt->add<glaze::Button>(tr(str::TermfNy));
    start->setImg(glaze::stockIcon(glaze::StockIcon::Terminal, kGlyf,
                                   glaze::IconStyle::Auto));
    start->onClick = [this] { nyDelaStorst(); };

    onLoad = [this] {
        if (!aterstall())
            nyDelaStorst();
    };
}

void TerminalsWindow::byggMenyer()
{
    glaze::Menu& m = menuBar.addMenu(tr(str::TermfMeny));
    m.addItem(tr(str::TermfNy)).onClick   = [this] { nyDelaStorst(); };
    m.addItem(tr(str::TermfFlik)).onClick = [this] { ny(glaze::Dock::Fill); };
    m.addSeparator();
    m.addItem(tr(str::TermfDelaHoger)).onClick = [this] { ny(glaze::Dock::Right); };
    m.addItem(tr(str::TermfDelaNed)).onClick = [this] { ny(glaze::Dock::Bottom); };
    m.addSeparator();
    m.addItem(tr(str::TermfStang)).onClick = [this] { stang(aktiv()); };

    glaze::Menu& l = menuBar.addMenu(tr(str::TermfLayout));
    l.addItem(tr(str::TermfEnFem)).onClick  = [this] { layout1Over5(); };
    l.addItem(tr(str::TermfTreTva)).onClick = [this] { layout3Over2(); };
    l.addItem(tr(str::TermfEnTre)).onClick  = [this] { layout1Bredvid3(); };
    l.addSeparator();
    l.addItem(tr(str::TermfSpara)).onClick     = [this] { spara(); };
    l.addItem(tr(str::TermfAterstall)).onClick = [this] { aterstall(); };
    l.addSeparator();
    glaze::MenuItem& full = l.addItem(tr(str::TermfHelskarm));
    // Texten visar tangenten; F11 tas i `event()`, för en terminal i fokus äter
    // den annars.
    full.shortcut = glaze::Shortcut{gfx::Key::F11, 0};
    full.onClick  = [this] { setFullscreen(!isFullscreen()); };
    menuBar.setInTitleBar(true);
    menuBar.show();

    snabbmeny_.addItem(tr(str::DocknKopiera)).onClick = [this] {
        for (const Ruta& r : rutor_)
            if (r.panel == aktiv())
                r.terminal->copy();
    };
    snabbmeny_.addItem(tr(str::DocknKlistra)).onClick = [this] {
        for (const Ruta& r : rutor_)
            if (r.panel == aktiv())
                r.terminal->paste(gfx::clipboardText());
    };
    snabbmeny_.addSeparator();
    snabbmeny_.addItem(tr(str::TermfFlik)).onClick = [this] {
        ny(glaze::Dock::Fill);
    };
    snabbmeny_.addItem(tr(str::TermfDelaHoger)).onClick = [this] {
        ny(glaze::Dock::Right);
    };
    snabbmeny_.addItem(tr(str::TermfDelaNed)).onClick = [this] {
        ny(glaze::Dock::Bottom);
    };
    snabbmeny_.addSeparator();
    snabbmeny_.addItem(tr(str::TermfStang)).onClick = [this] { stang(aktiv()); };
}

bool TerminalsWindow::event(const gfx::Event& e)
{
    // Läget kan också bytas av skrivbordets egen genväg.
    if (e.type == gfx::EventType::WindowFullscreenChanged) {
        isFullscreen() ? aterstallFull_->show() : aterstallFull_->hide();
        return true;
    }
    if (e.key != gfx::Key::F11)
        return false;
    if (e.type == gfx::EventType::KeyUp) {
        f11Nere_ = false;
        return true;
    }
    if (e.type != gfx::EventType::KeyDown)
        return false;
    if (!f11Nere_)
        setFullscreen(!isFullscreen());
    f11Nere_ = true;
    return true;
}

// ------------------------------------------------------------ terminalerna

TerminalsWindow::Ruta TerminalsWindow::skapa(const std::string& namn)
{
    std::string n = namn;
    for (int i = 1; n.empty(); ++i) {
        const std::string prov = kNamnPrefix + std::to_string(i);
        if (std::none_of(rutor_.begin(), rutor_.end(),
                         [&](const Ruta& r) { return r.panel->name == prov; }))
            n = prov;
    }

    Ruta r;
    r.panel         = dock_->add<glaze::DockPanel>(tr(str::TermfMeny));
    r.panel->name   = n;
    r.terminal      = r.panel->add<glaze::Terminal>();
    r.terminal->dock = glaze::Dock::Fill;
    rutor_.push_back(r);

    r.panel->onFocus         = [this, p = r.panel] { aktiv_ = p; };
    r.terminal->onTitleChange = [r] {
        if (r.terminal->title().empty())
            r.panel->setText(tr(str::TermfMeny));
        else
            r.panel->setText(r.terminal->title());
    };
    r.terminal->onExit        = [this, p = r.panel] { stang(p); };
    r.terminal->onContextMenu = [this, r](glaze::Widget* s,
                                          glaze::ContextMenuArgs& e) {
        aktiv_                      = r.panel;
        snabbmeny_.items[0].enabled = r.terminal->hasSelection();
        snabbmeny_.popupAt(*s, e.x, e.y);
    };
    if (!r.terminal->start())
        r.terminal->feedOutput(trs(str::TermFel) + r.terminal->lastError());
    return r;
}

glaze::DockPanel* TerminalsWindow::aktiv() const
{
    if (aktiv_)
        return aktiv_;
    return rutor_.empty() ? nullptr : rutor_.back().panel;
}

void TerminalsWindow::ny(glaze::Dock var)
{
    glaze::DockPanel* const mal = aktiv();
    const Ruta              r   = skapa();
    if (mal && var == glaze::Dock::Fill)
        dock_->dockPanel(*r.panel, *mal, var);
    else if (mal)
        dock_->splitPanel(*r.panel, *mal, var);
    r.terminal->focus();
}

void TerminalsWindow::nyDelaStorst()
{
    const gfx::Sizef yta = aktiv() ? aktiv()->actualSize() : gfx::Sizef{};
    ny(yta.w >= yta.h ? glaze::Dock::Right : glaze::Dock::Bottom);
}

void TerminalsWindow::stang(glaze::DockPanel* p)
{
    const auto it = std::find_if(rutor_.begin(), rutor_.end(),
                                 [p](const Ruta& r) { return r.panel == p; });
    if (it == rutor_.end())
        return;
    rutor_.erase(it);
    if (aktiv_ == p)
        aktiv_ = nullptr;
    dock_->removePanel(*p);
}

void TerminalsWindow::stangStangda()
{
    std::vector<glaze::DockPanel*> stangda;
    for (const Ruta& r : rutor_)
        if (!r.panel->isVisible())
            stangda.push_back(r.panel);
    for (glaze::DockPanel* p : stangda)
        stang(p);
}

// ------------------------------------------------------------ layouterna

void TerminalsWindow::forbered(std::size_t antal)
{
    while (rutor_.size() > antal)
        stang(rutor_.back().panel);
    while (rutor_.size() < antal)
        skapa();
}

void TerminalsWindow::layout1Over5()
{
    forbered(6);
    std::string s = "v2;s=top" + cell(rutor_[0].panel->name) + ";s=bottom";
    for (std::size_t i = 1; i < rutor_.size(); ++i)
        s += cell(rutor_[i].panel->name);
    dock_->setLayout(s);
}

void TerminalsWindow::layout3Over2()
{
    forbered(5);
    std::string s = "v2;s=top";
    for (std::size_t i = 0; i < rutor_.size(); ++i) {
        if (i == 3)
            s += ";s=bottom";
        s += cell(rutor_[i].panel->name);
    }
    dock_->setLayout(s);
}

void TerminalsWindow::layout1Bredvid3()
{
    forbered(4);
    std::string s = "v2;s=left" + cell(rutor_[0].panel->name) + ";s=left";
    for (std::size_t i = 1; i < rutor_.size(); ++i)
        s += cell(rutor_[i].panel->name);
    dock_->setLayout(s);
}

void TerminalsWindow::spara()
{
    const std::filesystem::path fil = layoutFil();
    std::error_code             fel;
    std::filesystem::create_directories(fil.parent_path(), fel);
    std::ofstream ut(fil, std::ios::binary | std::ios::trunc);
    ut << dock_->layout();
    if (!ut.flush())
        glaze::messageBox(*this, trs(str::TermfSparaFel), title(),
                          glaze::MessageBoxButtons::OK,
                          glaze::MessageBoxType::Error);
}

// Panelerna ska finnas FÖRE `setLayout`, som slår upp dem på namnet. En terminal
// som redan har ett sparat namn behålls med det som körs i den.
bool TerminalsWindow::aterstall()
{
    std::ifstream     in(layoutFil(), std::ios::binary);
    const std::string s{std::istreambuf_iterator<char>(in), {}};
    const std::vector<std::string> namn = panelnamn(s);
    if (namn.empty())
        return false;
    const std::vector<Ruta> fore = rutor_;
    for (const Ruta& r : fore)
        if (std::find(namn.begin(), namn.end(), r.panel->name) == namn.end())
            stang(r.panel);
    for (const std::string& n : namn)
        if (std::none_of(rutor_.begin(), rutor_.end(),
                         [&](const Ruta& r) { return r.panel->name == n; }))
            skapa(n);
    return dock_->setLayout(s);
}

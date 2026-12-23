// preview_tree — se .h. Det finns EN vandring, och den är headless-grindbar.

#include "preview_tree.h"

#include <algorithm>

namespace bld {

void drawPreviewTree(glaze::Widget& w, const glaze::Ctx& c)
{
    // SYNLIGHETSVAKTEN — speglar `AppWindow::drawTree`, som returnerar
    // tidigt för osynliga widgets. Utan den ritas barnen till en DOLD Panel
    // i canvasen men inte i appen, och remsraden nedan ritar overlay-lister
    // på en dold panel: `Panel::drawAfterChildren` kollar inte `visible_` —
    // det är `render()` som skyddar `draw()`, och kroken går utanför den.
    if (!w.isVisible())
        return;

    // WIDGETENS EGEN RECT MÅSTE BÄRAS I CTX:T UNDER draw() — `Draw::phys`
    // projicerar varje ritanrop mot `c.box`, så en widget som ritas med
    // osatt box lägger allt i en NOLLSTOR rect och blir helt osynlig.
    glaze::Ctx wc = c;
    wc.box        = w.resolve(c);
    // BILDENS STEG och DEN TOMMA REKTEN — som i `drawTree`: steget
    // också utan yta, ritningen (egen och efter barnen) bara med.
    const bool yta = wc.box.w > 0.0f && wc.box.h > 0.0f;
    w.frameStep();
    if (yta)
        w.render(wc);

    if (!w.children().empty()) {
        glaze::Ctx cc = c;
        cc.area       = w.childArea(c);
        // RADIEN FÖLJER MED: samma anrop som
        // `AppWindow::drawTree`, med samma `Widget`-virtuella par
        // (`clipRect`/`clipRadius`) — pariteten är strukturell, och den
        // grindas av preview_gate:s ordagranna sekvens.
        const bool doClip = w.clipsChildren();
        if (doClip)
            c.r->pushClip(w.clipRect(c), w.clipRadius(c));
        // DET FRÄMRE BARNET
        // ritas SIST, precis som i `AppWindow::drawTree` — en öppen
        // overlay hade annars hamnat under huvudytan i previewn.
        // Ett LYFT barn ritas inte här utan i `drawPreviewLifted`.
        glaze::Widget* fram = w.frontChild();
        if (fram && (fram->parent() != &w || fram->isLifted()))
            fram = nullptr;
        for (glaze::Widget* ch : w.children())
            if (ch != fram && !ch->isLifted())
                drawPreviewTree(*ch, cc);
        if (fram)
            drawPreviewTree(*fram, cc);
        if (doClip)
            c.r->popClip();
    }

    // OVERLAY-REMSORNA, sist och UTANFÖR barnklippet — exakt som
    // `drawTree` gör. Ctx:t är widgetens eget (`wc`, med satt box), och
    // ordningen följer av placeringen: efter barnloopen, efter `popClip`.
    if (yta)
        w.drawAfterChildren(wc);
}

std::vector<glaze::Widget*> previewLifted(glaze::Widget& root)
{
    std::vector<glaze::Widget*> ut;
    const auto samla = [&ut](auto&& själv, glaze::Widget& w) -> void {
        for (glaze::Widget* ch : w.children()) {
            if (ch->isLifted())
                ut.push_back(ch);
            själv(själv, *ch);
        }
    };
    samla(samla, root);
    return ut;
}

bool previewShown(const glaze::Widget& w, const glaze::Widget& root)
{
    for (const glaze::Widget* x = &w; x && x != &root; x = x->parent()) {
        if (!x->isVisible())
            return false;
        if (x->parent() &&
            (!x->parent()->showsChildren() || !x->parent()->showsChild(*x)))
            return false;
    }
    return true;
}

glaze::Ctx previewLiftedCtx(const glaze::Widget& w, const glaze::Widget& root,
                            const glaze::Ctx& c)
{
    std::vector<const glaze::Widget*> kedja;   // förfäderna under roten
    for (const glaze::Widget* p = w.parent(); p && p != &root; p = p->parent())
        kedja.push_back(p);
    glaze::Ctx lc = c;
    for (std::size_t i = kedja.size(); i-- > 0;) {
        const glaze::Widget& p     = *kedja[i];
        const glaze::Widget& nästa = i == 0 ? w : *kedja[i - 1];
        glaze::Ctx           cc    = lc;
        cc.area                    = p.childArea(lc);
        if (const glaze::Theme::Variant* t = p.childTheme(nästa, cc))
            cc.theme = t;
        lc = cc;
    }
    return lc;
}

gfx::Rectf previewLiftedClip(const glaze::Widget& w, const glaze::Ctx& lc,
                             const glaze::Ctx& c)
{
    const gfx::Rectf r  = w.liftedRect(lc);
    const float      x0 = std::max(r.x, c.area.x);
    const float      y0 = std::max(r.y, c.area.y);
    const float      x1 = std::min(r.x + r.w, c.area.x + c.area.w);
    const float      y1 = std::min(r.y + r.h, c.area.y + c.area.h);
    return gfx::Rectf{x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
}

void drawPreviewLifted(glaze::Widget& root, const glaze::Ctx& c)
{
    for (glaze::Widget* l : previewLifted(root)) {
        if (!previewShown(*l, root))
            continue;
        const glaze::Ctx lc = previewLiftedCtx(*l, root, c);
        const gfx::Rectf k  = previewLiftedClip(*l, lc, c);
        if (k.w <= 0.0f || k.h <= 0.0f)
            continue;
        c.r->pushClip(k);
        drawPreviewTree(*l, lc);
        c.r->popClip();
    }
}

} // namespace bld

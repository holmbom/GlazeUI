// d3d11_drop.cpp — släppmålet: OLE:s IDropTarget per fönster (d3d11_drop.h).

#include "d3d11_drop.h"

#include <ole2.h>
#include <shellapi.h>   // DragQueryFileW
#include <shlobj.h>     // IDropTargetHelper, CLSID_DragDropHelper
#include <wrl/client.h>

#include <string>
#include <vector>

#include "../drop_util.h"
#include "d3d11_backend.h"

namespace gfx {

using Microsoft::WRL::ComPtr;

namespace {

// EN rad per process och fel: OLE gick inte att starta, respektive
// RegisterDragDrop vägrade.
bool g_oleLoggad = false;
bool g_registerLoggad = false;

// OLE:s effekter är fasadens bitar (DROPEFFECT_COPY/MOVE/LINK = 1/2/4).
static_assert(DROPEFFECT_COPY == kDropCopy && DROPEFFECT_MOVE == kDropMove &&
                  DROPEFFECT_LINK == kDropLink,
              "DROPEFFECT och kDrop* måste vara samma bitar");
constexpr DWORD kDropMask = DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK;
// `DragQueryFileW` med det här indexet svarar med antalet filer.
constexpr UINT kFileCountIndex = 0xFFFFFFFF;

// Tangenterna ur OLE:s `grfKeyState` — källprogrammet har tangentbordet
// under draget, så `GetKeyState` i vår tråd svarar inte.
std::uint32_t modsOf(DWORD keys)
{
    std::uint32_t m = 0;
    if (keys & MK_CONTROL)
        m |= kModCtrl;
    if (keys & MK_SHIFT)
        m |= kModShift;
    if (keys & MK_ALT)
        m |= kModAlt;
    return m;
}

// Filerna ur CF_HDROP och texten ur CF_UNICODETEXT.
DropPayload läsLast(IDataObject* d)
{
    DropPayload p;
    p.complete = true;
    if (!d)
        return p;

    FORMATETC fe{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM sm{};
    if (SUCCEEDED(d->GetData(&fe, &sm))) {
        HDROP h = static_cast<HDROP>(sm.hGlobal);
        const UINT antal = DragQueryFileW(h, kFileCountIndex, nullptr, 0);
        std::vector<std::string> vägar;
        for (UINT i = 0; i < antal; ++i) {
            // Längden först — en lång sökväg ryms inte i MAX_PATH.
            const UINT n = DragQueryFileW(h, i, nullptr, 0);
            if (n == 0)
                continue;
            std::wstring w(n, L'\0');
            DragQueryFileW(h, i, w.data(), n + 1);
            vägar.push_back(toUtf8(w));
        }
        ReleaseStgMedium(&sm);
        if (!vägar.empty())
            p.formats.emplace_back(kMimeUriList, fileUriList(vägar));
    }

    fe.cfFormat = CF_UNICODETEXT;
    sm          = STGMEDIUM{};
    if (SUCCEEDED(d->GetData(&fe, &sm))) {
        std::string text = unicodeText(sm.hGlobal);   // urklippets väg
        ReleaseStgMedium(&sm);
        if (!text.empty())
            p.formats.emplace_back(kMimeText, std::move(text));
    }
    return p;
}

// OLE:s mål. Referensräknat — OLE håller det tills RevokeDragDrop, och ett
// anrop kan komma medan fönstret rivs: `klipp` gör målet till ett som
// alltid svarar nej.
class Mål final : public IDropTarget {
public:
    Mål(HWND h, WindowId id) : hwnd_(h), id_(id)
    {
        CoCreateInstance(CLSID_DragDropHelper, nullptr, CLSCTX_INPROC_SERVER,
                         IID_PPV_ARGS(&helper_));   // valfri — bara bilden
    }

    void klipp()
    {
        hwnd_ = nullptr;
        helper_.Reset();
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDropTarget) {
            *ppv = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG n = InterlockedDecrement(&ref_);
        if (n == 0)
            delete this;
        return n;
    }

    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* d, DWORD keys, POINTL pt,
                                        DWORD* effect) override
    {
        if (!effect)
            return E_INVALIDARG;
        if (!hwnd_) {
            *effect = DROPEFFECT_NONE;
            return S_OK;
        }
        besök_ = drop::nextId();
        drop::publish(besök_, läsLast(d));
        svar_   = fråga(EventType::DragEnter, keys, pt, *effect);
        *effect = svar_;
        if (helper_) {
            POINT p{pt.x, pt.y};
            helper_->DragEnter(hwnd_, d, &p, *effect);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragOver(DWORD keys, POINTL pt, DWORD* effect) override
    {
        if (!effect)
            return E_INVALIDARG;
        if (!hwnd_ || besök_ == 0) {
            *effect = DROPEFFECT_NONE;
            return S_OK;
        }
        svar_   = fråga(EventType::DragOver, keys, pt, *effect);
        *effect = svar_;
        if (helper_) {
            POINT p{pt.x, pt.y};
            helper_->DragOver(&p, *effect);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragLeave() override
    {
        if (hwnd_ && besök_ != 0) {
            Event e;
            e.type     = EventType::DragLeave;
            e.windowId = id_;
            e.dropId   = besök_;
            drop::dispatch(e);
        }
        if (helper_)
            helper_->DragLeave();
        besök_ = 0;
        svar_  = DROPEFFECT_NONE;
        return S_OK;
    }

    // SLÄPPET köas: OLE får sitt svar nu, och appens `onDrop` körs i
    // pumpen efteråt — ingen OS-loop väntar på den.
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* d, DWORD keys, POINTL pt,
                                   DWORD* effect) override
    {
        if (!effect)
            return E_INVALIDARG;
        const DWORD svar = (hwnd_ && besök_ != 0) ? (svar_ & *effect) : DROPEFFECT_NONE;
        if (hwnd_ && besök_ != 0) {
            drop::publish(besök_, läsLast(d));
            Event e     = händelse(EventType::Drop, keys, pt);
            e.dropActions = static_cast<std::uint8_t>(svar);
            pushEvent(e);
        }
        *effect = svar;
        if (helper_) {
            POINT p{pt.x, pt.y};
            helper_->Drop(d, &p, *effect);
        }
        besök_ = 0;
        svar_  = DROPEFFECT_NONE;
        return S_OK;
    }

private:
    ~Mål() = default;

    Event händelse(EventType t, DWORD keys, POINTL pt) const
    {
        POINT p{pt.x, pt.y};
        ScreenToClient(hwnd_, &p);
        Event e;
        e.type     = t;
        e.windowId = id_;
        e.mouseX   = static_cast<float>(p.x);
        e.mouseY   = static_cast<float>(p.y);
        e.mods     = modsOf(keys);
        e.dropId   = besök_;
        return e;
    }

    // Enter och Over: drophandlern svarar synkront, inom OLE:s mask.
    DWORD fråga(EventType t, DWORD keys, POINTL pt, DWORD tillåtna)
    {
        Event e       = händelse(t, keys, pt);
        e.dropActions = static_cast<std::uint8_t>(tillåtna & kDropMask);
        const DWORD svar = drop::dispatch(e);
        // `dispatch` kan ha kört appens kod som stängde fönstret.
        if (!hwnd_)
            return DROPEFFECT_NONE;
        return svar & tillåtna & kDropMask;
    }

    LONG                       ref_   = 1;
    HWND                       hwnd_  = nullptr;
    WindowId                   id_    = 0;
    std::uint32_t              besök_ = 0;
    DWORD                      svar_  = DROPEFFECT_NONE;
    ComPtr<IDropTargetHelper>  helper_;
};

} // namespace

struct D3dDropTarget::Impl {
    HWND hwnd = nullptr;
    Mål* mål  = nullptr;
    bool ole  = false;   // vår OleInitialize — balanseras i detach
};

D3dDropTarget::D3dDropTarget()  = default;
D3dDropTarget::~D3dDropTarget() { detach(); }

void D3dDropTarget::attach(HWND hwnd, const Window& win)
{
    detach();
    auto impl  = std::make_unique<Impl>();
    impl->hwnd = hwnd;
    // OLE i STA på UI-tråden — RegisterDragDrop kräver OleInitialize, inte
    // bara CoInitialize. En tråd som redan är MTA får inga släpp.
    const HRESULT hr = OleInitialize(nullptr);
    impl->ole        = SUCCEEDED(hr);
    if (!impl->ole) {
        if (!g_oleLoggad) {
            g_oleLoggad = true;
            log("OLE kunde inte startas (0x%08lx) — fönstren tar inte emot "
                "drag från andra program", static_cast<unsigned long>(hr));
        }
        impl_ = std::move(impl);
        return;
    }
    impl->mål = new Mål(hwnd, win.id());
    const HRESULT reg = RegisterDragDrop(hwnd, impl->mål);
    if (FAILED(reg)) {
        if (!g_registerLoggad) {
            g_registerLoggad = true;
            log("RegisterDragDrop misslyckades (0x%08lx) — fönstret tar inte "
                "emot drag från andra program", static_cast<unsigned long>(reg));
        }
        impl->mål->klipp();
        impl->mål->Release();
        impl->mål = nullptr;
    }
    impl_ = std::move(impl);
}

void D3dDropTarget::detach()
{
    if (!impl_)
        return;
    // Klipp FÖRST: RevokeDragDrop kan släppa sista referensen, och ett anrop
    // som kommer under rivningen ska svara nej utan att röra fönstret.
    if (impl_->mål) {
        impl_->mål->klipp();
        RevokeDragDrop(impl_->hwnd);
        impl_->mål->Release();
    }
    if (impl_->ole)
        OleUninitialize();
    impl_.reset();
}

// Fönster har en skärmposition här — appen bär dem själv.
bool beginAppDrag(Window&, Window*, float, float)
{
    return false;
}

void carryInAppDrag(Window&, float, float) {}

bool appDragCarriesWindows()
{
    return false;
}

} // namespace gfx

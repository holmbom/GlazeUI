#pragma once
// SLÄPPMÅLET i D3D11-backenden — intern header, får aldrig inkluderas
// utanför backend_d3d11/.
//
// Ett drag från ett annat program (Utforskaren, en webbläsare) över
// fönstret: OLE:s `IDropTarget`, registrerat per fönster med
// `RegisterDragDrop`. OLE anropar målet på UI-tråden medan pumpen väntar,
// och svaret (effekten i `*pdwEffect`) måste ges i samma anrop — därför går
// DragEnter, DragOver och DragLeave synkront genom drophandlern
// (`drop::dispatch`, ../drop_util.h), medan släppet köas som `EventType::Drop`
// efter att OLE fått sitt svar. Lasten — filerna (CF_HDROP) som
// `text/uri-list` och texten (CF_UNICODETEXT) — läses i inträdet och igen i
// släppet. `IDropTargetHelper` visar källans bild över fönstret när skalet
// har den. Kräver OLE i STA på UI-tråden; går det inte loggas det EN gång
// och fönstret tar inte emot drag.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <memory>

namespace gfx {

class Window;

class D3dDropTarget {
public:
    D3dDropTarget();
    ~D3dDropTarget();
    D3dDropTarget(const D3dDropTarget&)            = delete;
    D3dDropTarget& operator=(const D3dDropTarget&) = delete;

    // När OS-fönstret VISAS första gången (styrplattans regel — ett
    // offscreen-fönster visas aldrig och kopplas aldrig). `win` ger
    // fönstrets id till händelserna.
    void attach(HWND hwnd, const Window& win);
    // Före DestroyWindow. Idempotent; ett sent OLE-anrop svarar nej.
    void detach();
    bool attached() const { return impl_ != nullptr; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gfx

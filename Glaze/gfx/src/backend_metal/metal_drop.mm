// metal_drop.mm — släppmålets last och masker (metal_backend.h). Vyns
// NSDraggingDestination-metoder står i metal_window.mm, med resten av
// event-översättningen.

#include "metal_backend.h"

namespace gfx {

DropPayload dropPayloadFrom(NSPasteboard* pb)
{
    DropPayload p;
    p.complete = true;
    if (!pb)
        return p;

    // Filerna: bara fil-URL:er, och en filreferens (`/.file/id=…`) löses
    // till sin sökväg med `filePathURL`.
    NSArray<NSURL*>* urls =
        [pb readObjectsForClasses:@[ NSURL.class ]
                          options:@{NSPasteboardURLReadingFileURLsOnlyKey : @YES}];
    std::vector<std::string> vägar;
    for (NSURL* u in urls) {
        NSURL* fil = u.filePathURL;
        if (!fil)
            continue;
        const char* s = fil.fileSystemRepresentation;
        if (s && *s)
            vägar.emplace_back(s);
    }
    if (!vägar.empty())
        p.formats.emplace_back(kMimeUriList, fileUriList(vägar));

    NSString* text = [pb stringForType:NSPasteboardTypeString];
    if (text.length > 0)
        if (const char* s = text.UTF8String)
            p.formats.emplace_back(kMimeText, s);
    return p;
}

std::uint8_t dropActionsFrom(NSDragOperation mask)
{
    std::uint8_t a = 0;
    if (mask & (NSDragOperationCopy | NSDragOperationGeneric))
        a |= kDropCopy;
    if (mask & NSDragOperationMove)
        a |= kDropMove;
    if (mask & NSDragOperationLink)
        a |= kDropLink;
    return a;
}

NSDragOperation dragOperationFor(std::uint8_t reply, NSDragOperation mask)
{
    if (reply & kDropCopy)
        return (mask & NSDragOperationCopy) ? NSDragOperationCopy
                                            : NSDragOperationGeneric;
    if ((reply & kDropMove) && (mask & NSDragOperationMove))
        return NSDragOperationMove;
    if ((reply & kDropLink) && (mask & NSDragOperationLink))
        return NSDragOperationLink;
    return NSDragOperationNone;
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

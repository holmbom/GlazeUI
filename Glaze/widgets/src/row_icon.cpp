// row_icon — se row_icon.h. Inga tal och inga färger här: måtten ur
// `c.style`, bildens mått ur `Draw::imageSize`.

#include "row_icon.h"

#include "glaze/draw.h"

namespace glaze::rowicon {

float side(const Ctx& c, const ImageSource& img, float set)
{
    if (set > 0.0f)
        return set;
    const float k = img.valid() ? img.sizeClass() : 0.0f;
    return k > 0.0f ? k : c.style->iconFallback;
}

gfx::Sizef box(const Ctx& c, const ImageSource& img, float set)
{
    const float s = side(c, img, set);
    if (!img.valid())
        return gfx::Sizef{s, s};
    const gfx::Sizef n = Draw::imageSize(c, img);
    if (n.w <= 0.0f || n.h <= 0.0f)
        return gfx::Sizef{s, s};
    return gfx::Sizef{s * n.w / n.h, s};
}

gfx::Sizef fitHeight(gfx::Sizef box, float maxH)
{
    if (box.h <= maxH || box.h <= 0.0f)
        return box;
    const float k = maxH > 0.0f ? maxH / box.h : 0.0f;
    return gfx::Sizef{box.w * k, box.h * k};
}

} // namespace glaze::rowicon

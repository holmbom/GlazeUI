#pragma once

namespace gfx {

// Backend-neutrala geometri-typer — de enda punkt-/storleks-/rektangel-
// typerna i publika API:er. Flyttal i fysiska px — logiska mått
// multipliceras med uiScale före de hamnar här.

struct Pointf {
    float x = 0.0f;
    float y = 0.0f;
};

struct Sizef {
    float w = 0.0f;
    float h = 0.0f;
};

struct Rectf {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    // Punkt-i-rektangel — ersätter de lokala inRect-hjälparna.
    constexpr bool contains(float px, float py) const
    {
        return px >= x && px < x + w && py >= y && py < y + h;
    }

    // Den OMSLUTANDE rektangeln av två — en skada av både gammal och ny yta.
    constexpr Rectf united(const Rectf& o) const
    {
        const float x0 = x < o.x ? x : o.x;
        const float y0 = y < o.y ? y : o.y;
        const float x1 = x + w > o.x + o.w ? x + w : o.x + o.w;
        const float y1 = y + h > o.y + o.h ? y + h : o.y + o.h;
        return Rectf{x0, y0, x1 - x0, y1 - y0};
    }
};

} // namespace gfx

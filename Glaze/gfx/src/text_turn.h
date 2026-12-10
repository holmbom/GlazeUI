#pragma once
// TEXTEN VRIDEN ETT KVARTS VARV — regeln för en glyfs hörn, EN gång för de
// tre backendarna (`Renderer::drawTextTurned`). Backend-neutral och
// header-only (ingen CMake-rad, som font_fallback.h).
//
// En glyf ritas som i `drawText`: en kvadrant av fontens atlas, 1:1 i
// fysiska px och NEAREST. Vriden är det SAMMA kvadrant med hörnens uv
// omkastade — glyfens pixlar flyttas, ingenting omsamplas — så den vridna
// raden är den raka raden vriden, pixel för pixel.
//
// Rymderna: `glyf` är glyfens rekt i det RAKA blockets lokala px (origo i
// blockets övre vänstra hörn, x längs raden, y nedåt; heltal, som `drawText`
// fäster dem), `blockB` × `blockH` det raka blockets bredd (textens, avrundad)
// och höjd (radens, avrundad), och (x, y) det VRIDNA blockets hörn på målet.
//
//   Up    (lx, ly) → (x + ly,           y + blockB − lx)   moturs
//   Down  (lx, ly) → (x + blockH − ly,  y + lx)            medurs

#include "gfx/geometry.h"
#include "gfx/text.h"

namespace gfx::detail {

// Den vridna glyfen: rekten på målet och uv i dess fyra hörn — övre vänstra,
// övre högra, nedre vänstra, nedre högra.
struct TurnedGlyph {
    Rectf dst;
    float u[4];
    float v[4];
};

inline TurnedGlyph turnGlyph(float x, float y, float blockB, float blockH,
                             const Rectf& glyf, const Rectf& uv, TextTurn turn)
{
    const float u0 = uv.x, v0 = uv.y, u1 = uv.x + uv.w, v1 = uv.y + uv.h;
    TurnedGlyph t{};
    if (turn == TextTurn::Up) {
        // Glyfens övre högra hörn hamnar överst till vänster.
        t.dst = {x + glyf.y, y + blockB - (glyf.x + glyf.w), glyf.h, glyf.w};
        const float u[4] = {u1, u1, u0, u0};
        const float v[4] = {v0, v1, v0, v1};
        for (int i = 0; i < 4; ++i) {
            t.u[i] = u[i];
            t.v[i] = v[i];
        }
    } else {
        // Glyfens nedre vänstra hörn hamnar överst till vänster.
        t.dst = {x + blockH - (glyf.y + glyf.h), y + glyf.x, glyf.h, glyf.w};
        const float u[4] = {u0, u0, u1, u1};
        const float v[4] = {v1, v0, v1, v0};
        for (int i = 0; i < 4; ++i) {
            t.u[i] = u[i];
            t.v[i] = v[i];
        }
    }
    return t;
}

} // namespace gfx::detail

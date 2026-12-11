// overlay_watch — se .h.

#include "overlay_watch.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "glaze/app.h"
#include "glaze/timer.h"
#include "glaze/widget.h"

#include "ease.h"

namespace glaze::detail {

bool holdsFocus(const Widget& w)
{
    if (w.focused())
        return true;
    for (const Widget* b : w.children())
        if (holdsFocus(*b))
            return true;
    return false;
}

bool pressIn(const Widget& w)
{
    if (w.pressed())
        return true;
    for (const Widget* b : w.children())
        if (pressIn(*b))
            return true;
    return false;
}

void syncLeaveTimer(Timer& t, bool watching, int delayMs)
{
    if (!watching) {
        t.stop();   // no-op när den inte går
        return;
    }
    const int ms = std::max(delayMs, Timer::kMinIntervalMs);
    if (t.isRunning() && t.interval() == ms)
        return;
    t.setInterval(ms);   // en gående timer startas om med perioden
    if (!t.isRunning())
        t.start();
}

float glideMs(int helaMs, float from, float to)
{
    return static_cast<float>(helaMs) * std::abs(to - from);
}

bool glideStep(float from, float to, std::uint64_t start, float ms,
               std::uint64_t nu, float& now)
{
    const double t = ms > 0.0f ? static_cast<double>(nu - start) /
                                     static_cast<double>(ms)
                               : 1.0;
    if (t >= 1.0) {
        now = to;
        return false;
    }
    now = from + (to - from) * static_cast<float>(easeInOut(t));
    return true;
}

void postStepOnce(Widget& w, bool& posted, std::function<void()> steg)
{
    if (posted)
        return;
    posted                        = true;
    const std::weak_ptr<char> liv = w.lifeToken();
    bool* const               flagga = &posted;
    glaze::app().post([liv, flagga, steg = std::move(steg)] {
        if (liv.expired())
            return;   // widgeten dog innan steget kom fram
        *flagga = false;
        steg();
    });
}

} // namespace glaze::detail

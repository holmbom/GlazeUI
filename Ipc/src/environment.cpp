// Miljöns sammanslagning — ren std. Namnjämförelsen, processens miljö och
// programuppslaget är OS:ets (os_win.cpp, os_posix.cpp).

#include <algorithm>

#include "glaze_ipc/environment.h"

namespace glaze::ipc {

EnvList applyEnvironment(EnvList base, const std::vector<EnvChange>& changes)
{
    for (const EnvChange& c : changes) {
        const auto it = std::find_if(base.begin(), base.end(), [&](const auto& p) {
            return sameEnvironmentName(p.first, c.name);
        });
        if (!c.value) {
            if (it != base.end())
                base.erase(it);
        } else if (it != base.end()) {
            it->second = *c.value;
        } else {
            base.emplace_back(c.name, *c.value);
        }
    }
    return base;
}

} // namespace glaze::ipc

#pragma once

#include <algorithm>

namespace tob {

// The average of an effect that a cast gives for `seconds`, whole or falling evenly to 0, with a cast every `cycle` seconds;
// a new cast starts it again. 0 when nothing is cast.
inline double castAverage(double seconds, bool fades, double cycle) {
    if (seconds <= 0.0 || cycle <= 0.0) return 0.0;
    if (!fades) return std::min(1.0, seconds / cycle);
    return cycle >= seconds ? seconds / (2.0 * cycle) : 1.0 - cycle / (2.0 * seconds);
}

} // namespace tob

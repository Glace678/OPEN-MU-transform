#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace Core::Time
{
inline int NominalRefresh(double hertz)
{
    // A 143.98 Hz mode is marketed as 144 Hz; the pacer uses the exact rate.
    return std::isfinite(hertz) && hertz >= 1.0 && hertz <= 10000.0 ? static_cast<int>(std::lround(hertz)) : 60;
}

inline std::vector<int> DisplayFrameRates(double hertz, int savedRate = 0)
{
    constexpr std::array presets{30, 60, 75, 90, 120, 144, 165, 180, 200, 240, 300, 360, 480};
    const int            maximum = NominalRefresh(hertz);
    std::vector<int>     result;
    for (int preset : presets)
        if (preset < maximum)
            result.push_back(preset);
    // Keep an explicitly configured in-range cap (including touch slider values).
    if (savedRate > 0 && savedRate < maximum && !std::binary_search(result.begin(), result.end(), savedRate))
        result.insert(std::lower_bound(result.begin(), result.end(), savedRate), savedRate);
    result.push_back(maximum);
    return result;
}
}

#pragma once
#include <algorithm>
#include <cstdint>
#include <ctime>
#include <string>

namespace jrc
{
    // A Unix millisecond timestamp as a UTC date, "YYYY-MM-DD"; negative times read as the epoch.
    inline std::string utc_date(int64_t unix_ms)
    {
        const auto seconds = static_cast<std::time_t>(std::max<int64_t>(0, unix_ms) / 1000);
        std::tm date{};
#ifdef _WIN32
        gmtime_s(&date, &seconds);
#else
        gmtime_r(&seconds, &date);
#endif
        char text[16];
        std::strftime(text, sizeof(text), "%Y-%m-%d", &date);
        return text;
    }
}

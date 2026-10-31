#pragma once

#include <cstdint>
#include <algorithm>

namespace jrc
{
    inline int16_t recovery_gain(int32_t base, int32_t bonus, float rate, int32_t current, int32_t maximum,
        bool sitting)
    {
        int32_t gain = static_cast<int32_t>((base + bonus) * rate * (sitting ? 1.5f : 1.0f));
        return static_cast<int16_t>(std::clamp(gain, 0, std::max(0, maximum - current)));
    }

    class RecoveryClock
    {
    public:
        bool update(uint16_t elapsed, bool resting, bool needed, uint32_t interval)
        {
            if (!resting || !needed || interval == 0)
            {
                reset();
                return false;
            }

            elapsed_ms += elapsed;
            if (elapsed_ms < interval)
                return false;
            elapsed_ms %= interval;
            return true;
        }

        void reset()
        {
            elapsed_ms = 0;
        }

    private:
        uint32_t elapsed_ms = 0;
    };
}

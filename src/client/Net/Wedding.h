#pragma once
#include <cstdint>
#include <string>

namespace jrc::wedding
{
    // The officiator's line for a ceremony step the wedding scripts send (0 start, 1 blessings, 4 married), else
    // empty: the v83 ceremony-end packet only hid the officiator's line.
    std::string step_text(uint32_t step, bool ceremony_ended);
}

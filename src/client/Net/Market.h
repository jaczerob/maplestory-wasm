#pragma once

#include <cstdint>

namespace jrc::market
{
    // Maple Trading System commands. Entry and pages answer with the market view, leaving with the field.
    void enter();
    // Requests a listing page; category 0 lists every kind, 1-5 name an inventory type.
    void browse(int32_t category, int32_t page);
    void leave();
}

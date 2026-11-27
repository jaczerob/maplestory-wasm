#pragma once
#include <cstdint>
#include <tuple>
#include <vector>

namespace jrc::key_bindings
{
    // (key, type, action); type 0 clears the key.
    using Updates = std::vector<std::tuple<int32_t, uint8_t, int32_t>>;

    // Persists key slot changes the UI has already applied locally.
    void change(const Updates& updates);
}

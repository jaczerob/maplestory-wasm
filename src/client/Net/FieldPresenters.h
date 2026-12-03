#pragma once
#include <cstdint>
#include <string>

namespace jrc
{
    // Presenters the typed field calls after owner inventory, quest, storage and Cash Shop changes.

    // Recomputes stats and refreshes the windows that show inventory counts.
    void inventory_changed();
    // status 1 starts or updates a quest, 2 completes it, anything else removes it.
    void quest_record_changed(int16_t qid, int8_t status, const std::string& progress, int64_t completed);
    // Shows the storage refusal for mode 0x0A, 0x0B, 0x0C or 0x11; other modes show nothing.
    void show_storage_error(int8_t mode);
    // The Cash Shop refusal text for a result code.
    std::string cash_shop_error(uint8_t code);
}

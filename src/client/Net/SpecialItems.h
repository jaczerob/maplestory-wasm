#pragma once
#include "../Character/Inventory/InventoryType.h"
#include "../Template/Rectangle.h"

#include <cstdint>

namespace jrc::special_items
{
    // Catch items, bag scrolling with Legendary Spirit, White Scrolls and stored EXP exist on the typed wire only.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
#else
    inline constexpr bool SUPPORTED = false;
#endif
    inline constexpr int32_t WHITE_SCROLL = 2340000;
    inline constexpr const char* NO_TARGET = "There is no monster to catch nearby.";
    inline constexpr const char* CATCH_MISSED = "The monster resisted the catch.";
    inline constexpr const char* CATCH_REFUSED = "You cannot catch that monster.";
    inline constexpr const char* NO_STORED_EXP = "You have no stored EXP to redeem.";
    inline constexpr const char* CHOOSE_TARGET = "Choose the equipment to scroll.";
    inline constexpr const char* WHITE_SCROLL_QUESTION = "Use a White Scroll? If the scroll fails, the upgrade slot is kept.";

    constexpr bool catch_item(int32_t item_id) { return item_id / 10000 == 227; }
    constexpr bool scroll(int32_t item_id) { return item_id / 10000 == 204; }

    // A catch item's target monster and its catch area relative to the owner; mob_id 0 without one (Net/CatchInfo.cpp).
    struct CatchInfo
    {
        int32_t mob_id = 0;
        Rectangle<int16_t> range;
    };
    CatchInfo catch_info(int32_t item_id);

    // Throws a catch item at the closest live target monster in its area; says so when there is none.
    void throw_item(int32_t item_id);
    // True when the owner's Legendary Spirit lets a scroll target an EQUIP bag item.
    bool spirit();
    // Shows the hint for choosing a Legendary Spirit target.
    void ask_target();
    // Scrolls the EQUIPPED or EQUIP item at `target` with the USE scroll at `scroll_slot`, first asking whether to
    // spend a held White Scroll.
    void enhance(int16_t scroll_slot, InventoryType::Id tab, int16_t target);
    // Grants the EXP stored by Solomon items.
    void redeem();
}

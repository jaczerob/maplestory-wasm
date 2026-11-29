#include "SpecialItems.h"

#ifdef KITTY_TYPED_GAME
#include "InventoryWire.h"
#include "TypedField.h"
#include "Handlers/MessagingHandlers.h"
#include "../Character/SkillId.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UINotice.h"
#endif

namespace jrc::special_items
{
#ifdef KITTY_TYPED_GAME
    using game::TypedField;

    void throw_item(int32_t item_id)
    {
        const auto info = catch_info(item_id);
        auto& stage = Stage::get();
        const auto origin = stage.get_player().get_position();
        auto range = info.range;
        range.shift(origin);
        const int32_t oid = info.mob_id ? stage.get_mobs().closest_of(info.mob_id, range, origin) : 0;
        if (oid) TypedField::get().use_catch_item(item_id, oid);
        else messaging::show_status(Text::RED, NO_TARGET);
    }

    bool spirit() { return Stage::get().get_player().get_skills().get_level(SkillId::LEGENDARY_SPIRIT) > 0; }
    void ask_target() { messaging::show_status(Text::WHITE, CHOOSE_TARGET); }

    void enhance(int16_t scroll_slot, InventoryType::Id tab, int16_t target)
    {
        const auto send = [scroll_slot, tab, target](bool white) {
            TypedField::get().enhance_equipment(scroll_slot, tab, target, white);
        };
        if (Stage::get().get_player().get_inventory().count_items(WHITE_SCROLL) > 0)
            UI::get().emplace<UIYesNo>(WHITE_SCROLL_QUESTION, send, "Use", "Don't use", "White Scroll");
        else
            send(false);
    }

    void redeem() { TypedField::get().redeem_gacha_exp(); }
#else
    bool spirit() { return false; }
    void ask_target() {}
    void enhance(int16_t, InventoryType::Id, int16_t) {}
    void redeem() {}
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
    // tab is EQUIPPED (client slot) or, with Legendary Spirit, EQUIP; both items are named as the server checks them.
    void TypedField::enhance_equipment(int16_t scroll_slot, InventoryType::Id tab, int16_t target, bool white_scroll)
    {
        if (scroll_slot <= 0 || target <= 0 || (tab != InventoryType::EQUIPPED && tab != InventoryType::EQUIP)) return;
        const auto& inventory = Stage::get().get_player().get_inventory();
        const auto scroll_id = inventory.get_item_id(InventoryType::USE, scroll_slot);
        const auto target_id = inventory.get_item_id(tab, target);
        if (!scroll_id || !target_id) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_enhance_equipment_tag;
        cmd.body.enhance_equipment = {scroll_slot, scroll_id, true, wire_slot(tab, target), target_id, white_scroll};
        send_inventory(cmd, kitty_game_v1_InventoryArrangement_INVENTORY_ARRANGEMENT_UNSPECIFIED);
    }

    void TypedField::use_catch_item(int32_t item_id, int32_t oid)
    {
        if (!special_items::catch_item(item_id) || oid <= 0) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_use_catch_item_tag;
        cmd.body.use_catch_item = {item_id, oid};
        send_special(cmd);
    }

    void TypedField::redeem_gacha_exp()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_redeem_gacha_exp_tag;
        send_special(cmd);
    }

    // One catch or redemption at a time; presses while one is pending send nothing.
    void TypedField::send_special(ClientEnvelope& cmd)
    {
        if (!active_ || special_) return;
        special_ = send(cmd);
        catching_ = cmd.which_body == kitty_game_v1_ClientEnvelope_use_catch_item_tag;
    }

    // Applied changes arrive as owner deltas and item or EXP notices; misses and refusals are shown.
    void TypedField::special_item_result(uint64_t request, kitty_game_v1_SpecialItemOutcome outcome)
    {
        if (!request || request != special_) return;
        special_ = 0;
        if (outcome == kitty_game_v1_SpecialItemOutcome_SPECIAL_ITEM_OUTCOME_APPLIED) return;
        const bool missed = outcome == kitty_game_v1_SpecialItemOutcome_SPECIAL_ITEM_OUTCOME_MISSED;
        messaging::show_status(Text::RED, !catching_ ? special_items::NO_STORED_EXP :
            missed ? special_items::CATCH_MISSED : special_items::CATCH_REFUSED);
    }
}
#endif

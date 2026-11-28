#include "PlayerInfo.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "Handlers/MessagingHandlers.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UICharInfo.h"
#include "../IO/UITypes/UICharInfoData.h"
#include "../IO/UITypes/UIPlayerMenu.h"
#include "../IO/UITypes/UIStatusBar.h"
#endif

namespace jrc::player_info
{
#ifdef KITTY_TYPED_GAME
    bool request(int32_t character_id) { return game::TypedField::get().request_character_info(character_id); }
    bool request_self() { return game::TypedField::get().request_own_info(); }
    bool give_fame(int32_t character_id, bool raise) { return game::TypedField::get().give_fame(character_id, raise); }

    std::string fame_text(const kitty_game_v1_FameResult& result)
    {
        switch (result.outcome) {
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_ACCEPTED:
            return std::string(result.raise ? "You raised" : "You dropped") + " their fame to " +
                std::to_string(result.fame) + ".";
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_ABSENT:
            return "That character is no longer here.";
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_INVALID_TARGET:
            return "You cannot give fame to yourself.";
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_LEVEL_TOO_LOW:
            return "You must be level 15 to give fame.";
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_NOT_TODAY:
            return "You can give fame once a day.";
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_NOT_THIS_MONTH:
            return "You can give this character fame once a month.";
        default:
            return "Fame is unavailable right now.";
        }
    }

    Profile profile(const kitty_game_v1_CharacterInfo& info)
    {
        const auto text = [](const char* value) { return value ? std::string(value) : std::string(); };
        Profile result;
        result.character_id = info.character_id;
        result.name = text(info.name);
        result.guild = text(info.guild_name);
        result.alliance = text(info.alliance_name);
        result.level = info.level;
        result.job_id = info.job_id;
        result.fame = info.fame;
        result.medal = info.medal_item_id;
        for (pb_size_t i = 0; i < info.pets_count; ++i) {
            const auto& pet = info.pets[i];
            result.pets.push_back({pet.item_id, text(pet.name), pet.level, pet.tameness, pet.fullness});
        }
        if (info.has_mount) result.mount = Profile::Mount{info.mount.item_id, info.mount.level, info.mount.exp, info.mount.tiredness};
        result.wish_list_available = info.wish_list_available;
        result.wish_list.assign(info.wish_list_sns, info.wish_list_sns + info.wish_list_sns_count);
        result.medal_quests.assign(info.medal_quest_ids, info.medal_quest_ids + info.medal_quest_ids_count);
        if (info.has_monster_book) {
            const auto& book = info.monster_book;
            result.book = Profile::Book{book.level, book.normal_cards, book.special_cards, book.total_cards,
                book.cover_card_id, book.cover_mob_id_available ? std::optional<uint32_t>(book.cover_mob_id) : std::nullopt};
        }
        for (pb_size_t i = 0; i < info.equipped_items_count; ++i) {
            const auto& item = info.equipped_items[i];
            result.equips.push_back({item.item_id, item.slot, item.cash});
        }
        return result;
    }
#else
    bool request(int32_t) { return false; }
    bool request_self() { return false; }
    bool give_fame(int32_t, bool) { return false; }
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
    bool TypedField::request_character_info(int32_t character_id)
    {
        if (!active_ || character_id <= 0) return false;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_request_character_info_tag;
        cmd.body.request_character_info.character_id = character_id;
        info_ = send(cmd);
        return info_ != 0;
    }

    bool TypedField::request_own_info() { return request_character_info(owner_); }

    bool TypedField::give_fame(int32_t character_id, bool raise)
    {
        if (!active_ || fame_ || character_id <= 0 || character_id == owner_) return false;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_give_fame_tag;
        cmd.body.give_fame.character_id = character_id;
        cmd.body.give_fame.raise = raise;
        fame_ = send(cmd);
        return fame_ != 0;
    }

    // A found profile opens the character info window; a refusal prints a red status line.
    void TypedField::character_info(const kitty_game_v1_CharacterInfoResult& result)
    {
        info_ = 0;
        if (result.outcome == kitty_game_v1_CharacterInfoOutcome_CHARACTER_INFO_OUTCOME_FOUND && result.has_info) {
            const auto id = result.info.character_id;
            UI::get().emplace<UICharInfo>(player_info::profile(result.info), id == owner_, char_info::look(id));
            return;
        }
        const char* text = result.outcome == kitty_game_v1_CharacterInfoOutcome_CHARACTER_INFO_OUTCOME_ABSENT ?
            "That character is no longer here." : "Character info is unavailable right now.";
        if (auto statusbar = UI::get().get_element<UIStatusbar>()) statusbar->send_chatline(text, UIChatbar::RED);
    }

    // Like v83 SET_TAMING_MOB_INFO, the open info window shows the growth; the owner also hears of a level up.
    void TypedField::mount_stats(const kitty_game_v1_ActorMountStats& stats)
    {
        if (auto window = UI::get().get_element<UICharInfo>(); window && window->target() == stats.actor_id)
            window->mount_changed(stats.level, stats.exp, stats.tiredness);
        if (stats.actor_id == owner_ && stats.leveled_up)
            messaging::show_status(Text::WHITE, "Your mount grew to level " + std::to_string(stats.level) + ".");
    }

    // Shows the outcome in the open player menu or info window and as a status line, red for a refusal.
    void TypedField::fame_result(const kitty_game_v1_FameResult& result)
    {
        fame_ = 0;
        const auto text = player_info::fame_text(result);
        const bool accepted = result.outcome == kitty_game_v1_FameOutcome_FAME_OUTCOME_ACCEPTED;
        if (auto menu = UI::get().get_element<UIPlayerMenu>()) menu->fame_answered(text);
        if (auto window = UI::get().get_element<UICharInfo>()) window->fame_answered(text, accepted, result.fame);
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(text, accepted ? UIChatbar::WHITE : UIChatbar::RED);
    }
}
#endif

#include "TypedField.h"

#include "FieldPresentation.h"
#include "Messaging.h"
#include "MonsterBook.h"
#include "../Data/ItemData.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIStatusBar.h"

// TypedField glue for the D14 field presentation fields; text is in FieldPresentation, art in Char and MapMobs.
namespace jrc::game
{
    // Like v83 SPAWN_PLAYER, a spawned or updated actor shows its guild tag and active item effect.
    void TypedField::show_actor_tags(const kitty_game_v1_FieldActor& actor)
    {
        auto character = Stage::get().get_character(actor.character.character_id);
        if (!character) return;
        const auto& guild = actor.guild;
        character->set_guild(actor.has_guild && guild.name ? guild.name : "", guild.emblem);
        if (character->get_item_effect() != actor.item_effect_id) character->set_item_effect(actor.item_effect_id);
    }

    // v83 GUILD_MARK_CHANGED keeps the tag's name and replaces its emblem.
    void TypedField::guild_emblem(const kitty_game_v1_GuildEmblemShown& shown)
    {
        auto character = Stage::get().get_character(shown.character_id);
        if (character && !character->get_guild().empty()) character->set_guild(character->get_guild(), shown.emblem);
    }

    // SHOW_FOREIGN_EFFECT 13 for other members; the owner's gain already played with its book change, so it only
    // hears that a full card was not added. A script item buff plays for everyone.
    bool TypedField::presentation_effect(const kitty_game_v1_ActorEffect& e)
    {
        switch (e.which_effect) {
        case kitty_game_v1_ActorEffect_monster_card_gained_tag: {
            const auto& card = e.effect.monster_card_gained;
            if (e.actor_id != owner_) Stage::get().show_character_effect(e.actor_id, CharEffect::MONSTER_CARD);
            else if (card.full) messaging::show_status(Text::RED, presentation::card_full_line(monster_book::card_name(card.card_id)));
            return true;
        }
        case kitty_game_v1_ActorEffect_item_buff_tag:
            if (auto character = Stage::get().get_character(e.actor_id))
                character->show_item_buff(e.effect.item_buff.item_id);
            return true;
        default:
            return false;
        }
    }

    // A summon attack shows its skill's attack hit art on each target.
    void TypedField::summon_hits(const kitty_game_v1_SummonChanged& change)
    {
        if (change.action != kitty_game_v1_SummonAction_SUMMON_ACTION_ATTACK) return;
        for (pb_size_t i = 0; i < change.target_mob_object_ids_count; ++i)
            Stage::get().get_mobs().show_summon_hit(change.target_mob_object_ids[i], change.state.skill_id);
    }

    void TypedField::area_info(const kitty_game_v1_OwnerAreaInfo& records)
    {
        auto& quests = Stage::get().get_player().get_quests();
        quests.clear_area_info();
        for (pb_size_t i = 0; i < records.records_count; ++i)
            quests.set_area_info(records.records[i].area_id, records.records[i].info ? records.records[i].info : "");
    }

    void TypedField::area_info_changed(const kitty_game_v1_AreaInfoChanged& changed)
    {
        if (!changed.has_record) return;
        const auto& record = changed.record;
        Stage::get().get_player().get_quests().set_area_info(record.area_id, record.info ? record.info : "");
    }

    // The v83 Gachapon megaphone; an equipment prize shows its stats while hovered.
    void TypedField::gachapon(const kitty_game_v1_GachaponNotice& n)
    {
        auto statusbar = UI::get().get_element<UIStatusbar>();
        if (!statusbar) return;
        const auto line = presentation::gachapon_line(n.winner_name ? n.winner_name : "", n.town ? n.town : "",
            ItemData::get(n.item_id).get_name());
        if (n.has_equipment) statusbar->send_tooltip_line(line, UIChatbar::YELLOW, presentation::equipment_tooltip(n.equipment));
        else statusbar->send_chatline(line, UIChatbar::YELLOW);
    }
}

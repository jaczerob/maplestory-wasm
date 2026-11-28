#include "UICharInfoData.h"

#include "../Components/QuestText.h"
#include "../../Data/CashShopCatalog.h"
#include "../../Data/QuestData.h"
#include "../../Gameplay/Stage.h"

namespace jrc::char_info
{
    std::optional<CharLook> look(int32_t character_id)
    {
        auto& stage = Stage::get();
        if (stage.get_player().get_oid() == character_id) return stage.get_player().get_look();
        if (auto other = stage.get_chars().get_char(character_id)) return other->get_look();
        return std::nullopt;
    }

    int32_t wish_item(int32_t sn)
    {
        const auto* offer = CashShopCatalog::get().find(sn);
        return offer ? offer->item_id : 0;
    }

    std::string mob_name(int32_t mob_id) { return QuestText::mob_name(mob_id); }

    std::string quest_name(int32_t quest_id)
    {
        const auto& quest = QuestData::get(quest_id);
        return quest.is_valid() && !quest.get_name().empty() ? quest.get_name() : "Quest " + std::to_string(quest_id);
    }
}

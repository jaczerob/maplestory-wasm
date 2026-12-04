#include "char_info_data_stub.h"

#include "client/IO/UITypes/UICharInfoData.h"

namespace jrc
{
    // A look without art: nothing loads, and draws only record their position.
    CharEquips::CharEquips() {}
    CharLook::CharLook() : body(nullptr), hair(nullptr), face(nullptr) {}
    CharLook::CharLook(const LookEntry& entry) : CharLook() { test_support::built_looks.push_back(entry); }
    void CharLook::draw(Point<int16_t> pos, bool, Stance::Id, Expression::Id) const
    {
        test_support::look_draws.push_back(pos);
    }

    namespace char_info
    {
        std::optional<CharLook> look(int32_t character_id)
        {
            if (!test_support::field_looks.count(character_id)) return std::nullopt;
            return CharLook();
        }

        int32_t wish_item(int32_t sn)
        {
            const auto item = test_support::wish_items.find(sn);
            return item == test_support::wish_items.end() ? 0 : item->second;
        }

        std::string mob_name(int32_t mob_id)
        {
            const auto name = test_support::mob_names.find(mob_id);
            return name == test_support::mob_names.end() ? "Monster " + std::to_string(mob_id) : name->second;
        }

        std::string quest_name(int32_t quest_id)
        {
            const auto name = test_support::quest_names.find(quest_id);
            return name == test_support::quest_names.end() ? "Quest " + std::to_string(quest_id) : name->second;
        }
    }
}

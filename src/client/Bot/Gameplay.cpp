#include "Runtime.h"
#include "Trade.h"

#include "../Gameplay/MapleMap/Npc.h"
#include "../Gameplay/MapleMap/Reactor.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UINpcTalk.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIShop.h"
#include "../IO/UITypes/UIStatusBar.h"
#include "../Net/Packets/GameplayPackets.h"
#include "../Net/Packets/InventoryPackets.h"
#include "../Net/Packets/MessagingPackets.h"
#include "../Net/Packets/PlayerPackets.h"
#include "../Net/Packets/QuestPackets.h"
#include "../Util/Misc.h"
#include "nlnx/nx.hpp"

#include <charconv>
#include <sstream>

namespace jrc::bot
{
    namespace
    {
        enum class TradeAction : int8_t
        {
            Create = 0, Invite = 2, Decline = 3, Visit = 4, Room = 5,
            Exit = 0xA, Item = 0xF, Meso = 0x10, Confirm = 0x11
        };

        class TradePacket : public OutPacket
        {
        public:
            explicit TradePacket(TradeAction action) : OutPacket(0x7B)
            {
                write_byte(static_cast<int8_t>(action));
                if (action == TradeAction::Create) write_byte(3);
            }
            explicit TradePacket(const std::string& target) : TradePacket(TradeAction::Invite)
            {
                write_string(target);
            }
            explicit TradePacket(int32_t mesos) : TradePacket(TradeAction::Meso)
            {
                write_int(mesos);
            }
            TradePacket(InventoryType::Id tab, int16_t slot, int16_t count) : TradePacket(TradeAction::Item)
            {
                write_byte(static_cast<int8_t>(tab));
                write_short(slot);
                write_short(count);
            }
        };

        struct TradeState
        {
            bool invite = false;
            bool room = false;
            bool joined = false;
            bool accepting = false;
            int result = -1;
            int32_t offer = 0;
        } trade;

        template<class T> Optional<T> active_window()
        {
            auto window = UI::get().get_element<T>();
            return window && window->is_active() ? window : Optional<T>{};
        }

        void string_value(std::ostream& output, std::string_view value)
        {
            constexpr char digits[] = "0123456789abcdef";
            output << '"';
            for (unsigned char byte : value)
            {
                if (byte == '"' || byte == '\\')
                    output << '\\' << byte;
                else if (byte < 32)
                    output << "\\u00" << digits[byte >> 4] << digits[byte & 15];
                else
                    output << byte;
            }
            output << '"';
        }

        void position(std::ostream& output, Point<int16_t> point)
        {
            output << ",\"x\":" << point.x() << ",\"y\":" << point.y();
        }

        void field_geometry(std::ostream& out, int32_t map_id)
        {
            const auto map = nl::nx::map["Map"]["Map" + std::to_string(map_id / 100000000)]
                [string_format::extend_id(map_id, 9) + ".img"];
            const auto portals = map["portal"];
            bool comma = false;
            out << ",\"portals\":[";
            for (const auto& portal : portals)
            {
                if (comma) out << ',';
                comma = true;
                out << "{\"name\":";
                string_value(out, static_cast<std::string>(portal["pn"]));
                out << ",\"type\":" << static_cast<int32_t>(portal["pt"])
                    << ",\"to\":" << static_cast<int32_t>(portal["tm"])
                    << ",\"x\":" << static_cast<int32_t>(portal["x"])
                    << ",\"y\":" << static_cast<int32_t>(portal["y"])
                    << ",\"script\":";
                string_value(out, static_cast<std::string>(portal["script"]));
                out << '}';
            }
            out << "],\"climbs\":[";
            comma = false;
            for (const auto& ladder : map["ladderRope"])
            {
                if (comma) out << ',';
                comma = true;
                out << "{\"x\":" << static_cast<int32_t>(ladder["x"])
                    << ",\"y1\":" << static_cast<int32_t>(ladder["y1"])
                    << ",\"y2\":" << static_cast<int32_t>(ladder["y2"])
                    << ",\"ladder\":" << (static_cast<int32_t>(ladder["l"]) != 0) << '}';
            }
            out << "],\"seats\":[";
            comma = false;
            for (const auto& seat : map["seat"])
            {
                if (comma) out << ',';
                comma = true;
                out << "{\"x\":" << seat.x() << ",\"y\":" << seat.y() << '}';
            }
            out << ']';
        }
    }

    void TradeHandler::handle(InPacket& packet) const
    {
        switch (static_cast<TradeAction>(packet.read_byte()))
        {
        case TradeAction::Invite:
            if (packet.read_byte() == 3) trade.invite = true;
            break;
        case TradeAction::Room:
            if (packet.read_byte() != 3) break;
            trade.room = true;
            trade.joined = trade.accepting;
            trade.invite = trade.accepting = false;
            trade.result = -1;
            trade.offer = 0;
            break;
        case TradeAction::Visit:
            if (trade.room && packet.read_byte() == 1)
            {
                trade.joined = true;
                trade.result = -1;
            }
            break;
        case TradeAction::Exit:
            if (!trade.room) break;
            packet.read_byte();
            trade.result = packet.read_byte();
            if (trade.joined || trade.result != 2) trade.room = trade.joined = false;
            break;
        case TradeAction::Meso:
            if (trade.room && packet.read_byte() == 0) trade.offer = packet.read_int();
            break;
        default:
            break;
        }
    }

    std::string inspect()
    {
        auto& stage = Stage::get();
        auto& player = stage.get_player();
        const auto& stats = player.get_stats();
        const auto& inv = player.get_inventory();
        const auto& quests = player.get_quests();
        const auto& point = player.get_position();
        std::ostringstream out;
        out << std::boolalpha << "{\"ok\":true,\"map_id\":" << stage.get_mapid();
        position(out, point);
        out << ",\"trade_invite\":" << trade.invite << ",\"trade_room\":" << trade.room
            << ",\"trade_joined\":" << trade.joined << ",\"trade_offer\":" << trade.offer
            << ",\"trade_result\":" << trade.result;
        out << ",\"level\":" << player.get_level() << ",\"exp\":" << stats.get_exp()
            << ",\"hp\":" << stats.get_stat(Maplestat::HP) << ",\"mp\":" << stats.get_stat(Maplestat::MP)
            << ",\"ap\":" << stats.get_stat(Maplestat::AP) << ",\"sp\":" << stats.get_stat(Maplestat::SP)
            << ",\"str\":" << stats.get_stat(Maplestat::STR) << ",\"meso\":" << inv.get_meso()
            << ",\"snails\":" << player.get_skilllevel(1000)
            << ",\"dead\":" << player.is_dead() << ",\"sitting\":" << player.is_sitting()
            << ",\"climbing\":" << player.is_climbing() << ",\"facing_left\":" << player.getflip();

        if (auto hud = active_window<UIStatusbar>())
            out << ",\"party_id\":" << hud->get_party_id() << ",\"invite\":" << hud->get_pending_party_invite_id()
                << ",\"leader\":" << hud->get_party_leader_id() << ",\"party_size\":" << hud->get_party_members().size()
                << ",\"chat_lines\":" << hud->bot_chat_lines();

        out << ",\"dialog\":";
        if (auto talk = active_window<UINpcTalk>())
        {
            out << "{\"prompt\":";
            string_value(out, talk->bot_prompt());
            out << ",\"options\":[";
            bool comma = false;
            for (const auto& option : talk->bot_options())
            {
                if (comma) out << ',';
                comma = true;
                string_value(out, option);
            }
            out << "]}";
        }
        else
            out << "null";

        out << ",\"notice\":" << static_cast<bool>(active_window<UINotice>()) << ",\"shop\":[";
        bool comma = false;
        if (auto shop = active_window<UIShop>())
            for (const auto id : shop->bot_stock())
            {
                if (comma) out << ',';
                comma = true;
                out << id;
            }

        out << "],\"npcs\":[";
        comma = false;
        for (const auto& entry : *stage.get_npcs().get_npcs())
        {
            const auto& npc = static_cast<const Npc&>(*entry.second);
            if (!npc.is_active()) continue;
            if (comma) out << ',';
            comma = true;
            out << "{\"id\":" << npc.get_id();
            position(out, npc.get_position());
            out << '}';
        }

        out << "],\"mobs\":[";
        comma = false;
        for (const auto oid : stage.get_mobs().alive_by_distance(point))
        {
            if (comma) out << ',';
            comma = true;
            out << "{\"oid\":" << oid;
            position(out, stage.get_mobs().get_mob_position(oid));
            out << '}';
        }
        out << "],\"drops\":[";
        comma = false;
        for (const auto& entry : stage.get_drops().visible_drops())
        {
            if (!entry.second->is_active()) continue;
            if (comma) out << ',';
            comma = true;
            out << "{\"oid\":" << entry.first;
            position(out, entry.second->get_position());
            out << '}';
        }

        out << "],\"reactors\":[";
        comma = false;
        for (const auto& entry : stage.get_reactors().visible_reactors())
        {
            const auto& reactor = static_cast<const Reactor&>(*entry.second);
            if (!reactor.is_active()) continue;
            if (comma) out << ',';
            comma = true;
            out << "{\"oid\":" << entry.first << ",\"state\":" << static_cast<int>(reactor.bot_state())
                << ",\"attackable\":" << reactor.is_attackable();
            position(out, reactor.get_position());
            out << '}';
        }

        out << "],\"inventory\":[";
        comma = false;
        for (int8_t i = InventoryType::EQUIP; i < InventoryType::LENGTH; ++i)
        {
            const auto tab = static_cast<InventoryType::Id>(i);
            for (const auto slot : inv.get_slots(tab))
            {
                if (comma) out << ',';
                comma = true;
                out << "{\"item\":" << inv.get_item_id(tab, slot) << ",\"count\":" << inv.get_item_count(tab, slot)
                    << ",\"tab\":" << static_cast<int>(tab) << ",\"slot\":" << slot << '}';
            }
        }

        const auto quest_ids = [&](const auto& records) {
            bool first = true;
            for (const auto& record : records)
            {
                if (!first) out << ',';
                first = false;
                out << record.first;
            }
        };
        out << "],\"started\":[";
        quest_ids(quests.get_started());
        out << "],\"progress\":[";
        quest_ids(quests.get_in_progress());
        out << "],\"complete\":[";
        quest_ids(quests.get_completed());
        out << ']';
        field_geometry(out, stage.get_mapid());
        out << '}';
        return out.str();
    }

    const char* act(std::string_view command, std::string_view argument)
    {
        auto& stage = Stage::get();
        auto& player = stage.get_player();
        auto& inv = player.get_inventory();
        if (argument.empty())
        {
            if (command == "party-create") CreatePartyPacket().dispatch();
            else if (command == "party-leave") LeavePartyPacket().dispatch();
            else if (command == "trade-create") TradePacket(TradeAction::Create).dispatch();
            else if (command == "trade-accept" || command == "trade-decline")
            {
                if (!trade.invite) return "no-trade-invite";
                trade.accepting = command == "trade-accept";
                trade.invite = false;
                TradePacket(trade.accepting ? TradeAction::Visit : TradeAction::Decline).dispatch();
            }
            else if (command == "trade-cancel" || command == "trade-confirm")
            {
                if (!trade.room) return "no-trade-room";
                TradePacket(command == "trade-cancel" ? TradeAction::Exit : TradeAction::Confirm).dispatch();
            }
            else if (command == "party-accept" || command == "party-deny")
            {
                auto hud = active_window<UIStatusbar>();
                if (!hud || hud->get_pending_party_invite_id() <= 0) return "no-party-invite";
                if (command == "party-accept") JoinPartyPacket(hud->get_pending_party_invite_id()).dispatch();
                else DenyPartyInvitePacket(hud->get_pending_party_inviter()).dispatch();
                hud->clear_pending_party_invite();
            }
            else if (command == "revive" && player.is_dead())
            {
                auto notice = active_window<UINotice>();
                if (!notice) return "no-revival-notice";
                notice->send_key(KeyAction::RETURN, true, false);
            }
            else if (command == "dialog-next" || command == "dialog-decline")
            {
                auto talk = active_window<UINpcTalk>();
                if (!talk) return "no-dialogue";
                if (command == "dialog-next") talk->send_key(KeyAction::NPCCHAT, true, false);
                else if (!talk->bot_decline()) return "no-decline-option";
            }
            else if (command == "sit")
            {
                stage.send_key(KeyType::ACTION, KeyAction::SIT, true);
                stage.send_key(KeyType::ACTION, KeyAction::SIT, false);
            }
            else if (command == "spend-str") SpendApPacket(Maplestat::STR).dispatch();
            else return "invalid-action";
            return nullptr;
        }

        if ((command == "party-invite" || command == "trade-invite") && argument.size() <= 12 &&
            argument.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") == std::string_view::npos)
        {
            if (command == "party-invite") InviteToPartyPacket(std::string(argument)).dispatch();
            else
            {
                if (!trade.room) return "no-trade-room";
                TradePacket(std::string(argument)).dispatch();
            }
            return nullptr;
        }
        if ((command == "say" || command == "party-chat") && argument.size() <= 48 &&
            argument.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") == std::string_view::npos)
        {
            if (command == "say") GeneralChatPacket(std::string(argument), true).dispatch();
            else
            {
                auto hud = active_window<UIStatusbar>();
                if (!hud || hud->get_party_id() <= 0) return "not-in-party";
                hud->bot_party_chat(std::string(argument));
            }
            return nullptr;
        }
        int32_t value = 0;
        const auto parsed = std::from_chars(argument.data(), argument.data() + argument.size(), value);
        if (parsed.ec != std::errc{} || parsed.ptr != argument.data() + argument.size() || value < 0)
            return "invalid-action-value";

        if (command == "talk")
            return stage.get_npcs().interact_by_id(value) ? nullptr : "npc-not-on-field";
        if (command == "trade-item" || command == "trade-meso")
        {
            if (!trade.joined) return "no-trade-partner";
            if (command == "trade-meso") TradePacket(value).dispatch();
            else
            {
                const auto type = InventoryType::by_item_id(value);
                if (type == InventoryType::NONE) return "invalid-item";
                const auto slot = inv.find_item(type, value);
                if (!slot) return "item-unavailable";
                TradePacket(type, slot, inv.get_item_count(type, slot)).dispatch();
            }
            return nullptr;
        }
        if (command == "dialog-select")
        {
            auto talk = active_window<UINpcTalk>();
            return talk && talk->bot_choose(value) ? nullptr : "invalid-dialogue-option";
        }
        if (command == "shop-buy" || command == "shop-sell")
        {
            auto shop = active_window<UIShop>();
            if (!shop) return "shop-closed";
            const bool selected = command == "shop-buy" ? shop->bot_buy(value) : shop->bot_sell(value);
            return selected ? nullptr : "item-unavailable";
        }
        if (command == "use" || command == "drop" || command == "equip" || command == "unequip")
        {
            const auto type = command == "unequip" ? InventoryType::EQUIPPED : InventoryType::by_item_id(value);
            if (type == InventoryType::NONE) return "invalid-item";
            const auto slot = inv.find_item(type, value);
            if (!slot) return "item-unavailable";
            if (command == "use" && type == InventoryType::USE) UseItemPacket(slot, value).dispatch();
            else if (command == "drop") MoveItemPacket(type, slot, 0, 1).dispatch();
            else if (command == "equip" && type == InventoryType::EQUIP) EquipItemPacket(slot, inv.find_equipslot(value)).dispatch();
            else if (command == "unequip")
            {
                const auto target = inv.find_free_slot(InventoryType::EQUIP);
                if (!target) return "inventory-full";
                UnequipItemPacket(slot, target).dispatch();
            }
            else return "invalid-item-action";
            return nullptr;
        }
        if (command == "party-leader") ChangePartyLeaderPacket(value).dispatch();
        else if (command == "party-expel") ExpelFromPartyPacket(value).dispatch();
        else if (command == "spend-skill") SpendSpPacket(value).dispatch();
        else if (command == "use-skill") stage.send_key(KeyType::SKILL, value, true);
        else if (command == "quest-forfeit" && value <= 32767) ForfeitQuestPacket(static_cast<int16_t>(value)).dispatch();
        else return "invalid-action";
        return nullptr;
    }
}

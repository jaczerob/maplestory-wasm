#include "Pets.h"

#include "Messaging.h"
#include "TypedField.h"

#include "../Configuration.h"
#include "../Data/EquipData.h"
#include "../Gameplay/AutoBattle.h"
#include "../Gameplay/MapleMap/MapDrops.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIStatusBar.h"
#include "../Util/Randomizer.h"

#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

#include <algorithm>
#include <chrono>
#include <unordered_map>

namespace jrc::pets
{
    namespace
    {
        // One auto potion per stat each second; the next tries again if the first did not land.
        constexpr auto POTION_INTERVAL = std::chrono::seconds(1);

        int64_t now_ms()
        {
            using namespace std::chrono;
            return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        }

        nl::node pet_node(int32_t item_id)
        {
            return nl::nx::item["Pet"][std::to_string(item_id) + ".img"];
        }

        std::string dialog(int32_t item_id, const std::string& key)
        {
            return nl::nx::string["PetDialog.img"][std::to_string(item_id)][key].get_string();
        }

        // Item/Pet interact entries with their String/PetDialog command words, cached per pet item.
        const std::vector<Command>& commands(int32_t item_id)
        {
            static std::unordered_map<int32_t, std::vector<Command>> cache;
            auto [entry, added] = cache.try_emplace(item_id);
            if (!added) return entry->second;
            for (const auto& interact : pet_node(item_id)["interact"]) {
                const auto name = interact.name();
                if (name.empty() || name.find_first_not_of("0123456789") != std::string::npos) continue;
                entry->second.push_back({std::stoi(name), words(dialog(item_id, interact["command"].get_string())),
                    static_cast<int32_t>(interact["l0"].get_integer(1)),
                    static_cast<int32_t>(interact["l1"].get_integer(30))});
            }
            return entry->second;
        }

        // Whose spoils a drop is and when others may claim it.
        struct Spoils
        {
            int32_t owner, party;
            std::chrono::steady_clock::time_point lapses;
        };

        std::unordered_map<int32_t, Spoils>& spoils()
        {
            static std::unordered_map<int32_t, Spoils> drops;
            return drops;
        }

        // Whether the owner's pet may loot drop oid; an untracked drop is anyone's.
        bool claimable_drop(int32_t oid, bool pickup_others)
        {
            const auto found = spoils().find(oid);
            if (found == spoils().end()) return true;
            const auto statusbar = UI::get().get_element<UIStatusbar>();
            const auto& drop = found->second;
            return claimable(drop.owner, drop.party, game::TypedField::get().owner(), statusbar ? statusbar->get_party_id() : 0,
                std::chrono::steady_clock::now() >= drop.lapses, pickup_others);
        }

        // The food reaction for a pet of level; the first bucket when the level is unknown.
        nl::node food(int32_t item_id, int32_t level)
        {
            nl::node buckets = pet_node(item_id)["food"];
            for (const auto& bucket : buckets)
                if (level >= bucket["l0"].get_integer() && level <= bucket["l1"].get_integer()) return bucket;
            return buckets["0"];
        }

        int32_t owner_level(int32_t pet_id)
        {
            const auto& inventory = Stage::get().get_player().get_inventory();
            const auto pet = inventory.get_pet(inventory.find_pet(pet_id));
            return pet ? pet->level : 0;
        }

        void auto_potion(Player& player, bool hp, std::chrono::steady_clock::time_point now)
        {
            static std::chrono::steady_clock::time_point next[2];
            auto& due = next[hp ? 0 : 1];
            const auto& stats = player.get_stats();
            const auto& inventory = player.get_inventory();
            const int threshold = hp ? Setting<PetHPThreshold>::get().load() : Setting<MPThreshold>::get().load();
            const bool low = hp ? AutoBattle::needs_recovery(stats.get_stat(Maplestat::HP), stats.get_total(Equipstat::HP), threshold) :
                AutoBattle::needs_recovery(stats.get_stat(Maplestat::MP), stats.get_total(Equipstat::MP), threshold);
            if (now < due || !low || !equipped(inventory, 0, hp ? Ability::CONSUME_HP : Ability::CONSUME_MP)) return;
            // The v83 pet uses the key-config pet potion while the bag holds one.
            if (const int32_t id = potions()[hp ? 0 : 1]; id && inventory.count_items(id) > 0) {
                due = now + POTION_INTERVAL;
                player.use_item(id);
            }
        }
    }

    void toggle(int16_t slot, int32_t item_id) { game::TypedField::get().toggle_pet(slot, item_id, UI::get().shift_held()); }

    void track_drop(const kitty_game_v1_FieldDrop& drop)
    {
        const auto age = std::chrono::milliseconds(std::min<uint64_t>(drop.age_ms, OWNERSHIP_MS));
        spoils()[drop.object_id] = {drop.owner_id, drop.owner_party_id,
            std::chrono::steady_clock::now() + std::chrono::milliseconds(OWNERSHIP_MS) - age};
    }

    void forget_drop(int32_t oid) { spoils().erase(oid); }

    void forget_drops() { spoils().clear(); }

    void set_ignored(int32_t pet_id, const std::vector<int32_t>& item_ids)
    {
        game::TypedField::get().set_pet_ignored_items(pet_id, ignore_list(item_ids));
    }

    Ability ability_of(int32_t item_id) { return EquipData::get(item_id).get_pet_ability(); }

    bool equipped(const Inventory& inventory, size_t ordinal, Ability ability)
    {
        const int16_t slot = ability_slot(ability, ordinal);
        if (!slot) return false;
        const auto worn = static_cast<int16_t>(slot + 100);
        const int64_t expiration = inventory.get_expiration(InventoryType::EQUIPPED, worn);
        const int32_t id = inventory.get_item_id(InventoryType::EQUIPPED, worn);
        return id && ability_of(id) == ability && (expiration <= 0 || expiration > now_ms());
    }

    void update(Player& player, MapDrops& drops)
    {
        if (player.is_dead()) return;
        const auto now = std::chrono::steady_clock::now();
        auto_potion(player, true, now);
        auto_potion(player, false, now);
        const auto& inventory = player.get_inventory();
        for (uint8_t ordinal = 0; ordinal < MAX_PETS; ++ordinal) {
            auto pet = player.get_pet(ordinal);
            if (!pet) continue;
            pet->set_loot_target({}, 0);
            const bool items = equipped(inventory, ordinal, Ability::PICKUP_ITEM);
            const bool mesos = equipped(inventory, ordinal, Ability::PICKUP_MESO);
            if (!(items || mesos)) continue;
            const bool others = equipped(inventory, ordinal, Ability::PICKUP_OTHERS);
            const auto record = inventory.get_pet(inventory.find_pet(pet->get_petid()));
            const std::vector<int32_t> none;
            const auto& ignored = record ? record->ignored : none;
            const auto accepts = [&](int32_t oid, int32_t item_id) {
                return loots(item_id, items, mesos, ignored) && claimable_drop(oid, others);
            };
            // Wing Boots send the pet after loot near its owner; Binoculars widen the search.
            if (const int16_t range = sweep_range(equipped(inventory, ordinal, Ability::SWEEP_FOR_DROP),
                    equipped(inventory, ordinal, Ability::LONG_RANGE)))
                if (const auto target = drops.find_loot_near(player.get_position(), range, accepts); target.first)
                    pet->set_loot_target(target.second, range);
            const auto loot = drops.find_loot_at(pet->get_position(), accepts);
            if (loot.first)
                game::TypedField::get().pet_pick_up(loot.first, pet->get_petid(), pet->get_position(),
                    pet->get_stancebyte(), pet->get_foothold());
        }
    }
}

namespace jrc::game
{
    using namespace pets;

    void TypedField::toggle_pet(int16_t slot, int32_t item_id, bool lead)
    {
        if (slot <= 0 || !is_pet(item_id)) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_toggle_pet_tag;
        cmd.body.toggle_pet = {slot, item_id, lead};
        send_pet(cmd);
    }

    void TypedField::set_pet_ignored_items(int32_t pet_id, const std::vector<int32_t>& item_ids)
    {
        if (pet_id <= 0) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_set_pet_ignored_items_tag;
        cmd.body.set_pet_ignored_items.pet_id = pet_id;
        cmd.body.set_pet_ignored_items.item_ids_count = static_cast<pb_size_t>(item_ids.size());
        cmd.body.set_pet_ignored_items.item_ids = const_cast<int32_t*>(item_ids.data());
        if (const auto sequence = send_pet(cmd)) pet_ignores_.insert(sequence);
    }

    // Places the pet where the client drew it, then loots with it; the server checks reach from that pose.
    void TypedField::pet_pick_up(int32_t oid, int32_t pet_id, Point<int16_t> position, uint8_t stance, uint16_t foothold)
    {
        if (!active_ || pet_pickup_ || oid <= 0 || pet_id <= 0) return;
        ClientEnvelope place{};
        place.which_body = kitty_game_v1_ClientEnvelope_report_pet_movement_tag;
        place.body.report_pet_movement = {pet_id, true, {position.x(), position.y()}, stance, foothold};
        if (!send_pet(place)) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_pick_up_drop_tag;
        cmd.body.pick_up_drop = {oid, pet_id};
        pet_pickup_ = send(cmd);
    }

    // Sends a pet command for each summoned pet whose WZ command words match the owner's chat line.
    void TypedField::command_pets(const std::string& text)
    {
        auto owner = Stage::get().get_character(owner_);
        if (!active_ || !owner) return;
        for (uint8_t ordinal = 0; ordinal < MAX_PETS; ++ordinal) {
            const auto pet = owner->get_pet(ordinal);
            if (!pet) continue;
            const int32_t command = match(commands(pet->get_itemid()), text, owner_level(pet->get_petid()));
            if (command < 0) continue;
            ClientEnvelope cmd{};
            cmd.which_body = kitty_game_v1_ClientEnvelope_command_pet_tag;
            cmd.body.command_pet = {pet->get_petid(), command};
            send_pet(cmd);
        }
    }

    uint64_t TypedField::send_pet(ClientEnvelope& cmd)
    {
        if (!active_) return 0;
        const auto sequence = send(cmd);
        if (sequence) pet_commands_.insert(sequence);
        return sequence;
    }

    // Pet replies change nothing themselves: actor pets, profile patches and PetActed carry the outcome.
    void TypedField::pet_result(uint64_t request, bool accepted)
    {
        if (!pet_commands_.erase(request)) return;
        if (pet_ignores_.erase(request) && !accepted) messaging::show_status(Text::RED, IGNORE_REFUSED);
    }

    // Mirrors the v83 pet chat, command, level-up and food responses and the hunger and expiry dismissals.
    void TypedField::pet_acted(const kitty_game_v1_PetActed& acted)
    {
        const bool owner = acted.actor_id == owner_;
        if (acted.which_action == kitty_game_v1_PetActed_starved_tag ||
            acted.which_action == kitty_game_v1_PetActed_expired_tag) {
            if (owner)
                messaging::show_status(Text::RED, acted.which_action == kitty_game_v1_PetActed_starved_tag ? HUNGRY : EXPIRED);
            return;
        }
        auto character = Stage::get().get_character(acted.actor_id);
        auto pet = character ? character->get_pet(static_cast<uint8_t>(acted.pet_slot)) : Optional<PetLook>();
        if (!pet) return;
        const int32_t item_id = pet->get_itemid();
        nl::node reaction;
        bool success = false;
        switch (acted.which_action) {
        case kitty_game_v1_PetActed_spoke_tag:
            if (acted.action.spoke.text) pet->speak(acted.action.spoke.text);
            return;
        case kitty_game_v1_PetActed_leveled_up_tag:
            pet->level_up();
            return;
        case kitty_game_v1_PetActed_trick_tag:
            success = acted.action.trick.success;
            reaction = pet_node(item_id)["interact"][std::to_string(acted.action.trick.command)];
            break;
        case kitty_game_v1_PetActed_fed_tag:
            success = acted.action.fed.enjoyed;
            reaction = food(item_id, static_cast<int32_t>(acted.action.fed.level));
            break;
        default:
            return;
        }
        nl::node outcome = reaction[success ? "success" : "fail"]["0"];
        pet->act(outcome["act"].get_string());
        // The owner picks one line and shows it to the field as pet chat, as the v83 owner client does.
        std::vector<std::string> keys;
        for (const auto& line : outcome)
            if (line.name() != "act") keys.push_back(line.get_string());
        if (!owner || keys.empty()) return;
        const auto text = dialog(item_id, keys[Randomizer().next_int(keys.size())]);
        if (text.empty() || text.size() > 127) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_send_pet_chat_tag;
        cmd.body.send_pet_chat = {pet->get_petid(), 0, const_cast<char*>(text.c_str())};
        send_pet(cmd);
    }
}

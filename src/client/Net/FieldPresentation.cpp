#include "FieldPresentation.h"

#include <utility>

namespace jrc::presentation
{
    std::string whisper_line(const std::string& sender, const std::string& recipient, int32_t sender_channel,
        const std::string& text)
    {
        if (!recipient.empty()) return "[To " + recipient + "] " + text;
        const auto channel = sender_channel > 0 ? " (Ch. " + std::to_string(sender_channel) + ")" : "";
        return "[From " + sender + channel + "] " + text;
    }

    std::string find_line(const std::string& name, const std::string& map, int32_t x, int32_t y)
    {
        return name + " is at " + map + " (" + std::to_string(x) + ", " + std::to_string(y) + ").";
    }

    std::string gachapon_line(const std::string& winner, const std::string& town, const std::string& item)
    {
        return winner + " : got a(n) " + item + " from the " + town + " Gachapon!";
    }

    std::string equipment_tooltip(const kitty_game_v1_EquipmentAttributes& e)
    {
        const std::pair<const char*, int32_t> stats[] = {
            {"STR", e.strength}, {"DEX", e.dexterity}, {"INT", e.intelligence}, {"LUK", e.luck},
            {"MaxHP", e.hp}, {"MaxMP", e.mp}, {"Weapon Attack", e.weapon_attack}, {"Magic Attack", e.magic_attack},
            {"Weapon Defense", e.weapon_defense}, {"Magic Defense", e.magic_defense}, {"Accuracy", e.accuracy},
            {"Avoidability", e.avoid}, {"Hands", e.hands}, {"Speed", e.speed}, {"Jump", e.jump}};
        std::string text;
        for (const auto& [label, value] : stats)
            if (value) text += std::string(label) + ": " + (value > 0 ? "+" : "") + std::to_string(value) + "\n";
        return text + "Number of Upgrades Available: " + std::to_string(e.upgrade_slots);
    }

    std::string card_full_line(const std::string& card)
    {
        return "Monster Book: " + card + " is already at its maximum level.";
    }
}

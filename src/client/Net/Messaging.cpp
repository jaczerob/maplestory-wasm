#include "Messaging.h"

#include "../Character/Char.h"
#include "../Data/ItemData.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIParty.h"
#include "../IO/UITypes/UIStatusMessenger.h"
#include "../IO/UITypes/UIStatusBar.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cstdint>
#include <cctype>
#include <vector>

namespace jrc
{
    namespace
    {
        std::vector<std::string> split_path(const std::string& path)
        {
            std::vector<std::string> parts;
            std::string current;
            for (char ch : path)
            {
                if (ch == '/')
                {
                    if (!current.empty())
                    {
                        parts.push_back(current);
                        current.clear();
                    }
                    continue;
                }
                current.push_back(ch);
            }
            if (!current.empty())
            {
                parts.push_back(current);
            }
            return parts;
        }

        std::vector<std::string> token_variants(const std::string& token)
        {
            std::vector<std::string> variants;
            variants.reserve(4);
            variants.push_back(token);

            constexpr size_t IMG_SUFFIX_LENGTH = 4;
            if (token.size() > IMG_SUFFIX_LENGTH &&
                token.compare(token.size() - IMG_SUFFIX_LENGTH, IMG_SUFFIX_LENGTH, ".img") == 0)
            {
                variants.push_back(token.substr(0, token.size() - IMG_SUFFIX_LENGTH));
            }
            else
            {
                variants.push_back(token + ".img");
            }

            if (token == "Effect")
            {
                variants.push_back("effect");
            }
            else if (token == "effect")
            {
                variants.push_back("Effect");
            }

            return variants;
        }

        nl::node resolve_tokens(nl::node root, const std::vector<std::string>& tokens)
        {
            std::vector<nl::node> candidates;
            candidates.push_back(root);

            for (const std::string& token : tokens)
            {
                std::vector<nl::node> next_candidates;
                std::vector<std::string> options = token_variants(token);
                for (const nl::node& candidate : candidates)
                {
                    for (const std::string& option : options)
                    {
                        nl::node child = candidate[option];
                        if (child)
                        {
                            next_candidates.push_back(child);
                        }
                    }
                }

                if (next_candidates.empty())
                {
                    return {};
                }

                candidates.swap(next_candidates);
            }

            for (const nl::node& candidate : candidates)
            {
                if (candidate)
                {
                    return candidate;
                }
            }

            return {};
        }

        nl::node resolve_effect_node(const std::string& path)
        {
            std::vector<std::string> tokens = split_path(path);
            if (tokens.empty())
            {
                return {};
            }

            std::vector<std::vector<std::string>> token_sets;
            token_sets.push_back(tokens);

            if (tokens.front() == "Effect")
            {
                std::vector<std::string> without_prefix(tokens.begin() + 1, tokens.end());
                if (!without_prefix.empty())
                {
                    token_sets.push_back(without_prefix);
                }
            }
            else
            {
                std::vector<std::string> with_prefix;
                with_prefix.push_back("Effect");
                with_prefix.insert(with_prefix.end(), tokens.begin(), tokens.end());
                token_sets.push_back(with_prefix);
            }

            for (const std::vector<std::string>& token_set : token_sets)
            {
                nl::node node = resolve_tokens(nl::nx::effect, token_set);
                if (node)
                {
                    return node;
                }

                node = resolve_tokens(nl::nx::map["Effect.img"], token_set);
                if (node)
                {
                    return node;
                }
            }

            return {};
        }

        bool try_parse_int(const std::string& token, int32_t& value)
        {
            if (token.empty())
            {
                return false;
            }

            size_t index = 0;
            if (token[0] == '+' || token[0] == '-')
            {
                index = 1;
            }

            if (index >= token.size())
            {
                return false;
            }

            for (; index < token.size(); ++index)
            {
                if (!std::isdigit(static_cast<unsigned char>(token[index])))
                {
                    return false;
                }
            }

            try
            {
                value = std::stoi(token);
            }
            catch (...)
            {
                return false;
            }

            return true;
        }

        bool extract_intro_scene_warp(nl::node scene_node, int32_t& target_mapid, int32_t& delay_ms)
        {
            int32_t best_start = INT32_MAX;
            int32_t best_index = INT32_MAX;
            int32_t best_field = -1;
            int32_t visual_end_ms = 0;

            for (auto action : scene_node)
            {
                int32_t action_index = INT32_MAX;
                if (!try_parse_int(action.name(), action_index))
                {
                    continue;
                }

                int32_t type = action["type"];
                int32_t start = std::max<int32_t>(0, action["start"]);

                if (type == 0)
                {
                    int32_t end = start;
                    nl::node duration_node = action["duration"];
                    if (duration_node.data_type() == nl::node::type::integer)
                    {
                        int32_t duration = duration_node;
                        if (duration > 0)
                        {
                            end = start + duration;
                        }
                    }

                    visual_end_ms = std::max(visual_end_ms, end);
                    continue;
                }

                if (type != 2)
                {
                    continue;
                }

                int32_t field = action["field"];
                if (field <= 0)
                {
                    continue;
                }

                if (start < best_start || (start == best_start && action_index < best_index))
                {
                    best_start = start;
                    best_index = action_index;
                    best_field = field;
                }
            }

            if (best_field <= 0)
            {
                return false;
            }

            target_mapid = best_field;
            delay_ms = std::max<int32_t>(best_start, visual_end_ms);
            return true;
        }

        void schedule_intro_warp_from_path(const std::string& path)
        {
            nl::node scene = resolve_effect_node(path);
            if (!scene)
            {
                return;
            }

            int32_t target_mapid = -1;
            int32_t delay_ms = 0;
            if (!extract_intro_scene_warp(scene, target_mapid, delay_ms))
            {
                return;
            }

            Stage::get().schedule_intro_warp(target_mapid, delay_ms);
        }
    }

    namespace messaging
    {
        void show_status(Text::Color color, const std::string& message)
        {
            if (auto messenger = UI::get().get_element<UIStatusMessenger>())
                messenger->show_status(color, message);
        }

        void show_item_gain(int32_t itemid, int32_t qty)
        {
            const ItemData& idata = ItemData::get(itemid);
            if (!idata.is_valid())
                return;

            std::string sign = (qty < 0) ? "-" : "+";
            show_status(Text::WHITE, "Gained an item: " + idata.get_name() + " (" + sign + std::to_string(qty) + ")");
        }

        void show_intro(const std::string& path)
        {
            Stage::get().add_effect(path);
            schedule_intro_warp_from_path(path);
        }

        void show_item_gain_in_chat(int32_t itemid, int32_t qty)
        {
            const ItemData& idata = ItemData::get(itemid);
            if (!idata.is_valid())
                return;

            std::string sign = (qty < 0) ? "-" : "+";
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->send_chatline("Gained an item: " + idata.get_name() + " (" + sign + std::to_string(qty) + ")", UIChatbar::BLUE);
        }

        void show_meso_gain(int32_t gain)
        {
            std::string sign = (gain < 0) ? "-" : "+";
            show_status(Text::WHITE, "Received mesos (" + sign + std::to_string(gain) + ")");
        }

        void show_exp_gain(bool white, int32_t gain, int32_t bonus)
        {
            show_status(white ? Text::WHITE : Text::YELLOW, "You have gained experience (+" + std::to_string(gain) + ")");
            if (bonus > 0)
                show_status(Text::YELLOW, "+ Bonus EXP (+" + std::to_string(bonus) + ")");
        }

        void show_server_message(int8_t type, const std::string& message)
        {
            if (type == 4)
            {
                UI::get().set_scrollnotice(message);
            }
            else if (type == 5 || type == 6)
            {
                if (auto statusbar = UI::get().get_element<UIStatusbar>())
                    statusbar->send_chatline(message, UIChatbar::WHITE);
            }
        }

        void show_chat(int32_t charid, std::string message, int8_t linetype, bool balloon_only)
        {
            if (auto character = Stage::get().get_character(charid))
            {
                message = character->get_name() + ": " + message;
                character->speak(message);
            }

            if (balloon_only) return;
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->send_chatline(message, static_cast<UIChatbar::LineType>(linetype));
        }

        void show_party(int32_t party_id, int32_t leader_id, const std::vector<UIChatbar::PartyMember>& members)
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->set_party_state(party_id, leader_id, members);
            Stage::get().get_chars().clear_party_member_hp();
            if (auto party_window = UI::get().get_element<UIParty>())
                party_window->set_party_state(party_id, leader_id, members);
        }

        void clear_party()
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->clear_party_state();
            Stage::get().get_chars().clear_party_member_hp();
            if (auto party_window = UI::get().get_element<UIParty>())
                party_window->clear_party_state();
        }

        void show_party_leader(int32_t leader_id)
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->set_party_leader(leader_id);
            if (auto party_window = UI::get().get_element<UIParty>())
                party_window->set_party_leader(leader_id);
        }

        void show_party_invite(int32_t party_id, const std::string& inviter)
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->set_pending_party_invite(party_id, inviter);
            UIParty::show_invite(party_id, inviter);
            show_party_line("[Party] " + inviter + " invited you. Use /party accept or /party deny.");
        }

        void show_party_member_hp(int32_t cid, int32_t hp, int32_t max_hp)
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->update_party_member_hp(cid, hp, max_hp);
            if (auto party_window = UI::get().get_element<UIParty>())
                party_window->update_party_member_hp(cid, hp, max_hp);
            Stage::get().get_chars().update_party_member_hp(cid, hp, max_hp);
        }

        void show_party_line(const std::string& message)
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->send_chatline(message, UIChatbar::YELLOW);
        }

        void compose_chat(const std::string& draft)
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>()) statusbar->compose(draft);
        }

        std::string party_status_message(int8_t mode, const std::string& name)
        {
            switch (mode)
            {
            case 1:
            case 5:
            case 6:
            case 11:
            case 14:
                return "[Party] Request failed due to an unexpected error.";
            case 10:
                return "[Party] Beginners cannot create a party.";
            case 12:
                return "[Party] You left as leader, so the party was disbanded.";
            case 13:
                return "[Party] You are not currently in a party.";
            case 16:
                return "[Party] That character is already in a party.";
            case 17:
                return "[Party] The party is already full.";
            case 19:
                return "[Party] Unable to find the requested character in this channel.";
            case 21:
                return "[Party] " + name + " is blocking party invitations.";
            case 22:
                return "[Party] " + name + " is handling another invitation.";
            case 23:
                return "[Party] " + name + " denied the party invitation.";
            case 25:
                return "[Party] You cannot kick that player in this map.";
            case 28:
            case 29:
                return "[Party] Leadership can only be transferred to nearby party members.";
            case 30:
                return "[Party] Leadership can only be transferred on the same channel.";
            default:
                return "";
            }
        }

        void show_multi_chat(int8_t mode, const std::string& name, const std::string& message)
        {
            std::string channel_name;
            UIChatbar::LineType line_type = UIChatbar::WHITE;

            switch (mode)
            {
            case 0:
                channel_name = "Buddy";
                line_type = UIChatbar::BLUE;
                break;
            case 1:
                channel_name = "Party";
                line_type = UIChatbar::BLUE;
                break;
            case 2:
                channel_name = "Guild";
                break;
            case 3:
                channel_name = "Alliance";
                break;
            default:
                channel_name = "Chat";
                break;
            }

            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->send_chatline("[" + channel_name + "] " + name + ": " + message, line_type);
        }
    }
}

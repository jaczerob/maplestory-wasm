//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                          //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <http://www.gnu.org/licenses/>.    //
//////////////////////////////////////////////////////////////////////////////
#include "UINpcTalk.h"

#include "../Components/NpcMenu.h"
#include "../Components/PanelShell.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../UI.h"

#include "../../Console.h"
#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Gameplay/Stage.h"
#include "../KeyAction.h"
#include "../../Net/Packets/NpcInteractionPackets.h"
#include "../../Net/Packets/QuestPackets.h"
#include "../../Util/Misc.h"

#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <unordered_set>

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double OPTION_PADDING = 12;
        constexpr double CHIP_HEIGHT = 24;
        constexpr double CHIP_GLYPH = 12;
        constexpr double FADE_STEP = 4;
        constexpr Color NAME_PLATE{0x1F2641FFu};

        // Choice rows: 36 CSS px, 44 on touch.
        double option_target() { return Constants::touch_first() ? 44 : 36; }

        // End Chat: a small HUD_FILL chip with a close glyph, right-aligned in a larger hit area.
        class EndChip : public Button
        {
        public:
            EndChip() : label(Text::A11M, Text::LEFT, Text::WHITE, "End Chat")
            {
                state = NORMAL;
                active = true;
            }

            void draw(Point<int16_t> parentpos) const override
            {
                const auto box = bounds(parentpos);
                if (!active || box.empty()) return;
                const int16_t pad = Constants::ui_pixels(OPTION_PADDING) / 2, glyph = Constants::ui_pixels(CHIP_GLYPH);
                const int16_t height = Constants::ui_pixels(CHIP_HEIGHT);
                const auto width = static_cast<int16_t>(std::min<int>(box.width(), 3 * pad + glyph + label.width()));
                const auto top = static_cast<int16_t>(box.get_vertical().center() - height / 2);
                const Rectangle<int16_t> chip(static_cast<int16_t>(box.r() - width), box.r(), top,
                    static_cast<int16_t>(top + height));
                UIStyle::draw_rounded(chip, UIStyle::SLOT_RADIUS, state == MOUSEOVER || state == PRESSED ?
                    UIStyle::HUD_STRONG : UIStyle::HUD_FILL);
                const auto glyph_left = static_cast<int16_t>(chip.l() + pad);
                const auto glyph_top = static_cast<int16_t>(chip.get_vertical().center() - glyph / 2);
                UIIcons::draw_glyph_in(UIIcons::Glyph::CLOSE, {glyph_left, static_cast<int16_t>(glyph_left + glyph),
                    glyph_top, static_cast<int16_t>(glyph_top + glyph)});
                draw_text_in(label, {static_cast<int16_t>(glyph_left + glyph + pad), chip.r(), chip.t(), chip.b()},
                    Text::LEFT);
            }

            Rectangle<int16_t> bounds(Point<int16_t> parentpos) const override
            {
                return {area.getlt() + parentpos, area.getrb() + parentpos};
            }

            void set_area(const Rectangle<int16_t>& value) { area = value; }

        private:
            Text label;
            Rectangle<int16_t> area;
        };
        constexpr double OPTION_GAP = 4;
        constexpr double INPUT_TEXT = 24;
        constexpr double MIN_TEXT_WIDTH = 40;
        constexpr int8_t SELECTION_DIALOGUE_TYPE = 4;
        constexpr int8_t LEGACY_SELECTION_DIALOGUE_TYPE = 5;

        // Zero-parameter formatting tokens: bold, color switches, etc.
        // These must be handled before number-parsing to avoid greedily
        // consuming content like #e1000#k → stripping "1000".
        bool is_formatting_token(char ch)
        {
            switch (std::tolower(static_cast<unsigned char>(ch)))
            {
            case 'b':  // blue
            case 'd':  // dark/purple
            case 'e':  // bold on
            case 'g':  // green
            case 'k':  // black
            case 'n':  // normal
            case 'r':  // red
                return true;
            default:
                return false;
            }
        }

        bool is_selection_dialogue_type(int8_t msgtype)
        {
            // Cosmic-compatible servers have been observed using both values
            // for menu prompts with #L...#l options.
            return msgtype == SELECTION_DIALOGUE_TYPE || msgtype == LEGACY_SELECTION_DIALOGUE_TYPE;
        }

        bool try_parse_int32(const std::string& token, int32_t& value)
        {
            if (token.empty())
            {
                return false;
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

        bool try_parse_delimited_number(
            const std::string& source,
            size_t number_start,
            size_t& delimiter_pos,
            int32_t& value
        )
        {
            size_t number_end = number_start;
            while (number_end < source.size() && std::isdigit(static_cast<unsigned char>(source[number_end])))
            {
                number_end++;
            }

            if (number_end == number_start || number_end >= source.size() || source[number_end] != '#')
            {
                return false;
            }

            if (!try_parse_int32(source.substr(number_start, number_end - number_start), value))
            {
                return false;
            }

            delimiter_pos = number_end;
            return true;
        }

        std::string try_get_item_name(int32_t itemid)
        {
            const ItemData& item_data = ItemData::get(itemid);
            if (item_data.is_valid())
            {
                return item_data.get_name();
            }

            return {};
        }

        std::string try_get_npc_name(int32_t npcid)
        {
            nl::node npc_name = nl::nx::string["Npc.img"][std::to_string(npcid)]["name"];
            if (npc_name)
            {
                return npc_name.get_string();
            }

            return {};
        }

        std::string try_get_mob_name(int32_t mobid)
        {
            nl::node mob_name = nl::nx::string["Mob.img"][std::to_string(mobid)]["name"];
            if (mob_name)
            {
                return mob_name.get_string();
            }

            return {};
        }

        std::string try_get_map_name(int32_t mapid)
        {
            const NxHelper::Map::MapInfo map_info = NxHelper::Map::get_map_info_by_id(mapid);
            if (!map_info.full_name.empty())
            {
                return map_info.full_name;
            }

            return map_info.name;
        }

        std::string resolve_prefixed_reference(char prefix, int32_t id)
        {
            switch (prefix)
            {
            case 'm':
            case 'M':
                return try_get_map_name(id);
            case 't':
            case 'T':
            case 'z':
            case 'Z':
                return try_get_item_name(id);
            case 'p':
            case 'P':
                return try_get_npc_name(id);
            case 'o':
            case 'O':
                return try_get_mob_name(id);
            default:
                return {};
            }
        }

        std::string resolve_numeric_reference(int32_t id)
        {
            if (id >= 100000000)
            {
                return try_get_map_name(id);
            }

            // Some server scripts send bare "#123456#" placeholders without a
            // token prefix. Resolve by trying the most common string tables.
            std::string resolved = try_get_item_name(id);
            if (!resolved.empty())
            {
                return resolved;
            }

            resolved = try_get_npc_name(id);
            if (!resolved.empty())
            {
                return resolved;
            }

            resolved = try_get_mob_name(id);
            if (!resolved.empty())
            {
                return resolved;
            }

            return try_get_map_name(id);
        }

        void log_unresolved_npc_token(const std::string& token)
        {
            static std::unordered_set<std::string> logged_tokens;
            static bool emitted_log_limit_message = false;
            constexpr size_t MAX_UNRESOLVED_TOKEN_LOGS = 20;

            if (logged_tokens.find(token) != logged_tokens.end())
            {
                return;
            }

            if (logged_tokens.size() >= MAX_UNRESOLVED_TOKEN_LOGS)
            {
                if (!emitted_log_limit_message)
                {
                    Console::get().print(
                        "[npc] unresolved token log limit reached; suppressing additional unique token logs."
                    );
                    emitted_log_limit_message = true;
                }
                return;
            }

            logged_tokens.insert(token);
            Console::get().print("[npc] unresolved dialogue token: " + token);
        }
    }

    UINpcTalk::UINpcTalk()
        : UIWindow({0, 0}),
          dialogue_mode(DialogueMode::UNKNOWN),
          type(0),
          selected(0),
          hovered_selection(-1)
    {
        input = {Text::A12M, Text::LEFT, Text::WHITE, {}, 200};
        input.set_state(Textfield::DISABLED);
        input.set_key_callback(KeyAction::RETURN, [this] { submit_input(); });

        // Affirmative buttons are primary; negative and back buttons are secondary.
        buttons[OK] = std::make_unique<PanelButton>(PanelButton::BUTTON, "OK");
        buttons[NEXT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Next");
        buttons[PREV] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Prev", PanelButton::SECONDARY);
        buttons[END] = std::make_unique<EndChip>();
        buttons[YES] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Yes");
        buttons[NO] = std::make_unique<PanelButton>(PanelButton::BUTTON, "No", PanelButton::SECONDARY);

        active = false;
    }

    UINpcTalk::DialogueMode UINpcTalk::resolve_dialogue_mode(int8_t msgtype, bool has_navigation_flags)
    {
        if (is_selection_dialogue_type(msgtype))
        {
            return DialogueMode::SELECTION;
        }

        switch (msgtype)
        {
        case 0:
            return DialogueMode::TEXT;
        case 1:
            // Cosmic servers use type=1 for text dialogue with navigation flags,
            // while some older variants used it for yes/no prompts.
            return has_navigation_flags ? DialogueMode::TEXT : DialogueMode::YES_NO;
        case 2:
            return DialogueMode::YES_NO;
        case 12:
        case 14:
            return DialogueMode::ACCEPT_DECLINE;
        default:
            return DialogueMode::UNKNOWN;
        }
    }

    void UINpcTalk::draw(float inter) const
    {
        // The band bleeds to the canvas edges and fades in from transparent over its upper half.
        const auto screen = Constants::screen_ui();
        const int16_t top = layout.dialog.t(), fade = static_cast<int16_t>(layout.dialog.height() / 2);
        const int16_t step = std::max<int16_t>(1, Constants::ui_pixels(FADE_STEP));
        const Color strong = UIStyle::HUD_STRONG;
        for (int16_t y = 0; y < fade; y += step)
        {
            const float alpha = strong.a() * (y + step / 2.0f) / fade;
            UIStyle::draw_rounded({screen.l(), screen.r(), static_cast<int16_t>(top + y),
                static_cast<int16_t>(std::min<int>(top + y + step, top + fade))}, 0,
                Color(strong.r(), strong.g(), strong.b(), alpha));
        }
        UIStyle::draw_rounded({screen.l(), screen.r(), static_cast<int16_t>(top + fade), screen.b()}, 0, strong);

        if (layout.name.width() > 0)
        {
            if (speaker.is_valid() && speaker.width() > 0 && speaker.height() > 0)
            {
                // The sprite stands on the name plate, fitted to its column and never enlarged.
                const auto& area = layout.portrait;
                const float scale = std::min({1.0f, static_cast<float>(area.width()) / speaker.width(),
                    static_cast<float>(area.height()) / speaker.height()});
                const Point<int16_t> size(static_cast<int16_t>(speaker.width() * scale),
                    static_cast<int16_t>(speaker.height() * scale));
                const auto origin = speaker.get_origin();
                const Point<int16_t> anchor(
                    static_cast<int16_t>(area.get_horizontal().center() - size.x() / 2 + origin.x() * scale),
                    static_cast<int16_t>(area.b() - size.y() + origin.y() * scale));
                speaker.draw(DrawArgument(anchor, scale, scale));
            }
            UIStyle::draw_rounded(layout.name, UIStyle::SLOT_RADIUS, NAME_PLATE);
            draw_text_in(name, layout.name, Text::CENTER);
        }

        const Range<int16_t> clip(layout.text.t(), layout.text.b());
        const int32_t text_top = layout.text.t() - static_cast<int32_t>(scroll.first());
        text.draw_clipped({layout.text.l(), text_top}, clip);
        const int16_t pad = Constants::ui_pixels(OPTION_PADDING);
        for (size_t i = 0; i < selection_labels.size(); ++i)
        {
            const int32_t row_top = text_top + option_top(i), row_bottom = row_top + option_height(i);
            if (row_bottom <= clip.first() || row_top >= clip.second()) continue;
            const Rectangle<int16_t> row(layout.text.l(), layout.text.r(),
                static_cast<int16_t>(std::max<int32_t>(row_top, clip.first())),
                static_cast<int16_t>(std::min<int32_t>(row_bottom, clip.second())));
            const bool hovered = static_cast<int32_t>(i) == hovered_selection;
            UIStyle::draw_rounded(row, UIStyle::SLOT_RADIUS, hovered ? UIStyle::shade(UIStyle::HUD_TILE, 0.06f) :
                UIStyle::HUD_TILE);
            if (hovered || static_cast<int32_t>(i) == selected)
                UIStyle::draw_rounded({row.l(), static_cast<int16_t>(row.l() + 2), row.t(), row.b()}, 0, UIStyle::ORANGE);
            const auto& label = selection_labels[i];
            label.draw_clipped({layout.text.l() + pad, row_top + (option_height(i) - label.height()) / 2}, clip);
        }
        scroll.draw();

        if (dialogue_mode == DialogueMode::INPUT)
        {
            UIStyle::draw_rounded(input_row(), UIStyle::SLOT_RADIUS, UIStyle::HUD_FILL);
            input.draw(position);
        }

        UIElement::draw(inter);
    }

    void UINpcTalk::update()
    {
        UIWindow::update();
        if (stale)
        {
            stale = false;
            refresh();
        }
        input.update(position);
    }

    void UINpcTalk::cycle_selection(int32_t direction)
    {
        if (selections.empty())
        {
            return;
        }

        int32_t count = static_cast<int32_t>(selections.size());
        selected = (selected + direction + count) % count;
        reveal(selected);
    }

    void UINpcTalk::reveal(int32_t index)
    {
        if (index < 0 || static_cast<size_t>(index) >= selection_labels.size()) return;
        const int32_t first = static_cast<int32_t>(scroll.first()), visible = layout.text.height();
        const int32_t row_top = option_top(index), row_bottom = row_top + option_height(index);
        if (row_top < first)
            scroll.scroll(row_top - first);
        else if (row_bottom > first + visible)
            scroll.scroll(row_bottom - first - visible);
    }

    Button::State UINpcTalk::button_pressed(uint16_t buttonid)
    {
        if (menu_selection)
        {
            switch (buttonid)
            {
            case OK:
                if (selected >= 0 && static_cast<size_t>(selected) < selections.size())
                {
                    const size_t choice = static_cast<size_t>(selections[selected]);
                    // The callback may replace this dialog with a quest. Move
                    // it out before invocation so its captures stay alive.
                    auto on_select = std::move(menu_selection);
                    menu_selection = {};
                    active = false;
                    on_select(choice);
                }
                break;
            case NO:
            case END:
                menu_selection = {};
                active = false;
                break;
            default:
                break;
            }
            return Button::PRESSED;
        }
        if (quest)
        {
            return quest_button_pressed(buttonid);
        }

        switch (buttonid)
        {
        case OK:
            if (dialogue_mode == DialogueMode::INPUT)
            {
                return submit_input() ? Button::PRESSED : Button::NORMAL;
            }
            if (dialogue_mode == DialogueMode::SELECTION)
            {
                // Options are known only once the page has been expanded.
                if (!expanded)
                    break;
                int32_t selection = selections.empty() ? 0 : selections[selected];
                NpcTalkMorePacket::selection(type, selection).dispatch();
                active = false;
            }
            else
            {
                NpcTalkMorePacket(type, 1).dispatch();
                active = false;
            }
            break;
        case NEXT:
            if (dialogue_mode == DialogueMode::TEXT)
            {
                NpcTalkMorePacket(type, 1).dispatch();
                active = false;
            }
            break;
        case PREV:
            if (dialogue_mode == DialogueMode::TEXT)
            {
                NpcTalkMorePacket(type, 0).dispatch();
                active = false;
            }
            break;
        case YES:
            if (dialogue_mode == DialogueMode::YES_NO || dialogue_mode == DialogueMode::ACCEPT_DECLINE)
            {
                NpcTalkMorePacket(type, 1).dispatch();
                active = false;
            }
            break;
        case NO:
            if (dialogue_mode == DialogueMode::YES_NO || dialogue_mode == DialogueMode::ACCEPT_DECLINE)
            {
                NpcTalkMorePacket(type, 0).dispatch();
                active = false;
            }
            break;
        case END:
            close_server_dialogue();
            active = false;
            break;
        }
        return Button::PRESSED;
    }

    bool UINpcTalk::submit_input()
    {
        if (!active || dialogue_mode != DialogueMode::INPUT) return false;
        const auto& reply = input.get_text();
        if (number_prompt)
        {
            int32_t value = 0;
            const auto end = reply.data() + reply.size();
            const auto parsed = std::from_chars(reply.data(), end, value);
            if (parsed.ec != std::errc{} || parsed.ptr != end ||
                value < number_prompt->minimum || value > number_prompt->maximum)
            {
                if (input_error.empty())
                {
                    input_error = "Enter a number from " + std::to_string(number_prompt->minimum) + " to " +
                        std::to_string(number_prompt->maximum) + ".";
                    // Rewrap with the message on the next update.
                    text_width = 0;
                }
                stale = true;
                reveal_end = true;
                return false;
            }
            NpcTalkMorePacket::selection(type, value).dispatch();
        }
        else
            NpcTalkMorePacket(reply).dispatch();

        input.set_state(Textfield::DISABLED);
        input.change_text("");
        active = false;
        return true;
    }

    void UINpcTalk::close_server_dialogue()
    {
        if (dialogue_mode == DialogueMode::INPUT)
        {
            input.set_state(Textfield::DISABLED);
            input.change_text("");
            if (!number_prompt)
            {
                NpcTalkMorePacket(std::string{}, -1).dispatch();
                return;
            }
        }
        NpcTalkMorePacket::close(type).dispatch();
    }

    Button::State UINpcTalk::quest_button_pressed(uint16_t buttonid)
    {
        if (quest->awaiting_result)
            return Button::PRESSED;
        if (quest->showing_quiz_failure)
        {
            if (buttonid == OK)
            {
                quest->showing_quiz_failure = false;
                quest->line_index = 0;
                show_quest_line();
            }
            else if (buttonid == END)
            {
                quest.reset();
                active = false;
            }
            return Button::PRESSED;
        }
        if (quest->choosing_reward || quest->quiz.is_question(quest->line_index))
        {
            switch (buttonid)
            {
            case OK:
            {
                if (selected < 0 || static_cast<size_t>(selected) >= selections.size())
                    break;
                const int32_t choice = selections[selected];
                if (quest->choosing_reward)
                    submit_quest(static_cast<int16_t>(choice));
                else if (!quest->quiz.answer(quest->line_index, choice))
                {
                    quest->showing_quiz_failure = true;
                    set_dialogue(quest->npcid, 0, 0, true, 0,
                        quest->quiz.feedback(quest->line_index, choice));
                }
                else if (quest->line_index + 1 < quest->lines.size())
                {
                    ++quest->line_index;
                    show_quest_line();
                }
                else
                    finish_quest_dialogue();
                break;
            }
            case NO:
            case END:
                quest.reset();
                active = false;
                break;
            default:
                break;
            }
            return Button::PRESSED;
        }

        bool last_line = quest->line_index + 1 >= quest->lines.size();
        switch (buttonid)
        {
        case NEXT:
            if (!last_line)
            {
                quest->line_index++;
                show_quest_line();
            }
            break;
        case PREV:
            if (quest->line_index > 0)
            {
                quest->line_index--;
                show_quest_line();
            }
            break;
        case OK:
        case YES:
            if (!last_line)
            {
                break;
            }
            finish_quest_dialogue();
            break;
        case NO:
            if (!quest->informational)
            {
                auto lines = QuestData::get(quest->qid).get_dialog_branch(quest->start, "no");
                if (!lines.empty())
                {
                    show_quest_info(quest->npcid, lines);
                    break;
                }
            }
            quest.reset();
            active = false;
            break;
        case END:
            quest.reset();
            active = false;
            break;
        default:
            break;
        }
        return Button::PRESSED;
    }

    void UINpcTalk::finish_quest_dialogue()
    {
        if (quest->informational)
        {
            quest.reset();
            active = false;
        }
        else if (quest->quiz.complete())
        {
            if (!quest->start && !quest->reward_choices.empty())
                show_quest_rewards();
            else
                submit_quest();
        }
    }

    void UINpcTalk::submit_quest(int16_t selection)
    {
        if (!quest->quiz.complete())
            return;
        const int16_t qid = quest->qid;
        const int32_t npcid = quest->npcid;
        const bool start = quest->start;
        quest->awaiting_result = true;
        active = false;
        if (start)
            StartQuestPacket(qid, npcid).dispatch();
        else
            CompleteQuestPacket(qid, npcid, selection).dispatch();
    }

    void UINpcTalk::quest_action_result(int16_t qid, bool started)
    {
        if (!quest || !quest->awaiting_result || quest->qid != qid || quest->start != started)
            return;
        const int32_t npcid = quest->npcid;
        auto lines = QuestData::get(qid).get_dialog_branch(started, "yes");
        quest.reset();
        if (!lines.empty())
            show_quest_info(npcid, lines);
    }

    void UINpcTalk::show_menu(int32_t npcid, const std::vector<std::string>& options,
        std::function<void(size_t)> on_select, const std::string& greeting)
    {
        quest.reset();
        menu_selection = std::move(on_select);
        std::string text = (greeting.empty() ? "What would you like to do?" : greeting) + "\r\n\r\n";
        for (size_t i = 0; i < options.size(); ++i)
            text += "#L" + std::to_string(i) + "#" + options[i] + "#l\r\n";
        set_dialogue(npcid, SELECTION_DIALOGUE_TYPE, 0, false, 0, text);
        active = true;
    }

    void UINpcTalk::show_quest_info(int32_t npcid, const std::vector<std::string>& lines)
    {
        menu_selection = {};
        quest = std::make_unique<QuestDialogue>();
        quest->npcid = npcid;
        quest->lines = lines.empty() ? std::vector<std::string>{"Keep working on this quest."} : lines;
        quest->informational = true;
        show_quest_line();
        active = true;
    }

    void UINpcTalk::change_text(
        int32_t npcid,
        int8_t msgtype,
        int16_t style,
        bool has_navigation_flags,
        int8_t speakerbyte,
        const std::string& tx
    )
    {
        // A dialogue pushed by the server replaces any client-driven quest
        // conversation which may still be open.
        quest.reset();
        menu_selection = {};
        set_dialogue(npcid, msgtype, style, has_navigation_flags, speakerbyte, tx);
    }

    void UINpcTalk::show_input_prompt(int32_t npcid, int8_t speakerbyte, const std::string& prompt,
        std::optional<NumberPrompt> number)
    {
        if (number && number->minimum > number->maximum) return;
        quest.reset();
        menu_selection = {};
        number_prompt = number;
        set_dialogue(npcid, number ? 3 : 2, 0, false, speakerbyte, prompt, true);
        input.set_browser_input(number && number->minimum >= 0 ? Textfield::BrowserInput::Number :
            Textfield::BrowserInput::Text);
        input.change_text(number ? std::to_string(std::clamp(number->initial, number->minimum, number->maximum)) : "");
        input.set_state(Textfield::NORMAL);
        input.update(position);
        active = true;
    }

    void UINpcTalk::show_quest(
        int32_t npcid,
        int16_t qid,
        bool start,
        const std::vector<std::string>& lines,
        const std::vector<QuestData::ItemReward>& reward_choices
    )
    {
        menu_selection = {};
        quest = std::make_unique<QuestDialogue>();
        quest->qid = qid;
        quest->npcid = npcid;
        quest->start = start;
        quest->lines = lines;
        quest->reward_choices = reward_choices;
        const auto& data = QuestData::get(qid);
        // Fallback/server-check prompts have their own page order and must
        // not inherit quiz branches from a different conversation.
        if (lines == data.get_dialog(start))
            quest->quiz = QuestQuiz(data.get_quiz_questions(start));

        if (quest->lines.empty())
        {
            quest->lines.push_back(
                start ? "Will you accept this quest?" : "You have completed the quest."
            );
        }

        show_quest_line();
        active = true;
    }

    void UINpcTalk::show_quest_line()
    {
        bool last_line = quest->line_index + 1 >= quest->lines.size();
        const std::string& line = quest->lines[quest->line_index];

        if (quest->quiz.is_question(quest->line_index))
        {
            set_dialogue(quest->npcid, SELECTION_DIALOGUE_TYPE, 0, false, 0, line);
        }
        else if (last_line && !quest->informational)
        {
            // The final line carries the accept/decline (or hand-in) prompt.
            set_dialogue(quest->npcid, 12, 0, false, 0, line);
        }
        else
        {
            int16_t style = static_cast<int16_t>(
                (quest->line_index > 0 && !last_line ? 0x0001 : 0) | (!last_line ? 0x0100 : 0)
            );
            set_dialogue(quest->npcid, 0, style, true, 0, line);
        }
    }

    void UINpcTalk::show_quest_rewards()
    {
        std::string text = "You may choose one of the following rewards:\r\n";
        for (size_t i = 0; i < quest->reward_choices.size(); ++i)
        {
            const QuestData::ItemReward& reward = quest->reward_choices[i];
            text += "#L" + std::to_string(i) + "##t" + std::to_string(reward.id) + "#";
            if (reward.count > 1)
            {
                text += " x " + std::to_string(reward.count);
            }
            text += "#l\r\n";
        }

        quest->choosing_reward = true;
        set_dialogue(quest->npcid, SELECTION_DIALOGUE_TYPE, 0, false, 0, text);
    }

    void UINpcTalk::set_dialogue(
        int32_t npcid,
        int8_t msgtype,
        int16_t style,
        bool has_navigation_flags,
        int8_t speakerbyte,
        const std::string& tx,
        bool input_prompt
    )
    {
        // A menu selection can replace the dialog during a mouse press.
        // Require a new press before any control on the replacement fires.
        handled_button_press_id = UI::get().get_cursor_press_id();
        dialogue_mode = input_prompt ? DialogueMode::INPUT : resolve_dialogue_mode(msgtype, has_navigation_flags);
        input.set_state(Textfield::DISABLED);
        input_error.clear();

        // Expansion reads NX data, so it waits for the next update.
        source = tx;
        speaker_id = npcid;
        npc_speaks = speakerbyte == 0;
        expanded = false;
        stale = true;
        prompttext.clear();
        text = {};
        selections.clear();
        selection_texts.clear();
        selection_labels.clear();
        selected = 0;
        hovered_selection = -1;
        scroll.reset();

        for (auto& button : buttons)
        {
            button.second->set_active(false);
            button.second->set_state(Button::NORMAL);
        }
        auto activate_button = [&](Buttons id) { buttons[id]->set_active(true); };
        const bool accept = dialogue_mode == DialogueMode::ACCEPT_DECLINE;
        static_cast<PanelButton&>(*buttons[YES]).set_label(accept ? "Accept" : "Yes");
        static_cast<PanelButton&>(*buttons[NO]).set_label(accept ? "Decline" : "No");

        activate_button(END);
        switch (dialogue_mode)
        {
        case DialogueMode::TEXT:
        {
            // Text-only NPC dialogue carries the Prev/Next flags in two trailing
            // bytes. When no flags are present the dialog expects a plain OK button.
            const auto navigation = NpcDialogLayout::navigation(style, has_navigation_flags);
            if (navigation.next) activate_button(NEXT);
            if (navigation.ok) activate_button(OK);
            if (navigation.prev) activate_button(PREV);
            break;
        }
        case DialogueMode::YES_NO:
        case DialogueMode::ACCEPT_DECLINE:
            activate_button(NO);
            activate_button(YES);
            break;
        case DialogueMode::SELECTION:
            // Options are tapped directly; OK appears only for a menu without options.
            break;
        case DialogueMode::INPUT:
        case DialogueMode::UNKNOWN:
            // Older scripts and some server variants use dialogue types that this
            // client does not model yet. Showing OK keeps the flow usable.
            activate_button(OK);
            break;
        }

        type = msgtype;
    }

    void UINpcTalk::update_screen(int16_t, int16_t)
    {
        stale = true;
    }

    void UINpcTalk::refresh()
    {
        if (!expanded)
        {
            expanded = true;
            speaker = {};
            speaker_name.clear();
            if (npc_speaks)
            {
                std::string strid = std::to_string(speaker_id);
                strid.insert(0, 7 - std::min<size_t>(7, strid.size()), '0');
                speaker = nl::nx::npc[strid + ".img"]["stand"]["0"];
                speaker_name = try_get_npc_name(speaker_id);
            }
            const std::string processed = replace_macros(source);
            if (dialogue_mode == DialogueMode::SELECTION)
            {
                parse_selections(processed, prompttext);
                buttons[OK]->set_active(selections.empty());
            }
            else
                prompttext = processed;
            text_width = 0;
        }

        const auto area = Constants::usable_ui();
        const double scale = Constants::viewwidth() / Constants::csswidth();
        const bool touch = Constants::touch_first();
        bool footer = false;
        for (auto id : {NEXT, OK, PREV, YES, NO})
            footer = footer || buttons[id]->is_active();
        const auto probe = NpcDialogLayout::compute(area, scale, npc_speaks, 0, touch, footer);
        const auto wrap = std::max<int16_t>(Constants::ui_pixels(MIN_TEXT_WIDTH), probe.text.width());
        if (wrap != text_width)
        {
            text_width = wrap;
            rebuild_text();
        }

        layout = NpcDialogLayout::compute(area, scale, npc_speaks, content_height(), touch, footer);
        position = layout.dialog.getlt();
        dimension = {layout.dialog.width(), layout.dialog.height()};
        scroll.set_area(layout.bar);
        scroll.set_extent(static_cast<size_t>(content_height()), static_cast<size_t>(layout.text.height()));
        if (reveal_end)
        {
            reveal_end = false;
            scroll.scroll(content_height());
        }

        name = {Text::A13B, Text::LEFT, Text::WHITE, speaker_name};
        fit_text(name, static_cast<int16_t>(layout.name.width() - Constants::ui_pixels(OPTION_PADDING)));
        place_buttons();
    }

    void UINpcTalk::place_buttons()
    {
        const auto relative = [this](const Rectangle<int16_t>& screen) {
            return Rectangle<int16_t>(screen.getlt() - position, screen.getrb() - position);
        };
        static_cast<EndChip&>(*buttons[END]).set_area(relative(layout.end));
        // Right to left: the affirmative button at the right edge, then the negative or back button.
        std::vector<PanelButton*> right;
        for (auto id : {NEXT, OK, YES, PREV, NO})
            if (buttons[id]->is_active()) right.push_back(static_cast<PanelButton*>(buttons[id].get()));
        PanelButton::place_row(right, relative(layout.footer));

        if (dialogue_mode == DialogueMode::INPUT)
        {
            const auto field = input_row();
            const int16_t inset = Constants::ui_pixels(OPTION_PADDING) / 2, height = Constants::ui_pixels(INPUT_TEXT);
            const auto top = static_cast<int16_t>(field.t() + (field.height() - height) / 2 - position.y());
            input.set_bounds({static_cast<int16_t>(field.l() + inset - position.x()),
                static_cast<int16_t>(field.r() - inset - position.x()), top, static_cast<int16_t>(top + height)});
        }
    }

    Rectangle<int16_t> UINpcTalk::input_row() const
    {
        // The footer left of the buttons.
        int16_t right = layout.footer.r();
        for (auto id : {NEXT, OK, PREV, YES, NO})
            if (buttons.at(id)->is_active())
                right = std::min(right, buttons.at(id)->bounds(position).l());
        const int16_t gap = Constants::ui_pixels(OPTION_PADDING) / 2;
        return {layout.footer.l(), static_cast<int16_t>(std::max<int>(layout.footer.l(), right - gap)),
            layout.footer.t(), layout.footer.b()};
    }

    void UINpcTalk::rebuild_text()
    {
        text = NpcText(input_error.empty() ? prompttext : prompttext + "\r\n" + input_error, text_width, Text::WHITE);
        selection_labels.clear();
        selection_labels.reserve(selection_texts.size());
        const auto label_width = static_cast<int16_t>(std::max<int>(1,
            text_width - 2 * Constants::ui_pixels(OPTION_PADDING)));
        for (const auto& option : selection_texts)
            selection_labels.emplace_back(option, label_width, Text::WHITE);
    }

    bool UINpcTalk::wants_key(int32_t keycode) const
    {
        return active && (keycode == KeyAction::RETURN ||
            (dialogue_mode == DialogueMode::SELECTION && (keycode == KeyAction::UP || keycode == KeyAction::DOWN)));
    }

    void UINpcTalk::confirm()
    {
        if (dialogue_mode == DialogueMode::SELECTION)
        {
            button_pressed(OK);
            return;
        }
        for (auto id : {YES, NEXT, OK})
            if (buttons[id]->is_active())
            {
                button_pressed(id);
                return;
            }
    }

    void UINpcTalk::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (!escape && (keycode == KeyAction::NPCCHAT || keycode == KeyAction::RETURN ||
            keycode == KeyAction::UP || keycode == KeyAction::DOWN))
        {
            if (!pressed || !active)
                return;
            if (keycode == KeyAction::UP || keycode == KeyAction::DOWN)
            {
                if (dialogue_mode == DialogueMode::SELECTION)
                    cycle_selection(keycode == KeyAction::UP ? -1 : 1);
            }
            else
                confirm();
            return;
        }

        if (!pressed || !escape)
        {
            return;
        }

        active = false;

        if (menu_selection)
        {
            menu_selection = {};
            return;
        }

        // Client-driven quest conversations have no server-side session to
        // close; simply dismissing the dialog declines the quest.
        if (quest)
        {
            quest.reset();
            return;
        }

        close_server_dialogue();
    }

#ifdef JOURNEY_HEADLESS_BOT
    bool UINpcTalk::bot_choose(int32_t index)
    {
        if (!active || dialogue_mode != DialogueMode::SELECTION ||
            index < 0 || static_cast<size_t>(index) >= selection_texts.size())
            return false;
        selected = index;
        button_pressed(OK);
        return true;
    }

    bool UINpcTalk::bot_decline()
    {
        if (!active || !buttons[NO]->is_active())
            return false;
        button_pressed(NO);
        return true;
    }
#endif

    void UINpcTalk::send_scroll(double yoffset)
    {
        constexpr double SCROLL_STEP = 24;
        scroll.scroll(static_cast<int>(std::clamp(-yoffset * SCROLL_STEP, -32768.0, 32767.0)));
    }

    UIElement::CursorResult UINpcTalk::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (clicked && handled_button_press_id == UI::get().get_cursor_press_id())
            return { Cursor::CLICKING, true };
        if (scroll.cursor(cursorpos, clicked))
            return {clicked ? Cursor::CLICKING : Cursor::CANCLICK, true};
        if (active && dialogue_mode == DialogueMode::INPUT && input.get_state() != Textfield::DISABLED)
        {
            // The whole input row is the touch target.
            const auto field = input.get_bounds();
            const auto target = input_row().contains(cursorpos) ?
                Point<int16_t>(field.get_horizontal().center(), field.get_vertical().center()) : cursorpos;
            if (const auto cursor = input.send_cursor(target, clicked); cursor != Cursor::IDLE)
                return {cursor, true};
        }
        if (active && dialogue_mode == DialogueMode::SELECTION && !selection_labels.empty())
        {
            const int32_t hovered_option = option_at(cursorpos);
            hovered_selection = hovered_option;
            if (hovered_option >= 0)
            {
                selected = hovered_option;
                if (clicked)
                {
                    handled_button_press_id = UI::get().get_cursor_press_id();
                    button_pressed(OK);
                }
                return { clicked ? Cursor::CLICKING : Cursor::CANCLICK, true };
            }
        }

        return UIWindow::send_window_cursor(clicked, cursorpos);
    }

    bool UINpcTalk::remove_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        hovered_selection = -1;
        if (scroll.cursor(cursorpos, clicked))
            return clicked;
        return UIWindow::remove_window_cursor(clicked, cursorpos);
    }

    void UINpcTalk::parse_selections(const std::string& source_text, std::string& rendered_text)
    {
        auto menu = NpcMenu::parse(source_text);
        rendered_text = std::move(menu.prompt);
        selections.clear();
        selection_texts.clear();
        for (auto& option : menu.options)
        {
            selections.push_back(option.id);
            selection_texts.push_back(std::move(option.text));
        }
    }

    int32_t UINpcTalk::option_height(size_t index) const
    {
        return std::max<int32_t>(selection_labels[index].height() + Constants::ui_pixels(OPTION_PADDING),
            Constants::ui_pixels(option_target()));
    }

    int32_t UINpcTalk::option_top(size_t index) const
    {
        int32_t top = text.height() + (prompttext.empty() ? 0 : Constants::ui_pixels(OPTION_GAP));
        for (size_t i = 0; i < index; ++i)
            top += option_height(i) + Constants::ui_pixels(OPTION_GAP);
        return top;
    }

    int32_t UINpcTalk::content_height() const
    {
        if (selection_labels.empty())
            return text.height();
        const size_t last = selection_labels.size() - 1;
        return option_top(last) + option_height(last);
    }

    int32_t UINpcTalk::option_at(Point<int16_t> cursorpos) const
    {
        if (!layout.text.contains(cursorpos))
            return -1;
        const int32_t y = cursorpos.y() - layout.text.t() + static_cast<int32_t>(scroll.first());
        for (size_t i = 0; i < selection_labels.size(); ++i)
        {
            const int32_t top = option_top(i);
            if (y >= top && y < top + option_height(i))
                return static_cast<int32_t>(i);
        }
        return -1;
    }

    std::string UINpcTalk::replace_macros(const std::string& source)
    {
        std::string result;
        result.reserve(source.size());

        size_t cursor = 0;
        while (cursor < source.size())
        {
            if (source[cursor] != '#' || cursor + 1 >= source.size())
            {
                result.push_back(source[cursor]);
                cursor++;
                continue;
            }

            char token = source[cursor + 1];
            const size_t image_end = NpcText::image_tag_end(source, cursor);
            if (image_end != std::string::npos)
            {
                result.append(source, cursor, image_end - cursor);
                cursor = image_end;
                continue;
            }

            // Preserve formatting for the rich text layout, without consuming
            // the adjacent content (for example, the number in #e1000#k).
            if (is_formatting_token(token))
            {
                result.append(source, cursor, 2);
                cursor += 2;
                continue;
            }

            if (token == 'h' || token == 'H')
            {
                size_t token_end = source.find('#', cursor + 2);
                if (token_end != std::string::npos)
                {
                    result += Stage::get().get_player().get_stats().get_name();
                    cursor = token_end + 1;
                    continue;
                }
            }

            if (token == 'm' || token == 'M' ||
                token == 't' || token == 'T' ||
                token == 'z' || token == 'Z' ||
                token == 'p' || token == 'P' ||
                token == 'o' || token == 'O')
            {
                int32_t id = 0;
                size_t token_end = 0;
                if (try_parse_delimited_number(source, cursor + 2, token_end, id))
                {
                    std::string replacement = resolve_prefixed_reference(token, id);
                    std::string token_text = source.substr(cursor, token_end + 1 - cursor);
                    if (!replacement.empty())
                    {
                        result += replacement;
                    }
                    else
                    {
                        log_unresolved_npc_token(token_text);
                        result += token_text;
                    }

                    cursor = token_end + 1;
                    continue;
                }
            }

            if (std::isdigit(static_cast<unsigned char>(token)))
            {
                int32_t id = 0;
                size_t token_end = 0;
                if (try_parse_delimited_number(source, cursor + 1, token_end, id))
                {
                    std::string replacement = resolve_numeric_reference(id);
                    std::string token_text = source.substr(cursor, token_end + 1 - cursor);
                    if (!replacement.empty())
                    {
                        result += replacement;
                    }
                    else
                    {
                        log_unresolved_npc_token(token_text);
                        result += token_text;
                    }

                    cursor = token_end + 1;
                    continue;
                }
            }

            result.push_back(source[cursor]);
            cursor++;
        }

        return result;
    }
}

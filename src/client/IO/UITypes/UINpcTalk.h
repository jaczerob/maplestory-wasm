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
#pragma once
#include "../UIWindow.h"
#include "../Components/NpcDialogLayout.h"
#include "../Components/NpcText.h"
#include "../Components/PanelScroll.h"
#include "../Components/Textfield.h"

#include "../../Data/QuestData.h"
#include "../../Gameplay/QuestQuiz.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"
#include <memory>
#include <optional>
#include <functional>
#include <string>
#include <vector>

namespace jrc
{
    // NPC dialogue band: sprite column with a name plate, scrolling text, #L choice rows, End Chat, and buttons.
    // Packets only store the page; art, macros, and layout load on the next update().
    class UINpcTalk : public UIWindow
    {
    public:
        static constexpr Type TYPE = NPCTALK;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UINpcTalk();

        struct NumberPrompt { int32_t initial; int32_t minimum; int32_t maximum; };

        void draw(float inter) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        // Enter confirms; Up and Down move through #L options.
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        // Keys the open dialog takes from gameplay.
        bool wants_key(int32_t keycode) const;
        void send_scroll(double yoffset) override;
        CursorResult send_window_cursor(bool clicked, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool clicked, Point<int16_t> cursorpos) override;

        void change_text(
            int32_t npcid,
            int8_t msgtype,
            int16_t style,
            bool has_navigation_flags,
            int8_t speaker,
            const std::string& text
        );
        void show_input_prompt(int32_t npcid, int8_t speaker, const std::string& text,
            std::optional<NumberPrompt> number = std::nullopt);

        // Begin a client-driven quest conversation. Lines are navigated with
        // Next/Prev; the final line asks to accept (start) or hand in
        // (complete) the quest and dispatches the matching quest action.
        // reward_choices holds the selectable completion rewards, if any.
        void show_quest(
            int32_t npcid,
            int16_t qid,
            bool start,
            const std::vector<std::string>& lines,
            const std::vector<QuestData::ItemReward>& reward_choices
        );
        void show_menu(int32_t npcid, const std::vector<std::string>& options,
            std::function<void(size_t)> on_select, const std::string& greeting);
        void show_quest_info(int32_t npcid, const std::vector<std::string>& lines);
        // Continue the local conversation only after a quest record update
        // confirms that the server accepted the requested action.
        void quest_action_result(int16_t qid, bool started);
#ifdef JOURNEY_HEADLESS_BOT
        const std::string& bot_prompt() const { return prompttext; }
        const std::vector<std::string>& bot_options() const { return selection_texts; }
        bool bot_choose(int32_t index);
        bool bot_decline();
#endif

    protected:
        Button::State button_pressed(uint16_t buttonid) override;
        const NpcDialogLayout& dialog_layout() const { return layout; }

    private:
        enum class DialogueMode
        {
            TEXT,
            YES_NO,
            ACCEPT_DECLINE,
            SELECTION,
            INPUT,
            UNKNOWN
        };

        // A client-driven quest conversation. While set, dialogue buttons
        // navigate the stored lines and dispatch quest packets instead of
        // NpcTalkMore packets.
        struct QuestDialogue
        {
            int16_t qid = 0;
            int32_t npcid = 0;
            bool start = false;
            std::vector<std::string> lines;
            std::vector<QuestData::ItemReward> reward_choices;
            size_t line_index = 0;
            bool choosing_reward = false;
            bool awaiting_result = false;
            bool informational = false;
            QuestQuiz quiz;
            bool showing_quiz_failure = false;
        };

        void set_dialogue(
            int32_t npcid,
            int8_t msgtype,
            int16_t style,
            bool has_navigation_flags,
            int8_t speaker,
            const std::string& text,
            bool input = false
        );
        // Loads the speaker art, expands macros and #L options, and lays the dialog out.
        void refresh();
        void rebuild_text();
        void place_buttons();
        bool submit_input();
        void close_server_dialogue();
        void show_quest_line();
        void show_quest_rewards();
        void submit_quest(int16_t selection = -1);
        void finish_quest_dialogue();
        Button::State quest_button_pressed(uint16_t buttonid);
        void confirm();
        void cycle_selection(int32_t direction);
        // Scrolls the content so option index is fully visible.
        void reveal(int32_t index);

        void parse_selections(const std::string& text, std::string& rendered_text);
        static std::string replace_macros(const std::string& source);
        static DialogueMode resolve_dialogue_mode(int8_t msgtype, bool has_navigation_flags);
        int32_t content_height() const;
        // Option top relative to the content top.
        int32_t option_top(size_t index) const;
        int32_t option_height(size_t index) const;
        int32_t option_at(Point<int16_t> cursorpos) const;
        // Screen rectangle of the input row: the footer left of the buttons.
        Rectangle<int16_t> input_row() const;

        enum Buttons
        {
            OK,
            NEXT,
            PREV,
            END,
            YES,
            NO
        };

        NpcText text;
        Textfield input;
        std::optional<NumberPrompt> number_prompt;
        std::string input_error;
        Texture speaker;
        Text name;
        std::string speaker_name;
        NpcDialogLayout layout;
        // Scroll position in content pixels.
        PanelScroll scroll;
        int16_t text_width = 0;
        DialogueMode dialogue_mode;

        int8_t type;
        int32_t speaker_id = 0;
        bool npc_speaks = false;
        // Raw page text; expanded when false, and laid out when stale, on the next update.
        std::string source;
        bool expanded = true;
        bool stale = true;
        bool reveal_end = false;
        std::string prompttext;
        std::vector<std::string> selection_texts;
        std::vector<NpcText> selection_labels;
        std::vector<int32_t> selections;
        int32_t selected;
        int32_t hovered_selection;
        std::unique_ptr<QuestDialogue> quest;
        std::function<void(size_t)> menu_selection;
    };
}

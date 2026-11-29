#pragma once
#include "UINotice.h"

#include <string>

namespace jrc
{
    // Menu for another character in the field (DialogFrame titled with the name): a two-column grid of entries
    // and a status line. Fame stays open for its result; Info, Whisper, Party Invite, Trade, Guild Invite and
    // Report hand off and close.
    class UIPlayerMenu : public UINotice
    {
    public:
        static constexpr Type TYPE = UIElement::PLAYERMENU;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        // Add Buddy stays hidden until its window exists; Trade, Guild Invite and Report need the typed wire.
        enum Entry : uint16_t { INFO, FAME_UP, FAME_DOWN, WHISPER, PARTY, TRADE, BUDDY, REPORT, GUILD, NUM_ENTRIES };

        UIPlayerMenu(int32_t character_id, std::string name);

        void draw(float alpha) const override;
        void update_screen(int16_t width, int16_t height) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;

        // A FameResult arrived: the fame entries re-enable and the text replaces the status line.
        void fame_answered(const std::string& text);
        int32_t target() const { return character_id; }

    protected:
        Button::State button_pressed(uint16_t id) override;

        const std::string& status() const { return message; }
        bool fame_pending() const { return pending; }

    private:
        void refresh();

        int32_t character_id;
        std::string name;
        bool pending = false;
        bool refused = false;
        std::string message;
        Text note;
        Rectangle<int16_t> note_area;
    };
}

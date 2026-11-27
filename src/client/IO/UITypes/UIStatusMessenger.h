#pragma once
#include "../UIWindow.h"

#include "../../Graphics/Text.h"
#include "../../Template/Interpolated.h"

#include <cstdint>
#include <deque>
#include <map>
#include <string>

namespace jrc
{
    // One status message: TEXT on a white rounded bubble with a soft shadow; the bubble fades after 3 s.
    class StatusInfo
    {
    public:
        // The colour is ignored: every toast uses TEXT.
        StatusInfo(const std::string& str, Text::Color color);

        // Shorten the message to a toast of at most max_width; the full text is kept for later resizes.
        void fit(int16_t max_width);
        int16_t width() const;
        int16_t height() const;
        void draw(Point<int16_t> position, float alpha) const;
        bool update();

    private:
        std::string full;
        Text text;
        Linear<float> opacity;
        int64_t age = 0;
        int16_t fitted = -1;

        // Fully shown for 3 seconds, then fades out over one.
        static constexpr int64_t HOLD_DURATION = 3'000;
        static constexpr int64_t FADE_DURATION = 1'000;
    };


    // Status toasts and the party invitation prompt inside the HUD notifications rect.
    class UIStatusMessenger : public UIWindow
    {
    public:
        static constexpr Type TYPE = STATUSMESSENGER;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        UIStatusMessenger();

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t new_width, int16_t new_height) override;

        void show_status(Text::Color color, const std::string& message);
        void show_party_invite(int32_t party_id, const std::string& inviter);
        void clear_party_invite();

        bool is_in_range(Point<int16_t> cursorpos) const override;
        bool remove_window_cursor(bool clicked, Point<int16_t> cursorpos) override;

    protected:
        Button::State button_pressed(uint16_t buttonid) override;
        std::optional<Rectangle<int16_t>> draw_bounds() const override { return toast_area; }

    private:
        void update_layout(bool force = false);
        void set_invite_buttons_active(bool active);
        void draw_party_invite() const;
        void draw_button(uint16_t id) const;

        enum Buttons : uint16_t
        {
            BT_ACCEPT,
            BT_DECLINE
        };

        static constexpr int16_t INVITE_WIDTH = 300;
        static constexpr int16_t INVITE_HEIGHT = 96;
        static constexpr size_t MAX_MESSAGES = 5;

        Rectangle<int16_t> toast_area;

        bool has_party_invite;
        int32_t pending_party_invite_id;
        std::string pending_party_inviter;
        Text invite_title;
        Text invite_message;
        std::string invite_text;
        std::map<uint16_t, Text> button_labels;

        std::deque<StatusInfo> statusinfos;
    };
}

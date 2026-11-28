#include "UIChannel.h"

#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../../Constants.h"
#include "../../Net/Channel.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics.
        constexpr double TARGET = 44;
        constexpr double GAP = 8;
        constexpr double BUTTON_MAX = 160;
        constexpr double NOTE = 20;
        constexpr int COLUMNS = 4;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::string name(size_t channel) { return "Channel " + std::to_string(channel + 1); }
    }

    UIChannel::UIChannel(size_t channels, uint8_t on)
        : UIPanel("Channel"), count(channels), current(on), note(Text::A12M, Text::LEFT, Text::WHITE)
    {
        for (uint16_t id = 0; id < count; ++id)
            buttons[id] = std::make_unique<PanelButton>(PanelButton::BUTTON, name(id), PanelButton::SECONDARY);
        refresh();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIChannel::rejected(const std::string& reason)
    {
        target.reset();
        refused = true;
        message = reason;
        refresh();
    }

    void UIChannel::refresh()
    {
        for (auto& [id, button] : buttons)
            static_cast<PanelButton&>(*button).set_enabled(!target && id != current);
        if (target) message = "Changing to " + name(*target) + "...";
        else if (!refused) message = count ? "You are on " + name(current) + "." : "No channels are available.";
        note.change_text(message);
    }

    Button::State UIChannel::button_pressed(uint16_t id)
    {
        if (!target && id < count && id != current)
        {
            refused = !channel::change(static_cast<uint8_t>(id));
            if (refused) message = "The channel change could not be sent.";
            else target = static_cast<uint8_t>(id);
            refresh();
        }
        return buttons.at(id)->get_state();
    }

    // Rows of up to four buttons from the top; more columns when the rows would not fit above the status line.
    void UIChannel::layout_content()
    {
        const auto area = content();
        const int gap = px(GAP), target_height = px(TARGET);
        note_area = make_rect(area.l(), area.r(), area.b() - px(NOTE), area.b());
        if (!count) return;
        const int total = static_cast<int>(count);
        const int rows = std::max(1, (note_area.t() - area.t()) / (target_height + gap));
        const int columns = std::max(std::min(total, COLUMNS), (total + rows - 1) / rows);
        const int width = std::min<int>(px(BUTTON_MAX), (area.width() - (columns - 1) * gap) / columns);
        for (int i = 0; i < total; ++i)
        {
            const int left = area.l() + i % columns * (width + gap), top = area.t() + i / columns * (target_height + gap);
            place_button(static_cast<uint16_t>(i), make_rect(left, left + width, top, top + target_height));
        }
    }

    void UIChannel::draw_content(float) const
    {
        draw_text_in(note, note_area, Text::LEFT, refused ? UIStyle::HP : target ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
    }
}

#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/PanelShell.h"
#include "../../Constants.h"

#include <memory>
#include <string>

// Metrics and helpers shared by the Guild panel's tabs (UIGuild*.cpp).
namespace jrc::guild_ui
{
    using Rect = Rectangle<int16_t>;

    // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
    inline constexpr double TARGET = 44, GAP = 8, CARD = 56, CARD_GAP = 6, PAD = 10, LINE = 16, BAR = 12, NOTE = 20,
        FIELD_WIDTH = 200, ICON = 18;

    inline int16_t px(double css) { return Constants::ui_pixels(css); }

    inline Rect make_rect(int l, int r, int t, int b)
    {
        if (r <= l || b <= t) return {};
        return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
    }

    inline std::string str(const char* text) { return text ? text : ""; }

    inline PanelButton& panel_button(const std::unique_ptr<Button>& button) { return static_cast<PanelButton&>(*button); }
}
#endif

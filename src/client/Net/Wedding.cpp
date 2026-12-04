#include "Wedding.h"

#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIStatusBar.h"

namespace jrc::wedding
{
    std::string step_text(uint32_t step, bool ceremony_ended)
    {
        if (ceremony_ended) return {};
        switch (step) {
        case 0: return "The wedding ceremony has begun.";
        case 1: return "Guests may now bless the couple.";
        case 4: return "The couple are now married. Congratulations!";
        default: return {};
        }
    }
}

namespace jrc::game
{
    void TypedField::wedding_progressed(const kitty_game_v1_WeddingProgressed& progressed)
    {
        const auto text = wedding::step_text(progressed.step, progressed.ceremony_ended);
        if (text.empty()) return;
        if (auto statusbar = UI::get().get_element<UIStatusbar>()) statusbar->send_chatline(text, UIChatbar::YELLOW);
    }
}

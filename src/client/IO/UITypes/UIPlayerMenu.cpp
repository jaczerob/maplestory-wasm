#include "UIPlayerMenu.h"

#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../../Constants.h"
#include "../../Net/Handlers/MessagingHandlers.h"
#include "../../Net/Guild.h"
#include "../../Net/Party.h"
#include "../../Net/PlayerInfo.h"
#include "../../Net/Report.h"
#include "../../Net/Trade.h"
#ifdef KITTY_TYPED_GAME
#include "UIReport.h"
#include "../UI.h"
#endif

#include <algorithm>
#include <iterator>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        struct EntrySpec { const char* label; bool available; };

        // Indexed by UIPlayerMenu::Entry. Later cards set available when their window lands.
        constexpr EntrySpec ENTRIES[] = {
            {"Info", true}, {"Fame Up", true}, {"Fame Down", true}, {"Whisper", true}, {"Party Invite", true},
            {"Trade", trade::SUPPORTED}, {"Add Buddy", false}, {"Report", report::SUPPORTED},
            {"Guild Invite", guild::SUPPORTED}};
        static_assert(std::size(ENTRIES) == UIPlayerMenu::NUM_ENTRIES);

        // CSS pixel metrics.
        constexpr double GAP = 8;
        constexpr double NOTE = 20;

        int16_t px(double css) { return Constants::ui_pixels(css); }
        // Button height: 36 CSS px, 44 on touch.
        double row() { return Constants::touch_first() ? 44 : 36; }

        size_t rows()
        {
            return (std::count_if(std::begin(ENTRIES), std::end(ENTRIES), [](auto& e) { return e.available; }) + 1) / 2;
        }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }
    }

    UIPlayerMenu::UIPlayerMenu(int32_t id, std::string character)
        : UINotice(character, {}), character_id(id), name(std::move(character)), note(Text::A12M, Text::CENTER, Text::WHITE)
    {
        for (uint16_t entry = 0; entry < NUM_ENTRIES; ++entry)
        {
            buttons[entry] = std::make_unique<PanelButton>(PanelButton::BUTTON, ENTRIES[entry].label, PanelButton::SECONDARY);
            buttons[entry]->set_active(ENTRIES[entry].available);
        }
        refresh();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIPlayerMenu::fame_answered(const std::string& text)
    {
        if (!pending) return;
        pending = false;
        refused = false;
        message = text;
        refresh();
    }

    void UIPlayerMenu::refresh()
    {
        for (const auto entry : {FAME_UP, FAME_DOWN})
            static_cast<PanelButton&>(*buttons.at(entry)).set_enabled(!pending);
        note.change_text(message);
    }

    Button::State UIPlayerMenu::button_pressed(uint16_t id)
    {
        switch (id)
        {
        case INFO:
            refused = !player_info::request(character_id);
            if (refused) message = "Character info could not be requested.";
            else active = false;
            break;
        case FAME_UP:
        case FAME_DOWN:
            if (pending) break;
            pending = player_info::give_fame(character_id, id == FAME_UP);
            refused = !pending;
            message = pending ? "Giving fame..." : "Fame could not be sent.";
            break;
        case WHISPER:
            messaging::compose_chat("/w " + name + " ");
            active = false;
            break;
        case PARTY:
            party::invite(name);
            active = false;
            break;
        case GUILD:
            refused = !guild::invite(name);
            if (refused) message = "The guild invitation could not be sent.";
            else active = false;
            break;
#ifdef KITTY_TYPED_GAME
        case TRADE:
            refused = !trade::invite(name);
            if (refused) message = "The trade invitation could not be sent.";
            else active = false;
            break;
        case REPORT:
            active = false;
            UI::get().emplace<UIReport>(name);
            break;
#endif
        default:
            return UINotice::button_pressed(id);
        }
        refresh();
        return buttons.at(id)->get_state();
    }

    void UIPlayerMenu::send_key(int32_t, bool pressed, bool escape)
    {
        if (pressed && escape) active = false;
    }

    // Entries fill a two-column grid from the top; the status line sits below the last row.
    void UIPlayerMenu::update_screen(int16_t width, int16_t height)
    {
        const size_t count = rows();
        set_content_height(static_cast<int16_t>(count * (row() + GAP) + NOTE));
        UINotice::update_screen(width, height);
        const auto area = content();
        const int gap = px(GAP), tall = px(row()), wide = (area.width() - gap) / 2;
        int slot = 0;
        for (uint16_t entry = 0; entry < NUM_ENTRIES; ++entry)
        {
            auto& button = static_cast<PanelButton&>(*buttons.at(entry));
            if (!button.is_active()) continue;
            const int l = area.l() + slot % 2 * (wide + gap), t = area.t() + slot / 2 * (tall + gap);
            const auto screen = make_rect(l, l + wide, t, t + tall);
            button.set_area({screen.getlt() - position, screen.getrb() - position});
            ++slot;
        }
        note_area = make_rect(area.l(), area.r(), area.t() + static_cast<int>(count) * (tall + gap), area.b());
    }

    void UIPlayerMenu::draw(float alpha) const
    {
        UINotice::draw(alpha);
        draw_text_in(note, note_area, Text::CENTER, refused ? UIStyle::HP : pending ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
    }
}

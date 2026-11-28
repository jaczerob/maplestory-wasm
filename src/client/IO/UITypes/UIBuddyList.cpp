#ifdef KITTY_TYPED_GAME
#include "UIBuddyList.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../../Constants.h"
#include "../../Net/Buddy.h"
#include "../../Net/SocialState.h"
#include "../../Util/Misc.h"

#include <algorithm>
#include <cctype>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double GAP = 8;
        constexpr double CARD = 56;
        constexpr double CARD_GAP = 6;
        constexpr double PAD = 10;
        constexpr double LINE = 16;
        constexpr double BAR = 12;
        constexpr double NOTE = 20;
        constexpr double FIELD_WIDTH = 200;
        constexpr double FIELD_TEXT = 16;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::string str(const char* text) { return text ? text : ""; }

        bool same_name(const std::string& a, const std::string& b)
        {
            return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
                return std::tolower(x) == std::tolower(y);
            });
        }

        // The box a field's text line sits in, relative to the panel.
        Rect field_bounds(const Rect& box, Point<int16_t> position)
        {
            const int top = box.t() + (box.height() - px(FIELD_TEXT)) / 2;
            const auto screen = make_rect(box.l() + px(PAD), box.r() - px(PAD), top, top + px(FIELD_TEXT));
            return {screen.getlt() - position, screen.getrb() - position};
        }
    }

    UIBuddyList::UIBuddyList()
        : UIPanel("Buddies"), name_hint(Text::A12M, Text::LEFT, Text::WHITE, "Character name"),
          group_hint(Text::A12M, Text::LEFT, Text::WHITE, buddy::DEFAULT_GROUP),
          empty_text(Text::A12M, Text::LEFT, Text::WHITE, "No buddies yet."),
          note(Text::A12M, Text::LEFT, Text::WHITE), header_note(Text::A12M, Text::LEFT, Text::WHITE)
    {
        buttons[BT_ADD] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Add");
        buttons[BT_ACCEPT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Accept");
        buttons[BT_DECLINE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Decline", PanelButton::SECONDARY);
        buttons[BT_DELETE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Delete", PanelButton::TERTIARY);

        for (auto* field : {&name_field, &group_field})
        {
            *field = Textfield(Text::A12M, Text::LEFT, Text::SLATE, {}, field == &name_field ? 13 : 16);
            field->set_browser_input(Textfield::BrowserInput::Text);
            field->set_state(Textfield::NORMAL);
            field->set_enter_callback([this](std::string) { add(); });
        }

        sync();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIBuddyList::update()
    {
        UIPanel::update();
        name_field.update(position);
        group_field.update(position);
        if (seen != game::SocialState::get().revision()) sync();
    }

    void UIBuddyList::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (pressed && !escape && keycode == KeyAction::RETURN && !name_field.get_text().empty())
            add();
        else
            UIPanel::send_key(keycode, pressed, escape);
    }

    void UIBuddyList::send_scroll(double yoffset)
    {
        scroll.scroll_wheel(yoffset);
        arrange();
    }

    void UIBuddyList::release_focus()
    {
        for (auto* field : {&name_field, &group_field})
            if (field->get_state() == Textfield::FOCUSED) field->set_state(Textfield::NORMAL);
    }

    void UIBuddyList::toggle_active()
    {
        const bool was_active = active;
        UIPanel::toggle_active();
        if (was_active && !active) release_focus();
    }

    void UIBuddyList::close()
    {
        release_focus();
        UIPanel::close();
    }

    void UIBuddyList::type(const std::string& name, const std::string& group)
    {
        name_field.change_text(name);
        group_field.change_text(group);
    }

    std::optional<size_t> UIBuddyList::find(int32_t id, bool request) const
    {
        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].id == id && entries[i].request == request) return i;
        return std::nullopt;
    }

    // Requests first, oldest first; then buddies by group, in the server's name order within each.
    void UIBuddyList::sync()
    {
        const auto& list = game::SocialState::get().buddy_list();
        seen = game::SocialState::get().revision();
        const auto kept = selected >= 0 ? std::optional<Row>(entries[selected]) : std::nullopt;

        entries.clear();
        for (pb_size_t i = 0; i < list.requests_count; ++i)
            entries.push_back({list.requests[i].character_id, str(list.requests[i].name), {}, true, false, 0});
        const auto buddies = entries.size();
        size_t online = 0;
        for (pb_size_t i = 0; i < list.buddies_count; ++i)
        {
            const auto& b = list.buddies[i];
            const auto group = str(b.group);
            entries.push_back({b.character_id, str(b.name), group.empty() ? buddy::DEFAULT_GROUP : group, false,
                b.online, b.channel_id});
            online += b.online;
        }
        std::stable_sort(entries.begin() + buddies, entries.end(), [](const Row& a, const Row& b) { return a.group < b.group; });

        const auto found = kept ? find(kept->id, kept->request) : std::nullopt;
        selected = found ? static_cast<int>(*found) : -1;
        capacity_text = std::to_string(list.buddies_count) + " / " + std::to_string(list.capacity);
        header_note.change_text(capacity_text);
        if (message.empty()) note.change_text(std::to_string(online) + " online");
        build_views();
        scroll.set_extent(entries.size(), visible);
        arrange();
    }

    void UIBuddyList::build_views()
    {
        const auto card = row_rect(0);
        const auto& accept = static_cast<const PanelButton&>(*buttons.at(BT_ACCEPT));
        const auto& decline = static_cast<const PanelButton&>(*buttons.at(BT_DECLINE));
        // Every card leaves room for the actions, so text does not change width with the selection.
        const int16_t width = static_cast<int16_t>(card.width() - 3 * px(PAD) - accept.natural_width() -
            decline.natural_width() - px(GAP));
        views.clear();
        for (const auto& row : entries)
        {
            const std::string detail = row.request ? "Wants to be your buddy" :
                row.group + " - " + (row.online ? "Channel " + std::to_string(row.channel) : "Offline");
            RowView view{Text(Text::A12B, Text::LEFT, Text::WHITE, row.name), Text(Text::A11M, Text::LEFT, Text::WHITE, detail)};
            fit_text(view.name, width);
            fit_text(view.detail, width);
            views.push_back(std::move(view));
        }
    }

    void UIBuddyList::select_row(int index)
    {
        selected = index >= 0 && index < static_cast<int>(entries.size()) ? index : -1;
        arrange();
    }

    void UIBuddyList::layout_content()
    {
        const auto area = content();
        const int target = px(TARGET), gap = px(GAP);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };

        // Footer: name and group fields, then Add.
        const int footer = area.b() - target;
        auto& add_button = static_cast<PanelButton&>(*buttons.at(BT_ADD));
        const int fields = (area.width() - add_button.natural_width() - 2 * gap) / 2;
        const int field = std::max(0, std::min<int>(px(FIELD_WIDTH), fields));
        name_box = make_rect(area.l(), area.l() + field, footer, area.b());
        group_box = make_rect(name_box.r() + gap, name_box.r() + gap + field, footer, area.b());
        add_button.set_area(rel(make_rect(group_box.r() + gap, group_box.r() + gap + add_button.natural_width(), footer,
            area.b())));
        name_field.set_bounds(field_bounds(name_box, position));
        group_field.set_bounds(field_bounds(group_box, position));
        name_field.update(position);
        group_field.update(position);

        note_area = make_rect(area.l(), area.r(), footer - gap - px(NOTE), footer - gap);
        list = make_rect(area.l(), area.r(), area.t(), note_area.t() - gap);
        visible = static_cast<size_t>(std::max(1, (list.height() + px(CARD_GAP)) / (px(CARD) + px(CARD_GAP))));
        scroll.set_area(make_rect(list.r() - px(BAR), list.r(), list.t(),
            list.t() + static_cast<int>(visible) * (px(CARD) + px(CARD_GAP)) - px(CARD_GAP)));
        scroll.set_extent(entries.size(), visible);
        build_views();
        arrange();
    }

    // Accept and Decline sit on a selected request, Delete on a selected buddy, while the card is visible.
    void UIBuddyList::arrange()
    {
        const int slot = selected - static_cast<int>(first_row());
        const auto card = selected >= 0 && slot >= 0 && slot < static_cast<int>(visible) ? row_rect(static_cast<size_t>(slot)) : Rect();
        const bool request = !card.empty() && entries[selected].request;
        auto& accept = static_cast<PanelButton&>(*buttons.at(BT_ACCEPT));
        auto& decline = static_cast<PanelButton&>(*buttons.at(BT_DECLINE));
        auto& remove = static_cast<PanelButton&>(*buttons.at(BT_DELETE));
        accept.set_active(request);
        decline.set_active(request);
        remove.set_active(!card.empty() && !request);
        if (card.empty()) return;
        const int inset = (px(CARD) - px(TARGET)) / 2;
        const auto area = make_rect(card.l() + px(PAD), card.r() - px(PAD), card.t() + inset, card.b() - inset);
        const Rect relative(area.getlt() - position, area.getrb() - position);
        if (request) PanelButton::place_row({&accept, &decline}, relative);
        else PanelButton::place_row({&remove}, relative);
    }

    Rectangle<int16_t> UIBuddyList::row_rect(size_t slot) const
    {
        const int top = list.t() + static_cast<int>(slot) * (px(CARD) + px(CARD_GAP));
        return make_rect(list.l(), list.r() - px(BAR) - px(CARD_GAP), top, top + px(CARD));
    }

    void UIBuddyList::draw_content(float) const
    {
        const int line = px(LINE);
        for (size_t slot = 0; slot < visible && first_row() + slot < entries.size(); ++slot)
        {
            const size_t index = first_row() + slot;
            const auto& row = entries[index];
            const auto card = row_rect(slot);
            UIStyle::draw_rounded(make_rect(card.l(), card.r(), card.t() + 1, card.b() + 1), UIStyle::CARD_RADIUS,
                UIStyle::DIVIDER);
            UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::CARD);

            // Name over the request note or the group and channel; offline buddies are muted.
            const int y = card.t() + (card.height() - 2 * line) / 2;
            const auto text = make_rect(card.l() + px(PAD), card.r() - px(PAD), y, y + 2 * line);
            const Color name = row.request || row.online ? UIStyle::TEXT : UIStyle::TEXT_MUTED;
            const Color detail = row.request ? UIStyle::ORANGE : row.online ? UIStyle::PARTY : UIStyle::TEXT_MUTED;
            draw_text_in(views[index].name, make_rect(text.l(), text.r(), y, y + line), Text::LEFT, name);
            draw_text_in(views[index].detail, make_rect(text.l(), text.r(), y + line, y + 2 * line), Text::LEFT, detail);
            if (static_cast<int>(index) == selected)
                UIStyle::draw_outline(card, UIStyle::CARD_RADIUS, px(2), UIStyle::ORANGE);
        }
        scroll.draw();
        if (entries.empty()) draw_text_in(empty_text, list, Text::CENTER, UIStyle::TEXT_MUTED);

        draw_text_in(header_note, header_actions(), Text::RIGHT, UIStyle::NAV_TEXT);
        draw_text_in(note, note_area, Text::LEFT, refused ? UIStyle::HP : pending.empty() ? UIStyle::TEXT : UIStyle::TEXT_MUTED);

        const std::pair<const Textfield*, const Text*> fields[] = {{&name_field, &name_hint}, {&group_field, &group_hint}};
        for (const auto& [field, hint] : fields)
        {
            const auto box = field == &name_field ? name_box : group_box;
            UIStyle::draw_rounded(box, UIStyle::SLOT_RADIUS, UIStyle::CARD);
            if (field->get_state() == Textfield::FOCUSED) UIStyle::draw_outline(box, UIStyle::SLOT_RADIUS, 2, UIStyle::STEEL);
            field->draw(position);
            if (field->get_text().empty() && field->get_state() != Textfield::FOCUSED)
                draw_text_in(*hint, make_rect(box.l() + px(PAD), box.r(), box.t(), box.b()), Text::LEFT, UIStyle::TEXT_MUTED);
        }
    }

    UIElement::CursorResult UIBuddyList::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
        {
            arrange();
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        // A whole 44 px box focuses its field, whose own bounds are one text line.
        for (auto* field : {&name_field, &group_field})
        {
            const auto box = field == &name_field ? name_box : group_box;
            const auto text = field->get_bounds();
            const Point<int16_t> probe = box.contains(cursorpos) ?
                Point<int16_t>(text.get_horizontal().center(), text.get_vertical().center()) : cursorpos;
            if (const auto state = field->send_cursor(probe, down); state != Cursor::IDLE) return {state, true};
        }
        // Buttons on the selected card take the press before the card does.
        for (const uint16_t id : {BT_ACCEPT, BT_DECLINE, BT_DELETE})
            if (buttons.at(id)->is_active() && buttons.at(id)->bounds(position).contains(cursorpos))
                return UIPanel::send_window_cursor(down, cursorpos);
        for (size_t slot = 0; slot < visible && first_row() + slot < entries.size(); ++slot)
        {
            if (!row_rect(slot).contains(cursorpos)) continue;
            const uint64_t press = UI::get().get_cursor_press_id();
            if (down && press != row_press)
            {
                row_press = press;
                select_row(static_cast<int>(first_row() + slot));
            }
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIBuddyList::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    Button::State UIBuddyList::button_pressed(uint16_t id)
    {
        if (!active) return Button::NORMAL;
        const Row* row = selected >= 0 ? &entries[selected] : nullptr;
        switch (id)
        {
        case BT_ADD:
            add();
            break;
        case BT_ACCEPT:
            if (row && row->request) sent(buddy::accept(row->id), row->name + " is now your buddy.");
            break;
        case BT_DECLINE:
            if (row && row->request) sent(buddy::decline(row->id), "Declined " + row->name + "'s request.");
            break;
        case BT_DELETE:
            if (row && !row->request) sent(buddy::remove(row->id), "Deleted " + row->name + " from your buddies.");
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    // An empty group sends the v83 default; a listed name moves that buddy to the group.
    void UIBuddyList::add()
    {
        const auto name = string_format::trim(name_field.get_text());
        if (name.empty())
        {
            message = "Enter a character name to add.";
            refused = true;
            note.change_text(message);
            return;
        }
        auto group = string_format::trim(group_field.get_text());
        if (group.empty()) group = buddy::DEFAULT_GROUP;
        const bool listed = std::any_of(entries.begin(), entries.end(), [&](const Row& row) {
            return !row.request && same_name(row.name, name);
        });
        sent(buddy::add(name, group), listed ? "Moved " + name + " to " + group + "." : "Sent a buddy request to " + name + ".");
        name_field.change_text("");
    }

    void UIBuddyList::sent(uint64_t request, std::string success)
    {
        refused = !request;
        if (request) pending[request] = std::move(success);
        message = request ? "Sending..." : "The buddy command could not be sent.";
        note.change_text(message);
    }

    void UIBuddyList::result(uint64_t request, kitty_game_v1_BuddyOutcome outcome)
    {
        const auto it = pending.find(request);
        if (it == pending.end()) return;
        refused = outcome != kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED;
        message = refused ? buddy::refusal_text(outcome) : it->second;
        pending.erase(it);
        note.change_text(message);
    }
}
#endif

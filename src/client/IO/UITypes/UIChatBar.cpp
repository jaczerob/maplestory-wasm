#include "UIChatBar.h"

#include "../UI.h"

#include "../Components/AreaButton.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"

#include "../../Net/Chat.h"
#include "../../Net/Party.h"
#include "../../Gameplay/Stage.h"

#include "UIAutoBattleButton.h"
#include "UIParty.h"
#include "UIStatusMessenger.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace jrc
{
    namespace
    {
        constexpr int16_t MIN_TEXT_WIDTH = 40;
        constexpr Color HUD_DIVIDER{0xFFFFFF4Du};
        constexpr const char* TAB_LABELS[] = {"All", "Party", "Buddy", "Guild", "Ally", "Squad", "Spouse"};
        constexpr UIChatbar::ChatTarget TAB_ORDER[] = {UIChatbar::CHT_ALL, UIChatbar::CHT_PARTY, UIChatbar::CHT_BUDDY,
            UIChatbar::CHT_GUILD, UIChatbar::CHT_ALLIANCE, UIChatbar::CHT_SQUAD, UIChatbar::CHT_SPOUSE};

        Text::Color line_color(UIChatbar::LineType type)
        {
            switch (type)
            {
            case UIChatbar::RED: return Text::DARKRED;
            case UIChatbar::BLUE: return Text::MEDIUMBLUE;
            case UIChatbar::YELLOW: return Text::YELLOW;
            default: return Text::WHITE;
            }
        }

        std::string trim(const std::string& value)
        {
            size_t first = value.find_first_not_of(' ');
            if (first == std::string::npos)
            {
                return "";
            }

            size_t last = value.find_last_not_of(' ');
            return value.substr(first, last - first + 1);
        }

        std::string lowercase(std::string value)
        {
            std::transform(
                value.begin(),
                value.end(),
                value.begin(),
                [](unsigned char c)
                {
                    return static_cast<char>(std::tolower(c));
                }
            );
            return value;
        }

        bool parse_int32(const std::string& value, int32_t& out)
        {
            if (value.empty())
            {
                return false;
            }

            size_t start = 0;
            if (value[0] == '+' || value[0] == '-')
            {
                start = 1;
            }

            for (size_t i = start; i < value.size(); i++)
            {
                if (!std::isdigit(static_cast<unsigned char>(value[i])))
                {
                    return false;
                }
            }

            try
            {
                out = std::stoi(value);
            }
            catch (...)
            {
                return false;
            }
            return true;
        }
    }

    UIChatbar::UIChatbar(Point<int16_t> pos)
    {
        position = pos;

        for (size_t tab = 0; tab < NUM_TABS; ++tab)
        {
            buttons[BT_TAB + tab] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());
            tab_labels[tab] = {Text::A11M, Text::CENTER, Text::WHITE, TAB_LABELS[tab]};
        }
        buttons[BT_OPENCHAT] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());
        buttons[BT_CLOSECHAT] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());
        buttons[BT_SEND] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());

        chatfield = { Text::A11M, Text::LEFT, Text::WHITE, {}, CHAT_LIMIT };
        chatfield.set_browser_input(Textfield::BrowserInput::Text);
        set_chat_open(false);
        chatfield.set_enter_callback([&](std::string msg) {
            msg = trim(msg);
            if (msg.empty())
            {
                return;
            }

            if (AutoBattle::command(msg))
                send_line(Stage::get().toggle_autobattle() ? "Auto-battle enabled." : UIAutoBattleButton::REJECTED, YELLOW);
            else if (!handle_whisper_command(msg) && !handle_find_command(msg) && !handle_party_command(msg))
            {
                send_chat_message(msg);
            }

            lastentered.push_back(msg);
            lastpos = lastentered.size();
        });
        chatfield.set_key_callback(KeyAction::UP, [&](){
            if (lastpos > 0)
            {
                lastpos--;
                chatfield.change_text(lastentered[lastpos]);
            }
        });
        chatfield.set_key_callback(KeyAction::DOWN, [&](){
            if (lastentered.size() > 0 && lastpos < lastentered.size() - 1)
            {
                lastpos++;
                chatfield.change_text(lastentered[lastpos]);
            }
        });
    }

    void UIChatbar::set_chat_open(bool open)
    {
        chatopen = open;
        drag = Drag::NONE;
        restore_focus = false;
        if (open) unread = false;
        buttons[BT_OPENCHAT]->set_active(!open);
        buttons[BT_CLOSECHAT]->set_active(open);
        buttons[BT_SEND]->set_active(open);
        for (size_t tab = 0; tab < NUM_TABS; ++tab)
            buttons[BT_TAB + tab]->set_active(open);
        chatfield.set_state(open ? Textfield::NORMAL : Textfield::DISABLED);
#ifdef MS_PLATFORM_WASM
        if (!open) UI::get().retire_browser_field(&chatfield);
#endif
    }

    void UIChatbar::focus_chatfield()
    {
        if (!chatopen)
        {
            set_chat_open(true);
        }

        chatfield.set_state(Textfield::FOCUSED);
    }

    void UIChatbar::compose(const std::string& draft)
    {
        focus_chatfield();
        chatfield.change_text(draft);
    }

    void UIChatbar::draw(float) const
    {
        if (chatopen) draw_tray();
        else draw_preview();
    }

    void UIChatbar::draw_preview() const
    {
        if (launcher.empty()) return;
        // The open glyph in a square at the left, a divider, then the latest line or the placeholder.
        const auto area = bar();
        const Rectangle<int16_t> glyph(area.l(), static_cast<int16_t>(area.l() + std::min(area.height(), area.width())),
            area.t(), area.b());
        UIStyle::draw_rounded(area, UIStyle::SLOT_RADIUS, UIStyle::HUD_FILL);
        const auto inset = static_cast<int16_t>(area.height() / 4);
        UIStyle::draw_rounded({glyph.r(), static_cast<int16_t>(glyph.r() + 1),
            static_cast<int16_t>(area.t() + inset), static_cast<int16_t>(area.b() - inset)}, 0, HUD_DIVIDER);
        if (const auto text = preview_area(); text.width() >= MIN_TEXT_WIDTH)
        {
            if (lines.empty()) draw_text_in(empty_label, text, Text::LEFT, UIStyle::NAV_TEXT);
            else draw_text_in(latest, text, Text::LEFT, Color::WHITE, true);
        }
        UIIcons::draw_glyph_in(UIIcons::Glyph::CHEVRON_UP, UIIcons::glyph_bounds(glyph, 40), Color::WHITE, true);
        if (unread)
        {
            const auto dot = std::max<int16_t>(6, Constants::ui_pixels(8));
            const Point<int16_t> corner(static_cast<int16_t>(area.r() - dot - 2), static_cast<int16_t>(area.t() + 2));
            UIStyle::draw_circle({corner, corner + Point<int16_t>(dot, dot)}, UIStyle::HP);
        }
    }

    Rectangle<int16_t> UIChatbar::bar() const
    {
        return face;
    }

    Rectangle<int16_t> UIChatbar::preview_area() const
    {
        const auto pad = Constants::ui_pixels(8);
        const auto area = bar();
        const auto left = static_cast<int16_t>(area.l() + area.height() + pad);
        return {left, std::max(left, static_cast<int16_t>(area.r() - pad)), area.t(), area.b()};
    }

    void UIChatbar::draw_tray() const
    {
        if (tray.empty()) return;
        UIStyle::draw_rounded(tray, UIStyle::SLOT_RADIUS, UIStyle::HUD_FILL);

        UIIcons::draw_glyph_in(UIIcons::Glyph::CHEVRON_DOWN, UIIcons::glyph_bounds(close_area, 40), Color::WHITE, true);
        for (size_t tab = 0; tab < NUM_TABS; ++tab)
        {
            const bool selected = TAB_ORDER[tab] == chattarget;
            UIStyle::draw_rounded(tabs[tab], UIStyle::SLOT_RADIUS, selected ? UIStyle::HUD_TAB : UIStyle::HUD_FILL);
            // A label wider than its tab shrinks to fit.
            draw_text_scaled_in(tab_labels[tab], tabs[tab], Color::WHITE,
                std::min(1.0f, text_fit_scale(tab_labels[tab], tabs[tab])), Text::CENTER);
        }

        // Newest line sits at the bottom; older rows stack upward and are clipped at the top.
        auto y = history.b();
        for (int32_t row = newest; row >= 0 && y > history.t(); --row)
        {
            if (static_cast<size_t>(row) >= rows.size()) continue;
            y = static_cast<int16_t>(y - row_height(row));
            rows[row].draw_clipped({history.l(), y}, {history.t(), history.b()});
        }
        if (const auto bar = thumb(); !bar.empty())
        {
            UIStyle::draw_rounded(scrollbar, scrollbar.width() / 2, UIStyle::TRACK);
            UIStyle::draw_rounded(bar, scrollbar.width() / 2, UIStyle::NAV_TEXT);
        }

        UIStyle::draw_rounded(field, UIStyle::SLOT_RADIUS, chatfield.get_state() == Textfield::FOCUSED ?
            UIStyle::shade(UIStyle::HUD_FILL, 0.1f) : UIStyle::HUD_FILL);
        // The field's bounds span the whole composer so taps anywhere focus it; center the text.
        chatfield.draw(position + Point<int16_t>(0, static_cast<int16_t>(std::max(0, field.height() - CHATROWHEIGHT) / 2)));
        UIStyle::draw_rounded(send_area, UIStyle::SLOT_RADIUS, UIStyle::ORANGE);
        draw_text_in(send_label, send_area, Text::CENTER);
    }

    void UIChatbar::update()
    {
        UIElement::update();

        if (restore_focus)
        {
            restore_focus = false;
            if (chatopen) chatfield.set_state(Textfield::FOCUSED);
        }
        chatfield.update(position);
        refresh_text();
    }

    void UIChatbar::refresh_text()
    {
        const auto width = row_width();
        if (rows_width != width)
        {
            rows.clear();
            rows_width = width;
        }
        for (size_t i = rows.size(); i < lines.size(); ++i)
            rows.emplace_back(Text::A12M, Text::LEFT, line_color(lines[i].type), lines[i].text, width);

        const auto text_width = preview_area().width();
        if (!lines.empty() && (preview_lines != lines.size() || preview_width != text_width))
        {
            latest.change_text(lines.back().text);
            fit_text(latest, text_width);
            preview_lines = lines.size();
            preview_width = text_width;
        }
    }

    void UIChatbar::set_layout(const UnifiedHudLayout& layout)
    {
        face = layout.chat_face;
        if (launcher == layout.chat && tray == layout.chat_tray) return;

        launcher = layout.chat;
        tray = layout.chat_tray;
        position = tray.getlt();
        dimension = tray.getrb() - tray.getlt();

        const auto target = std::min({Constants::ui_pixels(44), static_cast<int16_t>(tray.width() / 5),
            static_cast<int16_t>(tray.height() / 3)});
        const auto head = std::min(Constants::ui_pixels(40), static_cast<int16_t>(tray.height() / 4));
        const auto pad = std::min(Constants::ui_pixels(6), static_cast<int16_t>(target / 4));
        const auto left = static_cast<int16_t>(tray.l() + pad), right = static_cast<int16_t>(tray.r() - pad);
        const auto head_top = static_cast<int16_t>(tray.t() + pad), head_bottom = static_cast<int16_t>(head_top + head);
        const auto foot_bottom = static_cast<int16_t>(tray.b() - pad), foot_top = static_cast<int16_t>(foot_bottom - target);
        const auto rect = [](int l, int r, int t, int b) {
            return Rectangle<int16_t>(static_cast<int16_t>(l), static_cast<int16_t>(std::max(l, r)),
                static_cast<int16_t>(t), static_cast<int16_t>(std::max(t, b)));
        };

        close_area = rect(left, left + head, head_top, head_bottom);
        const auto tab_width = std::max(0, right - close_area.r() - pad) / static_cast<int>(NUM_TABS);
        for (size_t tab = 0; tab < NUM_TABS; ++tab)
        {
            const int tab_left = close_area.r() + pad + static_cast<int>(tab) * tab_width;
            tabs[tab] = rect(tab_left, tab_left + tab_width - 2, head_top, head_bottom);
            place_button(BT_TAB + tab, tabs[tab]);
        }
        send_area = rect(right - target, right, foot_top, foot_bottom);
        field = rect(left, send_area.l() - pad, foot_top, foot_bottom);
        const auto bar_width = std::max<int16_t>(4, Constants::ui_pixels(4));
        history = rect(left, right - bar_width - 2, head_bottom + pad, foot_top - pad);
        scrollbar = rect(right - bar_width, right, history.t(), history.b());

        place_button(BT_OPENCHAT, launcher);
        place_button(BT_CLOSECHAT, close_area);
        place_button(BT_SEND, send_area);
        chatfield.set_bounds(rect(field.l() + pad - position.x(), field.r() - pad - position.x(),
            field.t() - position.y(), field.b() - position.y()));
    }

    void UIChatbar::place_button(uint16_t id, const Rectangle<int16_t>& area)
    {
        auto& button = static_cast<AreaButton&>(*buttons.at(id));
        button.set_position(area.getlt() - position);
        button.set_size(area.getrb() - area.getlt());
    }

    bool UIChatbar::is_tray_open() const
    {
        return chatopen;
    }

    void UIChatbar::dismiss_tray()
    {
        if (chatopen) set_chat_open(false);
    }

    Button::State UIChatbar::button_pressed(uint16_t id)
    {
        if (id >= BT_TAB)
        {
            restore_focus = chatfield.get_state() == Textfield::FOCUSED;
            set_chat_target(TAB_ORDER[id - BT_TAB]);
            return Button::NORMAL;
        }

        switch (id)
        {
        case BT_OPENCHAT:
            set_chat_open(true);
            break;
        case BT_CLOSECHAT:
            set_chat_open(false);
            break;
        case BT_SEND:
            // The field loses focus when this tap lands outside it; update() gives it back.
            restore_focus = chatfield.get_state() == Textfield::FOCUSED;
            chatfield.send_key(KeyType::ACTION, KeyAction::RETURN, true);
            break;
        }
        return Button::NORMAL;
    }

    bool UIChatbar::is_in_range(Point<int16_t> cursorpos) const
    {
        return (chatopen ? tray : launcher).contains(cursorpos);
    }

    UIElement::CursorResult UIChatbar::send_cursor(bool clicking, Point<int16_t> cursorpos)
    {
        if (drag != Drag::NONE)
        {
            if (!clicking)
            {
                drag = Drag::NONE;
                return {Cursor::IDLE, true};
            }
            drag_to(cursorpos.y());
            return {Cursor::CLICKING, true};
        }

        if (!is_in_range(cursorpos))
        {
            UI::get().clear_tooltip(Tooltip::CHAT);
            return {};
        }
        if (!clicking) show_line_tooltip(cursorpos);

        const auto press = UI::get().get_cursor_press_id();
        const bool fresh = clicking && press != seen_press;
        if (clicking) seen_press = press;

        if (chatopen && chatfield.get_state() == Textfield::NORMAL)
            if (const auto result = chatfield.send_cursor(cursorpos, clicking); result != Cursor::IDLE)
                return {result, true};
        if (const auto result = UIElement::send_cursor(clicking, cursorpos))
            return result;
        if (fresh && chatopen && (scrollbar.contains(cursorpos) || history.contains(cursorpos)))
        {
            drag = scrollbar.contains(cursorpos) ? Drag::THUMB : Drag::HISTORY;
            drag_origin_y = cursorpos.y();
            drag_origin_newest = newest;
            drag_to(cursorpos.y());
        }
        return {Cursor::IDLE, true};
    }

    void UIChatbar::send_scroll(double yoffset)
    {
        if (!chatopen || lines.empty()) return;
        scroll_remainder = std::clamp(scroll_remainder + yoffset, -32767.0, 32767.0);
        const int step = static_cast<int>(scroll_remainder);
        if (step == 0) return;
        scroll_remainder -= step;
        scroll_to(newest - step);
    }

    void UIChatbar::scroll_to(int32_t index)
    {
        newest = std::clamp<int32_t>(index, 0, static_cast<int32_t>(lines.size()) - 1);
    }

    void UIChatbar::drag_to(int16_t y)
    {
        if (lines.empty()) return;
        if (drag == Drag::HISTORY)
        {
            // The content follows the pointer: dragging down reveals older lines.
            scroll_to(drag_origin_newest - (y - drag_origin_y) / CHATROWHEIGHT);
            return;
        }

        const auto bar = thumb();
        const double travel = std::max(1, scrollbar.height() - bar.height());
        const double fraction = std::clamp((y - scrollbar.t() - bar.height() / 2.0) / travel, 0.0, 1.0);
        scroll_to(static_cast<int32_t>(std::lround(fraction * (static_cast<int32_t>(lines.size()) - 1))));
    }

    int16_t UIChatbar::row_height(size_t index) const
    {
        return index < rows.size() ? std::max(CHATROWHEIGHT, rows[index].height()) : CHATROWHEIGHT;
    }

    size_t UIChatbar::visible_rows() const
    {
        size_t count = 0;
        int height = 0;
        for (int32_t row = newest; row >= 0 && height < history.height(); --row, ++count)
            height += row_height(row);
        return count;
    }

    // Scrollbar thumb; empty when everything fits.
    Rectangle<int16_t> UIChatbar::thumb() const
    {
        const auto total = lines.size();
        const auto visible = visible_rows();
        if (scrollbar.empty() || visible == 0 || visible >= total) return {};

        const int track = scrollbar.height();
        const int size = std::clamp<int>(static_cast<int>(track * visible / total), std::min(track, 16), track);
        const int top = scrollbar.t() + (track - size) * newest / std::max<int32_t>(1, static_cast<int32_t>(total) - 1);
        return {scrollbar.l(), scrollbar.r(), static_cast<int16_t>(top), static_cast<int16_t>(top + size)};
    }

    int32_t UIChatbar::row_at(int16_t y) const
    {
        auto bottom = history.b();
        for (int32_t row = newest; row >= 0 && bottom > history.t(); --row)
        {
            bottom = static_cast<int16_t>(bottom - row_height(row));
            if (y >= bottom) return row;
        }
        return -1;
    }

    void UIChatbar::show_line_tooltip(Point<int16_t> cursorpos) const
    {
        const auto row = chatopen && history.contains(cursorpos) ? row_at(cursorpos.y()) : -1;
        if (row >= 0 && !lines[row].tooltip.empty()) UI::get().show_text(Tooltip::CHAT, lines[row].tooltip);
        else UI::get().clear_tooltip(Tooltip::CHAT);
    }

    void UIChatbar::send_line(const std::string& line, LineType type, const std::string& tooltip)
    {
        const bool follow_latest = newest + 1 >= static_cast<int32_t>(lines.size());
        lines.push_back({line, type, tooltip});
        if (follow_latest) newest = static_cast<int32_t>(lines.size()) - 1;
        if (!chatopen) unread = true;
    }

    uint16_t UIChatbar::row_width() const
    {
        // Text layout never finishes wrapping to a width narrower than a glyph.
        return static_cast<uint16_t>(std::max<int16_t>(MIN_TEXT_WIDTH, history.width()));
    }

    void UIChatbar::set_chat_target(ChatTarget target)
    {
        if (target < CHT_ALL || target >= NUM_TARGETS)
        {
            return;
        }

        chattarget = target;
    }

    void UIChatbar::cycle_chat_target()
    {
        chattarget = static_cast<ChatTarget>((chattarget + 1) % NUM_TARGETS);
    }

    void UIChatbar::set_pending_party_invite(int32_t in_party_id, const std::string& inviter)
    {
        pending_party_invite_id = in_party_id;
        pending_party_inviter = inviter;

        if (auto messenger = UI::get().get_element<UIStatusMessenger>())
        {
            messenger->show_party_invite(in_party_id, inviter);
        }
    }

    void UIChatbar::clear_pending_party_invite()
    {
        pending_party_invite_id = -1;
        pending_party_inviter.clear();

        if (auto messenger = UI::get().get_element<UIStatusMessenger>())
        {
            messenger->clear_party_invite();
        }
    }

    void UIChatbar::set_party_state(int32_t in_party_id, int32_t leader_id, const std::vector<PartyMember>& members)
    {
        party_id = in_party_id;
        party_leader_id = leader_id;
        party_members = members;

        if (pending_party_invite_id == in_party_id)
        {
            clear_pending_party_invite();
        }
    }

    void UIChatbar::clear_party_state()
    {
        party_id = -1;
        party_leader_id = -1;
        party_members.clear();
    }

    void UIChatbar::set_party_leader(int32_t leader_id)
    {
        party_leader_id = leader_id;
    }

    void UIChatbar::update_party_member_hp(int32_t cid, int32_t hp, int32_t max_hp)
    {
        for (PartyMember& member : party_members)
        {
            if (member.id == cid)
            {
                member.hp = hp;
                member.max_hp = max_hp;
                return;
            }
        }
    }

    int32_t UIChatbar::get_party_id() const
    {
        return party_id;
    }

    int32_t UIChatbar::get_party_leader_id() const
    {
        return party_leader_id;
    }

    int32_t UIChatbar::get_pending_party_invite_id() const
    {
        return pending_party_invite_id;
    }

    const std::string& UIChatbar::get_pending_party_inviter() const
    {
        return pending_party_inviter;
    }

    const std::vector<UIChatbar::PartyMember>& UIChatbar::get_party_members() const
    {
        return party_members;
    }

    int32_t UIChatbar::resolve_party_member_id(const std::string& token) const
    {
        int32_t member_id = 0;
        if (parse_int32(token, member_id))
        {
            return member_id;
        }

        std::string lowered = lowercase(token);
        for (const PartyMember& member : party_members)
        {
            if (lowercase(member.name) == lowered)
            {
                return member.id;
            }
        }

        return 0;
    }

    bool UIChatbar::handle_whisper_command(const std::string& message)
    {
        std::istringstream whole(message);
        std::string command, target, text;
        whole >> command >> target;
        command = lowercase(command);
        if (command != "/w" && command != "/whisper")
        {
            return false;
        }

        std::getline(whole, text);
        text = trim(text);
        if (target.empty() || text.empty())
        {
            send_line("[Whisper] Usage: /w <name> <message>", YELLOW);
            return true;
        }

        chat::whisper(target, text);
        return true;
    }

    bool UIChatbar::handle_find_command(const std::string& message)
    {
        std::istringstream whole(message);
        std::string command, target, extra;
        whole >> command >> target >> extra;
        if (lowercase(command) != "/find")
        {
            return false;
        }

        if (target.empty() || !extra.empty())
        {
            send_line("[Find] Usage: /find <name>", YELLOW);
            return true;
        }

        chat::find(target);
        return true;
    }

    bool UIChatbar::handle_party_command(const std::string& message)
    {
        if (message.empty() || message[0] != '/')
        {
            return false;
        }

        std::istringstream whole(message);
        std::string command;
        whole >> command;
        command = lowercase(command);

        std::string argument_block;
        std::getline(whole, argument_block);
        argument_block = trim(argument_block);

        if (command == "/pt")
        {
            if (argument_block.empty())
            {
                send_line("[Party] Usage: /pt <message>", YELLOW);
                return true;
            }

            send_party_message(argument_block);
            return true;
        }

        if (command != "/party" && command != "/p")
        {
            return false;
        }

        if (argument_block.empty())
        {
            send_line("[Party] /party create | leave | invite <name> | join <partyId>", YELLOW);
            send_line("[Party] /party expel <name|id> | leader <name|id> | accept | deny | list", YELLOW);
            return true;
        }

        std::istringstream args(argument_block);
        std::string action;
        args >> action;
        action = lowercase(action);

        std::string argument;
        std::getline(args, argument);
        argument = trim(argument);

        if (action == "create")
        {
            party::create();
            send_line("[Party] Sent create request.", YELLOW);
            return true;
        }

        if (action == "leave")
        {
            party::leave();
            send_line("[Party] Sent leave request.", YELLOW);
            return true;
        }

        if (action == "join")
        {
            int32_t join_party_id = 0;
            if (!parse_int32(argument, join_party_id))
            {
                send_line("[Party] Usage: /party join <partyId>", YELLOW);
                return true;
            }

            party::answer(join_party_id, {}, true);
            send_line("[Party] Sent join request.", YELLOW);
            return true;
        }

        if (action == "invite")
        {
            if (argument.empty())
            {
                send_line("[Party] Usage: /party invite <name>", YELLOW);
                return true;
            }

            party::invite(argument);
            send_line("[Party] Sent invite request to " + argument + ".", YELLOW);
            return true;
        }

        if (action == "expel" || action == "kick")
        {
            int32_t member_id = resolve_party_member_id(argument);
            if (member_id <= 0)
            {
                send_line("[Party] Usage: /party expel <name|id>", YELLOW);
                return true;
            }

            party::expel(member_id);
            send_line("[Party] Sent expel request.", YELLOW);
            return true;
        }

        if (action == "leader" || action == "lead")
        {
            int32_t member_id = resolve_party_member_id(argument);
            if (member_id <= 0)
            {
                send_line("[Party] Usage: /party leader <name|id>", YELLOW);
                return true;
            }

            party::make_leader(member_id);
            send_line("[Party] Sent leadership transfer request.", YELLOW);
            return true;
        }

        if (action == "accept")
        {
            if (pending_party_invite_id <= 0)
            {
                send_line("[Party] There is no pending invitation.", YELLOW);
                return true;
            }

            party::answer(pending_party_invite_id, pending_party_inviter, true);
            send_line("[Party] Sent invitation accept request.", YELLOW);
            clear_pending_party_invite();
            return true;
        }

        if (action == "deny")
        {
            if (pending_party_inviter.empty())
            {
                send_line("[Party] There is no pending invitation.", YELLOW);
                return true;
            }

            party::answer(pending_party_invite_id, pending_party_inviter, false);
            send_line("[Party] Declined invitation from " + pending_party_inviter + ".", YELLOW);
            clear_pending_party_invite();
            return true;
        }

        if (action == "list")
        {
            if (party_members.empty())
            {
                send_line("[Party] No cached party members.", YELLOW);
                return true;
            }

            send_line("[Party] Current members:", YELLOW);
            for (const PartyMember& member : party_members)
            {
                std::string leader_tag = member.id == party_leader_id ? " (leader)" : "";
                send_line(" - " + member.name + " Lv." + std::to_string(member.level) + leader_tag, WHITE);
            }
            return true;
        }

        send_line("[Party] Unknown command. Use /party for help.", YELLOW);
        return true;
    }

    void UIChatbar::send_party_message(const std::string& message)
    {
        chat::party(message);
    }

    void UIChatbar::send_chat_message(const std::string& message)
    {
        switch (chattarget)
        {
        case CHT_ALL:
            chat::say(message);
            break;
        case CHT_BUDDY:
            chat::buddy(message);
            break;
        case CHT_GUILD:
            chat::guild(message);
            break;
        case CHT_ALLIANCE:
            chat::alliance(message);
            break;
        case CHT_SPOUSE:
            chat::spouse(message);
            break;
        case CHT_SQUAD:
            // Most v83 servers route squad chat through party chat.
            send_party_message(message);
            break;
        case CHT_PARTY:
        default:
            send_party_message(message);
            break;
        }
    }
}

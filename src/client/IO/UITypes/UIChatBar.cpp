#include "UIChatBar.h"

#include "../UI.h"

#include "../Components/MapleButton.h"
#include "../Components/UIHudLayout.h"

#include "../../Net/Packets/GameplayPackets.h"
#include "../../Net/Packets/MessagingPackets.h"
#include "../../Gameplay/Stage.h"

#include "UIParty.h"
#include "UIStatusMessenger.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cctype>
#include <list>
#include <sstream>

namespace jrc
{
    namespace
    {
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
        dimension = { 500, 60 };
        chatopen = true;
        chattarget = CHT_ALL;
        party_id = -1;
        party_leader_id = -1;
        pending_party_invite_id = -1;
        chatrows = 4;
        rowpos = 0;
        rowmax = -1;
        lastpos = 0;
        dragchattop = false;

        nl::node mainbar = nl::nx::ui["StatusBar2.img"]["mainBar"];

        buttons[BT_OPENCHAT] = std::make_unique<MapleButton>(mainbar["chatOpen"]);
        buttons[BT_CLOSECHAT] = std::make_unique<MapleButton>(mainbar["chatClose"]);
        buttons[BT_CHATTARGETS] = std::make_unique<MapleButton>(mainbar["chatTarget"]["base"]);
        buttons[BT_SEND] = std::make_unique<MapleButton>(nl::nx::ui["Basic.img"]["BtOK4"]);
        buttons[BT_SEND]->set_active(false);

        chatspace[false] = mainbar["chatSpace"];
        chatspace[true] = mainbar["chatEnter"];
        chatenter = mainbar["chatSpace2"];
        chatcover = mainbar["chatCover"];

        chattargets[CHT_ALL] = mainbar["chatTarget"]["all"];
        chattargets[CHT_BUDDY] = mainbar["chatTarget"]["friend"];
        chattargets[CHT_GUILD] = mainbar["chatTarget"]["guild"];
        chattargets[CHT_ALLIANCE] = mainbar["chatTarget"]["association"];
        chattargets[CHT_PARTY] = mainbar["chatTarget"]["party"];
        chattargets[CHT_SQUAD] = mainbar["chatTarget"]["expedition"];

        nl::node chat = nl::nx::ui["StatusBar2.img"]["chat"];

        tapbar = chat["tapBar"];
        tapbartop = chat["tapBarOver"];

        chatbox = { DEFAULT_CHAT_WIDTH, 1 + chatrows * CHATROWHEIGHT, Geometry::BLACK, 0.6f };

        chatfield = { Text::A11M, Text::LEFT, Text::BLACK, { { -435, -58 }, { -40, -35} }, 0 };
        chatfield.set_browser_input(Textfield::BrowserInput::Text);
        set_chat_open(chatopen);
        chatfield.set_enter_callback([&](std::string msg) {
            msg = trim(msg);
            if (msg.empty())
            {
                return;
            }

            if (AutoBattle::command(msg))
                send_line(Stage::get().toggle_autobattle() ? "Auto-battle enabled." : "Auto-battle disabled (requires a living character on a ground map).", YELLOW);
            else if (!handle_party_command(msg))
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
        chatfield.set_key_callback(KeyAction::RETURN, [&](){
            chatfield.set_state(Textfield::NORMAL);
        });

        set_width(DEFAULT_CHAT_WIDTH);
    }

    void UIChatbar::set_chat_open(bool open)
    {
        chatopen = open;
        buttons[BT_OPENCHAT]->set_active(!open);
        buttons[BT_CLOSECHAT]->set_active(open);
        buttons[BT_CHATTARGETS]->set_active(open);
        buttons[BT_SEND]->set_active(compact_layout && open);
        chatfield.set_state(open ? Textfield::NORMAL : Textfield::DISABLED);
#ifdef MS_PLATFORM_WASM
        if (touch_layout && !open) UI::get().retire_browser_field(&chatfield);
#endif
    }

    bool UIChatbar::is_editing() const
    {
        return chatfield.get_state() == Textfield::FOCUSED;
    }

    void UIChatbar::focus_chatfield()
    {
        if (!chatopen)
        {
            set_chat_open(true);
        }

        chatfield.set_state(Textfield::FOCUSED);
    }

    void UIChatbar::draw(float inter) const
    {
        if (touch_layout)
        {
            draw_touch(inter);
            return;
        }

        Point<int16_t> chat_art_position = position + Point<int16_t>(DEFAULT_CHAT_WIDTH - chat_width, 0);
        auto draw_strip = [&](const Texture& texture) {
            texture.draw({{static_cast<int16_t>(getchatleft() + texture.get_origin().x()), position.y()},
                {chat_width, 0}});
        };
        draw_strip(chatspace[chatopen]);
        draw_strip(chatenter);

        UIElement::draw(inter);

        if (chatopen)
        {
            int16_t chat_left = getchatleft();
            DrawArgument header(
                Point<int16_t>(static_cast<int16_t>(chat_left - 64), getchattop()),
                Point<int16_t>(static_cast<int16_t>(chat_width + 64), tapbartop.height()));
            if (compact_layout)
                header = header.with_clip({chat_left, static_cast<int16_t>(chat_left + chat_width),
                    Constants::usable_ui().t(), Constants::usable_ui().b()});
            tapbartop.draw(header);
            chatbox.draw({ chat_left, getchattop() + 2 });

            int16_t chatheight = CHATROWHEIGHT * visible_rows();
            int16_t yshift = -chatheight;
            for (int16_t i = 0; i < visible_rows(); i++)
            {
                int16_t rowid = rowpos - i;
                if (!rowtexts.count(rowid))
                    break;

                int16_t textheight = rowtexts.at(rowid).height() / CHATROWHEIGHT;
                while (textheight > 0)
                {
                    yshift += CHATROWHEIGHT;
                    textheight--;
                }
                const Point<int16_t> row_position{static_cast<int16_t>(chat_left + 4),
                    static_cast<int16_t>(getchattop() - yshift - 1)};
                if (compact_layout)
                {
                    const auto top = std::max(getchattop(), Constants::usable_ui().t());
                    rowtexts.at(rowid).draw_clipped(row_position, {top,
                        static_cast<int16_t>(getchattop() + chatheight)});
                }
                else
                    rowtexts.at(rowid).draw(row_position);
            }

            slider.draw({ chat_left, getchattop() + 5 });

            if (chattarget >= CHT_ALL && chattarget < NUM_TARGETS)
            {
                chattargets[chattarget].draw(chat_art_position + Point<int16_t>(0, 2));
            }
            chatcover.draw(chat_art_position);
            chatfield.draw(position);
        }
        else if (rowtexts.count(rowmax))
        {
            rowtexts.at(rowmax).draw({static_cast<int16_t>(getchatleft() + 4), position.y() - 60});
        }
    }

    void UIChatbar::draw_touch(float alpha) const
    {
        auto draw_in = [](const Texture& texture, const Rectangle<int16_t>& bounds) {
            if (bounds.width() > 0 && bounds.height() > 0)
                texture.draw(DrawArgument(bounds.getlt() + texture.get_origin(),
                    bounds.getrb() - bounds.getlt()).with_clip(bounds));
        };
        if (!chatopen)
        {
            if (touch_launcher.empty()) return;
            draw_in(chatspace[false], touch_launcher);
            touch_launcher_label.draw({
                touch_launcher.get_horizontal().center(),
                static_cast<int16_t>(touch_launcher.get_vertical().center() - touch_launcher_label.height() / 2)});
            return;
        }

        if (touch_tray.empty()) return;
        chatbox.draw(touch_tray.getlt());
        draw_in(chatenter, touch_field);
        if (touch_field.width() > 4 && touch_field.height() > 4)
        {
            ColorBox(touch_field.width() - 4, touch_field.height() - 4, Geometry::WHITE, 0.95f)
                .draw(touch_field.getlt() + Point<int16_t>(2, 2));
        }
        draw_buttons(alpha);
        const auto channel_bounds = buttons.at(BT_CHATTARGETS)->bounds(position);
        draw_in(chattargets[chattarget], channel_bounds);
        chatfield.draw(position);

        const auto history_top = static_cast<int16_t>(touch_tray.t() + 4);
        auto y = static_cast<int16_t>(touch_footer_top - 4);
        if (y <= history_top) return;
        for (int16_t row = rowpos; row >= 0 && y > history_top; --row)
        {
            const auto line = rowtexts.find(row);
            if (line == rowtexts.end()) break;
            y -= std::max<int16_t>(CHATROWHEIGHT, line->second.height());
            line->second.draw_clipped({static_cast<int16_t>(touch_tray.l() + 6), y},
                {history_top, static_cast<int16_t>(touch_footer_top - 4)});
        }
    }

    void UIChatbar::update()
    {
        UIElement::update();

        chatfield.update(position);
    }

    void UIChatbar::set_position(Point<int16_t> pos)
    {
        position = pos;
    }

    void UIChatbar::set_touch_layout(const TouchHudLayout& layout)
    {
        if (!touch_layout)
        {
            desktop_chat_open = chatopen;
            touch_layout = true;
            chatfield.set_limit(TOUCH_CHAT_LIMIT);
            set_chat_open(false);
        }
        else if (touch_launcher.getlt() == layout.chat.getlt() && touch_launcher.getrb() == layout.chat.getrb() &&
            touch_tray.getlt() == layout.chat_tray.getlt() && touch_tray.getrb() == layout.chat_tray.getrb())
        {
            return;
        }

        touch_launcher = layout.chat;
        touch_tray = layout.chat_tray;
        position = touch_tray.getlt();
        const int16_t target = std::min({Constants::ui_pixels(44), static_cast<int16_t>(touch_tray.width() / 5),
            static_cast<int16_t>(touch_tray.height() / 2)});
        const int16_t padding = std::min(Constants::ui_pixels(8), static_cast<int16_t>(target / 4));
        const auto bottom = static_cast<int16_t>(touch_tray.b() - padding);
        touch_footer_top = bottom - target;
        set_width(touch_tray.width(), true);
        chatbox.setheight(touch_tray.height());

        auto place = [this](uint16_t id, const Rectangle<int16_t>& area, bool fit_art) {
            auto& button = static_cast<MapleButton&>(*buttons.at(id));
            button.set_position({});
            button.set_size({});
            const auto native = button.bounds({});
            const int16_t horizontal = fit_art ? std::max(0, area.width() - native.width()) / 2 : 0;
            const int16_t vertical = fit_art ? std::max(0, area.height() - native.height()) / 2 : 0;
            const Point<int16_t> inset(horizontal, vertical);
            button.set_size(area.getrb() - area.getlt() - inset - inset);
            button.set_touch_padding(inset);
            button.set_position(area.getlt() - position + inset - button.bounds({}).getlt());
        };
        place(BT_OPENCHAT, touch_launcher, false);

        const auto left = static_cast<int16_t>(touch_tray.l() + padding);
        const auto right = static_cast<int16_t>(touch_tray.r() - padding);
        const auto channel_end = static_cast<int16_t>(left + target + target / 2);
        const auto close_start = static_cast<int16_t>(right - target);
        const auto send_end = static_cast<int16_t>(close_start - padding);
        const auto send_start = static_cast<int16_t>(send_end - target);
        place(BT_CHATTARGETS, {left, channel_end, touch_footer_top, bottom}, true);
        place(BT_SEND, {send_start, send_end, touch_footer_top, bottom}, true);
        place(BT_CLOSECHAT, {close_start, right, touch_footer_top, bottom}, true);

        const auto field_left = static_cast<int16_t>(channel_end + padding);
        const auto field_right = static_cast<int16_t>(std::max<int>(field_left, send_start - padding));
        touch_field = {field_left, field_right, touch_footer_top, bottom};
        const auto text_top = static_cast<int16_t>(touch_footer_top + std::max(0, target - CHATROWHEIGHT) / 2);
        chatfield.set_bounds({
            static_cast<int16_t>(std::min<int>(field_left + 4, field_right) - position.x()),
            static_cast<int16_t>(field_right - position.x()),
            static_cast<int16_t>(text_top - position.y()),
            static_cast<int16_t>(bottom - position.y())});
    }

    void UIChatbar::clear_touch_layout()
    {
        if (!touch_layout) return;
        dismiss_touch_tray();
        touch_layout = false;
        chatfield.set_limit(0);
        for (auto& entry : buttons)
        {
            auto& button = entry.second;
            static_cast<MapleButton&>(*button).set_size({});
            button->set_position({});
            button->set_touch_padding({});
        }
        const auto width = chat_width;
        chat_width = 0;
        set_width(width, false);
        set_chat_open(desktop_chat_open);
    }

    bool UIChatbar::is_touch_tray_open() const
    {
        return touch_layout && chatopen;
    }

    void UIChatbar::dismiss_touch_tray()
    {
        if (is_touch_tray_open()) set_chat_open(false);
    }

    void UIChatbar::set_width(int16_t width, bool compact)
    {
        const int16_t minimum = compact ? 1 : MIN_CHAT_WIDTH;
        width = std::clamp<int16_t>(width, minimum, std::max(minimum, Constants::viewwidth()));
        if (width == chat_width && compact == compact_layout)
        {
            return;
        }

        chat_width = width;
        compact_layout = compact;
        dimension = {chat_width, dimension.y()};
        buttons[BT_SEND]->set_active(compact_layout && chatopen);
        buttons[BT_CHATTARGETS]->set_position({static_cast<int16_t>(DEFAULT_CHAT_WIDTH - chat_width), 0});
        buttons[BT_SEND]->set_position({-75, -54});
        chatbox.setheight(1 + visible_rows() * CHATROWHEIGHT);
        chatbox.setwidth(chat_width);
        int16_t field_left = static_cast<int16_t>(-chat_width + 67);
        const int16_t field_right = compact_layout ? -78 : -40;
        chatfield.set_bounds({{std::min<int16_t>(field_left, field_right - 1), -58}, {field_right, -35}});

        uint16_t text_width = static_cast<uint16_t>(std::max<int16_t>(1, chat_width - 22));
        for (auto& row : rowtexts)
        {
            row.second = {Text::A12M, Text::LEFT, rowcolors.at(row.first), row.second.get_text(), text_width};
        }

        slider = {11, Range<int16_t>(0, CHATROWHEIGHT * visible_rows() - 14),
            static_cast<int16_t>(chat_width - 12), visible_rows(), 1,
            [&](bool up) {
                int16_t next = up ? rowpos - 1 : rowpos + 1;
                if (next >= 0 && next <= rowmax)
                    rowpos = next;
            }};
        slider.setrows(rowpos, visible_rows(), rowmax);
    }

    Button::State UIChatbar::button_pressed(uint16_t id)
    {
        switch (id)
        {
        case BT_OPENCHAT:
            set_chat_open(true);
            break;
        case BT_CLOSECHAT:
            set_chat_open(false);
            break;
        case BT_CHATTARGETS:
            cycle_chat_target();
            return Button::PRESSED;
        case BT_SEND:
            chatfield.send_key(KeyType::ACTION, KeyAction::RETURN, true);
            break;
        }
        return Button::NORMAL;
    }

    bool UIChatbar::is_in_range(Point<int16_t> cursorpos) const
    {
        if (touch_layout)
            return (chatopen ? touch_tray : touch_launcher).contains(cursorpos);

        Point<int16_t> absp(getchatleft(), getchattop() - 16);
        Point<int16_t> dim(chat_width, visible_rows() * CHATROWHEIGHT + CHATYOFFSET + 16);
        if (Rectangle<int16_t>(absp, absp + dim).contains(cursorpos))
            return true;

        for (const auto& button : buttons)
            if (button.second->is_active() && button.second->bounds(position).contains(cursorpos))
                return true;
        return false;
    }

    bool UIChatbar::remove_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (!touch_layout && slider.remove_cursor(clicked))
            return true;

        return UIElement::remove_cursor(clicked, cursorpos);
    }

    UIElement::CursorResult UIChatbar::send_cursor(bool clicking, Point<int16_t> cursorpos)
    {
        if (touch_layout)
        {
            if (!is_in_range(cursorpos)) return {};
            if (chatopen && chatfield.get_state() == Textfield::NORMAL)
                if (const auto result = chatfield.send_cursor(cursorpos, clicking); result != Cursor::IDLE)
                    return {result, true};
            if (const auto result = UIElement::send_cursor(clicking, cursorpos))
                return result;
            return {Cursor::IDLE, true};
        }

        if (slider.isenabled())
        {
            auto cursoroffset = cursorpos - Point<int16_t>(getchatleft(), getchattop() + 5);
            Cursor::State sstate = slider.send_cursor(cursoroffset, clicking);
            if (sstate != Cursor::IDLE)
            {
                return { sstate, true };
            }
        }

        if (chatfield.get_state() == Textfield::NORMAL)
        {
            Cursor::State tstate = chatfield.send_cursor(cursorpos, clicking);
            if (tstate != Cursor::IDLE)
            {
                return { tstate, true };
            }
        }

        auto chattop = Rectangle<int16_t>(
            getchatleft(), getchatleft() + chat_width,
            getchattop(),
            getchattop() + 6
            );
        bool contains = !compact_layout && chattop.contains(cursorpos);
        if (dragchattop)
        {
            if (clicking)
            {
                int16_t ydelta = cursorpos.y() - getchattop();
                while (ydelta > 0 && chatrows > MINCHATROWS)
                {
                    chatrows--;
                    ydelta -= CHATROWHEIGHT;
                }
                while (ydelta < 0 && chatrows < MAXCHATROWS)
                {
                    chatrows++;
                    ydelta += CHATROWHEIGHT;
                }
                chatbox.setheight(1 + chatrows * CHATROWHEIGHT);
                slider.setrows(rowpos, chatrows, rowmax);
                slider.setvertical({ 0, CHATROWHEIGHT * chatrows - 14 });
                return { Cursor::CLICKING, true };
            }
            else
            {
                dragchattop = false;
            }
        }
        else if (contains)
        {
            if (clicking)
            {
                dragchattop = true;
                return { Cursor::CLICKING, true };
            }
            else
            {
                return { Cursor::CANCLICK, true };
            }
        }

        return UIElement::send_cursor(clicking, cursorpos);
    }

    void UIChatbar::send_scroll(double yoffset)
    {
        if (!chatopen || rowmax < 0) return;
        scroll_remainder = std::clamp(scroll_remainder + yoffset, -32767.0, 32767.0);
        const int rows = static_cast<int>(scroll_remainder);
        if (rows == 0) return;
        scroll_remainder -= rows;
        rowpos = static_cast<int16_t>(std::clamp<int>(rowpos - rows, 0, rowmax));
        slider.setrows(rowpos, visible_rows(), rowmax);
    }

    void UIChatbar::send_line(const std::string& line, LineType type)
    {
        const bool follow_latest = !touch_layout || rowpos >= rowmax;
        rowmax++;
        if (follow_latest) rowpos = rowmax;

        slider.setrows(rowpos, visible_rows(), rowmax);

        Text::Color color;
        switch (type)
        {
        case RED:
            color = Text::DARKRED;
            break;
        case BLUE:
            color = Text::MEDIUMBLUE;
            break;
        case YELLOW:
            color = Text::YELLOW;
            break;
        default:
            color = Text::WHITE;
            break;
        }

        rowtexts.emplace(
            std::piecewise_construct,
            std::forward_as_tuple(rowmax),
            std::forward_as_tuple(Text::A12M, Text::LEFT, color, line,
                static_cast<uint16_t>(std::max<int16_t>(1, chat_width - 22)))
        );
        rowcolors[rowmax] = color;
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

        if (auto party_window = UI::get().get_element<UIParty>())
        {
            party_window->clear_pending_party_invite();
        }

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
            CreatePartyPacket().dispatch();
            send_line("[Party] Sent create request.", YELLOW);
            return true;
        }

        if (action == "leave")
        {
            LeavePartyPacket().dispatch();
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

            JoinPartyPacket(join_party_id).dispatch();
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

            InviteToPartyPacket(argument).dispatch();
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

            ExpelFromPartyPacket(member_id).dispatch();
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

            ChangePartyLeaderPacket(member_id).dispatch();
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

            JoinPartyPacket(pending_party_invite_id).dispatch();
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

            DenyPartyInvitePacket(pending_party_inviter).dispatch();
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

    void UIChatbar::send_targeted_message(const std::string& target, const std::string& message)
    {
        send_line("[To " + target + "] " + message, WHITE);
    }

    void UIChatbar::send_party_message(const std::string& message)
    {
        std::list<int32_t> recipients;
        MultiChatPacket(MultiChatPacket::PARTY, recipients, message).dispatch();
        send_targeted_message("Party", message);
    }

    void UIChatbar::send_chat_message(const std::string& message)
    {
        std::list<int32_t> recipients;

        switch (chattarget)
        {
        case CHT_ALL:
            GeneralChatPacket(message, true).dispatch();
            break;
        case CHT_BUDDY:
            MultiChatPacket(MultiChatPacket::BUDDY, recipients, message).dispatch();
            send_targeted_message("Buddy", message);
            break;
        case CHT_GUILD:
            MultiChatPacket(MultiChatPacket::GUILD, recipients, message).dispatch();
            send_targeted_message("Guild", message);
            break;
        case CHT_ALLIANCE:
            MultiChatPacket(MultiChatPacket::ALLIANCE, recipients, message).dispatch();
            send_targeted_message("Alliance", message);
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

    int16_t UIChatbar::getchattop() const
    {
        return position.y() - visible_rows() * CHATROWHEIGHT - CHATYOFFSET;
    }

    int16_t UIChatbar::visible_rows() const
    {
        if (touch_layout)
            return std::clamp<int16_t>((touch_footer_top - touch_tray.t() - 8) / CHATROWHEIGHT, 1, MAXCHATROWS);
        return compact_layout ? std::min<int16_t>(chatrows, 2) : chatrows;
    }

    int16_t UIChatbar::getchatleft() const
    {
        return static_cast<int16_t>(std::clamp<int32_t>(
            static_cast<int32_t>(position.x()) - chat_width - 10, -32768, 32767));
    }
}

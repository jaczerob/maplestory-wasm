#include "UIChatBar.h"

#include "../UI.h"

#include "../Components/MapleButton.h"
#include "../Components/UnifiedHudLayout.h"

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
        chatopen = false;
        chattarget = CHT_ALL;
        party_id = -1;
        party_leader_id = -1;
        pending_party_invite_id = -1;
        rowpos = 0;
        rowmax = -1;
        lastpos = 0;

        nl::node mainbar = nl::nx::ui["StatusBar2.img"]["mainBar"];

        buttons[BT_OPENCHAT] = std::make_unique<MapleButton>(mainbar["chatOpen"]);
        buttons[BT_CLOSECHAT] = std::make_unique<MapleButton>(mainbar["chatClose"]);
        buttons[BT_CHATTARGETS] = std::make_unique<MapleButton>(mainbar["chatTarget"]["base"]);
        buttons[BT_SEND] = std::make_unique<MapleButton>(nl::nx::ui["Basic.img"]["BtOK4"]);

        launcher_art = mainbar["chatSpace"];
        chatenter = mainbar["chatSpace2"];

        chattargets[CHT_ALL] = mainbar["chatTarget"]["all"];
        chattargets[CHT_BUDDY] = mainbar["chatTarget"]["friend"];
        chattargets[CHT_GUILD] = mainbar["chatTarget"]["guild"];
        chattargets[CHT_ALLIANCE] = mainbar["chatTarget"]["association"];
        chattargets[CHT_PARTY] = mainbar["chatTarget"]["party"];
        chattargets[CHT_SQUAD] = mainbar["chatTarget"]["expedition"];

        chatbox = { 1, 1, Geometry::BLACK, 0.6f };

        chatfield = { Text::A11M, Text::LEFT, Text::BLACK, {}, CHAT_LIMIT };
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
    }

    void UIChatbar::set_chat_open(bool open)
    {
        chatopen = open;
        buttons[BT_OPENCHAT]->set_active(!open);
        buttons[BT_CLOSECHAT]->set_active(open);
        buttons[BT_CHATTARGETS]->set_active(open);
        buttons[BT_SEND]->set_active(open);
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

    void UIChatbar::draw(float alpha) const
    {
        auto draw_in = [](const Texture& texture, const Rectangle<int16_t>& bounds) {
            if (bounds.width() > 0 && bounds.height() > 0)
                texture.draw(DrawArgument(bounds.getlt() + texture.get_origin(),
                    bounds.getrb() - bounds.getlt()).with_clip(bounds));
        };
        if (!chatopen)
        {
            if (launcher.empty()) return;
            draw_in(launcher_art, launcher);
            // Preview the latest line, or label the launcher when there is none.
            if (const auto latest = rowtexts.find(rowmax); latest != rowtexts.end() && launcher.width() > 2 * CHATROWHEIGHT)
            {
                Text preview(Text::A12M, Text::LEFT, rowcolors.at(rowmax), latest->second.get_text(),
                    static_cast<uint16_t>(launcher.width() - 12));
                preview.draw_clipped({static_cast<int16_t>(launcher.l() + 6),
                    static_cast<int16_t>(launcher.get_vertical().center() - CHATROWHEIGHT / 2 - 2)},
                    {launcher.t(), launcher.b()});
                return;
            }
            launcher_label.draw({
                launcher.get_horizontal().center(),
                static_cast<int16_t>(launcher.get_vertical().center() - launcher_label.height() / 2)});
            return;
        }

        if (tray.empty()) return;
        chatbox.draw(tray.getlt());
        draw_in(chatenter, field);
        if (field.width() > 4 && field.height() > 4)
        {
            ColorBox(field.width() - 4, field.height() - 4, Geometry::WHITE, 0.95f)
                .draw(field.getlt() + Point<int16_t>(2, 2));
        }
        draw_buttons(alpha);
        const auto channel_bounds = buttons.at(BT_CHATTARGETS)->bounds(position);
        draw_in(chattargets[chattarget], channel_bounds);
        chatfield.draw(position);

        const auto history_top = static_cast<int16_t>(tray.t() + 4);
        auto y = static_cast<int16_t>(footer_top - 4);
        if (y <= history_top) return;
        for (int16_t row = rowpos; row >= 0 && y > history_top; --row)
        {
            const auto line = rowtexts.find(row);
            if (line == rowtexts.end()) break;
            y -= std::max<int16_t>(CHATROWHEIGHT, line->second.height());
            line->second.draw_clipped({static_cast<int16_t>(tray.l() + 6), y},
                {history_top, static_cast<int16_t>(footer_top - 4)});
        }
    }

    void UIChatbar::update()
    {
        UIElement::update();

        chatfield.update(position);
    }

    void UIChatbar::set_layout(const UnifiedHudLayout& layout)
    {
        if (launcher == layout.chat && tray == layout.chat_tray) return;

        launcher = layout.chat;
        tray = layout.chat_tray;
        position = tray.getlt();
        dimension = tray.getrb() - tray.getlt();
        const int16_t target = std::min({Constants::ui_pixels(44), static_cast<int16_t>(tray.width() / 5),
            static_cast<int16_t>(tray.height() / 2)});
        const int16_t padding = std::min(Constants::ui_pixels(8), static_cast<int16_t>(target / 4));
        const auto bottom = static_cast<int16_t>(tray.b() - padding);
        footer_top = bottom - target;
        if (chat_width != tray.width())
        {
            chat_width = tray.width();
            const auto text_width = row_width();
            for (auto& row : rowtexts)
                row.second = {Text::A12M, Text::LEFT, rowcolors.at(row.first), row.second.get_text(), text_width};
        }
        chatbox.setwidth(tray.width());
        chatbox.setheight(tray.height());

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
        place(BT_OPENCHAT, launcher, false);

        const auto left = static_cast<int16_t>(tray.l() + padding);
        const auto right = static_cast<int16_t>(tray.r() - padding);
        const auto channel_end = static_cast<int16_t>(left + target + target / 2);
        const auto close_start = static_cast<int16_t>(right - target);
        const auto send_end = static_cast<int16_t>(close_start - padding);
        const auto send_start = static_cast<int16_t>(send_end - target);
        place(BT_CHATTARGETS, {left, channel_end, footer_top, bottom}, true);
        place(BT_SEND, {send_start, send_end, footer_top, bottom}, true);
        place(BT_CLOSECHAT, {close_start, right, footer_top, bottom}, true);

        const auto field_left = static_cast<int16_t>(channel_end + padding);
        const auto field_right = static_cast<int16_t>(std::max<int>(field_left, send_start - padding));
        field = {field_left, field_right, footer_top, bottom};
        const auto text_top = static_cast<int16_t>(footer_top + std::max(0, target - CHATROWHEIGHT) / 2);
        chatfield.set_bounds({
            static_cast<int16_t>(std::min<int>(field_left + 4, field_right) - position.x()),
            static_cast<int16_t>(field_right - position.x()),
            static_cast<int16_t>(text_top - position.y()),
            static_cast<int16_t>(bottom - position.y())});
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
        return (chatopen ? tray : launcher).contains(cursorpos);
    }

    bool UIChatbar::remove_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        return UIElement::remove_cursor(clicked, cursorpos);
    }

    UIElement::CursorResult UIChatbar::send_cursor(bool clicking, Point<int16_t> cursorpos)
    {
        if (!is_in_range(cursorpos)) return {};
        if (chatopen && chatfield.get_state() == Textfield::NORMAL)
            if (const auto result = chatfield.send_cursor(cursorpos, clicking); result != Cursor::IDLE)
                return {result, true};
        if (const auto result = UIElement::send_cursor(clicking, cursorpos))
            return result;
        return {Cursor::IDLE, true};
    }

    void UIChatbar::send_scroll(double yoffset)
    {
        if (!chatopen || rowmax < 0) return;
        scroll_remainder = std::clamp(scroll_remainder + yoffset, -32767.0, 32767.0);
        const int rows = static_cast<int>(scroll_remainder);
        if (rows == 0) return;
        scroll_remainder -= rows;
        rowpos = static_cast<int16_t>(std::clamp<int>(rowpos - rows, 0, rowmax));
    }

    void UIChatbar::send_line(const std::string& line, LineType type)
    {
        const bool follow_latest = rowpos >= rowmax;
        rowmax++;
        if (follow_latest) rowpos = rowmax;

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
                row_width())
        );
        rowcolors[rowmax] = color;
    }

    uint16_t UIChatbar::row_width() const
    {
        // Text layout never finishes wrapping to a width narrower than a glyph.
        return static_cast<uint16_t>(std::max<int16_t>(40, chat_width - 22));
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
}

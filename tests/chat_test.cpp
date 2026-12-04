#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "support/hud_doubles.h"

// Tests inspect the chat's layout rectangles and composer directly.
#define private public
#include "client/Constants.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UI.h"
#include "client/IO/Components/UIIcons.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIChatBar.h"
#include "client/IO/UITypes/UIParty.h"
#include "client/IO/UITypes/UIStatusMessenger.h"
#undef private
#include "client/Net/Chat.h"
#include "client/Net/Party.h"

using namespace jrc;

namespace
{
    // Chat and party seam calls in order, such as "field: hi" or "invite Friend".
    std::vector<std::string> sent;
    Textfield* focused = nullptr;

    struct Fixture
    {
        Fixture()
        {
            test_support::HudFixture::reset();
            sent.clear();
            focused = nullptr;
        }
        ~Fixture() { Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT); }
    };

    void screen(int16_t width, int16_t height, bool touch)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& rect)
    {
        return rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() && rect.b() <= outer.b();
    }

    // One click with a fresh press id; returns whether the chat claimed the press.
    bool tap(UIChatbar& chat, Point<int16_t> at)
    {
        ++test_support::cursor_press_id;
        const bool handled = chat.send_cursor(true, at).handled;
        chat.send_cursor(false, at);
        return handled;
    }

    bool drawn(const std::string& text)
    {
        return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
    }

    // True when the last draw recorded glyph filling square, as UIIcons::draw_glyph_in draws it.
    bool drew_glyph_in(UIIcons::Glyph glyph, const Rectangle<int16_t>& square)
    {
        const auto before = test_support::rgba_draws;
        UIIcons::draw_glyph_in(glyph, square);
        const auto expected = test_support::rgba_draws.back();
        test_support::rgba_draws = before;
        return std::any_of(before.begin(), before.end(), [&](const auto& draw) {
            return draw.id == expected.id && draw.bounds == expected.bounds;
        });
    }

    void redraw(const UIChatbar& chat)
    {
        test_support::drawn_text.clear();
        test_support::rgba_draws.clear();
        chat.draw(1.0f);
    }

    // A chat placed by the real layout; the tray is open when requested.
    struct Chat
    {
        UIChatbar bar{Point<int16_t>{}};
        UnifiedHudLayout layout;

        Chat(int16_t width, int16_t height, bool touch, bool open = false)
        {
            screen(width, height, touch);
            layout = UnifiedHudLayout::current();
            bar.set_layout(layout);
            bar.update();
            if (!open) return;
            bar.focus_chatfield();
            bar.chatfield.set_state(Textfield::NORMAL);
            bar.update();
        }

        void lines(int count)
        {
            for (int i = 0; i < count; ++i)
                bar.send_line("line " + std::to_string(i), UIChatbar::WHITE);
            bar.update();
        }

        void submit(const std::string& text)
        {
            bar.chatfield.add_string(text);
            bar.chatfield.send_key(KeyType::ACTION, KeyAction::RETURN, true);
        }
    };
}

namespace jrc
{
    void chat::say(const std::string& text) { sent.push_back("field: " + text); }
    void chat::whisper(const std::string& target, const std::string& text) { sent.push_back("whisper " + target + ": " + text); }
    void chat::find(const std::string& name) { sent.push_back("find " + name); }
    void chat::party(const std::string& text) { sent.push_back("party: " + text); }
    void chat::buddy(const std::string& text) { sent.push_back("buddy: " + text); }
    void chat::guild(const std::string& text) { sent.push_back("guild: " + text); }
    void chat::alliance(const std::string& text) { sent.push_back("alliance: " + text); }
    void chat::spouse(const std::string& text) { sent.push_back("spouse: " + text); }
    void party::create() { sent.push_back("create"); }
    void party::leave() { sent.push_back("leave"); }
    void party::invite(const std::string& name) { sent.push_back("invite " + name); }
    void party::answer(int32_t id, const std::string& inviter, bool accept)
    {
        sent.push_back((accept ? "join " : "decline ") + std::to_string(id) + (inviter.empty() ? "" : " " + inviter));
    }
    void party::expel(int32_t cid) { sent.push_back("expel " + std::to_string(cid)); }
    void party::make_leader(int32_t cid) { sent.push_back("leader " + std::to_string(cid)); }
    void UI::focus_textfield(Textfield* field) { focused = field; }
    void UI::blur_textfield(Textfield* field) { if (focused == field) focused = nullptr; }
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
    bool AutoBattle::command(const std::string&) { return false; }
    Stage& Stage::get() { throw std::logic_error("unexpected stage access"); }
    bool Stage::toggle_autobattle() { return false; }
    void UIStatusMessenger::show_party_invite(int32_t, const std::string&) {}
    void UIStatusMessenger::clear_party_invite() {}
}

TEST_CASE("Clicking the preview opens the tray and Enter opens it with the composer focused")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    const auto preview = center(chat.layout.chat);
    REQUIRE_FALSE(chat.layout.chat.empty());

    CHECK_FALSE(chat.bar.is_tray_open());
    CHECK_FALSE(tap(chat.bar, {1, 1}));
    CHECK_FALSE(chat.bar.is_tray_open());
    CHECK(tap(chat.bar, preview));
    CHECK(chat.bar.is_tray_open());
    CHECK(chat.bar.chatfield.get_state() == Textfield::NORMAL);

    chat.bar.dismiss_tray();
    CHECK_FALSE(chat.bar.is_tray_open());
    chat.bar.focus_chatfield();
    CHECK(chat.bar.is_tray_open());
    CHECK(chat.bar.chatfield.get_state() == Textfield::FOCUSED);
    CHECK(focused == &chat.bar.chatfield);
}

TEST_CASE("The tray claims only its own area and the preview claims only its pill")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    const auto pill = chat.layout.chat;
    const auto panel = chat.layout.chat_tray;
    CHECK(chat.bar.is_in_range(center(pill)));
    CHECK_FALSE(chat.bar.is_in_range(center(panel)));

    chat.bar.dismiss_tray();
    tap(chat.bar, center(pill));
    CHECK(chat.bar.is_in_range(center(panel)));
    CHECK_FALSE(chat.bar.is_in_range({1270, 10}));
    CHECK_FALSE(chat.bar.send_cursor(true, {1270, 10}).handled);
}

TEST_CASE("Escape-style dismissal closes the tray and disables the composer")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    chat.bar.focus_chatfield();
    chat.bar.dismiss_tray();
    CHECK_FALSE(chat.bar.is_tray_open());
    CHECK(chat.bar.chatfield.get_state() == Textfield::DISABLED);
    CHECK(focused == nullptr);
    chat.bar.dismiss_tray();
    CHECK_FALSE(chat.bar.is_tray_open());
}

TEST_CASE("Enter sends a trimmed message and a blank submit sends nothing and keeps focus")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    chat.bar.focus_chatfield();

    chat.submit("   ");
    CHECK(sent.empty());
    chat.bar.chatfield.send_key(KeyType::ACTION, KeyAction::RETURN, true);
    CHECK(sent.empty());
    CHECK(chat.bar.chatfield.get_state() == Textfield::FOCUSED);

    chat.submit("  hello  ");
    CHECK(sent == std::vector<std::string>{"field: hello"});
    CHECK(chat.bar.chatfield.get_state() == Textfield::FOCUSED);
    CHECK(chat.bar.chatfield.empty());
}

TEST_CASE("The Send button sends once, ignores a blank composer, and keeps typing possible")
{
    Fixture fixture;
    Chat chat(1280, 720, false, true);
    const auto send = center(chat.bar.send_area);

    CHECK(tap(chat.bar, send));
    CHECK(sent.empty());

    chat.bar.chatfield.set_state(Textfield::FOCUSED);
    chat.bar.chatfield.add_string("hi");
    CHECK(tap(chat.bar, send));
    CHECK(sent == std::vector<std::string>{"field: hi"});
    CHECK(tap(chat.bar, send));
    CHECK(sent.size() == 1);

    // A tap outside the field blurs it; the next update gives focus back.
    chat.bar.chatfield.set_state(Textfield::NORMAL);
    chat.bar.update();
    CHECK(chat.bar.chatfield.get_state() == Textfield::FOCUSED);
}

TEST_CASE("The close button closes the tray and keeps the draft")
{
    Fixture fixture;
    Chat chat(1280, 720, false, true);
    chat.bar.chatfield.add_string("draft");
    CHECK(tap(chat.bar, center(chat.bar.close_area)));
    CHECK_FALSE(chat.bar.is_tray_open());
    CHECK(chat.bar.chatfield.get_text() == "draft");
}

TEST_CASE("Target tabs switch the destination and route the message")
{
    Fixture fixture;
    Chat chat(1280, 720, false, true);
    CHECK(chat.bar.chattarget == UIChatbar::CHT_ALL);

    const UIChatbar::ChatTarget order[] = {UIChatbar::CHT_ALL, UIChatbar::CHT_PARTY, UIChatbar::CHT_BUDDY,
        UIChatbar::CHT_GUILD, UIChatbar::CHT_ALLIANCE, UIChatbar::CHT_SQUAD};
    for (size_t tab = 0; tab < 6; ++tab)
    {
        CHECK(tap(chat.bar, center(chat.bar.tabs[tab])));
        CHECK(chat.bar.chattarget == order[tab]);
    }

    CHECK(tap(chat.bar, center(chat.bar.tabs[1])));
    chat.bar.chatfield.set_state(Textfield::FOCUSED);
    chat.submit("party hello");
    CHECK(sent == std::vector<std::string>{"party: party hello"});

    CHECK(tap(chat.bar, center(chat.bar.history)));
    CHECK(chat.bar.chattarget == UIChatbar::CHT_PARTY);
    chat.bar.set_chat_target(static_cast<UIChatbar::ChatTarget>(UIChatbar::NUM_TARGETS));
    CHECK(chat.bar.chattarget == UIChatbar::CHT_PARTY);
}

TEST_CASE("Party commands keep working and unknown slash text is plain chat")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    chat.bar.focus_chatfield();
    chat.submit("/party create");
    chat.submit("/party");
    chat.submit("/pt");
    chat.submit("/pt hello");
    chat.submit("/unknown");
    CHECK(sent == std::vector<std::string>{"create", "party: hello", "field: /unknown"});
    CHECK(chat.bar.lines.size() >= 4);
}

TEST_CASE("Whisper commands send the target and message and explain a missing argument")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    chat.bar.focus_chatfield();

    chat.submit("/w Friend  hello there ");
    chat.submit("/WHISPER Friend hi");
    CHECK(sent == std::vector<std::string>{"whisper Friend: hello there", "whisper Friend: hi"});

    const auto lines = chat.bar.lines.size();
    chat.submit("/w");
    chat.submit("/w Friend");
    CHECK(sent.size() == 2);
    CHECK(chat.bar.lines.size() == lines + 2);
    CHECK(chat.bar.lines.back().text == "[Whisper] Usage: /w <name> <message>");

    chat.submit("/wave hello");
    REQUIRE(sent.size() == 3);
    CHECK(sent.back() == "field: /wave hello");
}

TEST_CASE("Find commands send one name and explain a missing or extra argument")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    chat.bar.focus_chatfield();

    chat.submit("/find Friend");
    chat.submit("/FIND  Friend ");
    CHECK(sent == std::vector<std::string>{"find Friend", "find Friend"});

    const auto lines = chat.bar.lines.size();
    chat.submit("/find");
    chat.submit("/find Friend extra");
    CHECK(sent.size() == 2);
    CHECK(chat.bar.lines.size() == lines + 2);
    CHECK(chat.bar.lines.back().text == "[Find] Usage: /find <name>");

    chat.submit("/finder Friend");
    REQUIRE(sent.size() == 3);
    CHECK(sent.back() == "field: /finder Friend");
}

TEST_CASE("Compose opens the tray with the draft focused, a typed message completes the whisper")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    REQUIRE_FALSE(chat.bar.is_tray_open());

    chat.bar.compose("/w Friend ");
    CHECK(chat.bar.is_tray_open());
    CHECK(chat.bar.chatfield.get_state() == Textfield::FOCUSED);
    CHECK(chat.bar.chatfield.get_text() == "/w Friend ");
    CHECK(sent.empty());

    chat.submit("hi");
    CHECK(sent == std::vector<std::string>{"whisper Friend: hi"});

    // A new draft replaces an unsent one; submitting the bare prefix only explains the usage.
    chat.bar.compose("/w Other ");
    chat.bar.compose("/w Friend ");
    CHECK(chat.bar.chatfield.get_text() == "/w Friend ");
    chat.bar.chatfield.send_key(KeyType::ACTION, KeyAction::RETURN, true);
    CHECK(sent.size() == 1);
    CHECK(chat.bar.lines.back().text == "[Whisper] Usage: /w <name> <message>");
}

TEST_CASE("Party commands send party operations through the party seam")
{
    using Calls = std::vector<std::string>;
    Fixture fixture;
    Chat chat(1280, 720, false);
    chat.bar.focus_chatfield();
    chat.submit("/party create");
    chat.submit("/party leave");
    chat.submit("/party invite Friend");
    chat.submit("/party join 9");
    CHECK(sent == Calls{"create", "leave", "invite Friend", "join 9"});

    UIChatbar::PartyMember member;
    member.id = 5;
    member.name = "Lead";
    chat.bar.set_party_state(3, 5, {member});
    chat.submit("/party expel lead");
    chat.submit("/party leader 5");
    chat.submit("/party expel Nobody");
    REQUIRE(sent.size() == 6);
    CHECK(Calls(sent.begin() + 4, sent.end()) == Calls{"expel 5", "leader 5"});

    chat.submit("/party accept");
    chat.submit("/party deny");
    CHECK(sent.size() == 6);
    chat.bar.set_pending_party_invite(7, "Lead");
    chat.submit("/party accept");
    REQUIRE(sent.size() == 7);
    CHECK(sent.back() == "join 7 Lead");
    CHECK(chat.bar.get_pending_party_invite_id() == -1);
    chat.bar.set_pending_party_invite(8, "Lead");
    chat.submit("/party deny");
    REQUIRE(sent.size() == 8);
    CHECK(sent.back() == "decline 8 Lead");
    CHECK(chat.bar.get_pending_party_inviter().empty());

    const auto lines = chat.bar.lines.size();
    chat.submit("/pt hello");
    REQUIRE(sent.size() == 9);
    CHECK(sent.back() == "party: hello");
    // The server echoes group chat; nothing is echoed locally.
    CHECK(chat.bar.lines.size() == lines);
}

TEST_CASE("Guild and alliance tabs send group chat through the chat seam")
{
    Fixture fixture;
    Chat chat(1280, 720, false, true);
    const auto lines = chat.bar.lines.size();
    CHECK(tap(chat.bar, center(chat.bar.tabs[3])));
    chat.bar.chatfield.set_state(Textfield::FOCUSED);
    chat.submit("hi");
    CHECK(tap(chat.bar, center(chat.bar.tabs[4])));
    chat.bar.chatfield.set_state(Textfield::FOCUSED);
    chat.submit("yo");
    CHECK(sent == std::vector<std::string>{"guild: hi", "alliance: yo"});
    CHECK(chat.bar.lines.size() == lines);
}

TEST_CASE("The Buddy tab sends buddy chat through the chat seam without a local echo")
{
    Fixture fixture;
    Chat chat(1280, 720, false, true);
    const auto lines = chat.bar.lines.size();
    CHECK(tap(chat.bar, center(chat.bar.tabs[2])));
    chat.bar.chatfield.set_state(Textfield::FOCUSED);
    chat.submit("hi");
    CHECK(sent == std::vector<std::string>{"buddy: hi"});
    CHECK(chat.bar.lines.size() == lines);
}

TEST_CASE("Party state accessors round-trip")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    UIChatbar::PartyMember member;
    member.id = 5;
    member.name = "Ann";
    chat.bar.set_party_state(3, 5, {member});
    CHECK(chat.bar.get_party_id() == 3);
    CHECK(chat.bar.get_party_leader_id() == 5);
    chat.bar.update_party_member_hp(5, 10, 20);
    chat.bar.update_party_member_hp(99, 1, 1);
    CHECK(chat.bar.get_party_members()[0].hp == 10);
    chat.bar.set_party_leader(7);
    CHECK(chat.bar.get_party_leader_id() == 7);
    chat.bar.clear_party_state();
    CHECK(chat.bar.get_party_id() == -1);
    CHECK(chat.bar.get_party_members().empty());
}

TEST_CASE("The preview shows the latest line and an unread dot until the tray opens")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    redraw(chat.bar);
    CHECK(drawn("Chat"));

    chat.bar.send_line("first", UIChatbar::WHITE);
    chat.bar.send_line("second", UIChatbar::BLUE);
    chat.bar.send_line("third", UIChatbar::YELLOW);
    chat.bar.update();
    redraw(chat.bar);
    // The 28 px desktop bar holds one line.
    CHECK_FALSE(drawn("first"));
    CHECK_FALSE(drawn("second"));
    CHECK(drawn("third"));
    const auto dot = [] {
        return std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(),
            [](const auto& draw) { return draw.color.r() == UIStyle::HP.r() && draw.color.g() == UIStyle::HP.g(); });
    };
    CHECK(dot());

    tap(chat.bar, center(chat.layout.chat));
    chat.bar.dismiss_tray();
    redraw(chat.bar);
    CHECK_FALSE(dot());
}

TEST_CASE("A line arriving while the tray is open leaves no unread dot")
{
    Fixture fixture;
    Chat chat(1280, 720, false, true);
    chat.bar.send_line("hello", UIChatbar::WHITE);
    CHECK_FALSE(chat.bar.unread);
    chat.bar.dismiss_tray();
    chat.bar.send_line("again", UIChatbar::WHITE);
    CHECK(chat.bar.unread);
}

TEST_CASE("The tray draws a collapse chevron, tabs, history, and the Send button")
{
    Fixture fixture;
    Chat chat(1280, 720, false, true);
    chat.lines(3);
    redraw(chat.bar);
    for (const auto* label : {"All", "Party", "Buddy", "Guild", "Ally", "Squad", "Send", "line 0", "line 2"})
        CHECK(drawn(label));
    CHECK_FALSE(drawn("X"));
    CHECK(drew_glyph_in(UIIcons::Glyph::CHEVRON_DOWN, UIIcons::glyph_bounds(chat.bar.close_area, 40)));
    // The collapse button leads the header row; the tabs follow it.
    CHECK(chat.bar.close_area.l() < chat.bar.tabs[0].l());
}

TEST_CASE("The bar shows the open glyph at its left and a left-aligned placeholder or latest line")
{
    Fixture fixture;
    for (const int16_t width : {1280, 568})
    {
        CAPTURE(width);
        Chat chat(width, width == 1280 ? 720 : 320, false);
        const auto bar = chat.layout.chat;
        REQUIRE(bar.width() >= 3 * bar.height());
        const auto text_left = static_cast<int16_t>(bar.l() + bar.height());

        redraw(chat.bar);
        REQUIRE(drawn("Chat"));
        // The ^ glyph sits in the square at the left, never over the text.
        CHECK(drew_glyph_in(UIIcons::Glyph::CHEVRON_UP,
            UIIcons::glyph_bounds({bar.l(), text_left, bar.t(), bar.b()}, 40)));
        const auto placeholder = test_support::text_positions.back();
        CHECK(placeholder.x() > text_left);
        CHECK(placeholder.x() < bar.get_horizontal().center());
        // The double's 12 px glyph box is centred vertically in the bar.
        CHECK(std::abs(placeholder.y() + 6 - bar.get_vertical().center()) <= 1);

        chat.bar.send_line("hello there", UIChatbar::WHITE);
        chat.bar.update();
        redraw(chat.bar);
        CHECK_FALSE(drawn("Chat"));
        CHECK(drawn("hello there"));
        // The latest line is shadowed: the shadow copy and the line share the placeholder's left edge.
        CHECK(test_support::text_positions.back().x() == placeholder.x());
        CHECK(test_support::text_positions.back().y() == placeholder.y());

        chat.bar.send_line(std::string(300, 'w'), UIChatbar::WHITE);
        chat.bar.update();
        CHECK(chat.bar.latest.width() <= chat.bar.preview_area().width());
        CHECK(chat.bar.latest.get_text().size() >= 3);
    }
}

TEST_CASE("History wraps no narrower than 40 px")
{
    Fixture fixture;
    Chat roomy(1280, 720, false, true);
    CHECK(roomy.bar.row_width() == roomy.bar.history.width());
    CHECK(roomy.bar.row_width() >= 40);

    UIChatbar narrow{Point<int16_t>{}};
    UnifiedHudLayout tiny;
    tiny.chat = {0, 44, 0, 44};
    tiny.chat_tray = {0, 44, 0, 120};
    narrow.set_layout(tiny);
    narrow.send_line(std::string(200, 'w'), UIChatbar::WHITE);
    narrow.update();
    CHECK(narrow.history.width() < 40);
    CHECK(narrow.row_width() == 40);
    CHECK(narrow.rows_width == 40);
}

TEST_CASE("The wheel scrolls the history within bounds and only while open")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    chat.lines(30);
    chat.bar.send_scroll(5);
    CHECK(chat.bar.newest == 29);

    chat.bar.focus_chatfield();
    chat.bar.send_scroll(5);
    CHECK(chat.bar.newest == 24);
    chat.bar.send_scroll(0.5);
    CHECK(chat.bar.newest == 24);
    chat.bar.send_scroll(0.5);
    CHECK(chat.bar.newest == 23);
    chat.bar.send_scroll(-3);
    CHECK(chat.bar.newest == 26);
    chat.bar.send_scroll(1000);
    CHECK(chat.bar.newest == 0);
    chat.bar.send_scroll(-1000);
    CHECK(chat.bar.newest == 29);

    UIChatbar empty{Point<int16_t>{}};
    empty.set_layout(chat.layout);
    empty.focus_chatfield();
    empty.send_scroll(3);
    CHECK(empty.newest == -1);
}

TEST_CASE("Resting on a history line with a tooltip shows it, and other lines and places clear it")
{
    Fixture fixture;
    Chat chat(1280, 720, false, true);
    chat.lines(2);
    chat.bar.send_line("prize", UIChatbar::YELLOW, "STR: +12");
    chat.bar.update();
    const auto newest = Point<int16_t>{chat.bar.history.get_horizontal().center(),
        static_cast<int16_t>(chat.bar.history.b() - UIChatbar::CHATROWHEIGHT / 2)};
    const auto older = Point<int16_t>{newest.x(), static_cast<int16_t>(newest.y() - UIChatbar::CHATROWHEIGHT)};

    chat.bar.send_cursor(false, newest);
    chat.bar.send_cursor(false, older);
    chat.bar.send_cursor(false, {0, 0});
    CHECK(test_support::tooltips == std::vector<std::string>{"text:STR: +12", "clear", "clear"});

    // Pressing never shows it, and a closed tray shows none.
    test_support::tooltips.clear();
    ++test_support::cursor_press_id;
    chat.bar.send_cursor(true, newest);
    CHECK(test_support::tooltips.empty());
    chat.bar.send_cursor(false, newest);
    Chat closed(1280, 720, false);
    closed.bar.send_line("prize", UIChatbar::YELLOW, "STR: +12");
    closed.bar.update();
    test_support::tooltips.clear();
    closed.bar.send_cursor(false, newest);
    CHECK(std::count(test_support::tooltips.begin(), test_support::tooltips.end(), "text:STR: +12") == 0);
}

TEST_CASE("Dragging the history moves it with the pointer and a release ends the drag")
{
    Fixture fixture;
    Chat chat(568, 320, true, true);
    chat.lines(40);
    const auto start = center(chat.bar.history);

    ++test_support::cursor_press_id;
    chat.bar.send_cursor(true, start);
    chat.bar.send_cursor(true, {start.x(), static_cast<int16_t>(start.y() + 3 * UIChatbar::CHATROWHEIGHT)});
    CHECK(chat.bar.newest == 36);
    // Dragging back up past the start follows the newest line and clamps at it.
    chat.bar.send_cursor(true, {start.x(), static_cast<int16_t>(start.y() - 200)});
    CHECK(chat.bar.newest == 39);
    chat.bar.send_cursor(true, {start.x(), static_cast<int16_t>(start.y() + 5 * UIChatbar::CHATROWHEIGHT)});
    CHECK(chat.bar.newest == 34);
    CHECK(chat.bar.send_cursor(false, start).handled);
    CHECK(chat.bar.drag == UIChatbar::Drag::NONE);
    chat.bar.send_cursor(true, {start.x(), static_cast<int16_t>(start.y() + 100)});
    CHECK(chat.bar.newest == 34);
}

TEST_CASE("A drag that continues outside the tray keeps scrolling, a press outside never starts one")
{
    Fixture fixture;
    Chat chat(568, 320, true, true);
    chat.lines(40);
    const auto start = center(chat.bar.history);

    ++test_support::cursor_press_id;
    CHECK_FALSE(chat.bar.send_cursor(true, {0, 0}).handled);
    CHECK(chat.bar.drag == UIChatbar::Drag::NONE);
    // Sliding into the history while that press is held still does not start a drag.
    CHECK(chat.bar.send_cursor(true, start).handled);
    CHECK(chat.bar.send_cursor(false, start).handled);

    ++test_support::cursor_press_id;
    chat.bar.send_cursor(true, start);
    CHECK(chat.bar.drag == UIChatbar::Drag::HISTORY);
    CHECK(chat.bar.send_cursor(true, {0, 0}).handled);
    CHECK(chat.bar.send_cursor(false, {0, 0}).handled);
    CHECK(chat.bar.drag == UIChatbar::Drag::NONE);
}

TEST_CASE("The scrollbar thumb appears only when history overflows and dragging it scrolls")
{
    Fixture fixture;
    Chat chat(1280, 720, false, true);
    chat.lines(2);
    CHECK(chat.bar.thumb().empty());

    chat.lines(60);
    const auto bar = chat.bar.thumb();
    REQUIRE_FALSE(bar.empty());
    CHECK(inside(chat.bar.scrollbar, bar));
    CHECK(bar.b() == chat.bar.scrollbar.b());

    ++test_support::cursor_press_id;
    chat.bar.send_cursor(true, {chat.bar.scrollbar.get_horizontal().center(), chat.bar.scrollbar.t()});
    CHECK(chat.bar.drag == UIChatbar::Drag::THUMB);
    CHECK(chat.bar.newest == 0);
    CHECK(chat.bar.thumb().t() == chat.bar.scrollbar.t());
    chat.bar.send_cursor(true, {chat.bar.scrollbar.get_horizontal().center(), chat.bar.scrollbar.b()});
    CHECK(chat.bar.newest == 61);
    chat.bar.send_cursor(false, {0, 0});
    CHECK(chat.bar.drag == UIChatbar::Drag::NONE);
}

TEST_CASE("Draft, target, and scroll survive close, reopen, and resize")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    chat.lines(30);
    chat.bar.focus_chatfield();
    chat.bar.chatfield.add_string("half a thought");
    chat.bar.set_chat_target(UIChatbar::CHT_GUILD);
    chat.bar.send_scroll(10);
    REQUIRE(chat.bar.newest == 19);

    chat.bar.dismiss_tray();
    chat.bar.send_line("while closed", UIChatbar::WHITE);
    chat.bar.update();
    CHECK(chat.bar.newest == 19);
    chat.bar.focus_chatfield();
    CHECK(chat.bar.chatfield.get_text() == "half a thought");
    CHECK(chat.bar.chattarget == UIChatbar::CHT_GUILD);
    CHECK(chat.bar.newest == 19);

    screen(568, 320, true);
    chat.bar.set_layout(UnifiedHudLayout::current());
    chat.bar.update();
    CHECK(chat.bar.is_tray_open());
    CHECK(chat.bar.chatfield.get_text() == "half a thought");
    CHECK(chat.bar.chattarget == UIChatbar::CHT_GUILD);
    CHECK(chat.bar.newest == 19);
    CHECK(chat.bar.lines.size() == 31);
    CHECK(chat.bar.chatfield.get_state() == Textfield::FOCUSED);
}

TEST_CASE("New lines follow the bottom only when the view is at the bottom")
{
    Fixture fixture;
    Chat chat(1280, 720, false, true);
    chat.lines(5);
    CHECK(chat.bar.newest == 4);
    chat.bar.send_scroll(2);
    chat.bar.send_line("late", UIChatbar::WHITE);
    CHECK(chat.bar.newest == 2);
    chat.bar.send_scroll(-10);
    chat.bar.send_line("later", UIChatbar::WHITE);
    CHECK(chat.bar.newest == 6);
}

TEST_CASE("Messages are capped at the server limit for typing and browser edits")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    chat.bar.focus_chatfield();
    CHECK(chat.bar.chatfield.get_limit() == 127);
    chat.bar.chatfield.add_string(std::string(300, 'a'));
    CHECK(chat.bar.chatfield.get_text().size() == 127);
    chat.bar.chatfield.apply_browser_edit(std::string(300, 'b'), 300);
    CHECK(chat.bar.chatfield.get_text().size() == 127);
    CHECK(chat.bar.chatfield.get_browser_input() == Textfield::BrowserInput::Text);
}

TEST_CASE("A closed composer is disabled so stale browser field events find nothing to edit")
{
    Fixture fixture;
    Chat chat(568, 320, true);
    CHECK(chat.bar.chatfield.get_state() == Textfield::DISABLED);
    chat.bar.focus_chatfield();
    chat.bar.chatfield.apply_browser_edit("typed", 5);
    chat.bar.dismiss_tray();
    CHECK(chat.bar.chatfield.get_state() == Textfield::DISABLED);
    CHECK(focused == nullptr);
    CHECK(chat.bar.chatfield.get_text() == "typed");
}

TEST_CASE("Tray controls stay inside the tray and apart at every size, including a keyboard-short screen")
{
    Fixture fixture;
    struct Size { int16_t width, height; bool touch; };
    for (const auto size : {Size{568, 320, true}, Size{568, 320, false}, Size{1280, 720, false},
         Size{2560, 1440, false}, Size{568, 150, true}})
    {
        Chat chat(size.width, size.height, size.touch, true);
        const auto& bar = chat.bar;
        const auto tray = chat.layout.chat_tray;
        REQUIRE_FALSE(tray.empty());
        std::vector<Rectangle<int16_t>> controls{bar.close_area, bar.send_area, bar.field};
        controls.insert(controls.end(), std::begin(bar.tabs), std::end(bar.tabs));
        for (const auto& control : controls)
        {
            CHECK_FALSE(control.empty());
            CHECK(inside(tray, control));
        }
        CHECK(inside(tray, bar.history));
        for (size_t i = 0; i < controls.size(); ++i)
            for (size_t j = i + 1; j < controls.size(); ++j)
                CHECK_FALSE(controls[i].overlaps(controls[j]));
        CHECK_FALSE(bar.history.overlaps(bar.field));
        CHECK_FALSE(bar.history.overlaps(bar.tabs[0]));
        CHECK(bar.row_width() >= 40);
        CHECK(bar.send_area.height() >= 22);
        // The published composer region covers the whole field so any tap in it focuses.
        const auto bounds = bar.chatfield.get_bounds();
        CHECK(bounds.t() == bar.field.t());
        CHECK(bounds.b() == bar.field.b());
    }
}

TEST_CASE("Taps inside the tray are claimed even on empty space")
{
    Fixture fixture;
    Chat chat(568, 320, true, true);
    CHECK(tap(chat.bar, {static_cast<int16_t>(chat.bar.tray.l() + 1), static_cast<int16_t>(chat.bar.tray.t() + 1)}));
    CHECK(chat.bar.is_tray_open());
    CHECK_FALSE(tap(chat.bar, {static_cast<int16_t>(chat.bar.tray.r() + 5), chat.bar.tray.t()}));
}

TEST_CASE("Touch chat is a bottom bar 20 px tall at the foot of a 32 px target that shows the latest line and opens the tray")
{
    Fixture fixture;
    for (const int16_t width : {568, 844})
    {
        CAPTURE(width);
        Chat chat(width, width == 568 ? 320 : 390, true);
        const auto target = chat.layout.chat;
        REQUIRE(target.width() >= 2 * target.height());
        REQUIRE(target.height() == Constants::ui_pixels(32));
        const auto bar = chat.bar.bar();
        CHECK(bar == chat.layout.chat_face);
        CHECK(bar.height() == Constants::ui_pixels(20));
        CHECK(bar.l() == target.l());
        CHECK(bar.r() == target.r());
        CHECK(bar.b() == target.b());

        redraw(chat.bar);
        CHECK(drawn("Chat"));
        // The ^ glyph fills the visible bar's square at the left; no round launcher remains.
        CHECK(drew_glyph_in(UIIcons::Glyph::CHEVRON_UP,
            UIIcons::glyph_bounds({bar.l(), static_cast<int16_t>(bar.l() + bar.height()), bar.t(), bar.b()}, 40)));
        CHECK_FALSE(drew_glyph_in(UIIcons::Glyph::CHEVRON_UP, UIIcons::glyph_bounds(target, 40)));
        CHECK(chat.bar.preview_area().l() > bar.l() + bar.height());

        chat.bar.send_line("hello", UIChatbar::WHITE);
        chat.bar.update();
        redraw(chat.bar);
        CHECK(drawn("hello"));
        CHECK_FALSE(drawn("Chat"));

        // The whole 32 px target, above the bar too, opens the tray, which grows up from the bar's bottom.
        CHECK(tap(chat.bar, {static_cast<int16_t>(target.l() + 1), static_cast<int16_t>(target.t() + 1)}));
        CHECK(chat.bar.is_tray_open());
        CHECK(chat.layout.chat_tray.b() == target.b());
        CHECK(chat.layout.chat_tray.l() <= target.l());
        chat.bar.dismiss_tray();
        CHECK_FALSE(tap(chat.bar, {static_cast<int16_t>(target.l() - 1), target.get_vertical().center()}));
        CHECK_FALSE(chat.bar.is_tray_open());
    }
}

TEST_CASE("Desktop chat keeps its 28 px bar as both target and visible bar")
{
    Fixture fixture;
    Chat chat(1280, 720, false);
    CHECK(chat.bar.bar() == chat.layout.chat);
}

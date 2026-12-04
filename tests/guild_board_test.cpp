#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"

// Tests mark the typed field active, set the owner, swap the UI state and settle pending commands.
#define private public
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIChatBar.h"
#include "client/IO/UITypes/UIGuild.h"
#include "client/IO/UITypes/UIGuildRanking.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/IO/UITypes/UIStatusMessenger.h"
#include "client/Net/Guild.h"
#include "client/Net/SocialState.h"
#include "client/Net/TypedField.h"
#include "client/Util/UtcDate.h"
#undef private
#include "client/Util/Misc.h"

using namespace jrc;
using game::SocialState;
using game::TypedField;

namespace
{
    // One sent guild settings or board command, with its strings copied before the caller's buffers go away.
    struct Command
    {
        pb_size_t body = 0, kind = 0;
        std::vector<std::string> text;
        std::vector<int32_t> values;
        bool flag = false;
        bool operator==(const Command& o) const
        {
            return body == o.body && kind == o.kind && text == o.text && values == o.values && flag == o.flag;
        }
    };

    std::vector<Command> commands;
    std::vector<std::pair<std::string, UIChatbar::LineType>> status_lines;
    uint64_t next_sequence = 1;
    bool connected = true;
    bool statusbar_present = false;

    constexpr pb_size_t EDIT = kitty_game_v1_ClientEnvelope_edit_guild_tag;
    constexpr pb_size_t DISBAND = kitty_game_v1_ClientEnvelope_disband_guild_tag;
    constexpr pb_size_t BBS = kitty_game_v1_ClientEnvelope_guild_bbs_command_tag;
    constexpr pb_size_t NOTICE = kitty_game_v1_EditGuild_notice_tag;
    constexpr pb_size_t TITLES = kitty_game_v1_EditGuild_rank_titles_tag;
    constexpr pb_size_t EMBLEM = kitty_game_v1_EditGuild_emblem_tag;
    constexpr pb_size_t GROW = kitty_game_v1_EditGuild_increase_capacity_tag;
    constexpr pb_size_t LIST = kitty_game_v1_GuildBbsCommand_list_tag;
    constexpr pb_size_t READ = kitty_game_v1_GuildBbsCommand_read_tag;
    constexpr pb_size_t POST = kitty_game_v1_GuildBbsCommand_post_tag;
    constexpr pb_size_t REWRITE = kitty_game_v1_GuildBbsCommand_edit_tag;
    constexpr pb_size_t DELETE_THREAD = kitty_game_v1_GuildBbsCommand_delete_thread_tag;
    constexpr pb_size_t REPLY = kitty_game_v1_GuildBbsCommand_reply_tag;
    constexpr pb_size_t DELETE_REPLY = kitty_game_v1_GuildBbsCommand_delete_reply_tag;
    constexpr auto ACCEPTED = kitty_game_v1_GuildOutcome_GUILD_OUTCOME_ACCEPTED;

    std::string str(const char* text) { return text ? text : ""; }

    Command record(const game::ClientEnvelope& cmd)
    {
        Command sent{cmd.which_body};
        if (cmd.which_body == EDIT)
        {
            const auto& edit = cmd.body.edit_guild;
            sent.kind = edit.which_change;
            if (sent.kind == NOTICE) sent.text = {str(edit.change.notice)};
            if (sent.kind == TITLES)
                for (pb_size_t i = 0; i < edit.change.rank_titles.titles_count; ++i)
                    sent.text.push_back(str(edit.change.rank_titles.titles[i]));
            if (sent.kind == EMBLEM)
            {
                const auto& e = edit.change.emblem;
                sent.values = {e.logo_bg, e.logo_bg_color, e.logo, e.logo_color};
            }
        }
        if (cmd.which_body == BBS)
        {
            const auto& bbs = cmd.body.guild_bbs_command;
            const auto& a = bbs.action;
            sent.kind = bbs.which_action;
            switch (sent.kind) {
            case LIST: sent.values = {a.list.page_index}; break;
            case READ: sent.values = {a.read.local_thread_id, a.read.reply_page_index}; break;
            case POST:
                sent.text = {str(a.post.title), str(a.post.body)};
                sent.values = {a.post.icon};
                sent.flag = a.post.notice;
                break;
            case REWRITE:
                sent.text = {str(a.edit.title), str(a.edit.body)};
                sent.values = {a.edit.local_thread_id, a.edit.icon};
                break;
            case DELETE_THREAD: sent.values = {a.delete_thread.local_thread_id}; break;
            case REPLY:
                sent.text = {str(a.reply.text)};
                sent.values = {a.reply.local_thread_id};
                break;
            case DELETE_REPLY: sent.values = {a.delete_reply.reply_id, a.delete_reply.reply_page_index}; break;
            default: break;
            }
        }
        return sent;
    }

    // Keeps the elements it is given so the guild window and dialogs open for real; the status bar is an inert
    // stand-in whose send_chatline the test records.
    class TestState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override
        {
            if (type == UIElement::STATUSBAR)
            {
                alignas(UIStatusbar) static unsigned char storage[sizeof(UIStatusbar)];
                return statusbar_present ? reinterpret_cast<UIStatusbar*>(storage) : nullptr;
            }
            return elements[type].get();
        }

    public:
        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };
}

// TypedField's socket and chat sends: the guild seam's real envelope builders run against them.
namespace jrc::game
{
    TypedField& TypedField::get()
    {
        static TypedField field;
        return field;
    }

    uint64_t TypedField::send(ClientEnvelope& cmd)
    {
        commands.push_back(record(cmd));
        return connected ? next_sequence++ : 0;
    }

    void TypedField::say(const std::string&, kitty_game_v1_ChatChannel) {}
    void TypedField::whisper(const std::string&, const std::string&) {}
    void TypedField::find_character(const std::string&) {}
    void TypedField::express(int32_t) {}
    void TypedField::create_party() {}
    void TypedField::leave_party() {}
    void TypedField::invite_party(const std::string&) {}
    void TypedField::answer_party(int32_t, bool) {}
    void TypedField::expel_party(int32_t) {}
    void TypedField::make_party_leader(int32_t) {}
}

namespace jrc
{
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    const std::string& ItemData::get_name() const { return name; }
    // The ranking board compiles PanelList, whose mesos labels only need digit grouping.
    void string_format::split_number(std::string&) {}
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
    bool AutoBattle::command(const std::string&) { return false; }
    Stage& Stage::get() { throw std::logic_error("unexpected stage access"); }
    bool Stage::toggle_autobattle() { return false; }
    void UIStatusMessenger::show_party_invite(int32_t, const std::string&) {}
    void UIStatusMessenger::clear_party_invite() {}
    void UIStatusbar::send_chatline(const std::string& line, UIChatbar::LineType type) { status_lines.emplace_back(line, type); }
}

namespace
{
    constexpr int32_t LEADER = 7, JUNIOR = 8, MEMBER = 21;

    // Applies a guild of three led by LEADER; rank is the viewer's.
    bool apply_guild(int32_t rank, int32_t capacity = 10, kitty_game_v1_GuildEmblem emblem = {},
        const char* notice = "Welcome")
    {
        std::array<kitty_game_v1_GuildMember, 3> members{{{LEADER, const_cast<char*>("Player"), 10, 100, 1, true, 1},
            {JUNIOR, const_cast<char*>("Friend"), 30, 100, 2, true, 1}, {MEMBER, const_cast<char*>("Away"), 31, 100, 3, true, 1}}};
        std::array<char*, 5> titles{const_cast<char*>("Master"), const_cast<char*>("Jr. Master"),
            const_cast<char*>("Member"), const_cast<char*>("Member"), const_cast<char*>("Recruit")};
        kitty_game_v1_OwnerSocial social{};
        social.has_guild = true;
        social.guild.has_guild = true;
        auto& g = social.guild.guild;
        g.guild_id = 4;
        g.name = const_cast<char*>("Kitties");
        g.leader_id = LEADER;
        g.rank = rank;
        g.rank_titles_count = titles.size();
        g.rank_titles = titles.data();
        g.capacity = capacity;
        g.notice = const_cast<char*>(notice);
        g.has_emblem = true;
        g.emblem = emblem;
        g.members_count = members.size();
        g.members = members.data();
        return SocialState::get().apply(social);
    }

    bool leave_guild()
    {
        kitty_game_v1_OwnerSocial social{};
        social.has_guild = true;
        return SocialState::get().apply(social);
    }

    kitty_game_v1_GuildState state(int32_t rank, int32_t capacity = 10)
    {
        kitty_game_v1_GuildState g{};
        g.leader_id = LEADER;
        g.rank = rank;
        g.capacity = capacity;
        return g;
    }

    struct ThreadSpec { int32_t id, author; const char* name; const char* title; int32_t replies, icon; };
    struct ReplySpec { int32_t id, author; const char* name; const char* text; };
    constexpr int64_t DAY = 1764331200000; // 2025-11-28 12:00 UTC.

    kitty_game_v1_GuildBbsThread thread(const ThreadSpec& t, const char* body = nullptr)
    {
        return {t.id, t.author, const_cast<char*>(t.name), const_cast<char*>(t.title), DAY, t.icon, t.replies,
            const_cast<char*>(body)};
    }

    // Settles a pending board command with a list page built from temporaries.
    void answer_list(uint64_t request, int32_t page, int32_t total, std::vector<ThreadSpec> threads,
        std::optional<ThreadSpec> notice = std::nullopt)
    {
        std::vector<kitty_game_v1_GuildBbsThread> list;
        for (const auto& t : threads) list.push_back(thread(t));
        kitty_game_v1_GuildBbsResult result{};
        result.accepted = result.has_board = true;
        result.board.page_index = page;
        result.board.total_threads = total;
        result.board.has_notice = notice.has_value();
        if (notice) result.board.notice = thread(*notice);
        result.board.threads_count = static_cast<pb_size_t>(list.size());
        result.board.threads = list.data();
        TypedField::get().guild_board(request, result);
    }

    // Settles a pending board command with an opened thread and its replies.
    void answer_thread(uint64_t request, const ThreadSpec& opened, const char* body, std::vector<ReplySpec> replies,
        int32_t reply_page = 0, int32_t total_replies = -1)
    {
        std::vector<kitty_game_v1_GuildBbsReplyEntry> list;
        for (const auto& r : replies)
            list.push_back({r.id, r.author, const_cast<char*>(r.name), DAY, const_cast<char*>(r.text)});
        kitty_game_v1_GuildBbsResult result{};
        result.accepted = result.has_board = true;
        result.board.has_opened = true;
        result.board.opened = thread(opened, body);
        result.board.reply_page_index = reply_page;
        result.board.total_replies = total_replies < 0 ? static_cast<int32_t>(replies.size()) : total_replies;
        result.board.replies_count = static_cast<pb_size_t>(list.size());
        result.board.replies = list.data();
        TypedField::get().guild_board(request, result);
    }

    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    struct View { double width, height; bool touch; };
    constexpr View VIEWS[] = {{640, 360, false}, {1280, 720, false}, {568, 320, true}, {844, 390, true}};

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& rect)
    {
        return !rect.empty() && rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() &&
            rect.b() <= outer.b();
    }

    TestState& ui_state() { return static_cast<TestState&>(*UI::get().state); }

    class ProbeGuild : public UIGuild
    {
    public:
        using UIGuild::BoardView;
        using UIGuild::Section;
        using UIGuild::body_field;
        using UIGuild::board_view;
        using UIGuild::button_pressed;
        using UIGuild::content;
        using UIGuild::editing_notice;
        using UIGuild::emblem;
        using UIGuild::emblem_text;
        using UIGuild::notice_input;
        using UIGuild::opened;
        using UIGuild::page_text;
        using UIGuild::post_icon;
        using UIGuild::post_rect;
        using UIGuild::posts;
        using UIGuild::reply_input;
        using UIGuild::section;
        using UIGuild::section_shown;
        using UIGuild::segment_rect;
        using UIGuild::selected_post;
        using UIGuild::show_section;
        using UIGuild::status;
        using UIGuild::title_field;
        using UIGuild::title_input;
        using UIGuild::visible_posts;
        using UIPanel::select_tab;
        using UIPanel::selected_tab;
        using UIPanel::tab_bounds;

        static constexpr size_t MEMBERS_TAB = MEMBERS, BOARD_TAB = BOARD, SETTINGS_TAB = SETTINGS;
        static constexpr Section NOTICE_PART = UIGuild::NOTICE, TITLES_PART = UIGuild::TITLES,
            EMBLEM_PART = UIGuild::EMBLEM, MANAGE_PART = UIGuild::MANAGE;
        static constexpr uint16_t NEW_POST = BT_NEW_POST, PREV = BT_PREV, NEXT = BT_NEXT, BACK = BT_BACK,
            EDIT_POST = BT_EDIT_POST, DELETE_POST = BT_DELETE_POST, SEND_REPLY = BT_REPLY,
            REMOVE_REPLY = BT_DELETE_REPLY, SUBMIT = BT_SUBMIT_POST, CANCEL = BT_CANCEL_POST,
            NOTICE_TOGGLE = BT_POST_NOTICE, ICON = BT_ICON, SAVE_NOTICE = BT_SAVE_NOTICE,
            SAVE_TITLES = BT_SAVE_TITLES, SAVE_EMBLEM = BT_SAVE_EMBLEM, GROW_BUTTON = BT_GROW,
            DISBAND_BUTTON = BT_DISBAND, STEP = BT_EMBLEM;

        bool shown(uint16_t id) const { return buttons.at(id)->is_visible(); }
        bool enabled(uint16_t id) const { return buttons.at(id)->get_state() != Button::DISABLED; }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool tab_shown(size_t tab) const { return !tab_bounds(tab).empty(); }

        void tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, at);
            send_cursor(false, at);
        }
        void press(uint16_t id) { tap(center(area(id))); }
        void open_tab(size_t tab) { tap(center(tab_bounds(tab))); }
    };

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            SocialState::get().clear();
            UI::get().state = std::make_unique<TestState>();
            commands.clear();
            status_lines.clear();
            next_sequence = 1;
            connected = true;
            statusbar_present = false;
            auto& field = TypedField::get();
            field.active_ = true;
            field.owner_ = MEMBER;
            field.guild_.clear();
            viewport(640, 360);
        }
        ~Fixture()
        {
            UI::get().state = std::make_unique<UIStateNull>();
            viewport(800, 600);
        }
    };

    // Opens the panel as the UI's Guild element, so results reach it.
    ProbeGuild& open_panel() { return *UI::get().emplace<ProbeGuild>(); }

    Command edit(pb_size_t kind, std::vector<std::string> text = {}, std::vector<int32_t> values = {})
    {
        return {EDIT, kind, std::move(text), std::move(values)};
    }

    Command bbs(pb_size_t kind, std::vector<int32_t> values, std::vector<std::string> text = {}, bool flag = false)
    {
        return {BBS, kind, std::move(text), std::move(values), flag};
    }

    const std::array<std::string, 5> TITLES_OK{"Boss", "Second", "Third", "Fourth", "Fifth"};
}

TEST_CASE("The leader and jr. masters edit the notice; only the leader manages and grows the guild")
{
    for (int32_t rank = 1; rank <= 5; ++rank)
    {
        CAPTURE(rank);
        const auto g = state(rank);
        CHECK(guild::may_edit_notice(g) == (rank <= 2));
        CHECK(guild::may_manage(g) == (rank == 1));
        CHECK(guild::may_grow(g) == (rank == 1));
    }
    CHECK(guild::may_grow(state(1, 195)));
    CHECK_FALSE(guild::may_grow(state(1, 200)));
    CHECK_FALSE(guild::may_grow(state(1, 255)));
    CHECK_FALSE(guild::may_edit_notice(state(0)));
    CHECK_FALSE(guild::may_edit_notice(state(6)));
}

TEST_CASE("A post's author, the leader and jr. masters moderate it; nobody else does")
{
    Fixture fixture;
    TypedField::get().owner_ = MEMBER;
    for (int32_t rank = 1; rank <= 5; ++rank)
    {
        CAPTURE(rank);
        CHECK(guild::may_moderate(state(rank), MEMBER));
        CHECK(guild::may_moderate(state(rank), LEADER) == (rank <= 2));
        CHECK(guild::may_moderate(state(rank), 0) == (rank <= 2));
    }
    // An owner of zero (no field) never matches an unknown author.
    TypedField::get().owner_ = 0;
    CHECK_FALSE(guild::may_moderate(state(3), 0));
}

TEST_CASE("Settings commands send the EditGuild and DisbandGuild envelopes with their success texts")
{
    Fixture fixture;
    REQUIRE(apply_guild(1, 10));
    CHECK(guild::set_notice("Be nice") == 1);
    CHECK(guild::set_notice("") == 2);
    CHECK(guild::set_titles(TITLES_OK) == 3);
    CHECK(guild::set_emblem({1001, 2, 3004, 5}) == 4);
    CHECK(guild::increase_capacity() == 5);
    CHECK(guild::disband() == 6);
    const std::vector<Command> expected{edit(NOTICE, {"Be nice"}), edit(NOTICE, {""}),
        edit(TITLES, {TITLES_OK.begin(), TITLES_OK.end()}), edit(EMBLEM, {}, {1001, 2, 3004, 5}), edit(GROW),
        Command{DISBAND}};
    CHECK(commands == expected);
    const auto& pending = TypedField::get().guild_;
    CHECK(pending.at(1).accepted == "Updated the guild notice.");
    CHECK(pending.at(3).accepted == "Updated the rank titles.");
    CHECK(pending.at(4).accepted == "Updated the guild emblem.");
    CHECK(pending.at(5).accepted == "The guild now holds 15 members.");
    CHECK(pending.at(6).accepted == "Disbanded the guild.");
    for (const uint64_t id : {1, 3, 4, 5, 6}) CHECK(pending.at(id).refused.empty());

    // Growth never names more than 200.
    REQUIRE(apply_guild(1, 198));
    guild::increase_capacity();
    CHECK(pending.at(7).accepted == "The guild now holds 200 members.");
}

TEST_CASE("Settings outside the wire bounds or the field send nothing")
{
    Fixture fixture;
    CHECK(guild::set_notice(std::string(101, 'a')) == 0);
    CHECK(guild::set_notice("tab\there") == 0);
    CHECK(guild::set_notice(std::string(100, 'a')) == 1);
    for (size_t i = 0; i < 5; ++i)
    {
        CAPTURE(i);
        auto titles = TITLES_OK;
        titles[i] = "";
        CHECK(guild::set_titles(titles) == 0);
        titles[i] = std::string(13, 'x');
        CHECK(guild::set_titles(titles) == 0);
        titles[i] = "line\nbreak";
        CHECK(guild::set_titles(titles) == 0);
    }
    auto boundary = TITLES_OK;
    boundary[0] = "a";
    boundary[4] = std::string(12, 'b');
    CHECK(guild::set_titles(boundary) == 2);
    for (const auto bad : {kitty_game_v1_GuildEmblem{-1, 0, 0, 0}, kitty_game_v1_GuildEmblem{0x10000, 0, 0, 0},
             kitty_game_v1_GuildEmblem{0, 256, 0, 0}, kitty_game_v1_GuildEmblem{0, 0, -1, 0},
             kitty_game_v1_GuildEmblem{0, 0, 0x10000, 0}, kitty_game_v1_GuildEmblem{0, 0, 0, 256}})
        CHECK(guild::set_emblem(bad) == 0);
    CHECK(guild::set_emblem({0xFFFF, 0xFF, 0xFFFF, 0xFF}) == 3);
    CHECK(guild::set_emblem({0, 0, 0, 0}) == 4);
    CHECK(commands.size() == 4);

    // A closed socket sends nothing pending; an inactive field sends nothing at all.
    connected = false;
    CHECK(guild::disband() == 0);
    CHECK(TypedField::get().guild_.size() == 4);
    TypedField::get().active_ = false;
    CHECK(guild::increase_capacity() == 0);
    CHECK(guild::bbs_list(0) == 0);
    CHECK(commands.size() == 5);
}

TEST_CASE("Board commands send each GuildBbsCommand action with its success and refusal texts")
{
    Fixture fixture;
    guild::bbs_list(2);
    guild::bbs_read(0, 1);
    guild::bbs_post("Rules", "Be kind", 1, true);
    guild::bbs_post("Hello", "Hi all", 0, false);
    guild::bbs_edit(11, "Edited", "new body", 2);
    guild::bbs_delete(11);
    guild::bbs_reply(11, "agreed");
    guild::bbs_delete_reply(21, 3);
    const std::vector<Command> expected{bbs(LIST, {2}), bbs(READ, {0, 1}), bbs(POST, {1}, {"Rules", "Be kind"}, true),
        bbs(POST, {0}, {"Hello", "Hi all"}), bbs(REWRITE, {11, 2}, {"Edited", "new body"}), bbs(DELETE_THREAD, {11}),
        bbs(REPLY, {11}, {"agreed"}), bbs(DELETE_REPLY, {21, 3})};
    CHECK(commands == expected);
    const auto& pending = TypedField::get().guild_;
    const std::vector<std::pair<std::string, std::string>> texts{{"", "The guild board could not be loaded."},
        {"", "That thread could not be opened."}, {"Posted the notice.", "The thread could not be posted."},
        {"Posted the thread.", "The thread could not be posted."}, {"Saved the thread.", "The thread could not be saved."},
        {"Deleted the thread.", "The thread could not be deleted."}, {"Posted the reply.", "The reply could not be posted."},
        {"Deleted the reply.", "The reply could not be deleted."}};
    for (size_t i = 0; i < texts.size(); ++i)
    {
        CAPTURE(i);
        CHECK(pending.at(i + 1).accepted == texts[i].first);
        CHECK(pending.at(i + 1).refused == texts[i].second);
    }
}

TEST_CASE("Board commands outside the wire bounds send nothing")
{
    Fixture fixture;
    CHECK(guild::bbs_list(-1) == 0);
    CHECK(guild::bbs_read(-1, 0) == 0);
    CHECK(guild::bbs_read(1, -1) == 0);
    CHECK(guild::bbs_post("", "body", 0, false) == 0);
    CHECK(guild::bbs_post("title", "", 0, false) == 0);
    CHECK(guild::bbs_post(std::string(101, 't'), "body", 0, false) == 0);
    CHECK(guild::bbs_post("title", std::string(2401, 'b'), 0, false) == 0);
    for (const int32_t icon : {-1, 4, 99, 107})
    {
        CAPTURE(icon);
        CHECK(guild::bbs_post("title", "body", icon, false) == 0);
        CHECK(guild::bbs_edit(1, "title", "body", icon) == 0);
    }
    CHECK(guild::bbs_edit(-1, "title", "body", 0) == 0);
    CHECK(guild::bbs_edit(1, "", "body", 0) == 0);
    CHECK(guild::bbs_delete(-1) == 0);
    CHECK(guild::bbs_reply(-1, "text") == 0);
    CHECK(guild::bbs_reply(1, "") == 0);
    CHECK(guild::bbs_reply(1, std::string(101, 'r')) == 0);
    CHECK(guild::bbs_delete_reply(0, 0) == 0);
    CHECK(guild::bbs_delete_reply(1, -1) == 0);
    CHECK(commands.empty());

    // Each upper bound itself is sent.
    CHECK(guild::bbs_post(std::string(100, 't'), std::string(2400, 'b'), 3, false) == 1);
    CHECK(guild::bbs_edit(0, "t", "b", 100) == 2);
    CHECK(guild::bbs_post("t", "b", 106, false) == 3);
    CHECK(guild::bbs_reply(0, std::string(100, 'r')) == 4);
    CHECK(guild::bbs_delete_reply(1, 0) == 5);
    CHECK(guild::bbs_delete(0) == 6);
}

TEST_CASE("Settings results present once, red for a refusal; board results use their own refusal text")
{
    Fixture fixture;
    statusbar_present = true;
    REQUIRE(apply_guild(1));
    auto& field = TypedField::get();
    const auto notice = guild::set_notice("Hi");
    field.guild_result(notice, ACCEPTED);
    const auto grow = guild::increase_capacity();
    field.guild_result(grow, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_CAPACITY_MAXED);
    const auto titles = guild::set_titles(TITLES_OK);
    field.guild_result(titles, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NOT_PERMITTED);
    field.guild_result(titles, ACCEPTED);
    REQUIRE(status_lines.size() == 3);
    CHECK(status_lines[0] == std::make_pair(std::string("Updated the guild notice."), UIChatbar::WHITE));
    CHECK(status_lines[1] == std::make_pair(std::string("The guild cannot grow any larger."), UIChatbar::RED));
    CHECK(status_lines[2] == std::make_pair(std::string("Your guild rank does not allow that."), UIChatbar::RED));

    // A refused board action, or a protocol error on one, reads its own text.
    const auto post = guild::bbs_post("Hi", "There", 0, false);
    kitty_game_v1_GuildBbsResult refused{};
    field.guild_board(post, refused);
    const auto reply = guild::bbs_reply(1, "ok");
    field.guild_result(reply, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_REJECTED);
    REQUIRE(status_lines.size() == 5);
    CHECK(status_lines[3] == std::make_pair(std::string("The thread could not be posted."), UIChatbar::RED));
    CHECK(status_lines[4] == std::make_pair(std::string("The reply could not be posted."), UIChatbar::RED));
    CHECK(field.guild_.empty());
    CHECK_FALSE(SocialState::get().has_board());
}

TEST_CASE("An accepted board result is stored and only a changing action prints a status line")
{
    Fixture fixture;
    statusbar_present = true;
    auto& field = TypedField::get();
    const auto before = SocialState::get().board_revision();
    const auto list = guild::bbs_list(0);
    answer_list(list, 0, 1, {{3, LEADER, "Player", "First", 2, 1}});
    REQUIRE(SocialState::get().has_board());
    CHECK(SocialState::get().board_revision() > before);
    CHECK(status_lines.empty());
    REQUIRE(SocialState::get().board().threads_count == 1);
    CHECK(std::string(SocialState::get().board().threads[0].title) == "First");

    const auto reply = guild::bbs_reply(3, "agreed");
    answer_thread(reply, {3, LEADER, "Player", "First", 1, 1}, "Body", {{21, MEMBER, "Away", "agreed"}});
    REQUIRE(status_lines.size() == 1);
    CHECK(status_lines[0] == std::make_pair(std::string("Posted the reply."), UIChatbar::WHITE));
    CHECK(SocialState::get().board().has_opened);
    CHECK(std::string(SocialState::get().board().replies[0].text) == "agreed");

    // Unknown and repeated replies change nothing; accepted without a board is refused and keeps the last page.
    const auto revision = SocialState::get().board_revision();
    answer_list(reply, 0, 0, {});
    answer_list(99, 0, 0, {});
    CHECK(SocialState::get().board_revision() == revision);
    const auto empty = guild::bbs_list(0);
    kitty_game_v1_GuildBbsResult hollow{};
    hollow.accepted = true;
    field.guild_board(empty, hollow);
    CHECK(SocialState::get().board_revision() == revision);
    CHECK(status_lines.back() == std::make_pair(std::string("The guild board could not be loaded."), UIChatbar::RED));
}

TEST_CASE("The stored board survives other sections and drops when the guild does")
{
    Fixture fixture;
    REQUIRE(apply_guild(3));
    answer_list(guild::bbs_list(0), 0, 0, {});
    REQUIRE(SocialState::get().has_board());
    REQUIRE(apply_guild(2));
    CHECK(SocialState::get().has_board());
    kitty_game_v1_OwnerSocial buddies{};
    buddies.has_buddy_list = true;
    REQUIRE(SocialState::get().apply(buddies));
    CHECK(SocialState::get().has_board());

    const auto revision = SocialState::get().board_revision();
    REQUIRE(leave_guild());
    CHECK_FALSE(SocialState::get().has_board());
    CHECK(SocialState::get().board_revision() > revision);

    answer_list(guild::bbs_list(0), 0, 0, {});
    REQUIRE(SocialState::get().has_board());
    SocialState::get().clear();
    CHECK_FALSE(SocialState::get().has_board());
}

TEST_CASE("Emblem steps wrap within each part and cross mark families; unknown values start at the first")
{
    using guild::EmblemPart;
    const kitty_game_v1_GuildEmblem none{};
    const auto first = guild::step_emblem(none, EmblemPart::BACKGROUND, 0);
    CHECK(first.logo_bg == 1000);
    CHECK(first.logo_bg_color == 1);
    CHECK(first.logo == 2000);
    CHECK(first.logo_color == 1);
    CHECK(guild::step_emblem(none, EmblemPart::BACKGROUND, -1).logo_bg == 1030);
    CHECK(guild::step_emblem({1030, 1, 2000, 1}, EmblemPart::BACKGROUND, 1).logo_bg == 1000);
    CHECK(guild::step_emblem({1000, 16, 2000, 1}, EmblemPart::BACKGROUND_COLOR, 1).logo_bg_color == 1);
    CHECK(guild::step_emblem({1000, 1, 2000, 1}, EmblemPart::MARK_COLOR, -1).logo_color == 16);
    CHECK(guild::step_emblem({1000, 1, 2020, 1}, EmblemPart::MARK, 1).logo == 3000);
    CHECK(guild::step_emblem({1000, 1, 5035, 1}, EmblemPart::MARK, 1).logo == 9000);
    CHECK(guild::step_emblem({1000, 1, 9026, 1}, EmblemPart::MARK, 1).logo == 2000);
    CHECK(guild::step_emblem({1000, 1, 2000, 1}, EmblemPart::MARK, -1).logo == 9026);
    // A step changes only its part.
    const auto stepped = guild::step_emblem({1005, 3, 4002, 7}, EmblemPart::BACKGROUND_COLOR, 2);
    CHECK(stepped.logo_bg == 1005);
    CHECK(stepped.logo_bg_color == 5);
    CHECK(stepped.logo == 4002);
    CHECK(stepped.logo_color == 7);

    CHECK(guild::emblem_label({1005, 3, 4002, 7}, EmblemPart::BACKGROUND) == "Background 6 / 31");
    CHECK(guild::emblem_label({1005, 3, 4002, 7}, EmblemPart::BACKGROUND_COLOR) == "Color 3 / 16");
    CHECK(guild::emblem_label({1005, 3, 4002, 7}, EmblemPart::MARK) == "Pattern 3 / 22");
    CHECK(guild::emblem_label({1005, 3, 9026, 16}, EmblemPart::MARK) == "Etc 27 / 27");
    CHECK(guild::emblem_label({1005, 3, 9026, 16}, EmblemPart::MARK_COLOR) == "Color 16 / 16");
    CHECK(guild::emblem_label(none, EmblemPart::MARK) == "Mark 1 / 113");

    CHECK(std::string(guild::mark_family(2000)) == "Animal");
    CHECK(std::string(guild::mark_family(3006)) == "Plant");
    CHECK(std::string(guild::mark_family(5035)) == "Letter");
    CHECK(guild::mark_family(0) == nullptr);
    CHECK(guild::mark_family(2021) == nullptr);
    CHECK(guild::mark_family(6000) == nullptr);
}

TEST_CASE("Board dates read as UTC days")
{
    CHECK(utc_date(DAY) == "2025-11-28");
    CHECK(utc_date(0) == "1970-01-01");
    CHECK(utc_date(-5) == "1970-01-01");
    CHECK(utc_date(1700000000000) == "2023-11-14");
}

TEST_CASE("Tabs follow the rank: none outside a guild, Members and Board for ranks 3-5, Settings for ranks 1-2")
{
    Fixture fixture;
    {
        auto& panel = open_panel();
        CHECK_FALSE(panel.tab_shown(ProbeGuild::MEMBERS_TAB));
        CHECK_FALSE(panel.tab_shown(ProbeGuild::BOARD_TAB));
        CHECK_FALSE(panel.tab_shown(ProbeGuild::SETTINGS_TAB));
    }
    for (int32_t rank = 1; rank <= 5; ++rank)
    {
        CAPTURE(rank);
        REQUIRE(apply_guild(rank));
        auto& panel = open_panel();
        CHECK(panel.tab_shown(ProbeGuild::MEMBERS_TAB));
        CHECK(panel.tab_shown(ProbeGuild::BOARD_TAB));
        CHECK(panel.tab_shown(ProbeGuild::SETTINGS_TAB) == (rank <= 2));
    }

    // Losing the rank or the guild while on a hidden tab returns to Members.
    REQUIRE(apply_guild(2));
    auto& panel = open_panel();
    panel.open_tab(ProbeGuild::SETTINGS_TAB);
    REQUIRE(panel.selected_tab() == ProbeGuild::SETTINGS_TAB);
    REQUIRE(apply_guild(3));
    panel.update();
    CHECK(panel.selected_tab() == ProbeGuild::MEMBERS_TAB);
    panel.open_tab(ProbeGuild::BOARD_TAB);
    REQUIRE(panel.selected_tab() == ProbeGuild::BOARD_TAB);
    REQUIRE(leave_guild());
    panel.update();
    CHECK(panel.selected_tab() == ProbeGuild::MEMBERS_TAB);
    CHECK_FALSE(panel.tab_shown(ProbeGuild::BOARD_TAB));
}

TEST_CASE("A jr. master's settings are the notice alone; the leader's add titles, emblem and guild")
{
    Fixture fixture;
    REQUIRE(apply_guild(2, 10, {}, "Hello there"));
    auto& junior = open_panel();
    junior.open_tab(ProbeGuild::SETTINGS_TAB);
    CHECK(junior.section() == ProbeGuild::NOTICE_PART);
    CHECK(junior.segment_rect(ProbeGuild::NOTICE_PART).empty());
    for (const auto section : {ProbeGuild::TITLES_PART, ProbeGuild::EMBLEM_PART, ProbeGuild::MANAGE_PART})
    {
        CHECK_FALSE(junior.section_shown(section));
        junior.show_section(section);
        CHECK(junior.section() == ProbeGuild::NOTICE_PART);
    }
    CHECK(junior.notice_input().text() == "Hello there");
    CHECK(junior.shown(ProbeGuild::SAVE_NOTICE));
    for (const auto id : {ProbeGuild::SAVE_TITLES, ProbeGuild::SAVE_EMBLEM, ProbeGuild::GROW_BUTTON,
             ProbeGuild::DISBAND_BUTTON})
    {
        CHECK_FALSE(junior.shown(id));
        junior.button_pressed(id);
    }
    CHECK(commands.size() == 0);

    REQUIRE(apply_guild(1));
    auto& leader = open_panel();
    leader.open_tab(ProbeGuild::SETTINGS_TAB);
    for (const auto section : {ProbeGuild::NOTICE_PART, ProbeGuild::TITLES_PART, ProbeGuild::EMBLEM_PART, ProbeGuild::MANAGE_PART})
    {
        CAPTURE(section);
        CHECK(leader.section_shown(section));
        leader.tap(center(leader.segment_rect(section)));
        CHECK(leader.section() == section);
    }
}

TEST_CASE("Save Notice sends the trimmed notice, including an empty one, and shows the reply")
{
    Fixture fixture;
    REQUIRE(apply_guild(2));
    auto& panel = open_panel();
    panel.open_tab(ProbeGuild::SETTINGS_TAB);
    panel.notice_input().set_text("  Raid at 8  ");
    panel.press(ProbeGuild::SAVE_NOTICE);
    panel.notice_input().set_text("   ");
    panel.press(ProbeGuild::SAVE_NOTICE);
    CHECK(commands == std::vector<Command>{edit(NOTICE, {"Raid at 8"}), edit(NOTICE, {""})});
    CHECK(panel.status() == "Sending...");
    TypedField::get().guild_result(1, ACCEPTED);
    CHECK(panel.status() == "Updated the guild notice.");
    TypedField::get().guild_result(2, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NOT_PERMITTED);
    CHECK(panel.status() == "Your guild rank does not allow that.");
}

TEST_CASE("Titles start from the guild, need 4-12 characters each, and save all five trimmed")
{
    Fixture fixture;
    REQUIRE(apply_guild(1));
    auto& panel = open_panel();
    panel.open_tab(ProbeGuild::SETTINGS_TAB);
    panel.show_section(ProbeGuild::TITLES_PART);
    CHECK(panel.title_input(0).text() == "Master");
    CHECK(panel.title_input(4).text() == "Recruit");
    REQUIRE(panel.shown(ProbeGuild::SAVE_TITLES));

    // "Member" is kept; a three-character title is refused locally.
    panel.title_input(0).set_text(" Boss ");
    panel.title_input(2).set_text("Abc");
    panel.press(ProbeGuild::SAVE_TITLES);
    CHECK(commands.empty());
    CHECK(panel.status() == "Rank titles are 4 to 12 characters.");
    panel.title_input(2).set_text("Elder");
    panel.press(ProbeGuild::SAVE_TITLES);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == edit(TITLES, {"Boss", "Jr. Master", "Elder", "Member", "Recruit"}));
    panel.title_input(4).set_text("");
    panel.press(ProbeGuild::SAVE_TITLES);
    CHECK(commands.size() == 1);
}

TEST_CASE("The emblem editor steps each part from the guild's emblem and saves the draft")
{
    Fixture fixture;
    REQUIRE(apply_guild(1, 10, {1001, 2, 3004, 5}));
    auto& panel = open_panel();
    panel.open_tab(ProbeGuild::SETTINGS_TAB);
    panel.show_section(ProbeGuild::EMBLEM_PART);
    CHECK(panel.emblem().logo_bg == 1001);
    CHECK(panel.emblem_text(0) == "Background 2 / 31");
    CHECK(panel.emblem_text(2) == "Plant 5 / 7");
    for (uint16_t i = 0; i < 8; ++i) CHECK(panel.shown(ProbeGuild::STEP + i));

    panel.press(ProbeGuild::STEP + 1);     // Background forward.
    panel.press(ProbeGuild::STEP + 2);     // Background color back.
    panel.press(ProbeGuild::STEP + 5);     // Mark forward.
    panel.press(ProbeGuild::STEP + 5);
    panel.press(ProbeGuild::STEP + 5);     // Plant 7 is the last; the next is Pattern 1.
    panel.press(ProbeGuild::STEP + 7);     // Mark color forward.
    CHECK(panel.emblem().logo_bg == 1002);
    CHECK(panel.emblem().logo_bg_color == 1);
    CHECK(panel.emblem().logo == 4000);
    CHECK(panel.emblem().logo_color == 6);
    CHECK(panel.emblem_text(2) == "Pattern 1 / 22");
    CHECK(commands.empty());
    panel.press(ProbeGuild::SAVE_EMBLEM);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == edit(EMBLEM, {}, {1002, 1, 4000, 6}));

    // A guild without an emblem starts at the first of each part.
    REQUIRE(apply_guild(1));
    auto& fresh = open_panel();
    fresh.open_tab(ProbeGuild::SETTINGS_TAB);
    fresh.show_section(ProbeGuild::EMBLEM_PART);
    CHECK(fresh.emblem().logo_bg == 1000);
    CHECK(fresh.emblem().logo == 2000);
}

TEST_CASE("Add 5 Slots grows the guild until 200; Disband asks first and only Disband sends")
{
    Fixture fixture;
    REQUIRE(apply_guild(1, 195));
    auto& panel = open_panel();
    panel.open_tab(ProbeGuild::SETTINGS_TAB);
    panel.show_section(ProbeGuild::MANAGE_PART);
    REQUIRE(panel.shown(ProbeGuild::GROW_BUTTON));
    CHECK(panel.enabled(ProbeGuild::GROW_BUTTON));
    panel.press(ProbeGuild::GROW_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == edit(GROW));
    CHECK(TypedField::get().guild_.at(1).accepted == "The guild now holds 200 members.");

    REQUIRE(apply_guild(1, 200));
    panel.update();
    CHECK_FALSE(panel.enabled(ProbeGuild::GROW_BUTTON));
    panel.press(ProbeGuild::GROW_BUTTON);
    panel.button_pressed(ProbeGuild::GROW_BUTTON);
    CHECK(commands.size() == 1);

    panel.press(ProbeGuild::DISBAND_BUTTON);
    auto dialog = UI::get().get_element<UIYesNo>();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Disband Kitties? This deletes the guild and its board.");
    dialog->send_key(0, true, true);
    CHECK(commands.size() == 1);
    ui_state().elements[UIElement::NOTICE].reset();
    panel.press(ProbeGuild::DISBAND_BUTTON);
    UI::get().get_element<UIYesNo>()->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == Command{DISBAND});
}

TEST_CASE("Opening the board lists its first page; a list result shows the notice first and the pager")
{
    Fixture fixture;
    REQUIRE(apply_guild(3));
    auto& panel = open_panel();
    panel.open_tab(ProbeGuild::BOARD_TAB);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == bbs(LIST, {0}));
    CHECK(panel.posts().empty());
    CHECK(panel.status() == "Sending...");

    answer_list(1, 0, 12, {{1, LEADER, "Player", "First", 2, 1}, {2, MEMBER, "", "Second", 1, 104}},
        ThreadSpec{0, JUNIOR, "Friend", "Rules", 0, 0});
    panel.update();
    CHECK(panel.board_view() == ProbeGuild::BoardView::LIST);
    REQUIRE(panel.posts().size() == 3);
    CHECK(panel.posts()[0].notice);
    CHECK(panel.posts()[0].title == "Rules");
    CHECK(panel.posts()[0].detail == "Notice - Friend - 2025-11-28 - 0 replies");
    CHECK(panel.posts()[1].detail == "Player - 2025-11-28 - 2 replies");
    CHECK(panel.posts()[2].detail == "Unknown - 2025-11-28 - 1 reply");
    CHECK(panel.posts()[2].icon == 104);
    CHECK(panel.page_text() == "Page 1 / 2");
    CHECK(panel.status() == "3 online");
    CHECK(panel.shown(ProbeGuild::NEW_POST));
    CHECK_FALSE(panel.enabled(ProbeGuild::PREV));
    CHECK(panel.enabled(ProbeGuild::NEXT));
    panel.press(ProbeGuild::PREV);
    CHECK(commands.size() == 1);
    panel.press(ProbeGuild::NEXT);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == bbs(LIST, {1}));

    // The last page disables Next; an empty board says so.
    answer_list(2, 1, 12, {{11, LEADER, "Player", "Eleventh", 0, 0}});
    panel.update();
    CHECK(panel.page_text() == "Page 2 / 2");
    CHECK(panel.enabled(ProbeGuild::PREV));
    CHECK_FALSE(panel.enabled(ProbeGuild::NEXT));
    answer_list(guild::bbs_list(0), 0, 0, {});
    panel.update();
    CHECK(panel.posts().empty());
    CHECK(panel.page_text() == "Page 1 / 1");
}

TEST_CASE("A tapped thread opens with its replies; moderation follows the author and the rank")
{
    Fixture fixture;
    viewport(1280, 720);
    REQUIRE(apply_guild(3));
    auto& panel = open_panel();
    panel.open_tab(ProbeGuild::BOARD_TAB);
    answer_list(1, 0, 2, {{5, LEADER, "Player", "Leader's", 1, 0}, {6, MEMBER, "Away", "Mine", 0, 2}});
    panel.update();
    panel.tap(center(panel.post_rect(0)));
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == bbs(READ, {5, 0}));

    // Another member's thread: no Edit or Delete; only the viewer's own reply can be deleted.
    answer_thread(2, {5, LEADER, "Player", "Leader's", 2, 0}, "Hello guild",
        {{31, LEADER, "Player", "first"}, {32, MEMBER, "Away", "mine"}});
    panel.update();
    REQUIRE(panel.board_view() == ProbeGuild::BoardView::THREAD);
    CHECK(panel.opened().id == 5);
    CHECK(panel.opened().detail == "Player - 2025-11-28");
    REQUIRE(panel.posts().size() == 2);
    CHECK(panel.posts()[1].title == "Away - 2025-11-28");
    CHECK(panel.posts()[1].detail == "mine");
    CHECK_FALSE(panel.shown(ProbeGuild::EDIT_POST));
    CHECK_FALSE(panel.shown(ProbeGuild::DELETE_POST));
    CHECK(panel.shown(ProbeGuild::SEND_REPLY));
    CHECK(panel.shown(ProbeGuild::BACK));
    CHECK_FALSE(panel.shown(ProbeGuild::PREV));
    panel.tap(center(panel.post_rect(0)));
    CHECK(panel.selected_post() == 0);
    CHECK_FALSE(panel.shown(ProbeGuild::REMOVE_REPLY));
    panel.button_pressed(ProbeGuild::REMOVE_REPLY);
    panel.button_pressed(ProbeGuild::EDIT_POST);
    panel.button_pressed(ProbeGuild::DELETE_POST);
    CHECK(commands.size() == 2);
    CHECK(panel.board_view() == ProbeGuild::BoardView::THREAD);
    panel.tap(center(panel.post_rect(1)));
    REQUIRE(panel.shown(ProbeGuild::REMOVE_REPLY));
    CHECK(inside(panel.post_rect(1), panel.area(ProbeGuild::REMOVE_REPLY)));
    panel.press(ProbeGuild::REMOVE_REPLY);
    REQUIRE(commands.size() == 3);
    CHECK(commands[2] == bbs(DELETE_REPLY, {32, 0}));

    // The viewer's own thread can be edited and deleted; Delete asks first.
    answer_thread(3, {6, MEMBER, "Away", "Mine", 0, 2}, "Body", {});
    panel.update();
    CHECK(panel.shown(ProbeGuild::EDIT_POST));
    REQUIRE(panel.shown(ProbeGuild::DELETE_POST));
    panel.press(ProbeGuild::DELETE_POST);
    auto dialog = UI::get().get_element<UIYesNo>();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Delete the thread \"Mine\"?");
    dialog->send_key(0, true, true);
    CHECK(commands.size() == 3);
    ui_state().elements[UIElement::NOTICE].reset();
    panel.press(ProbeGuild::DELETE_POST);
    UI::get().get_element<UIYesNo>()->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 4);
    CHECK(commands[3] == bbs(DELETE_THREAD, {6}));
    answer_list(4, 0, 1, {{5, LEADER, "Player", "Leader's", 2, 0}});
    panel.update();
    CHECK(panel.board_view() == ProbeGuild::BoardView::LIST);

    // A jr. master moderates every thread and reply.
    REQUIRE(apply_guild(2));
    panel.update();
    answer_thread(guild::bbs_read(5, 0), {5, LEADER, "Player", "Leader's", 1, 0}, "Hi", {{31, LEADER, "Player", "x"}});
    panel.update();
    CHECK(panel.shown(ProbeGuild::EDIT_POST));
    CHECK(panel.shown(ProbeGuild::DELETE_POST));
    panel.tap(center(panel.post_rect(0)));
    CHECK(panel.shown(ProbeGuild::REMOVE_REPLY));
}

TEST_CASE("Reply sends the trimmed text and clears it; Back and reply pages request the board")
{
    Fixture fixture;
    REQUIRE(apply_guild(4));
    auto& panel = open_panel();
    panel.open_tab(ProbeGuild::BOARD_TAB);
    answer_list(1, 1, 15, {{12, LEADER, "Player", "Twelfth", 0, 0}});
    panel.update();
    answer_thread(guild::bbs_read(12, 0), {12, LEADER, "Player", "Twelfth", 70, 0}, "Long", {{1, LEADER, "Player", "a"}},
        1, 70);
    panel.update();
    CHECK(panel.page_text() == "Page 2 / 2");
    REQUIRE(panel.shown(ProbeGuild::PREV));
    CHECK_FALSE(panel.enabled(ProbeGuild::NEXT));

    panel.press(ProbeGuild::SEND_REPLY);
    CHECK(panel.status() == "Enter a reply.");
    panel.reply_input().set_text("  nice  ");
    panel.press(ProbeGuild::SEND_REPLY);
    CHECK(panel.reply_input().text().empty());
    panel.press(ProbeGuild::PREV);
    panel.press(ProbeGuild::BACK);
    const std::vector<Command> tail{bbs(REPLY, {12}, {"nice"}), bbs(READ, {12, 0}), bbs(LIST, {1})};
    REQUIRE(commands.size() == 5);
    CHECK(std::vector<Command>(commands.begin() + 2, commands.end()) == tail);

    // An unsent reply says so.
    connected = false;
    panel.reply_input().set_text("again");
    panel.press(ProbeGuild::SEND_REPLY);
    CHECK(panel.status() == "The guild command could not be sent.");
}

TEST_CASE("New Post composes with an icon; only ranks 1-2 may post the notice; Cancel returns")
{
    Fixture fixture;
    for (int32_t rank = 1; rank <= 5; ++rank)
    {
        CAPTURE(rank);
        commands.clear();
        next_sequence = 1;
        TypedField::get().guild_.clear();
        REQUIRE(apply_guild(rank));
        auto& panel = open_panel();
        panel.open_tab(ProbeGuild::BOARD_TAB);
        answer_list(1, 0, 0, {});
        panel.update();
        panel.press(ProbeGuild::NEW_POST);
        REQUIRE(panel.board_view() == ProbeGuild::BoardView::COMPOSE);
        CHECK(panel.title_field().text().empty());
        CHECK(panel.post_icon() == 0);
        CHECK(panel.shown(ProbeGuild::NOTICE_TOGGLE) == (rank <= 2));
        for (uint16_t i = 0; i < 3; ++i) CHECK(panel.shown(ProbeGuild::ICON + i));
        panel.press(ProbeGuild::ICON + 2);
        CHECK(panel.post_icon() == 2);
        panel.press(ProbeGuild::NOTICE_TOGGLE);
        panel.button_pressed(ProbeGuild::NOTICE_TOGGLE);
        if (rank <= 2) panel.press(ProbeGuild::NOTICE_TOGGLE);
        CHECK(panel.editing_notice() == (rank <= 2));

        panel.press(ProbeGuild::SUBMIT);
        CHECK(panel.status() == "Enter a title.");
        panel.title_field().set_text(" Hello ");
        panel.press(ProbeGuild::SUBMIT);
        CHECK(panel.status() == "Enter a message.");
        panel.body_field().set_text(" Long message ");
        panel.press(ProbeGuild::SUBMIT);
        REQUIRE(commands.size() == 2);
        CHECK(commands[1] == bbs(POST, {2}, {"Hello", "Long message"}, rank <= 2));

        // A refusal keeps the draft; Cancel returns to the list.
        TypedField::get().guild_board(2, {});
        CHECK(panel.board_view() == ProbeGuild::BoardView::COMPOSE);
        CHECK(panel.status() == "The thread could not be posted.");
        CHECK(panel.title_field().text() == " Hello ");
        panel.press(ProbeGuild::CANCEL);
        CHECK(panel.board_view() == ProbeGuild::BoardView::LIST);
    }
}

TEST_CASE("Edit prefills the opened thread, keeps its icon, sends Save and returns to it")
{
    Fixture fixture;
    REQUIRE(apply_guild(5));
    auto& panel = open_panel();
    panel.open_tab(ProbeGuild::BOARD_TAB);
    answer_thread(1, {9, MEMBER, "Away", "Old title", 0, 103}, "Old body", {});
    panel.update();
    panel.press(ProbeGuild::EDIT_POST);
    REQUIRE(panel.board_view() == ProbeGuild::BoardView::COMPOSE);
    CHECK(panel.title_field().text() == "Old title");
    CHECK(panel.body_field().text() == "Old body");
    CHECK(panel.post_icon() == 103);
    CHECK_FALSE(panel.shown(ProbeGuild::NOTICE_TOGGLE));
    panel.press(ProbeGuild::CANCEL);
    CHECK(panel.board_view() == ProbeGuild::BoardView::THREAD);

    panel.press(ProbeGuild::EDIT_POST);
    panel.title_field().set_text("New title");
    panel.press(ProbeGuild::SUBMIT);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == bbs(REWRITE, {9, 103}, {"New title", "Old body"}));
    answer_thread(2, {9, MEMBER, "Away", "New title", 0, 103}, "Old body", {});
    panel.update();
    CHECK(panel.board_view() == ProbeGuild::BoardView::THREAD);
    CHECK(panel.opened().title == "New title");
    CHECK(panel.status() == "Saved the thread.");
}

TEST_CASE("Board and settings controls fit the content as 44 px targets at desktop and phone sizes")
{
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        Fixture fixture;
        viewport(view.width, view.height, view.touch);
        REQUIRE(apply_guild(1));
        auto& panel = open_panel();
        const auto content = panel.content();
        const int16_t target = Constants::ui_pixels(44);
        const auto fits = [&](uint16_t id) {
            CAPTURE(id);
            REQUIRE(panel.shown(id));
            CHECK(inside(content, panel.area(id)));
            CHECK(panel.area(id).height() >= target);
        };

        panel.open_tab(ProbeGuild::BOARD_TAB);
        std::vector<ThreadSpec> many;
        for (int32_t i = 1; i <= 10; ++i) many.push_back({i, LEADER, "Player", "Thread", 0, 0});
        answer_list(1, 0, 30, many);
        panel.update();
        CHECK(panel.visible_posts() < panel.posts().size());
        for (size_t slot = 0; slot < panel.visible_posts(); ++slot) CHECK(inside(content, panel.post_rect(slot)));
        for (const auto id : {ProbeGuild::NEW_POST, ProbeGuild::PREV, ProbeGuild::NEXT}) fits(id);
        for (int i = 0; i < 20; ++i) panel.send_scroll(-1);
        CHECK(panel.posts().size() - panel.visible_posts() > 0);

        answer_thread(guild::bbs_read(1, 0), {1, MEMBER, "Away", "Thread", 0, 0}, "Body", {{1, MEMBER, "Away", "r"}});
        panel.update();
        for (const auto id : {ProbeGuild::EDIT_POST, ProbeGuild::DELETE_POST, ProbeGuild::SEND_REPLY, ProbeGuild::BACK})
            fits(id);
        CHECK(inside(content, panel.reply_input().box));
        CHECK(panel.reply_input().box.r() < panel.area(ProbeGuild::SEND_REPLY).l());
        CHECK(panel.area(ProbeGuild::SEND_REPLY).r() < panel.area(ProbeGuild::BACK).l());

        panel.press(ProbeGuild::EDIT_POST);
        for (const auto id : {ProbeGuild::SUBMIT, ProbeGuild::CANCEL, ProbeGuild::ICON}) fits(id);
        CHECK(inside(content, panel.title_field().box));
        CHECK(inside(content, panel.body_field().box));
        CHECK(panel.title_field().box.b() < panel.body_field().box.t());

        panel.open_tab(ProbeGuild::SETTINGS_TAB);
        fits(ProbeGuild::SAVE_NOTICE);
        CHECK(inside(content, panel.notice_input().box));
        panel.show_section(ProbeGuild::TITLES_PART);
        fits(ProbeGuild::SAVE_TITLES);
        for (size_t i = 0; i < 5; ++i) CHECK(inside(content, panel.title_input(i).box));
        panel.show_section(ProbeGuild::EMBLEM_PART);
        for (uint16_t i = 0; i < 8; ++i) fits(ProbeGuild::STEP + i);
        fits(ProbeGuild::SAVE_EMBLEM);
        panel.show_section(ProbeGuild::MANAGE_PART);
        fits(ProbeGuild::GROW_BUTTON);
        fits(ProbeGuild::DISBAND_BUTTON);
    }
}

namespace
{
    class ProbeRanking : public UIGuildRanking
    {
    public:
        using UIGuildRanking::guild_list;
        using UIGuildRanking::guilds;
        using UIPanel::body;

        bool drew(const std::string& text) const
        {
            test_support::drawn_text.clear();
            draw(1.0f);
            return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
        }
    };

    ProbeRanking* ranking_window()
    {
        auto element = UI::get().get_element<UIGuildRanking>();
        return element ? static_cast<ProbeRanking*>(element.get()) : nullptr;
    }

    // Presents a ranking board built from temporaries as TypedField does.
    void show_ranking(std::vector<kitty_game_v1_GuildRanking> guilds, int32_t npc = 9040004)
    {
        kitty_game_v1_GuildRankingShown shown{npc, static_cast<pb_size_t>(guilds.size()), guilds.data()};
        TypedField::get().guild_ranking_shown(shown);
    }

    kitty_game_v1_GuildRanking ranked(const char* name, int32_t points, kitty_game_v1_GuildEmblem emblem = {})
    {
        return {const_cast<char*>(name), points, true, emblem};
    }
}

TEST_CASE("Guild notices name the member who joined, left or was expelled, and the disbanding")
{
    using K = kitty_game_v1_GuildNoticeKind;
    CHECK(guild::notice_text(kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_JOINED, "Friend") == "Friend has joined the guild.");
    CHECK(guild::notice_text(kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_LEFT, "Friend") == "Friend has left the guild.");
    CHECK(guild::notice_text(kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_EXPELLED, "Away") ==
        "Away has been expelled from the guild.");
    CHECK(guild::notice_text(kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_INVITE_DECLINED, "Carol") ==
        "Carol declined your guild invitation.");
    CHECK(guild::notice_text(kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_DISBANDED, "Player") ==
        "The guild has been disbanded.");
    CHECK(guild::notice_text(kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_DISBANDED, "") == "The guild has been disbanded.");

    // A named notice without its name, and unknown kinds, say nothing.
    for (const auto kind : {kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_JOINED, kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_LEFT,
             kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_EXPELLED, kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_INVITE_DECLINED})
        CHECK(guild::notice_text(kind, "").empty());
    CHECK(guild::notice_text(kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_UNSPECIFIED, "Friend").empty());
    CHECK(guild::notice_text(static_cast<K>(99), "Friend").empty());
}

TEST_CASE("A guild notice prints one white chat line, nameless and unknown notices print nothing")
{
    Fixture fixture;
    statusbar_present = true;
    TypedField::get().guild_notice({kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_JOINED, const_cast<char*>("Friend")});
    TypedField::get().guild_notice({kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_EXPELLED, nullptr});
    TypedField::get().guild_notice({kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_UNSPECIFIED, const_cast<char*>("Friend")});
    TypedField::get().guild_notice({kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_DISBANDED, nullptr});
    using Lines = std::vector<std::pair<std::string, UIChatbar::LineType>>;
    CHECK(status_lines == Lines{{"Friend has joined the guild.", UIChatbar::WHITE},
        {"The guild has been disbanded.", UIChatbar::WHITE}});

    // Without a status bar nothing is shown and nothing fails.
    statusbar_present = false;
    status_lines.clear();
    TypedField::get().guild_notice({kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_LEFT, const_cast<char*>("Friend")});
    CHECK(status_lines.empty());
}

TEST_CASE("The ranking board keeps the wire order and leaves out nameless guilds")
{
    kitty_game_v1_GuildRanking list[] = {ranked("Kitties", 900, {1001, 2, 3004, 5}), ranked(nullptr, 50), ranked("", 40),
        ranked("Second", 10)};
    const kitty_game_v1_GuildRankingShown shown{9040004, 4, list};
    const auto guilds = guild::ranking(shown);
    REQUIRE(guilds.size() == 2);
    CHECK(guilds[0].name == "Kitties");
    CHECK(guilds[0].points == 900);
    CHECK(guilds[0].emblem.logo_bg == 1001);
    CHECK(guilds[0].emblem.logo_color == 5);
    CHECK(guilds[1].name == "Second");
    CHECK(guilds[1].points == 10);
    CHECK(guild::ranking({9040008, 0, nullptr}).empty());
}

TEST_CASE("GuildRankingShown opens the board with each guild's place, name and points, and replaces it")
{
    Fixture fixture;
    viewport(1280, 720);
    show_ranking({ranked("Kitties", 900, {1001, 2, 3004, 5}), ranked("Second", 1), ranked("Third", 0)});
    auto* board = ranking_window();
    REQUIRE(board);
    CHECK(board->is_active());
    board->update();
    REQUIRE(board->guilds().size() == 3);
    CHECK(board->guild_list().size() == 3);
    CHECK(board->drew("#1"));
    CHECK(board->drew("Kitties"));
    CHECK(board->drew("900 points"));
    CHECK(board->drew("1 point"));
    CHECK(board->drew("0 points"));
    CHECK_FALSE(board->drew("No guilds are ranked yet."));
    // Nothing is sent: the board is read-only.
    CHECK(commands.empty());

    // A later board replaces the earlier one.
    show_ranking({ranked("Fresh", 5)});
    board = ranking_window();
    REQUIRE(board);
    board->update();
    REQUIRE(board->guilds().size() == 1);
    CHECK(board->guilds()[0].name == "Fresh");
}

TEST_CASE("An empty or nameless ranking board shows its empty state")
{
    Fixture fixture;
    show_ranking({});
    auto* board = ranking_window();
    REQUIRE(board);
    board->update();
    CHECK(board->guilds().empty());
    CHECK(board->drew("No guilds are ranked yet."));

    show_ranking({ranked(nullptr, 9)});
    board = ranking_window();
    REQUIRE(board);
    board->update();
    CHECK(board->guilds().empty());
    CHECK(board->drew("No guilds are ranked yet."));
}

TEST_CASE("Ranking rows and icon wells fit the board as 44 px targets at desktop and phone sizes")
{
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        Fixture fixture;
        viewport(view.width, view.height, view.touch);
        std::vector<kitty_game_v1_GuildRanking> many;
        for (int i = 0; i < 50; ++i) many.push_back(ranked("Guild", 50 - i));
        show_ranking(many);
        auto* board = ranking_window();
        REQUIRE(board);
        board->update();
        const auto& list = board->guild_list();
        REQUIRE(list.visible() > 0);
        CHECK(list.visible() < 50);
        for (size_t i = list.first(); i < list.first() + list.visible(); ++i)
        {
            CAPTURE(i);
            CHECK(inside(board->body(), list.row_bounds(i)));
            CHECK(list.row_bounds(i).height() >= Constants::ui_pixels(44));
            CHECK(inside(list.row_bounds(i), list.icon_bounds(i)));
        }
        CHECK(list.icon_bounds(list.first() + list.visible()).empty());
    }
}

TEST_CASE("A default guild mark is empty and drawing into any rectangle is harmless")
{
    CHECK(GuildMark().empty()); // guild_mark_assets_test checks emblems against the real art.
    GuildMark({1001, 2, 3004, 5}).draw({0, 17, 0, 17});
    GuildMark({1001, 2, 3004, 5}).draw({});
}

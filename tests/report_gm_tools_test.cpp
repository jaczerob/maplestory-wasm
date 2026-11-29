#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"

// Tests arm the typed field, swap the UI state and read pending commands directly.
#define private public
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIGmTools.h"
#include "client/IO/UITypes/UIReport.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Net/GmTools.h"
#include "client/Net/Report.h"
#include "client/Net/TypedField.h"
#undef private

using namespace jrc;
using game::TypedField;

namespace
{
    // One sent command, with its strings copied before the caller's buffers go away.
    struct Sent
    {
        pb_size_t body = 0;
        std::string name, text;
        uint32_t reason = 0;
        bool chat_log = false;
        kitty_game_v1_AdminChatScope scope{};
        kitty_game_v1_ServerMessageStyle style{};
    };

    std::vector<Sent> commands;
    std::vector<std::pair<std::string, UIChatbar::LineType>> status_lines;
    uint64_t next_sequence = 1;
    // False makes the session refuse every send, as a closed socket does.
    bool connected = true;

    constexpr pb_size_t REPORT = kitty_game_v1_ClientEnvelope_report_player_tag;
    constexpr pb_size_t RUN = kitty_game_v1_ClientEnvelope_run_admin_command_tag;
    constexpr pb_size_t NOTICE = kitty_game_v1_ClientEnvelope_send_admin_chat_tag;

    std::string str(const char* text) { return text ? text : ""; }

    // Keeps the elements it is given; the status bar is an inert stand-in whose send_chatline the test records.
    class TestState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override
        {
            if (type == UIElement::STATUSBAR)
            {
                alignas(UIStatusbar) static unsigned char storage[sizeof(UIStatusbar)];
                return reinterpret_cast<UIStatusbar*>(storage);
            }
            return elements[type].get();
        }

    public:
        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };
}

namespace jrc::game
{
    TypedField& TypedField::get()
    {
        static TypedField field;
        return field;
    }

    uint64_t TypedField::send(ClientEnvelope& cmd)
    {
        Sent sent;
        sent.body = cmd.which_body;
        switch (cmd.which_body) {
        case REPORT:
            sent.name = str(cmd.body.report_player.character_name);
            sent.reason = cmd.body.report_player.reason;
            sent.text = str(cmd.body.report_player.description);
            sent.chat_log = cmd.body.report_player.chat_log != nullptr;
            break;
        case RUN: sent.text = str(cmd.body.run_admin_command.text); break;
        case NOTICE:
            sent.scope = cmd.body.send_admin_chat.scope;
            sent.style = cmd.body.send_admin_chat.style;
            sent.text = str(cmd.body.send_admin_chat.text);
            break;
        default: break;
        }
        commands.push_back(sent);
        return connected ? next_sequence++ : 0;
    }
}

namespace jrc
{
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    const std::string& ItemData::get_name() const { return name; }
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
    void UIStatusbar::send_chatline(const std::string& line, UIChatbar::LineType type) { status_lines.emplace_back(line, type); }
}

namespace
{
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

    TypedField& field() { return TypedField::get(); }

    // Shared probe helpers for a window's buttons.
    template <class Window>
    struct Probe : Window
    {
        using Window::Window;

        bool shown(uint16_t id) const { return this->buttons.at(id)->is_active(); }
        bool enabled(uint16_t id) const { return this->buttons.at(id)->get_state() != Button::DISABLED; }
        Rectangle<int16_t> area(uint16_t id) const { return this->buttons.at(id)->bounds(this->position); }
        const std::string& label(uint16_t id) const { return static_cast<PanelButton&>(*this->buttons.at(id)).label.get_text(); }
        bool primary(uint16_t id) const
        {
            return static_cast<PanelButton&>(*this->buttons.at(id)).variant == PanelButton::PRIMARY;
        }
        std::vector<uint16_t> shown_buttons() const
        {
            std::vector<uint16_t> ids;
            for (const auto& [id, button] : this->buttons)
                if (button->is_active()) ids.push_back(id);
            return ids;
        }

        void tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            this->send_cursor(true, at);
            this->send_cursor(false, at);
        }
        void press(uint16_t id) { tap(center(area(id))); }
    };

    class ProbeReport : public Probe<UIReport>
    {
    public:
        using Probe::Probe;
        using UIReport::content;
        using UIReport::description_box;
        using UIReport::frame;
        using UIReport::pending;
        using UIReport::reasons;
        using UIReport::refusal;
        using UIReport::status;
        using UIReport::status_area;
        using UIReport::type_description;
        static constexpr uint16_t SEND_ID = SEND, CANCEL_ID = CANCEL, CLOSE_ID = CLOSE;
        uint16_t reason_id(size_t index) const { return reasons().id(index); }
    };

    class ProbeGm : public Probe<UIGmTools>
    {
    public:
        using Probe::Probe;
        using UIGmTools::arguments_box;
        using UIGmTools::audience;
        using UIGmTools::command_grid;
        using UIGmTools::content;
        using UIGmTools::notice_box;
        using UIGmTools::pending;
        using UIGmTools::refusal;
        using UIGmTools::select_tab;
        using UIGmTools::selected_tab;
        using UIGmTools::status;
        using UIGmTools::status_area;
        using UIGmTools::style_grid;
        using UIGmTools::type_arguments;
        using UIGmTools::type_notice;
        using UIGmTools::usage;
        static constexpr uint16_t RUN_ID = BT_RUN, SEND_ID = BT_SEND;
        uint16_t command_id(size_t index) const { return command_grid().id(index); }
        uint16_t style_id(size_t index) const { return style_grid().id(index); }
        size_t command_index(const std::string& name) const
        {
            for (size_t i = 0; i < gm_tools::COMMANDS.size(); ++i)
                if (name == gm_tools::COMMANDS[i].name) return i;
            FAIL("unknown command " << name);
            return 0;
        }
        void choose(const std::string& name) { press(command_id(command_index(name))); }
    };

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            UI::get().state = std::make_unique<TestState>();
            commands.clear();
            status_lines.clear();
            next_sequence = 1;
            connected = true;
            field() = TypedField{};
            field().active_ = true;
            field().gm_level_ = 3;
            viewport(640, 360);
        }
        ~Fixture()
        {
            UI::get().state = std::make_unique<UIStateNull>();
            viewport(800, 600);
        }
    };

    ProbeReport& open_report(const std::string& name = "Victim")
    {
        auto element = UI::get().emplace<ProbeReport>(name);
        REQUIRE(element);
        return static_cast<ProbeReport&>(*element);
    }

    ProbeGm& open_gm()
    {
        auto element = UI::get().emplace<ProbeGm>();
        REQUIRE(element);
        return static_cast<ProbeGm&>(*element);
    }

    constexpr auto ACCEPTED = kitty_game_v1_ReportOutcome_REPORT_OUTCOME_ACCEPTED;
    constexpr auto QUOTA = kitty_game_v1_ReportOutcome_REPORT_OUTCOME_QUOTA_EXHAUSTED;
    constexpr auto MESO = kitty_game_v1_ReportOutcome_REPORT_OUTCOME_INSUFFICIENT_MESO;
    constexpr auto UNAVAILABLE = kitty_game_v1_ReportOutcome_REPORT_OUTCOME_UNAVAILABLE;
    constexpr auto COMPLETED = kitty_game_v1_ChatCommandOutcome_CHAT_COMMAND_OUTCOME_COMPLETED;
    constexpr auto UNKNOWN = kitty_game_v1_ChatCommandOutcome_CHAT_COMMAND_OUTCOME_UNKNOWN;
    constexpr auto REFUSED = kitty_game_v1_ChatCommandOutcome_CHAT_COMMAND_OUTCOME_REFUSED;
    constexpr auto FAILED = kitty_game_v1_ChatCommandOutcome_CHAT_COMMAND_OUTCOME_FAILED;
}

// --- Report seam ---

TEST_CASE("ReportPlayer carries the name, reason and description, never a chat log, one report at a time")
{
    Fixture fixture;
    const auto sequence = report::send("Victim", 1, "spam");
    REQUIRE(sequence == 1);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].body == REPORT);
    CHECK(commands[0].name == "Victim");
    CHECK(commands[0].reason == 1);
    CHECK(commands[0].text == "spam");
    CHECK_FALSE(commands[0].chat_log);
    CHECK(field().player_report_ == sequence);

    CHECK(report::send("Other", 0, "") == 0);
    CHECK(commands.size() == 1);
}

TEST_CASE("The field refuses a report while inactive or for a bad name, reason or description; boundaries send")
{
    Fixture fixture;
    const std::string longest(13, 'n'), full(report::TEXT_LIMIT, 'd');
    const auto refused = [](const std::string& name, uint32_t reason, const std::string& text) {
        const auto before = commands.size();
        CHECK(report::send(name, reason, text) == 0);
        CHECK(commands.size() == before);
    };
    const auto accepted = [](const std::string& name, uint32_t reason, const std::string& text) {
        CHECK(report::send(name, reason, text) != 0);
        field().player_report_ = 0;
    };
    refused("", 0, "");
    refused(longest + "n", 0, "");
    refused("Victim", static_cast<uint32_t>(report::REASONS.size()), "");
    refused("Victim", 0, full + "d");
    accepted(longest, 0, "");
    accepted("Victim", static_cast<uint32_t>(report::REASONS.size() - 1), full);
    CHECK(commands.back().text.size() == report::TEXT_LIMIT);

    field().active_ = false;
    refused("Victim", 0, "");
}

TEST_CASE("An unsent report leaves nothing pending, so the next one can send")
{
    Fixture fixture;
    connected = false;
    CHECK(report::send("Victim", 0, "") == 0);
    CHECK(field().player_report_ == 0);
    connected = true;
    CHECK(report::send("Victim", 0, "") != 0);
}

TEST_CASE("Each report outcome has its own text and an unknown one reads as unavailable")
{
    const std::vector<std::string> texts{report::result_text(ACCEPTED), report::result_text(QUOTA),
        report::result_text(MESO), report::result_text(UNAVAILABLE)};
    CHECK(texts[0] == "Your report was sent to staff. 300 mesos were charged.");
    CHECK(texts[1] == "You have used all your reports for this session.");
    CHECK(texts[2] == "A report costs 300 mesos.");
    CHECK(texts[3] == "Reports are unavailable right now. Nothing was charged.");
    CHECK(report::result_text(kitty_game_v1_ReportOutcome_REPORT_OUTCOME_UNSPECIFIED) == texts[3]);
}

// --- Report dialog ---

TEST_CASE("The report dialog names the target, offers the six reasons with Hacking chosen, and fits every view")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        auto& dialog = open_report();
        CHECK(dialog.target() == "Victim");
        REQUIRE(dialog.reasons().size() == report::REASONS.size());
        CHECK(dialog.reasons().selected() == 0);
        const auto card = dialog.frame().card, content = dialog.content();
        CHECK(inside(dialog.frame().body, content));
        for (size_t i = 0; i < report::REASONS.size(); ++i)
        {
            CAPTURE(i);
            const auto id = dialog.reason_id(i);
            CHECK(dialog.label(id) == report::REASONS[i]);
            CHECK(dialog.primary(id) == (i == 0));
            CHECK(inside(content, dialog.area(id)));
            for (size_t other = 0; other < i; ++other) CHECK_FALSE(dialog.area(id).overlaps(dialog.area(dialog.reason_id(other))));
        }
        CHECK(inside(content, dialog.description_box()));
        CHECK(inside(content, dialog.status_area()));
        CHECK(dialog.description_box().t() > dialog.area(dialog.reason_id(5)).b());
        CHECK(dialog.status_area().t() >= dialog.description_box().b());
        for (const auto id : {ProbeReport::SEND_ID, ProbeReport::CANCEL_ID}) CHECK(inside(card, dialog.area(id)));
        CHECK(dialog.status() == "Costs 300 mesos. Recent map chat is attached.");
    }
}

TEST_CASE("Report sends the tapped reason and trimmed description, then waits with Report disabled")
{
    Fixture fixture;
    auto& dialog = open_report();
    dialog.press(dialog.reason_id(3));
    CHECK(dialog.reasons().selected() == 3);
    CHECK(dialog.primary(dialog.reason_id(3)));
    CHECK_FALSE(dialog.primary(dialog.reason_id(0)));
    dialog.type_description("  fake staff  ");
    dialog.press(ProbeReport::SEND_ID);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].name == "Victim");
    CHECK(commands[0].reason == 3);
    CHECK(commands[0].text == "fake staff");
    CHECK(dialog.pending());
    CHECK(dialog.status() == "Sending the report...");
    CHECK_FALSE(dialog.enabled(ProbeReport::SEND_ID));

    dialog.press(ProbeReport::SEND_ID);
    dialog.send_key(KeyAction::RETURN, true, false);
    CHECK(commands.size() == 1);
}

TEST_CASE("Report with no description sends an empty one; Return sends like Report")
{
    Fixture fixture;
    auto& dialog = open_report();
    dialog.type_description("   ");
    dialog.send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].text.empty());
    CHECK(commands[0].reason == 0);
}

TEST_CASE("Acceptance closes the dialog with a white status line")
{
    Fixture fixture;
    auto& dialog = open_report();
    dialog.press(ProbeReport::SEND_ID);
    field().report_result(field().player_report_, ACCEPTED);
    CHECK_FALSE(dialog.is_active());
    CHECK(field().player_report_ == 0);
    REQUIRE(status_lines.size() == 1);
    CHECK(status_lines[0].first == report::result_text(ACCEPTED));
    CHECK(status_lines[0].second == UIChatbar::WHITE);
}

TEST_CASE("Each refusal keeps the dialog open in red with Report enabled for a retry")
{
    for (const auto outcome : {QUOTA, MESO, UNAVAILABLE})
    {
        CAPTURE(outcome);
        Fixture fixture;
        auto& dialog = open_report();
        dialog.press(ProbeReport::SEND_ID);
        field().report_result(field().player_report_, outcome);
        CHECK(dialog.is_active());
        CHECK(dialog.refusal());
        CHECK_FALSE(dialog.pending());
        CHECK(dialog.status() == report::result_text(outcome));
        CHECK(dialog.enabled(ProbeReport::SEND_ID));
        REQUIRE(status_lines.size() == 1);
        CHECK(status_lines[0].second == UIChatbar::RED);

        dialog.press(ProbeReport::SEND_ID);
        CHECK(commands.size() == 2);
    }
}

TEST_CASE("A result for another request, or with nothing pending, changes nothing")
{
    Fixture fixture;
    auto& dialog = open_report();
    dialog.press(ProbeReport::SEND_ID);
    const auto pending = field().player_report_;
    field().report_result(pending + 1, QUOTA);
    CHECK(dialog.pending());
    CHECK(field().player_report_ == pending);
    CHECK(status_lines.empty());

    field().report_result(pending, ACCEPTED);
    field().report_result(pending, QUOTA);
    CHECK(status_lines.size() == 1);
    dialog.answered("late", false);
    CHECK_FALSE(dialog.refusal());
    CHECK(dialog.status() == "Sending the report...");
}

TEST_CASE("An unsent report keeps the dialog open with a red note and Report enabled")
{
    Fixture fixture;
    connected = false;
    auto& dialog = open_report();
    dialog.press(ProbeReport::SEND_ID);
    CHECK(dialog.is_active());
    CHECK(dialog.refusal());
    CHECK_FALSE(dialog.pending());
    CHECK(dialog.status() == report::UNSENT);
    CHECK(dialog.enabled(ProbeReport::SEND_ID));
}

TEST_CASE("Cancel, Close and Escape dismiss the dialog without sending; releases and other keys do nothing")
{
    for (const int way : {0, 1, 2})
    {
        CAPTURE(way);
        Fixture fixture;
        auto& dialog = open_report();
        dialog.send_key(KeyAction::RETURN, false, false);
        dialog.send_key(KeyAction::LEFT, true, false);
        CHECK(dialog.is_active());
        if (way == 0) dialog.press(ProbeReport::CANCEL_ID);
        else if (way == 1) dialog.press(ProbeReport::CLOSE_ID);
        else dialog.send_key(0, true, true);
        CHECK_FALSE(dialog.is_active());
        CHECK(commands.empty());
    }
}

// --- GM tools seam ---

TEST_CASE("The GM panel is offered from GM level 2, never to players or interns")
{
    Fixture fixture;
    const std::vector<std::pair<int32_t, bool>> levels{{0, false}, {1, false}, {2, true}, {3, true}, {6, true}};
    for (const auto& [level, shown] : levels)
    {
        CAPTURE(level);
        field().gm_level_ = level;
        CHECK(gm_tools::level() == level);
        CHECK(gm_tools::shown() == shown);
    }
}

TEST_CASE("The field sends GM commands only from level 2, while active, one at a time and within bounds")
{
    Fixture fixture;
    const std::string longest(gm_tools::COMMAND_LIMIT, 'x'), notice(gm_tools::NOTICE_LIMIT, 'n');
    const auto none = [] { const auto before = commands.size(); return [before] { CHECK(commands.size() == before); }; };
    const auto clear = [] { field().admin_ = 0; };

    for (const int level : {0, 1})
    {
        field().gm_level_ = level;
        auto unchanged = none();
        CHECK(field().run_admin_command("warp 100000000") == 0);
        CHECK(gm_tools::notice(0, 0, "hi") == 0);
        unchanged();
    }
    field().gm_level_ = 2;
    CHECK(field().run_admin_command(longest) != 0);
    clear();
    CHECK(gm_tools::notice(2, 6, notice) != 0);
    clear();
    {
        auto unchanged = none();
        CHECK(field().run_admin_command("") == 0);
        CHECK(field().run_admin_command(longest + "x") == 0);
        CHECK(gm_tools::notice(0, 0, "") == 0);
        CHECK(gm_tools::notice(0, 0, notice + "n") == 0);
        CHECK(gm_tools::notice(gm_tools::SCOPES.size(), 0, "hi") == 0);
        CHECK(gm_tools::notice(0, gm_tools::STYLES.size(), "hi") == 0);
        unchanged();
    }
    const auto pending = gm_tools::run("warp", "100000000");
    CHECK(pending != 0);
    {
        auto unchanged = none();
        CHECK(gm_tools::run("warp", "") == 0);
        CHECK(gm_tools::notice(0, 0, "hi") == 0);
        unchanged();
    }
    clear();
    field().active_ = false;
    auto unchanged = none();
    CHECK(gm_tools::run("warp", "") == 0);
    unchanged();
}

TEST_CASE("Notices carry the audience and style one above their index")
{
    Fixture fixture;
    for (size_t scope = 0; scope < gm_tools::SCOPES.size(); ++scope)
        for (size_t style = 0; style < gm_tools::STYLES.size(); ++style)
        {
            REQUIRE(gm_tools::notice(scope, style, "Event soon") != 0);
            field().admin_ = 0;
            CHECK(commands.back().body == NOTICE);
            CHECK(commands.back().scope == static_cast<kitty_game_v1_AdminChatScope>(scope + 1));
            CHECK(commands.back().style == static_cast<kitty_game_v1_ServerMessageStyle>(style + 1));
            CHECK(commands.back().text == "Event soon");
        }
    CHECK(commands.front().scope == kitty_game_v1_AdminChatScope_ADMIN_CHAT_SCOPE_WORLD);
    CHECK(commands.back().scope == kitty_game_v1_AdminChatScope_ADMIN_CHAT_SCOPE_MAP);
    CHECK(commands.front().style == kitty_game_v1_ServerMessageStyle_SERVER_MESSAGE_STYLE_NOTICE);
    CHECK(commands.back().style == kitty_game_v1_ServerMessageStyle_SERVER_MESSAGE_STYLE_WORLD);
}

TEST_CASE("Command and notice outcomes have their own texts")
{
    CHECK(gm_tools::result_text(COMPLETED, false) == "Command completed.");
    CHECK(gm_tools::result_text(UNKNOWN, false) == "That command is not available at your GM level.");
    CHECK(gm_tools::result_text(REFUSED, false) == "The command was refused. The chat shows why.");
    CHECK(gm_tools::result_text(FAILED, false) == "The command failed.");
    CHECK(gm_tools::result_text(COMPLETED, true) == "Notice sent.");
    CHECK(gm_tools::result_text(REFUSED, true) == "The notice was refused or reached no one.");
    CHECK(gm_tools::result_text(FAILED, true) == "The notice failed.");
}

// --- GM panel ---

TEST_CASE("The command grid shows only the commands the GM level allows")
{
    Fixture fixture;
    field().gm_level_ = 2;
    auto& panel = open_gm();
    for (size_t i = 0; i < gm_tools::COMMANDS.size(); ++i)
    {
        CAPTURE(gm_tools::COMMANDS[i].name);
        CHECK(panel.label(panel.command_id(i)) == gm_tools::COMMANDS[i].name);
        CHECK(panel.shown(panel.command_id(i)) == (gm_tools::COMMANDS[i].level <= 2));
    }
    CHECK(panel.command_grid().selected() == 0);
    CHECK(panel.usage() == "warp <map> [portal]");

    // A senior GM sees item, meso and ban; reopening at a lower level drops a hidden choice back to warp.
    panel.toggle_active();
    field().gm_level_ = 3;
    panel.toggle_active();
    for (const auto* name : {"item", "meso", "ban"}) CHECK(panel.shown(panel.command_id(panel.command_index(name))));
    panel.choose("ban");
    CHECK(panel.usage() == "ban <player> [reason]");
    panel.toggle_active();
    field().gm_level_ = 2;
    panel.toggle_active();
    CHECK(panel.command_grid().selected() == 0);
    CHECK_FALSE(panel.shown(panel.command_id(panel.command_index("ban"))));

    // Switching commands clears the argument field; pressing the chosen command again keeps it.
    panel.type_arguments("100000000");
    panel.choose("warp");
    CHECK(panel.arguments.input.get_text() == "100000000");
    panel.choose("level");
    CHECK(panel.arguments.input.get_text().empty());
}

TEST_CASE("Run sends every listed command with its trimmed arguments and waits with Run disabled")
{
    Fixture fixture;
    auto& panel = open_gm();
    for (const auto& command : gm_tools::COMMANDS)
    {
        CAPTURE(command.name);
        panel.choose(command.name);
        CHECK(panel.usage() == std::string(command.name) + " " + command.usage);
        panel.type_arguments("  Friend 7 ");
        panel.press(ProbeGm::RUN_ID);
        REQUIRE(commands.size() > 0);
        CHECK(commands.back().body == RUN);
        CHECK(commands.back().text == std::string(command.name) + " Friend 7");
        CHECK(panel.pending());
        CHECK(panel.status() == "Running the command...");
        CHECK_FALSE(panel.enabled(ProbeGm::RUN_ID));
        const auto sent = commands.size();
        panel.press(ProbeGm::RUN_ID);
        CHECK(commands.size() == sent);
        field().admin_result(field().admin_, COMPLETED);
        CHECK_FALSE(panel.pending());
        CHECK(panel.enabled(ProbeGm::RUN_ID));
    }
    CHECK(commands.size() == gm_tools::COMMANDS.size());

    panel.choose("warp");
    panel.type_arguments("   ");
    panel.send_key(KeyAction::RETURN, true, false);
    CHECK(commands.back().text == "warp");
}

TEST_CASE("Each command outcome fills the status line, red unless completed; an unasked result is ignored")
{
    Fixture fixture;
    auto& panel = open_gm();
    const std::vector<std::pair<kitty_game_v1_ChatCommandOutcome, bool>> outcomes{{COMPLETED, false}, {UNKNOWN, true},
        {REFUSED, true}, {FAILED, true}};
    for (const auto& [outcome, red] : outcomes)
    {
        CAPTURE(outcome);
        panel.press(ProbeGm::RUN_ID);
        const auto pending = field().admin_;
        field().admin_result(pending + 1, COMPLETED);
        CHECK(panel.pending());
        field().admin_result(pending, outcome);
        CHECK(panel.status() == gm_tools::result_text(outcome, false));
        CHECK(panel.refusal() == red);
        CHECK(field().admin_ == 0);
    }
    const auto before = panel.status();
    field().admin_result(0, FAILED);
    panel.answered("late", false);
    CHECK(panel.status() == before);
}

TEST_CASE("A command the field cannot send shows a red note and keeps Run enabled")
{
    Fixture fixture;
    auto& panel = open_gm();
    field().gm_level_ = 1;
    panel.press(ProbeGm::RUN_ID);
    CHECK(commands.empty());
    CHECK(panel.status() == gm_tools::UNSENT);
    CHECK(panel.refusal());
    CHECK(panel.enabled(ProbeGm::RUN_ID));

    field().gm_level_ = 3;
    connected = false;
    panel.press(ProbeGm::RUN_ID);
    CHECK(panel.status() == gm_tools::UNSENT);
    CHECK_FALSE(panel.pending());
}

TEST_CASE("Notice sends the tapped audience and style with the trimmed text; empty text is refused")
{
    Fixture fixture;
    auto& panel = open_gm();
    panel.select_tab(UIGmTools::NOTICE);
    CHECK_FALSE(panel.shown(ProbeGm::RUN_ID));
    CHECK(panel.shown(ProbeGm::SEND_ID));
    panel.type_notice("   ");
    panel.press(ProbeGm::SEND_ID);
    CHECK(commands.empty());
    CHECK(panel.status() == "Enter the notice text.");
    CHECK(panel.refusal());

    panel.tap(center(panel.audience().segment_bounds(2)));
    CHECK(panel.audience().selected() == 2);
    panel.press(panel.style_id(3));
    CHECK(panel.style_grid().selected() == 3);
    CHECK(panel.primary(panel.style_id(3)));
    panel.type_notice(" Event starts soon ");
    panel.press(ProbeGm::SEND_ID);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].scope == kitty_game_v1_AdminChatScope_ADMIN_CHAT_SCOPE_MAP);
    CHECK(commands[0].style == kitty_game_v1_ServerMessageStyle_SERVER_MESSAGE_STYLE_SUPER_MEGAPHONE);
    CHECK(commands[0].text == "Event starts soon");
    CHECK(panel.status() == "Sending the notice...");
    CHECK_FALSE(panel.enabled(ProbeGm::SEND_ID));

    field().admin_result(field().admin_, REFUSED);
    CHECK(panel.status() == gm_tools::result_text(REFUSED, true));
    CHECK(panel.refusal());
    panel.send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 2);
    field().admin_result(field().admin_, COMPLETED);
    CHECK(panel.status() == "Notice sent.");
    CHECK_FALSE(panel.refusal());
}

TEST_CASE("Both tabs fit inside the panel without overlaps at desktop and phone sizes")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        CAPTURE(view.height);
        viewport(view.width, view.height, view.touch);
        auto& panel = open_gm();
        for (const auto tab : {UIGmTools::COMMANDS, UIGmTools::NOTICE})
        {
            CAPTURE(tab);
            panel.select_tab(tab);
            const auto content = panel.content();
            const auto ids = panel.shown_buttons();
            CHECK(ids.size() == (tab == UIGmTools::COMMANDS ? gm_tools::COMMANDS.size() : gm_tools::STYLES.size()) + 1);
            std::vector<Rectangle<int16_t>> areas;
            for (const auto id : ids) areas.push_back(panel.area(id));
            areas.push_back(tab == UIGmTools::COMMANDS ? panel.arguments_box() : panel.notice_box());
            if (tab == UIGmTools::NOTICE)
            {
                const auto first = panel.audience().segment_bounds(0);
                const auto last = panel.audience().segment_bounds(gm_tools::SCOPES.size() - 1);
                areas.push_back({first.l(), last.r(), first.t(), last.b()});
            }
            areas.push_back(panel.status_area());
            for (size_t i = 0; i < areas.size(); ++i)
            {
                CAPTURE(i);
                CHECK(inside(content, areas[i]));
                for (size_t other = 0; other < i; ++other) CHECK_FALSE(areas[i].overlaps(areas[other]));
            }
            CHECK((tab == UIGmTools::COMMANDS ? panel.notice_box() : panel.arguments_box()).empty());
        }
        panel.select_tab(UIGmTools::COMMANDS);
    }
}

TEST_CASE("Escape closes the panel without sending; a pending result still reaches it while closed")
{
    Fixture fixture;
    auto& panel = open_gm();
    panel.press(ProbeGm::RUN_ID);
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.is_active());
    field().admin_result(field().admin_, COMPLETED);
    CHECK(panel.status() == "Command completed.");
    CHECK(commands.size() == 1);
}

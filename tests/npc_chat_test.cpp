#include "support/assets.h"
#include "support/hud_doubles.h"
#include <doctest/doctest.h>
#include "client/Graphics/Text.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Graphics/Geometry.h"
#include "client/IO/UI.h"
#include "client/IO/KeyAction.h"
#include "client/IO/Cursor.h"
#include "client/IO/Components/ScrollingNotice.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UINpcTalk.h"
#include "client/Audio/Audio.h"
#include "client/Gameplay/Physics/Physics.h"
#include "client/Gameplay/Stage.h"
#include "client/Gameplay/MapleMap/MapNpcs.h"
#include "client/Gameplay/MapleMap/Npc.h"
#include "client/Gameplay/QuestDelivery.h"
#include "client/Net/NpcTalk.h"
#include "client/Net/QuestActions.h"
#include "client/Constants.h"
#include "nlnx/nx.hpp"

#include <memory>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace
{
    std::vector<size_t> selected_options;
    // NPC talk and quest seam calls, e.g. "advance 1" or "start 1021 2000".
    std::vector<std::string> calls;
    void record(const std::string& call, int a, int b) { calls.push_back(call + " " + std::to_string(a) + " " + std::to_string(b)); }
    jrc::Textfield* focused_editor = nullptr;
    uint64_t cursor_press = 0;
    struct TextDraw { std::string text; jrc::Point<int16_t> position; int16_t clip_top; int16_t clip_bottom; jrc::Text::Color color; };
    std::vector<TextDraw> text_draws;

    enum ButtonId : uint16_t { OK, NEXT, PREV, END, YES, NO };

    class Dialog : public jrc::UINpcTalk
    {
    public:
        jrc::Rectangle<int16_t> button_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        jrc::Rectangle<int16_t> bounds() const { return get_bounds(); }
        using jrc::UINpcTalk::dialog_layout;
        jrc::Point<int16_t> field_point() const
        {
            const auto confirm = button_bounds(ButtonId::OK);
            return {static_cast<int16_t>(position.x() + dimension.x() / 2),
                static_cast<int16_t>(confirm.t() + confirm.height() / 2)};
        }

        // One press: a new press ID, down, then release at the same point.
        void tap(jrc::Point<int16_t> at)
        {
            ++cursor_press;
            send_cursor(true, at);
            send_cursor(false, at);
        }

        void press(uint16_t id)
        {
            const auto area = button_bounds(id);
            tap({area.get_horizontal().center(), area.get_vertical().center()});
        }

        void key(int32_t action)
        {
            send_key(action, true, false);
            send_key(action, false, false);
        }

        void resize(int16_t width, int16_t height, bool touch = false)
        {
            jrc::Constants::set_viewport_metrics(width, height, 1);
            jrc::Constants::set_usable_ui(0, 0, width, height, touch, false);
            update_screen(width, height);
            update();
        }
    };

    // UI pixels per CSS pixel, as the dialog lays itself out.
    double ui_scale() { return jrc::Constants::viewwidth() / jrc::Constants::csswidth(); }

    const TextDraw* find_text(const std::string& text)
    {
        auto found = std::find_if(text_draws.begin(), text_draws.end(), [&](const TextDraw& draw) { return draw.text == text; });
        return found == text_draws.end() ? nullptr : &*found;
    }

    // Collects the [UI layout] diagnostics draw_checked writes to stderr.
    class LayoutLog
    {
    public:
        LayoutLog() : previous(std::cerr.rdbuf(log.rdbuf())) {}
        ~LayoutLog() { std::cerr.rdbuf(previous); }
        bool clean() const { return log.str().find("[UI layout]") == std::string::npos; }
    private:
        std::ostringstream log;
        std::streambuf* previous;
    };

    // The viewport without laying the dialog out, as before the frame's first update.
    void set_viewport(jrc::Point<int16_t> size, bool touch)
    {
        jrc::Constants::set_viewport_metrics(size.x(), size.y(), 1);
        jrc::Constants::set_usable_ui(0, 0, size.x(), size.y(), touch, false);
    }

    struct Assets
    {
        test_support::NxFile ui{"UI.nx", nl::nx::ui};
        test_support::NxFile npc{"Npc.nx", nl::nx::npc};
        test_support::NxFile strings{"String.nx", nl::nx::string};
    };
}

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
    void GraphicsGL::drawrectangle(int16_t, int16_t, int16_t, int16_t, float, float, float, float) {}
    ColorBox::ColorBox() : width(0), height(0), color(BLACK), opacity(0) {}
    Text::Layout::Layout() {}
    Text::Text() : font(A12M), color(DARKGREY) {}
    Text::Text(Font f, Alignment a, Color c, Background b, const std::string& value, uint16_t width, bool format)
        : font(f), alignment(a), color(c), background(b), maxwidth(width), formatted(format), text(value) {}
    Text::Text(Font f, Alignment a, Color c, const std::string& value, uint16_t width, bool format)
        : Text(f, a, c, NONE, value, width, format) {}
    int16_t Text::width() const { return static_cast<int16_t>(text.size() * 6); }
    int16_t Text::height() const { return text.empty() ? 0 : 16; }
    bool Text::empty() const { return text.empty(); }
    uint16_t Text::advance(size_t index) const { return static_cast<uint16_t>(std::min(index, text.size()) * 6); }
    const std::string& Text::get_text() const { return text; }
    Text::Alignment Text::get_alignment() const { return alignment; }
    Text::Metrics Text::metrics() const { return {12, 4, 12}; }
    void Text::draw(const DrawArgument& args) const
    {
        text_draws.push_back({text, args.getpos(), -32768, 32767, color});
    }
    void Text::change_text(const std::string& value) { text = value; }
    void Text::change_color(Color value) { color = value; }
    void Text::draw_clipped(const DrawArgument& args, Range<int16_t> clip) const
    {
        text_draws.push_back({text, args.getpos(), clip.first(), clip.second(), color});
    }

    UI::UI() : cursor_press_id(0), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return cursor_press; }
    void UI::focus_textfield(Textfield* editor) { focused_editor = editor; }
    void UI::blur_textfield(Textfield* editor) { if (focused_editor == editor) focused_editor = nullptr; }
    Keyboard::Keyboard() {}
    Stage& Stage::get() { throw std::logic_error("unexpected Stage access"); }
    Player& Stage::get_player() { throw std::logic_error("unexpected player access"); }
    int32_t Stage::get_mapid() const { throw std::logic_error("unexpected map access"); }
    CharStats& Player::get_stats() { throw std::logic_error("unexpected player stats access"); }
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
    void Physics::move_object(PhysicsObject& object) const { object.normalize(); }

    namespace npc_talk
    {
        void talk(int32_t oid) { calls.push_back("talk " + std::to_string(oid)); }
        void advance(bool forward) { calls.push_back("advance " + std::to_string(forward)); }
        void answer(bool accepted) { calls.push_back("answer " + std::to_string(accepted)); }
        void select(int32_t option) { calls.push_back("select " + std::to_string(option)); }
        void number(int32_t value) { calls.push_back("number " + std::to_string(value)); }
        void text(const std::string& reply) { calls.push_back("text " + reply); }
        void cancel() { calls.push_back("cancel"); }
    }

    namespace quest_actions
    {
        void start(int16_t qid, int32_t npcid) { record("start", qid, npcid); }
        void complete(int16_t qid, int32_t npcid, int16_t) { record("complete", qid, npcid); }
    }

    namespace QuestDelivery
    {
        bool offer_quests(int32_t, int32_t, bool) { return false; }
    }
}

TEST_CASE("NPC chat confirms the highlighted menu option once per press")
{
    Assets assets;
    jrc::Constants::set_viewsize(800, 600);
    selected_options.clear();

    Dialog talk;
    talk.show_menu(2000, {"First", "Second"}, [](size_t option) { selected_options.push_back(option); }, "Choose");
    talk.update();
    talk.send_key(jrc::KeyAction::DOWN, true, false);
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(selected_options == std::vector<size_t>{1});

    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.show_menu(2000, {"Again"}, [](size_t option) { selected_options.push_back(option + 2); }, "Choose");
    talk.update();
    talk.send_key(jrc::KeyAction::RETURN, true, false);
    CHECK(selected_options == std::vector<size_t>{1, 2});
}

TEST_CASE("NPC chat ignores empty, unexpanded, and inactive menu selections")
{
    Assets assets;
    jrc::Constants::set_viewsize(800, 600);
    selected_options.clear();

    Dialog talk;
    talk.show_menu(2000, {"Only"}, [](size_t option) { selected_options.push_back(option); }, "Choose");
    // The options are known only after the next update expands the page.
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(selected_options.empty());
    CHECK(talk.is_active());

    talk.show_menu(2000, {}, [](size_t option) { selected_options.push_back(option); }, "Choose");
    talk.update();
    CHECK(talk.shown(OK));
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(selected_options.empty());

    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.send_key(0, true, true);
    CHECK_FALSE(talk.is_active());
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(selected_options.empty());
    CHECK(calls.empty());
}

TEST_CASE("NPC menu resize preserves selection and clamps scrolling to the new layout")
{
    Assets assets;
    using namespace jrc;

    selected_options.clear();
    Dialog talk;
    std::vector<std::string> options;
    for (int i = 0; i < 23; ++i)
        options.push_back(i == 22 ? "LastChoice" : "Choice" + std::to_string(i));
    talk.show_menu(2000, options, [](size_t option) { selected_options.push_back(option); }, "Choose");
    talk.resize(800, 600);
    talk.key(KeyAction::DOWN);
    talk.send_scroll(-1000);

    for (const auto& size : {Point<int16_t>(800, 280), Point<int16_t>(800, 600)})
    {
        CAPTURE(size.y());
        talk.resize(size.x(), size.y());
        talk.send_scroll(-1000);
        text_draws.clear();
        talk.draw(1.0f);
        const auto* last = find_text("LastChoice");
        REQUIRE(last);
        CHECK(last->position.y() >= last->clip_top);
        CHECK(last->position.y() + 16 <= last->clip_bottom);
        CHECK(talk.bounds().b() <= Constants::usable_ui().b());
    }

    // Arrow keys move the highlight and scroll it back into view.
    talk.send_scroll(1000);
    talk.key(KeyAction::UP);
    talk.key(KeyAction::DOWN);
    text_draws.clear();
    talk.draw(1.0f);
    const auto* selected = find_text("Choice1");
    REQUIRE(selected);
    CHECK(selected->position.y() >= selected->clip_top);
    talk.send_key(KeyAction::NPCCHAT, true, false);
    CHECK(selected_options == std::vector<size_t>{1});
    talk.send_key(KeyAction::NPCCHAT, false, false);

    calls.clear();
    talk.change_text(2000, 0, 0x0100, true, 0, "Next page");
    talk.makeactive();
    talk.resize(800, 280);
    CHECK(talk.shown(NEXT));
    CHECK(Constants::usable_ui().contains(talk.button_bounds(NEXT).getrb()));
    talk.press(NEXT);
    CHECK(calls == std::vector<std::string>{"advance 1"});
    Constants::set_viewsize(800, 600);
}

TEST_CASE("NPC chat advances text, accepts a yes prompt, and completes client quest pages")
{
    Assets assets;
    test_support::NxFile quest_file("Quest.nx", nl::nx::quest);
    calls.clear();

    jrc::UINpcTalk talk;
    talk.makeactive();
    talk.change_text(2000, 0, 0x0100, true, 0, "Next page");
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(calls == std::vector<std::string>{"advance 1"});

    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.makeactive();
    talk.change_text(2000, 2, 0, false, 0, "Accept?");
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(calls == std::vector<std::string>{"advance 1", "answer 1"});

    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.makeactive();
    talk.show_quest(2000, 1021, true, {"Quest details", "Accept?"}, {});
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(calls.size() == 2);
    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(calls == std::vector<std::string>{"advance 1", "answer 1", "start 1021 2000"});
}

TEST_CASE("Each NPC dialog type shows its buttons and answers once per press")
{
    Assets assets;
    using namespace jrc;
    Constants::set_viewport_metrics(1280, 720, 1);
    Constants::set_usable_ui(0, 0, 1280, 720, false, false);
    struct Page
    {
        int8_t type;
        int16_t style;
        bool flags;
        std::vector<uint16_t> buttons;
        uint16_t pressed;
        std::string response;
    };
    const std::vector<Page> pages = {
        {0, 0x0100, true, {NEXT, END}, NEXT, "advance 1"},
        {0, 0x0101, true, {NEXT, PREV, END}, PREV, "advance 0"},
        {0, 0x0001, true, {OK, PREV, END}, OK, "advance 1"},
        {0, 0, false, {OK, END}, OK, "advance 1"},
        {1, 0, false, {YES, NO, END}, YES, "answer 1"},
        {1, 0, false, {YES, NO, END}, NO, "answer 0"},
        {12, 0, false, {YES, NO, END}, YES, "answer 1"},
        {12, 0, false, {YES, NO, END}, END, "cancel"},
        {7, 0, false, {OK, END}, OK, "advance 1"},
    };
    for (const auto& page : pages)
    {
        CAPTURE(static_cast<int>(page.type));
        CAPTURE(page.pressed);
        calls.clear();
        Dialog talk;
        talk.makeactive();
        talk.change_text(2000, page.type, page.style, page.flags, 0, "Hello");
        talk.update();
        for (uint16_t id : {OK, NEXT, PREV, END, YES, NO})
        {
            const bool expected = std::find(page.buttons.begin(), page.buttons.end(), id) != page.buttons.end();
            CHECK(talk.shown(id) == expected);
            if (!expected) continue;
            const auto area = talk.button_bounds(id);
            CHECK(area.height() >= Constants::ui_pixels(id == END ? 28 : 36));
            CHECK(talk.bounds().contains(area.getlt()));
            CHECK(talk.bounds().contains(area.getrb()));
        }
        // Roles: the affirmative button sits at the bottom right with the negative or back one on its left;
        // End Chat sits alone at the band's top right.
        for (uint16_t negative : {PREV, NO})
            for (uint16_t affirmative : {NEXT, OK, YES})
                if (talk.shown(negative) && talk.shown(affirmative))
                    CHECK(talk.button_bounds(negative).r() < talk.button_bounds(affirmative).l());
        for (uint16_t affirmative : {NEXT, OK, YES})
            if (talk.shown(affirmative))
            {
                CHECK(talk.button_bounds(affirmative).r() == talk.bounds().r() - Constants::ui_pixels(12));
                CHECK(talk.button_bounds(affirmative).b() == talk.bounds().b() - Constants::ui_pixels(12));
                CHECK(talk.button_bounds(END).b() < talk.button_bounds(affirmative).t());
            }
        CHECK(talk.button_bounds(END).r() == talk.bounds().r() - Constants::ui_pixels(12));
        CHECK(talk.button_bounds(END).t() >= talk.dialog_layout().solid.t());
        CHECK(talk.button_bounds(END).t() < talk.dialog_layout().solid.t() + Constants::ui_pixels(12));
        // Two down events in one press answer once.
        const auto area = talk.button_bounds(page.pressed);
        const Point<int16_t> at(area.get_horizontal().center(), area.get_vertical().center());
        ++cursor_press;
        talk.send_cursor(true, at);
        talk.send_cursor(true, at);
        talk.send_cursor(false, at);
        CHECK(calls == std::vector<std::string>{page.response});
        CHECK_FALSE(talk.is_active());
    }

    Dialog accept;
    accept.makeactive();
    accept.change_text(2000, 12, 0, false, 0, "Take the quest?");
    accept.update();
    text_draws.clear();
    accept.draw(1.0f);
    CHECK(find_text("Accept"));
    CHECK(find_text("Decline"));
    CHECK(find_text("End Chat"));

    // On touch every button, End Chat included, is a 44 px target.
    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(0, 0, 568, 320, true, false);
    for (const auto& page : pages)
    {
        Dialog talk;
        talk.makeactive();
        talk.change_text(2000, page.type, page.style, page.flags, 0, "Hello");
        talk.update();
        for (uint16_t id : page.buttons)
        {
            CAPTURE(id);
            CHECK(talk.button_bounds(id).height() >= Constants::ui_pixels(44));
            CHECK(talk.button_bounds(id).width() >= Constants::ui_pixels(44));
        }
    }
    Constants::set_viewport_metrics(1280, 720, 1);
    Constants::set_usable_ui(0, 0, 1280, 720, false, false);
}

TEST_CASE("NPC #L options are tappable rows and keyboard choices")
{
    Assets assets;
    using namespace jrc;
    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(0, 0, 568, 320, true, false);
    calls.clear();
    Dialog talk;
    talk.makeactive();
    talk.change_text(2000, 4, 0, false, 0, "Where to?#b\r\n#L3#Sleepywood#l\r\n#L7#Amherst#l");
    CHECK(talk.wants_key(KeyAction::DOWN));
    talk.update();
    CHECK_FALSE(talk.shown(OK));
    CHECK(talk.shown(END));
    text_draws.clear();
    talk.draw(1.0f);
    const auto* first = find_text("Sleepywood");
    const auto* second = find_text("Amherst");
    REQUIRE(first);
    REQUIRE(second);
    CHECK(second->position.y() - first->position.y() >= Constants::ui_pixels(44));
    CHECK(first->color == Text::WHITE);

    // Hovering or pressing outside the rows chooses nothing.
    talk.tap({static_cast<int16_t>(talk.bounds().l() + 2), static_cast<int16_t>(talk.bounds().t() + 2)});
    CHECK(calls.empty());
    talk.tap({static_cast<int16_t>(second->position.x() + 4), static_cast<int16_t>(second->position.y() + 4)});
    CHECK(calls == std::vector<std::string>{"select 7"});
    CHECK_FALSE(talk.is_active());
    CHECK_FALSE(talk.wants_key(KeyAction::RETURN));

    talk.makeactive();
    talk.change_text(2000, 5, 0, false, 0, "Again?\r\n#L3#Sleepywood#l\r\n#L7#Amherst#l");
    talk.update();
    talk.key(KeyAction::DOWN);
    talk.key(KeyAction::DOWN);
    talk.key(KeyAction::UP);
    talk.key(KeyAction::RETURN);
    CHECK(calls == std::vector<std::string>{"select 7", "select 7"});

    // Text pages take Enter but not the arrow keys.
    talk.makeactive();
    talk.change_text(2000, 0, 0, false, 0, "Plain");
    CHECK(talk.wants_key(KeyAction::RETURN));
    CHECK_FALSE(talk.wants_key(KeyAction::UP));
    CHECK_FALSE(talk.wants_key(KeyAction::LEFT));
}

TEST_CASE("Long NPC text scrolls to its last line by wheel and by the bar")
{
    Assets assets;
    using namespace jrc;
    Constants::set_viewport_metrics(1280, 720, 1);
    Constants::set_usable_ui(0, 0, 1280, 720, false, false);
    std::string text;
    for (int i = 0; i < 60; ++i)
        text += "Line" + std::to_string(i) + "\r\n";
    text += "TheEnd";
    Dialog talk;
    talk.makeactive();
    talk.change_text(2000, 0, 0, false, 0, text);
    talk.update();
    CHECK(talk.bounds().height() <= Constants::usable_ui().height() * 6 / 10 + 1);

    const auto visible = [&](const std::string& line) {
        text_draws.clear();
        talk.draw(1.0f);
        const auto* found = find_text(line);
        return found && found->position.y() >= found->clip_top && found->position.y() + 16 <= found->clip_bottom;
    };
    CHECK(visible("Line0"));
    CHECK_FALSE(visible("TheEnd"));
    for (int i = 0; i < 100; ++i)
        talk.send_scroll(-1);
    CHECK(visible("TheEnd"));
    talk.send_scroll(1000);
    CHECK(visible("Line0"));

    // Dragging the bar to its bottom reaches the end as well.
    const auto bar = talk.dialog_layout().bar;
    const Point<int16_t> top(bar.get_horizontal().center(), static_cast<int16_t>(bar.t() + 2));
    // Past the bar's end clamps to the last line; releasing there presses nothing.
    const Point<int16_t> bottom(top.x(), static_cast<int16_t>(talk.button_bounds(OK).t() + Constants::ui_pixels(10)));
    calls.clear();
    ++cursor_press;
    talk.send_cursor(true, top);
    talk.send_cursor(true, bottom);
    talk.send_cursor(false, bottom);
    CHECK(visible("TheEnd"));
    CHECK(calls.empty());
    CHECK(talk.is_active());
}

TEST_CASE("Escape ends a server chat once and only closes client menus")
{
    Assets assets;
    calls.clear();
    Dialog talk;
    talk.makeactive();
    talk.change_text(2000, 0, 0x0100, true, 0, "Bye?");
    talk.send_key(0, true, true);
    CHECK_FALSE(talk.is_active());
    CHECK(calls == std::vector<std::string>{"cancel"});

    talk.show_menu(2000, {"Option"}, [](size_t) {}, "Menu");
    talk.send_key(0, true, true);
    CHECK_FALSE(talk.is_active());
    CHECK(calls.size() == 1);
}

TEST_CASE("NPC dialogue is a bottom band with a sprite column and a centred name plate at three sizes")
{
    Assets assets;
    using namespace jrc;
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(1920, 1080)})
    {
        CAPTURE(size.x());
        Dialog talk;
        talk.makeactive();
        talk.change_text(2000, 0, 0x0100, true, 0, "Hello there");
        talk.resize(size.x(), size.y(), size.x() == 568);
        const auto usable = Constants::usable_ui();
        const auto bounds = talk.bounds();
        // Full width, sized to its short page, on the bottom edge.
        CHECK(bounds.b() == usable.b());
        CHECK(bounds.l() == usable.l());
        CHECK(bounds.r() == usable.r());
        CHECK(bounds.height() <= usable.height() * 6 / 10 + 1);
        CHECK(talk.dialog_layout().solid.b() == bounds.b());

        const auto layout = talk.dialog_layout();
        const int column = std::min<int>(usable.width() / 4, Constants::ui_pixels(220));
        CHECK(layout.portrait.l() == usable.l());
        CHECK(layout.portrait.width() == column);
        CHECK(layout.portrait.t() < bounds.t());
        CHECK(layout.name.height() == Constants::ui_pixels(32));
        CHECK(layout.name.width() <= Constants::ui_pixels(160));
        CHECK(std::abs(layout.name.get_horizontal().center() - layout.portrait.get_horizontal().center()) <= 1);
        CHECK(layout.name.t() >= layout.portrait.b());
        CHECK(layout.text.l() > layout.portrait.r());
        CHECK(layout.text.width() <= usable.width() * 70 / 100);

        text_draws.clear();
        test_support::rgba_draws.clear();
        talk.draw(1.0f);
        const auto* hello = find_text("Hello");
        REQUIRE(hello);
        CHECK(hello->position.x() >= layout.text.l());
        // The name is centred on its plate.
        const std::string npc_name = nl::nx::string["Npc.img"]["2000"]["name"].get_string();
        const auto* name = find_text(npc_name);
        REQUIRE(name);
        const int name_center = name->position.x() + static_cast<int>(npc_name.size()) * 3;
        CHECK(std::abs(name_center - layout.name.get_horizontal().center()) <= 1);
        CHECK(name->position.x() < hello->position.x());
        CHECK_FALSE(test_support::rgba_draws.empty());
        for (const auto& draw : test_support::rgba_draws)
        {
            CHECK(bounds.contains(draw.bounds.getlt()));
            CHECK(bounds.contains(draw.bounds.getrb()));
        }
    }

    // A speaker that is not the NPC drops the column and its plate; the text starts at the band's edge.
    Dialog player;
    player.makeactive();
    player.change_text(2000, 0, 0x0100, true, 1, "Me");
    player.resize(1280, 720);
    const auto layout = NpcDialogLayout::compute(Constants::usable_ui(), ui_scale(), false, 0, false);
    CHECK(layout.portrait.empty());
    CHECK(layout.name.empty());
    CHECK(layout.text.l() == Constants::usable_ui().l() + Constants::ui_pixels(12));
    // Without buttons the text runs to the band's bottom.
    CHECK(NpcDialogLayout::compute(Constants::usable_ui(), ui_scale(), true, 0, false, false).footer.empty());
}

TEST_CASE("A server page reopens a recreated NPC dialog with full bounds at desktop and phone sizes")
{
    Assets assets;
    using namespace jrc;
    for (const auto& viewport : {std::pair{Point<int16_t>(1280, 720), false}, std::pair{Point<int16_t>(568, 320), true}})
    {
        const auto size = viewport.first;
        CAPTURE(size.x());
        set_viewport(size, viewport.second);
        const auto usable = Constants::usable_ui();
        const auto shows_band = [&](Dialog& talk) {
            // The network delivers the page after the frame's update, so one draw precedes its layout.
            LayoutLog log;
            text_draws.clear();
            test_support::rgba_draws.clear();
            talk.draw_checked(1.0f);
            CHECK(log.clean());
            CHECK(text_draws.empty());
            CHECK(test_support::rgba_draws.empty());

            talk.update();
            const auto bounds = talk.bounds();
            CHECK(bounds.l() == usable.l());
            CHECK(bounds.r() == usable.r());
            CHECK(bounds.b() == usable.b());
            CHECK(bounds.height() > 0);
            CHECK(talk.shown(OK));
            talk.draw_checked(1.0f);
            CHECK(log.clean());
            CHECK(find_text("Hello"));
            return bounds;
        };

        // First open: emplace toggles the hidden window the game state created.
        auto first = std::make_unique<Dialog>();
        first->update_screen(size.x(), size.y());
        first->toggle_active();
        first->change_text(2000, 0, 0, true, 0, "Hello");
        REQUIRE(first->is_active());
        const auto opened = shows_band(*first);
        first->press(OK);
        CHECK_FALSE(first->is_active());

        // The typed close removes the window; the next page arrives in a newly created, hidden one.
        first.reset();
        Dialog reopened;
        reopened.update_screen(size.x(), size.y());
        CHECK_FALSE(reopened.is_active());
        reopened.change_text(2000, 0, 0, true, 0, "Hello");
        REQUIRE(reopened.is_active());
        CHECK(shows_band(reopened) == opened);

        // A page for a window that is still shown keeps it shown after emplace's toggle.
        reopened.toggle_active();
        reopened.change_text(2000, 0, 0, true, 0, "Hello");
        CHECK(reopened.is_active());
    }
}

TEST_CASE("NPC text starts inside the solid band below the fade for any page length and choice count")
{
    Assets assets;
    using namespace jrc;
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 800), Point<int16_t>(1920, 1080)})
        for (int lines : {1, 3, 6})
            for (int choices = 0; choices <= 4; ++choices)
            {
                CAPTURE(size.x());
                CAPTURE(lines);
                CAPTURE(choices);
                std::string page;
                for (int i = 0; i < lines; ++i)
                    page += "Para" + std::to_string(i) + "\r\n";
                for (int i = 0; i < choices; ++i)
                    page += "#L" + std::to_string(i) + "#Pick" + std::to_string(i) + "#l\r\n";
                Dialog talk;
                talk.makeactive();
                talk.change_text(2000, choices > 0 ? 4 : 0, 0x0100, choices == 0, 0, page);
                talk.resize(size.x(), size.y(), size.x() == 568);
                const auto& layout = talk.dialog_layout();
                const auto usable = Constants::usable_ui();
                CHECK(layout.solid.b() == usable.b());
                CHECK(layout.dialog.t() >= usable.t());
                CHECK(layout.solid.t() - layout.dialog.t() <= Constants::ui_pixels(32));
                CHECK(talk.bounds().height() <= usable.height() * 6 / 10 + 1);

                text_draws.clear();
                talk.draw(1.0f);
                const auto* first = find_text("Para0");
                REQUIRE(first);
                CHECK(first->position.y() - layout.solid.t() >= Constants::ui_pixels(12));
                // End Chat and the buttons sit in the solid region too.
                CHECK(talk.button_bounds(END).t() >= layout.solid.t());
                if (choices == 0) CHECK(talk.button_bounds(NEXT).t() >= layout.solid.t());
                // A short page fits without scrolling.
                if (lines + choices <= 4 && size.y() >= 800)
                    CHECK(layout.max_scroll == 0);
            }
}

TEST_CASE("Short landscape NPC input retains its editor and footer across resize")
{
    Assets assets;
    using namespace jrc;

    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(12, 0, 556, 320, true, false);
    calls.clear();
    focused_editor = nullptr;
    Dialog talk;
    talk.show_input_prompt(2000, 0, "What should I call you?");
    talk.update();
    ++cursor_press;
    REQUIRE(talk.send_cursor(true, talk.field_point()).handled);
    REQUIRE(focused_editor != nullptr);
    focused_editor->apply_browser_edit("Hero", 4);

    Constants::set_usable_ui(12, 0, 556, 105, true, false);
    talk.update_screen(Constants::viewwidth(), Constants::viewheight());
    talk.update();
    CHECK(Constants::usable_ui().contains(focused_editor->get_bounds().getrb()));
    CHECK(Constants::usable_ui().contains(talk.button_bounds(END).getrb()));
    CHECK(Constants::usable_ui().contains(talk.button_bounds(OK).getrb()));
    CHECK(talk.button_bounds(OK).height() >= Constants::ui_pixels(44));
    CHECK_FALSE(talk.button_bounds(END).overlaps(focused_editor->get_bounds()));
    CHECK_FALSE(talk.button_bounds(OK).overlaps(focused_editor->get_bounds()));
    focused_editor->send_key(KeyType::ACTION, KeyAction::RETURN, true);
    CHECK(calls == std::vector<std::string>{"text Hero"});

    talk.show_input_prompt(2000, 0, "A second prompt");
    talk.send_key(0, true, true);
    CHECK(calls == std::vector<std::string>{"text Hero", "cancel"});
    Constants::set_usable_ui(0, 0, 568, 320, false, false);
    Constants::set_viewsize(800, 600);
}

TEST_CASE("NPC number input rejects invalid values and sends an accepted signed result")
{
    Assets assets;
    using namespace jrc;

    Constants::set_viewsize(800, 600);
    calls.clear();
    focused_editor = nullptr;
    Dialog talk;
    talk.show_input_prompt(2000, 0, "Pick a number", UINpcTalk::NumberPrompt{0, -3, 4});
    talk.update();
    ++cursor_press;
    REQUIRE(talk.send_cursor(true, talk.field_point()).handled);
    REQUIRE(focused_editor != nullptr);
    focused_editor->apply_browser_edit("5", 1);
    focused_editor->send_key(KeyType::ACTION, KeyAction::RETURN, true);
    CHECK(talk.is_active());
    CHECK(calls.empty());
    CHECK(focused_editor->get_text() == "5");
    talk.update();
    text_draws.clear();
    talk.draw(1.0f);
    CHECK(find_text("-3"));
    focused_editor->apply_browser_edit("-2", 2);
    focused_editor->send_key(KeyType::ACTION, KeyAction::RETURN, true);
    CHECK(calls == std::vector<std::string>{"number -2"});
    CHECK_FALSE(talk.is_active());
}

TEST_CASE("NPC chat chooses the nearest active NPC and ignores an empty map")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile npc_file("Npc.nx", nl::nx::npc);
    test_support::NxFile strings("String.nx", nl::nx::string);
    calls.clear();

    jrc::MapNpcs npcs;
    auto* objects = npcs.get_npcs();
    objects->add(std::make_unique<jrc::Npc>(2000, 10, false, 0, false, jrc::Point<int16_t>(100, 0)));
    objects->add(std::make_unique<jrc::Npc>(2000, 20, false, 0, false, jrc::Point<int16_t>(30, 0)));

    CHECK(npcs.interact_nearest({0, 0}));
    CHECK(calls == std::vector<std::string>{"talk 20"});

    objects->get(20)->deactivate();
    CHECK(npcs.interact_nearest({0, 0}));
    CHECK(calls == std::vector<std::string>{"talk 20", "talk 10"});

    npcs.clear();
    CHECK_FALSE(npcs.interact_nearest({0, 0}));
    CHECK(calls.size() == 2);
}

TEST_CASE("Touch talk rechecks the nearest eligible NPC within both axes")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile npc_file("Npc.nx", nl::nx::npc);
    test_support::NxFile strings("String.nx", nl::nx::string);
    calls.clear();

    jrc::MapNpcs npcs;
    auto* objects = npcs.get_npcs();
    const auto add = [objects](int32_t id, int32_t oid, jrc::Point<int16_t> position) {
        objects->add(std::make_unique<jrc::Npc>(id, oid, false, 0, false, position));
    };
    add(2000, 10, {97, 0});
    add(2000, 11, {0, -49});
    add(1012115, 12, {5, 0});
    CHECK_FALSE(npcs.has_nearby_npc({0, 0}));
    CHECK_FALSE(npcs.interact_nearby({0, 0}));
    CHECK(calls.empty());

    add(2000, 13, {96, 48});
    add(2000, 14, {-15, -12});
    CHECK(npcs.has_nearby_npc({0, 0}));
    CHECK(calls.empty());
    CHECK(npcs.interact_nearby({0, 0}));
    CHECK(calls == std::vector<std::string>{"talk 14"});

    npcs.remove(14);
    CHECK(npcs.interact_nearby({0, 0}));
    CHECK(calls == std::vector<std::string>{"talk 14", "talk 13"});

    CHECK(npcs.has_nearby_npc({0, 0}));
    objects->remove(13);
    CHECK_FALSE(npcs.interact_nearby({0, 0}));
    CHECK(calls.size() == 2);
}

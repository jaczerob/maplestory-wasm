#include "support/assets.h"
#include <doctest/doctest.h>
#include "client/Graphics/Text.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Graphics/Geometry.h"
#include "client/IO/UI.h"
#include "client/IO/KeyAction.h"
#include "client/IO/Cursor.h"
#include "client/IO/Components/ScrollingNotice.h"
#include "client/IO/UITypes/UINpcTalk.h"
#include "client/Audio/Audio.h"
#include "client/Gameplay/Physics/Physics.h"
#include "client/Gameplay/Stage.h"
#include "client/Gameplay/MapleMap/MapNpcs.h"
#include "client/Gameplay/MapleMap/Npc.h"
#include "client/Gameplay/QuestDelivery.h"
#include "client/Net/OutPacket.h"
#include "client/Constants.h"
#include "nlnx/nx.hpp"

#include <memory>
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace
{
    std::vector<size_t> selected_options;
    std::vector<std::vector<int8_t>> sent_packets;
    jrc::Textfield* focused_editor = nullptr;
    uint64_t cursor_press = 0;
    struct TextDraw { std::string text; jrc::Point<int16_t> position; int16_t clip_top; int16_t clip_bottom; jrc::Text::Color color; };
    std::vector<TextDraw> text_draws;

    class Dialog : public jrc::UINpcTalk
    {
    public:
        void select_next() { button_pressed(1); } // Next button.
        jrc::Rectangle<int16_t> button_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }
        jrc::Point<int16_t> field_point() const
        {
            const auto confirm = button_bounds(0);
            return {static_cast<int16_t>(position.x() + dimension.x() / 2),
                static_cast<int16_t>(confirm.t() + confirm.height() / 2)};
        }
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
    uint16_t Text::advance(size_t index) const { return static_cast<uint16_t>(std::min(index, text.size()) * 6); }
    const std::string& Text::get_text() const { return text; }
    void Text::draw(const DrawArgument&) const {}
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
    void OutPacket::dispatch() { sent_packets.push_back(data()); }

    namespace QuestDelivery
    {
        bool offer_quests(int32_t, int32_t, bool) { return false; }
    }
}

TEST_CASE("NPC chat confirms the highlighted menu option once per press")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile npc("Npc.nx", nl::nx::npc);
    test_support::NxFile strings("String.nx", nl::nx::string);
    selected_options.clear();

    Dialog talk;
    talk.show_menu(2000, {"First", "Second"}, [](size_t option) { selected_options.push_back(option); }, "Choose");
    talk.select_next();
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(selected_options == std::vector<size_t>{1});

    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.show_menu(2000, {"Again"}, [](size_t option) { selected_options.push_back(option + 2); }, "Choose");
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(selected_options == std::vector<size_t>{1, 2});
}

TEST_CASE("NPC chat ignores empty and inactive menu selections")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile npc("Npc.nx", nl::nx::npc);
    test_support::NxFile strings("String.nx", nl::nx::string);
    selected_options.clear();

    jrc::UINpcTalk talk;
    talk.show_menu(2000, {}, [](size_t option) { selected_options.push_back(option); }, "Choose");
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(selected_options.empty());

    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.send_key(0, true, true);
    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(selected_options.empty());
}

TEST_CASE("NPC menu resize preserves selection and clamps scrolling to the new layout")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile npc("Npc.nx", nl::nx::npc);
    test_support::NxFile strings("String.nx", nl::nx::string);
    using namespace jrc;

    Constants::set_viewsize(800, 600);
    selected_options.clear();
    Dialog talk;
    std::vector<std::string> options;
    for (int i = 0; i < 23; ++i)
        options.push_back(i == 22 ? "LastChoice" : "Choice" + std::to_string(i));
    talk.show_menu(2000, options, [](size_t option) { selected_options.push_back(option); }, "Choose");
    talk.select_next();
    talk.send_scroll(-1000);

    Constants::set_viewsize(800, 280);
    talk.update_screen(800, 280);
    talk.send_scroll(-1000);
    text_draws.clear();
    talk.draw(1.0f);
    auto last_choice = std::find_if(text_draws.begin(), text_draws.end(), [](const TextDraw& draw) {
        return draw.text == "LastChoice";
    });
    REQUIRE(last_choice != text_draws.end());
    CHECK(last_choice->position.y() >= last_choice->clip_top);
    CHECK(last_choice->position.y() + 16 <= last_choice->clip_bottom);

    Constants::set_viewsize(800, 600);
    talk.update_screen(800, 600);
    text_draws.clear();
    talk.draw(1.0f);
    last_choice = std::find_if(text_draws.begin(), text_draws.end(), [](const TextDraw& draw) {
        return draw.text == "LastChoice";
    });
    REQUIRE(last_choice != text_draws.end());
    CHECK(last_choice->position.y() >= last_choice->clip_top);
    CHECK(last_choice->position.y() + 16 <= last_choice->clip_bottom);

    talk.send_scroll(1000);
    text_draws.clear();
    talk.draw(1.0f);
    const auto selected = std::find_if(text_draws.begin(), text_draws.end(), [](const TextDraw& draw) {
        return draw.text == "Choice1";
    });
    REQUIRE(selected != text_draws.end());
    CHECK(selected->color == Text::MEDIUMBLUE);

    talk.send_key(KeyAction::NPCCHAT, true, false);
    CHECK(selected_options == std::vector<size_t>{1});
    talk.send_key(KeyAction::NPCCHAT, false, false);

    sent_packets.clear();
    talk.change_text(2000, 0, 0x0100, true, 0, "Next page");
    talk.makeactive();
    Constants::set_viewsize(800, 280);
    talk.update_screen(800, 280);
    bool next_visible = false;
    for (int16_t y = 0; y < 280 && !next_visible; y += 2)
    {
        for (int16_t x = 400; x < 800; x += 2)
        {
            if (talk.send_cursor(false, {x, y}).state == Cursor::CANCLICK)
            {
                next_visible = true;
                break;
            }
        }
    }
    CHECK(next_visible);
    talk.send_key(KeyAction::NPCCHAT, true, false);
    REQUIRE(sent_packets.size() == 1);
    CHECK(sent_packets.back().back() == 1);
    Constants::set_viewsize(800, 600);
}

TEST_CASE("NPC chat advances text, accepts a yes prompt, and completes client quest pages")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile npc_file("Npc.nx", nl::nx::npc);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile quest_file("Quest.nx", nl::nx::quest);
    sent_packets.clear();

    jrc::UINpcTalk talk;
    talk.makeactive();
    talk.change_text(2000, 0, 0x0100, true, 0, "Next page");
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    REQUIRE(sent_packets.size() == 1);
    CHECK(sent_packets.back().back() == 1);

    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.makeactive();
    talk.change_text(2000, 2, 0, false, 0, "Accept?");
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    REQUIRE(sent_packets.size() == 2);
    CHECK(sent_packets.back().back() == 1);

    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.makeactive();
    talk.show_quest(2000, 1021, true, {"Quest details", "Accept?"}, {});
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(sent_packets.size() == 2);
    talk.send_key(jrc::KeyAction::NPCCHAT, false, false);
    talk.send_key(jrc::KeyAction::NPCCHAT, true, false);
    CHECK(sent_packets.size() == 3);
}

TEST_CASE("Short landscape NPC input retains its editor and footer across resize")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile npc("Npc.nx", nl::nx::npc);
    test_support::NxFile strings("String.nx", nl::nx::string);
    using namespace jrc;

    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(12, 0, 556, 320, true, false);
    sent_packets.clear();
    focused_editor = nullptr;
    Dialog talk;
    talk.show_input_prompt(2000, 0, "What should I call you?");
    ++cursor_press;
    REQUIRE(talk.send_cursor(true, talk.field_point()).handled);
    REQUIRE(focused_editor != nullptr);
    focused_editor->apply_browser_edit("Hero", 4);

    Constants::set_usable_ui(12, 0, 556, 105, true, false);
    talk.update_screen(Constants::viewwidth(), Constants::viewheight());
    talk.update();
    CHECK(Constants::usable_ui().contains(focused_editor->get_bounds().getrb()));
    CHECK(Constants::usable_ui().contains(talk.button_bounds(3).getrb()));
    CHECK(Constants::usable_ui().contains(talk.button_bounds(0).getrb()));
    CHECK(talk.button_bounds(0).height() >= Constants::ui_pixels(44));
    focused_editor->send_key(KeyType::ACTION, KeyAction::RETURN, true);
    REQUIRE(sent_packets.size() == 1);
    CHECK((sent_packets[0] == std::vector<int8_t>{60, 0, 2, 1, 4, 0, 'H', 'e', 'r', 'o'}));

    talk.show_input_prompt(2000, 0, "A second prompt");
    talk.send_key(0, true, true);
    REQUIRE(sent_packets.size() == 2);
    CHECK((sent_packets[1] == std::vector<int8_t>{60, 0, 2, -1, 0, 0}));
    Constants::set_usable_ui(0, 0, 568, 320, false, false);
    Constants::set_viewsize(800, 600);
}

TEST_CASE("NPC number input rejects invalid values and sends an accepted signed result")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile npc("Npc.nx", nl::nx::npc);
    test_support::NxFile strings("String.nx", nl::nx::string);
    using namespace jrc;

    Constants::set_viewsize(800, 600);
    sent_packets.clear();
    focused_editor = nullptr;
    Dialog talk;
    talk.show_input_prompt(2000, 0, "Pick a number", UINpcTalk::NumberPrompt{0, -3, 4});
    ++cursor_press;
    REQUIRE(talk.send_cursor(true, talk.field_point()).handled);
    REQUIRE(focused_editor != nullptr);
    focused_editor->apply_browser_edit("5", 1);
    focused_editor->send_key(KeyType::ACTION, KeyAction::RETURN, true);
    CHECK(talk.is_active());
    CHECK(sent_packets.empty());
    CHECK(focused_editor->get_text() == "5");
    focused_editor->apply_browser_edit("-2", 2);
    focused_editor->send_key(KeyType::ACTION, KeyAction::RETURN, true);
    REQUIRE(sent_packets.size() == 1);
    CHECK((sent_packets[0] == std::vector<int8_t>{60, 0, 3, 1, -2, -1, -1, -1}));
    CHECK_FALSE(talk.is_active());
}

TEST_CASE("NPC chat chooses the nearest active NPC and ignores an empty map")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile npc_file("Npc.nx", nl::nx::npc);
    test_support::NxFile strings("String.nx", nl::nx::string);
    sent_packets.clear();

    jrc::MapNpcs npcs;
    auto* objects = npcs.get_npcs();
    objects->add(std::make_unique<jrc::Npc>(2000, 10, false, 0, false, jrc::Point<int16_t>(100, 0)));
    objects->add(std::make_unique<jrc::Npc>(2000, 20, false, 0, false, jrc::Point<int16_t>(30, 0)));

    CHECK(npcs.interact_nearest({0, 0}));
    REQUIRE(sent_packets.size() == 1);
    CHECK(sent_packets.back()[2] == 20);

    objects->get(20)->deactivate();
    CHECK(npcs.interact_nearest({0, 0}));
    REQUIRE(sent_packets.size() == 2);
    CHECK(sent_packets.back()[2] == 10);

    npcs.clear();
    CHECK_FALSE(npcs.interact_nearest({0, 0}));
    CHECK(sent_packets.size() == 2);
}

TEST_CASE("Touch talk rechecks the nearest eligible NPC within both axes")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile npc_file("Npc.nx", nl::nx::npc);
    test_support::NxFile strings("String.nx", nl::nx::string);
    sent_packets.clear();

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
    CHECK(sent_packets.empty());

    add(2000, 13, {96, 48});
    add(2000, 14, {-15, -12});
    CHECK(npcs.has_nearby_npc({0, 0}));
    CHECK(sent_packets.empty());
    CHECK(npcs.interact_nearby({0, 0}));
    REQUIRE(sent_packets.size() == 1);
    CHECK(sent_packets.back()[2] == 14);

    npcs.remove(14);
    CHECK(npcs.interact_nearby({0, 0}));
    REQUIRE(sent_packets.size() == 2);
    CHECK(sent_packets.back()[2] == 13);

    CHECK(npcs.has_nearby_npc({0, 0}));
    objects->remove(13);
    CHECK_FALSE(npcs.interact_nearby({0, 0}));
    CHECK(sent_packets.size() == 2);
}

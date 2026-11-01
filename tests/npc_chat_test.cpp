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
    struct TextDraw { std::string text; jrc::Point<int16_t> position; int16_t clip_top; int16_t clip_bottom; jrc::Text::Color color; };
    std::vector<TextDraw> text_draws;

    class Dialog : public jrc::UINpcTalk
    {
    public:
        void select_next() { button_pressed(1); } // Next button.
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
    void Text::draw(const DrawArgument&) const {}
    void Text::change_text(const std::string& value) { text = value; }
    void Text::change_color(Color value) { color = value; }
    void Text::draw_clipped(const DrawArgument& args, Range<int16_t> clip) const
    {
        text_draws.push_back({text, args.getpos(), clip.first(), clip.second(), color});
    }

    UI::UI() : cursor_press_id(0), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return cursor_press_id; }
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

#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIHudMenus.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Audio/Audio.h"
#include "client/Configuration.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIGameOptions.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Net/Handlers/PlayerHandlers.h"
#include "client/Net/Packets/GameSettingsPackets.h"
#include "client/Net/OutPacket.h"
#include "client/Net/InPacket.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <vector>

namespace
{
    using namespace jrc;
    std::vector<KeyAction::Id> actions;
    std::vector<std::vector<int8_t>> settings_packets;
    uint64_t press_id = 0;
    Textfield* focused_field = nullptr;
    UIGameOptions* shown_options = nullptr;
    int audio_updates = 0;

    class OptionsState : public UIStateNull
    {
        UIElement* get(UIElement::Type type) override
        {
            return type == UIElement::GAMEOPTIONS ? shown_options : nullptr;
        }
    };

    void receive_settings(const std::vector<int8_t>& bytes)
    {
        InPacket packet(bytes.data(), bytes.size());
        const GameSettingsHandler handler;
        static_cast<const PacketHandler&>(handler).handle(packet);
    }

    class ProbeMainMenu : public UIMainMenu
    {
    public:
        explicit ProbeMainMenu(Point<int16_t> anchor = {}) : UIMainMenu(anchor) { set_type(TYPE); }

        Point<int16_t> button_center(uint16_t id) const
        {
            const auto bounds = buttons.at(id)->bounds(position);
            return { static_cast<int16_t>((bounds.l() + bounds.r()) / 2),
                     static_cast<int16_t>((bounds.t() + bounds.b()) / 2) };
        }

        Point<int16_t> empty_panel_point() const
        {
            return position + Point<int16_t>(dimension.x() - 3, dimension.y() - 3);
        }

        Point<int16_t> location() const { return position; }
        Point<int16_t> size() const { return dimension; }
    };

    class ProbeSystemMenu : public UISystemMenu
    {
    public:
        explicit ProbeSystemMenu(Point<int16_t> anchor) : UISystemMenu(anchor) {}
        Point<int16_t> location() const { return position; }
        Point<int16_t> size() const { return dimension; }
        Point<int16_t> button_center(uint16_t id) const
        {
            const auto bounds = buttons.at(id)->bounds(position);
            return { static_cast<int16_t>((bounds.l() + bounds.r()) / 2),
                     static_cast<int16_t>((bounds.t() + bounds.b()) / 2) };
        }
    };

    class ProbeGameOptions : public UIGameOptions
    {
    public:
        Point<int16_t> location() const { return position; }
    };

    const test_support::Draw* find_draw(uint32_t id)
    {
        auto found = std::find_if(test_support::draws.begin(), test_support::draws.end(),
            [id](const auto& draw) { return draw.bitmap.id() == id; });
        return found == test_support::draws.end() ? nullptr : &*found;
    }
}

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
    Text::Layout GraphicsGL::createlayout(const std::string&, Text::Font, Text::Alignment, int16_t, bool) { return {}; }
    void GraphicsGL::drawtext(const DrawArgument&, const std::string&, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*) {}
    ColorBox::ColorBox() : width(0), height(0), color(BLACK), opacity(0) {}
    UI::UI() : state(std::make_unique<OptionsState>()), cursor_press_id(0), enabled(true), quitted(false) {}
    void UI::apply_audio_settings() { ++audio_updates; }
    void UIStatusbar::send_chatline(const std::string&, UIChatbar::LineType) {}
    void UI::send_menu(KeyAction::Id action) { actions.push_back(action); }
    void UI::quit() { quitted = true; }
    void UI::focus_textfield(Textfield* field) { focusedtextfield = field; focused_field = field; }
    void UI::blur_textfield(Textfield*) { focusedtextfield = {}; }
    void UI::remove_textfield() { focusedtextfield = {}; }
    uint64_t UI::get_cursor_press_id() const { return press_id; }
    Keyboard::Keyboard() {}
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
    void OutPacket::dispatch() { settings_packets.push_back(data()); }
}

TEST_CASE("HUD menus use native popup artwork at stable opacity and dock anchors")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    actions.clear();

    ProbeMainMenu menu({712, 554});
    ProbeSystemMenu system({769, 554});
    const auto main_src = nl::nx::ui["StatusBar2.img"]["mainBar"]["Menu"];
    const auto system_src = nl::nx::ui["StatusBar2.img"]["mainBar"]["System"];
    const auto main_top_id = main_src["backgrnd"]["0"].get_bitmap().id();
    const auto main_tile_id = main_src["backgrnd"]["1"].get_bitmap().id();
    const auto main_bottom_id = main_src["backgrnd"]["2"].get_bitmap().id();
    const auto system_top_id = system_src["backgrnd"]["0"].get_bitmap().id();
    const auto system_tile_id = system_src["backgrnd"]["1"].get_bitmap().id();
    const auto system_bottom_id = system_src["backgrnd"]["2"].get_bitmap().id();

    CHECK(menu.location().x() == 673);
    CHECK(menu.size().x() == 79);
    CHECK(menu.location().y() + menu.size().y() == 532);
    CHECK(system.location().x() == 721);
    CHECK(system.location().y() + system.size().y() == 532);

    test_support::draws.clear();
    menu.draw(0.1f);
    const auto* top = find_draw(main_top_id);
    const auto* tile = find_draw(main_tile_id);
    const auto* bottom = find_draw(main_bottom_id);
    REQUIRE(top);
    REQUIRE(tile);
    REQUIRE(bottom);
    CHECK(top->bounds.width() == 79);
    CHECK(top->bounds.height() == 34);
    CHECK(tile->bounds.height() == 74);
    CHECK(bottom->bounds.height() == 41);
    CHECK(top->opacity == 1.0f);
    CHECK(tile->opacity == 1.0f);
    CHECK(bottom->opacity == 1.0f);
    const auto low_alpha_background = test_support::draws;

    test_support::draws.clear();
    menu.draw(0.9f);
    CHECK(test_support::draws.size() == low_alpha_background.size());
    for (size_t i = 0; i < std::min(test_support::draws.size(), low_alpha_background.size()); ++i)
    {
        CHECK(test_support::draws[i].bitmap.id() == low_alpha_background[i].bitmap.id());
        CHECK(test_support::draws[i].bounds.getlt() == low_alpha_background[i].bounds.getlt());
        CHECK(test_support::draws[i].bounds.getrb() == low_alpha_background[i].bounds.getrb());
        CHECK(test_support::draws[i].opacity == 1.0f);
    }

    test_support::draws.clear();
    system.draw(0.9f);
    top = find_draw(system_top_id);
    bottom = find_draw(system_bottom_id);
    REQUIRE(top);
    REQUIRE(bottom);
    CHECK(top->bounds.t() == system.location().y());
    CHECK(bottom->bounds.b() == system.location().y() + system.size().y());
    CHECK(top->opacity == 1.0f);
    CHECK(bottom->opacity == 1.0f);
    CHECK(find_draw(system_tile_id));
    test_support::snapshot(test_support::artifact("hud-system-menu.ppm"), 800, 600);

    test_support::draws.clear();
    menu.draw(0.1f);
    test_support::snapshot(test_support::artifact("hud-main-menu.ppm"), 800, 600);
}

TEST_CASE("Open HUD menus track their dock anchors and stay on screen after resize")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    ProbeMainMenu main({712, 554});
    ProbeSystemMenu system({769, 554});

    Constants::set_viewsize(1280, 720);
    main.update_screen(1280, 720);
    system.update_screen(1280, 720);

    CHECK(main.location().x() == 1153);
    CHECK(main.location().y() + main.size().y() == 652);
    CHECK(system.location().x() == 1201);
    CHECK(system.location().y() + system.size().y() == 652);
    CHECK(main.location().x() >= 0);
    CHECK(main.location().x() + main.size().x() <= 1280);
    CHECK(system.location().x() >= 0);
    CHECK(system.location().x() + system.size().x() <= 1280);

    Constants::set_viewsize(640, 480);
    main.update_screen(640, 480);
    system.update_screen(640, 480);
    CHECK(main.location().x() == 513);
    CHECK(main.location().y() + main.size().y() == 412);
    CHECK(system.location().x() == 561);
    CHECK(system.location().y() + system.size().y() == 412);

    ProbeMainMenu keyboard_menu;
    CHECK(keyboard_menu.location().y() + keyboard_menu.size().y() == 412);
    Constants::set_viewsize(1280, 720);
    keyboard_menu.update_screen(1280, 720);
    CHECK(keyboard_menu.location().y() + keyboard_menu.size().y() == 652);
}

TEST_CASE("Main menu dispatches one action per click and dismisses on Escape press")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    actions.clear();

    ProbeMainMenu menu({712, 554});
    const auto equip_button = menu.button_center(0);
    REQUIRE(menu.is_active());
    ++press_id;
    CHECK(menu.send_cursor(true, equip_button).handled);
    CHECK((actions == std::vector<KeyAction::Id>{KeyAction::EQUIPS}));
    CHECK_FALSE(menu.is_active());

    menu.send_cursor(true, equip_button);
    menu.send_cursor(false, equip_button);
    CHECK((actions == std::vector<KeyAction::Id>{KeyAction::EQUIPS}));

    ProbeMainMenu untouched({712, 554});
    ++press_id;
    CHECK_FALSE(untouched.send_cursor(true, untouched.empty_panel_point()).handled);
    CHECK((actions == std::vector<KeyAction::Id>{KeyAction::EQUIPS}));
    CHECK(untouched.is_active());

    untouched.send_key(0, false, true);
    CHECK(untouched.is_active());
    untouched.send_key(0, true, false);
    CHECK(untouched.is_active());
    untouched.send_key(0, true, true);
    CHECK_FALSE(untouched.is_active());
}

TEST_CASE("System menu opens key settings and closes")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    actions.clear();

    ProbeSystemMenu menu({769, 554});
    const auto key_setting = menu.button_center(0);
    ++press_id;
    CHECK(menu.send_cursor(true, key_setting).handled);
    CHECK((actions == std::vector<KeyAction::Id>{KeyAction::KEYCONFIG}));
    CHECK_FALSE(menu.is_active());
}

TEST_CASE("The shared auto HP setting starts at 50 percent and validates changes")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    PetHPThreshold defaults;
    CHECK(defaults.load() == 50);
    Setting<PetHPThreshold>::get().save(50);
    UIEnterNumber prompt("Auto HP threshold (%)", [](int32_t value)
        { Setting<PetHPThreshold>::get().save(static_cast<uint8_t>(value)); }, 0, 100, 50);
    REQUIRE(focused_field);
    for (const auto& invalid : {"101", "-1", "garbage"})
    {
        focused_field->change_text(invalid);
        prompt.send_key(KeyAction::RETURN, true, false);
        CHECK(prompt.is_active());
        CHECK(Setting<PetHPThreshold>::get().load() == 50);
    }
    focused_field->change_text("30");
    prompt.send_key(KeyAction::RETURN, true, false);
    CHECK_FALSE(prompt.is_active());
    CHECK(Setting<PetHPThreshold>::get().load() == 30);
    Setting<PetHPThreshold>::get().save(50);
}

TEST_CASE("Game options apply edits immediately and submit once without waiting for a save response")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    GameSettings{}.store();
    GameSettings::ready = true;
    settings_packets.clear();
    UIGameOptions options;
    test_support::draws.clear();
    options.draw(1.0f);
    test_support::snapshot(test_support::artifact("game-options.ppm"), 800, 600);
    const auto previous_audio_updates = audio_updates;
    options.send_key(KeyAction::RIGHT, true, false);
    CHECK(Setting<BGMVolume>::get().load() == 51);
    CHECK(audio_updates == previous_audio_updates + 1);
    options.send_key(KeyAction::RETURN, true, false);
    REQUIRE(settings_packets.size() == 1);
    InPacket packet(settings_packets[0].data(), settings_packets[0].size());
    CHECK(packet.read_short() == 480);
    CHECK(packet.read_byte() == 1);
    CHECK(packet.read_byte() == 51);
    CHECK(Setting<BGMVolume>::get().load() == 51);
    CHECK(audio_updates == previous_audio_updates + 1);
    CHECK_FALSE(options.is_active());
    options.send_key(KeyAction::RETURN, true, false);
    CHECK(settings_packets.size() == 1);
}

TEST_CASE("Late save responses cannot undo newer settings or close a reopened options panel")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    GameSettings{}.store();
    GameSettings::ready = true;
    settings_packets.clear();
    UIGameOptions first;
    first.send_key(KeyAction::RIGHT, true, false);
    first.send_key(KeyAction::RETURN, true, false);
    REQUIRE(settings_packets.size() == 1);
    const auto old_save = settings_packets.front();
    UIGameOptions second;
    second.send_key(KeyAction::RIGHT, true, false);
    second.send_key(KeyAction::RETURN, true, false);
    CHECK(Setting<BGMVolume>::get().load() == 52);
    UIGameOptions reopened;
    shown_options = &reopened;
    reopened.send_key(KeyAction::RIGHT, true, false);
    const auto previous_audio_updates = audio_updates;
    receive_settings({old_save.begin() + 2, old_save.end()});
    CHECK(reopened.is_active());
    CHECK(Setting<BGMVolume>::get().load() == 53);
    CHECK(audio_updates == previous_audio_updates);
    receive_settings({2});
    CHECK(reopened.is_active());
    CHECK(Setting<BGMVolume>::get().load() == 53);
    reopened.send_key(KeyAction::RETURN, true, false);
    CHECK_FALSE(reopened.is_active());
    CHECK(Setting<BGMVolume>::get().load() == 53);
    shown_options = nullptr;
}

TEST_CASE("Game options discard cancelled edits and clamp keyboard percentages")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    GameSettings{{0, 100, 50, 50}, true, false}.store();
    GameSettings::ready = true;
    settings_packets.clear();
    UIGameOptions cancelled;
    const auto previous_audio_updates = audio_updates;
    cancelled.send_key(KeyAction::RIGHT, true, false);
    for (int i = 0; i < 4; ++i) cancelled.send_key(KeyAction::TAB, true, false);
    cancelled.send_key(KeyAction::SPACE, true, false);
    CHECK_FALSE(Setting<BGMMuted>::get().load());
    CHECK(audio_updates == previous_audio_updates + 2);
    cancelled.send_key(0, true, true);
    CHECK_FALSE(cancelled.is_active());
    CHECK(settings_packets.empty());
    CHECK(Setting<BGMVolume>::get().load() == 0);
    CHECK(Setting<BGMMuted>::get().load());
    CHECK(audio_updates == previous_audio_updates + 3);

    UIGameOptions threshold;
    threshold.send_key(KeyAction::TAB, true, false);
    threshold.send_key(KeyAction::TAB, true, false);
    threshold.send_key(KeyAction::RIGHT, true, false);
    CHECK(Setting<PetHPThreshold>::get().load() == 51);
    threshold.send_key(0, true, true);
    CHECK(Setting<PetHPThreshold>::get().load() == 50);
    CHECK(settings_packets.empty());

    UIGameOptions options;
    options.send_key(KeyAction::LEFT, true, false);
    options.send_key(KeyAction::TAB, true, false);
    options.send_key(KeyAction::RIGHT, true, false);
    options.send_key(KeyAction::RETURN, true, false);
    REQUIRE(settings_packets.size() == 1);
    CHECK(settings_packets[0][3] == 0);
    CHECK(settings_packets[0][4] == 100);
    CHECK(settings_packets[0][5] == 1);
    GameSettings{}.store();
}

TEST_CASE("Game options roll back on destruction without undoing later settings")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    GameSettings{}.store();
    GameSettings::ready = true;
    {
        UIGameOptions replaced;
        replaced.send_key(KeyAction::RIGHT, true, false);
    }
    CHECK(Setting<BGMVolume>::get().load() == 50);
    {
        UIGameOptions cancelled;
        cancelled.send_key(KeyAction::RIGHT, true, false);
        cancelled.send_key(0, true, true);
        Setting<BGMVolume>::get().save(70);
    }
    CHECK(Setting<BGMVolume>::get().load() == 70);
    GameSettings{}.store();
}

TEST_CASE("Game options keep the volume when muted and let users close after a load failure")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    GameSettings{}.store();
    GameSettings::ready = true;
    settings_packets.clear();
    UIGameOptions options;
    for (int i = 0; i < 4; ++i) options.send_key(KeyAction::TAB, true, false);
    options.send_key(KeyAction::SPACE, true, false);
    options.send_key(KeyAction::RETURN, true, false);
    REQUIRE(settings_packets.size() == 1);
    CHECK(settings_packets[0][3] == 50);
    CHECK(settings_packets[0][5] == 1);
    CHECK(Setting<BGMMuted>::get().load());

    GameSettings::ready = false;
    GameSettings::loading = false;
    settings_packets.clear();
    UIGameOptions loading;
    REQUIRE(settings_packets.size() == 1);
    CHECK(settings_packets[0].size() == 3);
    loading.send_key(KeyAction::RIGHT, true, false);
    receive_settings({2});
    CHECK_FALSE(GameSettings::loading);
    loading.send_key(KeyAction::RETURN, true, false);
    CHECK_FALSE(loading.is_active());
    CHECK(settings_packets.size() == 1);
    CHECK(Setting<BGMVolume>::get().load() == 50);
    UIGameOptions retry;
    CHECK(settings_packets.size() == 2);
    retry.send_key(0, true, true);
    CHECK_FALSE(retry.is_active());
    GameSettings::loading = false;
    GameSettings::ready = true;
}

TEST_CASE("Loaded account settings populate an open panel and malformed responses change nothing")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    GameSettings{}.store();
    GameSettings::ready = false;
    GameSettings::loading = false;
    UIGameOptions options;
    shown_options = &options;
    for (const auto& invalid : {std::vector<int8_t>{3}, {2, 0}, {0, 30}, {1, 30}})
    {
        CHECK_THROWS_AS(receive_settings(invalid), PacketError);
        CHECK(Setting<BGMVolume>::get().load() == 50);
        CHECK_FALSE(GameSettings::ready);
    }
    auto response = GameSettingsPacket(GameSettings{{30, 40, 20, 10}, false, true}).data();
    response.erase(response.begin(), response.begin() + 2);
    response[0] = 0;
    receive_settings(response);
    CHECK(GameSettings::ready);
    CHECK_FALSE(GameSettings::loading);
    CHECK(options.is_active());
    options.send_key(KeyAction::RIGHT, true, false);
    options.send_key(KeyAction::RETURN, true, false);
    CHECK_FALSE(options.is_active());
    CHECK(Setting<BGMVolume>::get().load() == 31);
    CHECK(Setting<MPThreshold>::get().load() == 10);
    CHECK_FALSE(Setting<BGMMuted>::get().load());
    shown_options = nullptr;
}

TEST_CASE("Game options mouse controls apply slider and mute changes and submit once")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    GameSettings{}.store();
    GameSettings::ready = true;
    settings_packets.clear();
    ProbeGameOptions options;
    const auto click = [&](Point<int16_t> local)
    {
        ++press_id;
        CHECK(options.send_cursor(true, options.location() + local).handled);
        options.send_cursor(false, options.location() + local);
    };
    const auto previous_audio_updates = audio_updates;
    click({231, 35});
    CHECK(Setting<BGMMuted>::get().load());
    CHECK(audio_updates == previous_audio_updates + 1);
    const auto slider = options.location() + Point<int16_t>(119, 66);
    ++press_id;
    auto cursor = options.send_cursor(true, slider);
    CHECK(cursor.state == Cursor::CLICKING);
    cursor = options.send_cursor(cursor.state == Cursor::CLICKING, slider + Point<int16_t>(3, 0));
    CHECK(cursor.state == Cursor::CLICKING);
    const auto outside = slider + Point<int16_t>(400, 0);
    CHECK(options.remove_cursor(cursor.state == Cursor::CLICKING, outside));
    cursor = options.send_cursor(false, outside);
    CHECK(cursor.state == Cursor::IDLE);
    CHECK(Setting<SFXVolume>::get().load() == 100);
    test_support::draws.clear();
    options.draw(1.0f);
    test_support::snapshot(test_support::artifact("game-options-checked.ppm"), 800, 600);
    CHECK_FALSE(options.send_cursor(true, options.location() + Point<int16_t>(119, 210)).handled);
    click({119, 156});
    REQUIRE(settings_packets.size() == 1);
    CHECK(settings_packets[0][3] == 50);
    CHECK(settings_packets[0][4] == 100);
    CHECK(settings_packets[0][5] == 1);
    CHECK(settings_packets[0][9] == 0);
    CHECK_FALSE(options.is_active());
}

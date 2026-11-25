#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>
#include "client/IO/UI.h"
#include "client/IO/HudStyle.h"
#include "client/IO/Components/UIHudLayout.h"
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
#include "client/IO/UITypes/UIWorldMap.h"
#include "client/IO/UITypes/UIQuestLog.h"
#include "client/Gameplay/Stage.h"
#include "client/Character/Inventory/Inventory.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <cmath>
#include <GLFW/glfw3.h>
#include <iterator>
#include <stdexcept>
#include <vector>

#define private public
#include "client/IO/UITypes/UIMiniMap.h"
#include "client/IO/UITypes/UIQuestTracker.h"
#undef private

namespace
{
    using namespace jrc;
    std::vector<KeyAction::Id> actions;
    std::vector<std::vector<int8_t>> settings_packets;
    uint64_t press_id = 0;
    Textfield* focused_field = nullptr;
    UIGameOptions* shown_options = nullptr;
    UIMiniMap* shown_minimap = nullptr;
    UIQuestLog* shown_journal = nullptr;
    int16_t opened_quest = -1;
    UIElement* shown_front = nullptr;
    std::vector<UIElement::Type> opened_panels;
    Keyboard::Mapping f11_mapping{};
    int audio_updates = 0;

    class ProbeFrontElement : public UIElement
    {
    public:
        explicit ProbeFrontElement(Type front_type) : UIElement() { set_type(front_type); }
    };

    class OptionsState : public UIStateNull
    {
        UIElement* get(UIElement::Type type) override
        {
            if (type == UIElement::GAMEOPTIONS) return shown_options;
            if (type == UIElement::MINIMAP) return shown_minimap;
            if (type == UIElement::QUESTLOG) return shown_journal;
            return nullptr;
        }
        Iterator pre_add(UIElement::Type type, bool, bool) override
        {
            opened_panels.push_back(type);
            return {nullptr, UIElement::NUM_TYPES};
        }
        UIElement* get_front(const std::list<UIElement::Type>&) override { return shown_front; }
    };

    void touch_landscape(int16_t height = 320)
    {
        Constants::set_viewport_metrics(568, height, 1);
        Constants::set_usable_ui(12, 0, 550, height, true, false);
    }

    Point<int16_t> midpoint(const Rectangle<int16_t>& area)
    {
        return {area.get_horizontal().center(), area.get_vertical().center()};
    }

    void receive_settings(const std::vector<int8_t>& bytes)
    {
        InPacket packet(bytes.data(), bytes.size());
        const GameSettingsHandler handler;
        static_cast<const PacketHandler&>(handler).handle(packet);
    }

    void receive_legacy_quickslots(const std::vector<int8_t>& bytes)
    {
        InPacket packet(bytes.data(), bytes.size());
        const QuickslotInitHandler handler;
        static_cast<const PacketHandler&>(handler).handle(packet);
    }

    void receive_extended_quickslots(const std::vector<int8_t>& bytes)
    {
        InPacket packet(bytes.data(), bytes.size());
        const ExtendedQuickslotHandler handler;
        static_cast<const PacketHandler&>(handler).handle(packet);
    }

    class ProbeMainMenu : public UIMainMenu
    {
    public:
        explicit ProbeMainMenu(Point<int16_t> anchor = {}) : UIMainMenu(anchor) { set_type(TYPE); }

        Point<int16_t> button_center(uint16_t id) const
        {
            return midpoint(button_bounds(id));
        }

        Rectangle<int16_t> button_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool button_active(uint16_t id) const { return buttons.at(id)->is_active(); }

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
        void press_button(uint16_t id) { button_pressed(id); }
        Point<int16_t> button_point(uint16_t id) const
        {
            const auto bounds = buttons.at(id)->bounds({});
            return {static_cast<int16_t>((bounds.l() + bounds.r()) / 2),
                static_cast<int16_t>((bounds.t() + bounds.b()) / 2)};
        }
        Point<int16_t> ok_point() const { return button_point(0); }
    };

    class ProbeMiniMap : public UIMiniMap
    {
    public:
        using UIMiniMap::UIMiniMap;
        void set_location(Point<int16_t> value) { position = value; }
        Point<int16_t> location() const { return position; }
        Point<int16_t> size() const { return dimension; }
        void load_map_for_test(int32_t id, nl::node source)
        {
            mapid = id;
            map_node = source;
            has_map = static_cast<bool>(source["miniMap"]);
            type = MAX;
            classic_type = MAX;
            update_text();
            update_buttons();
            update_canvas();
            update_static_markers();
        }
        int16_t canvas_width() const { return map_sprite.width(); }
        int16_t canvas_height() const { return map_sprite.height(); }
        int16_t normal_width() const { return normal_dimensions.x(); }
        float canvas_scale() const { return map_sprite_scale; }
        void set_map_visible(bool visible) { has_map = visible; }
        bool buttons_inactive() const
        {
            return std::all_of(buttons.begin(), buttons.end(), [](const auto& button) {
                return !button.second->is_active();
            });
        }
    };

    class ProbeQuestTracker : public UIQuestTracker
    {
    public:
        using UIQuestTracker::UIQuestTracker;
        Point<int16_t> location() const { return position; }
        Point<int16_t> size() const { return dimension; }
        bool button_active(uint16_t id) const { return buttons.at(id)->is_active(); }
        void press(uint16_t id) { button_pressed(id); }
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
    ColorBox::ColorBox(int16_t width, int16_t height, Geometry::Color color, float opacity)
        : width(width), height(height), color(color), opacity(opacity) {}
    void ColorBox::draw(const DrawArgument&) const {}
    UI::UI() : state(std::make_unique<OptionsState>()), cursor_press_id(0), enabled(true), quitted(false) {}
    void UI::apply_audio_settings() { ++audio_updates; }
    Keyboard& UI::get_keyboard() { return keyboard; }
    void UI::clear_tooltip(Tooltip::Parent) {}
    void UI::show_text(Tooltip::Parent, const std::string&) {}
    void UI::show_map(Tooltip::Parent, const std::string&, const std::string&, int32_t, bool, bool) {}
    void UIStatusbar::send_chatline(const std::string&, UIChatbar::LineType) {}
    void UI::send_menu(KeyAction::Id action) { actions.push_back(action); }
    void UI::quit() { quitted = true; }
    void UI::focus_textfield(Textfield* field) { focusedtextfield = field; focused_field = field; }
    void UI::blur_textfield(Textfield*) { focusedtextfield = {}; }
    void UI::remove_textfield() { focusedtextfield = {}; }
    uint64_t UI::get_cursor_press_id() const { return press_id; }
    Keyboard::Keyboard() {}
    Keyboard::Mapping Keyboard::get_mapping(int32_t keycode) const
    {
        return keycode == GLFW_KEY_F11 ? f11_mapping : Mapping{};
    }
    const Keyboard::Quickslots& Keyboard::get_quickslots() const { return quickslots; }
    uint64_t Keyboard::get_quickslots_revision() const { return quickslots_revision; }
    bool Keyboard::get_quickslots_needs_save() const { return quickslots_needs_save; }
    bool Keyboard::set_quickslots(const Quickslots& keys)
    {
        if (keys.size() < MIN_QUICKSLOTS || keys.size() > MAX_QUICKSLOTS || quickslots == keys) return false;
        quickslots = keys;
        ++quickslots_revision;
        quickslots_needs_save = true;
        return true;
    }
    bool Keyboard::set_quickslots_from_server(const Quickslots& keys)
    {
        if (keys.size() < MIN_QUICKSLOTS || keys.size() > MAX_QUICKSLOTS) return false;
        const bool changed = quickslots != keys;
        quickslots = keys;
        quickslots_needs_save = false;
        return changed;
    }
    void Keyboard::acknowledge_quickslots(const Quickslots& keys)
    {
        if (keys.size() >= MIN_QUICKSLOTS && keys.size() <= MAX_QUICKSLOTS)
            quickslots_needs_save = quickslots != keys;
    }
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
    Stage& Stage::get() { throw std::logic_error("unexpected minimap stage access"); }
    MapNpcs& Stage::get_npcs() { static MapNpcs npcs; return npcs; }
    MapChars& Stage::get_chars() { static MapChars chars; return chars; }
    int32_t Stage::get_mapid() const { return -1; }
    Player& Stage::get_player() { throw std::logic_error("unexpected quest log stage access"); }
    CharStats& Player::get_stats() { throw std::logic_error("unexpected quest log player access"); }
    Inventory& Player::get_inventory() { throw std::logic_error("unexpected quest log player access"); }
    Questlog& Player::get_quests() { throw std::logic_error("unexpected quest log player access"); }
    UIWorldMap::UIWorldMap() : UIDragElement<PosMAP>({1, 0}) {}
    void UIWorldMap::draw(float) const {}
    void UIWorldMap::update_screen(int16_t, int16_t) {}
    void UIWorldMap::update() {}
    void UIWorldMap::toggle_active() {}
    bool UIWorldMap::remove_window_cursor(bool, Point<int16_t>) { return false; }
    UIElement::CursorResult UIWorldMap::send_window_cursor(bool, Point<int16_t>) { return {}; }
    void UIWorldMap::send_key(int32_t, bool, bool) {}
    Button::State UIWorldMap::button_pressed(uint16_t) { return Button::NORMAL; }
    UIQuestLog::UIQuestLog(const CharStats& stats, const Inventory& inventory, const Questlog& questlog)
        : UIDragElement<PosQUEST>({1, 0}), stats(stats), inventory(inventory), questlog(questlog) {}
    void UIQuestLog::draw(float) const {}
    void UIQuestLog::send_key(int32_t, bool, bool) {}
    void UIQuestLog::send_scroll(double) {}
    UIElement::CursorResult UIQuestLog::send_window_cursor(bool, Point<int16_t>) { return {}; }
    bool UIQuestLog::remove_window_cursor(bool, Point<int16_t>) { return false; }
    void UIQuestLog::update_screen(int16_t, int16_t) {}
    UIElement::Type UIQuestLog::get_type() const { return TYPE; }
    void UIQuestLog::refresh() {}
    void UIQuestLog::show_quest(int16_t qid) { opened_quest = qid; }
    Button::State UIQuestLog::button_pressed(uint16_t) { return Button::NORMAL; }
    void OutPacket::dispatch() { settings_packets.push_back(data()); }
}

TEST_CASE("Fullscreen shortcut yields to mapped keys and the Quickslot editor")
{
    using namespace jrc;
    f11_mapping = {};
    shown_front = nullptr;
    CHECK(UI::get().allows_shortcut(GLFW_KEY_F11));

    f11_mapping = {KeyType::SKILL, 1001005};
    CHECK_FALSE(UI::get().allows_shortcut(GLFW_KEY_F11));
    f11_mapping = {KeyType::ITEM, 2000000};
    CHECK_FALSE(UI::get().allows_shortcut(GLFW_KEY_F11));

    f11_mapping = {};
    ProbeFrontElement quickslot(UIElement::QUICKSLOTCONFIG);
    shown_front = &quickslot;
    CHECK_FALSE(UI::get().allows_shortcut(GLFW_KEY_F11));

    ProbeFrontElement notice(UIElement::NOTICE);
    shown_front = &notice;
    CHECK(UI::get().allows_shortcut(GLFW_KEY_F11));
    shown_front = nullptr;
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

TEST_CASE("Touch drawer dispatches the existing menus and scrolls to hidden actions")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    touch_landscape();
    actions.clear();
    opened_panels.clear();
    ProbeMainMenu menu;
    const std::vector<KeyAction::Id> expected{KeyAction::EQUIPS, KeyAction::INVENTORY,
        KeyAction::QUESTLOG, KeyAction::SKILLBOOK, KeyAction::CHARSTATS, KeyAction::CASHSHOP, KeyAction::MTS};
    for (uint16_t id = 0; id < expected.size(); ++id)
    {
        menu.makeactive();
        REQUIRE(menu.button_active(id));
        const auto bounds = menu.button_bounds(id);
        CHECK(bounds.height() >= Constants::ui_pixels(44));
        CHECK(bounds.width() >= Constants::ui_pixels(44));
        CHECK(TouchHudLayout::current().drawer.contains(bounds.getlt()));
        CHECK(TouchHudLayout::current().drawer.contains(bounds.getrb()));
        ++press_id;
        CHECK(menu.send_cursor(true, menu.button_center(id)).handled);
        CHECK_FALSE(menu.is_active());
        menu.send_cursor(true, menu.button_center(id));
    }
    CHECK(actions == expected);
    CHECK(opened_panels.empty());

    touch_landscape(190);
    menu.update_screen(Constants::viewwidth(), Constants::viewheight());
    menu.makeactive();
    CHECK_FALSE(menu.button_active(7));
    menu.send_scroll(-1.0);
    REQUIRE(menu.button_active(7));
    CHECK_FALSE(menu.button_active(0));
    ++press_id;
    CHECK(menu.send_cursor(true, menu.button_center(7)).handled);
    CHECK_FALSE(menu.is_active());
    CHECK((opened_panels == std::vector<UIElement::Type>{UIElement::SYSTEMMENU}));
    CHECK(actions == expected);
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

TEST_CASE("Compact game options keep touch slider edits and cancel after resize")
{
    using namespace jrc;
    struct RestoreView
    {
        ~RestoreView()
        {
            Constants::set_viewsize(800, 600);
            Constants::set_usable_ui(0, 0, 800, 600, false, false);
        }
    } restore_view;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(18, 5, 550, 316, true, false);
    GameSettings{{50, 50, 50, 50}, false, false}.store();
    GameSettings::ready = true;
    settings_packets.clear();
    ProbeGameOptions options;

    const auto start = options.location() + Point<int16_t>(117, 24);
    const auto end = options.location() + Point<int16_t>(168, 24);
    CHECK(options.send_cursor(false, start).state == Cursor::CANGRAB);
    ++press_id;
    CHECK(options.send_cursor(true, start).handled);
    CHECK(options.send_cursor(true, end).handled);
    CHECK(options.send_cursor(false, end).handled);
    CHECK(Setting<BGMVolume>::get().load() == 93);

    Constants::set_usable_ui(84, 70, 500, 280, true, false);
    options.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK(Setting<BGMVolume>::get().load() == 93);
    const auto cancel = options.location() + options.button_point(1);
    CHECK(Constants::usable_ui().contains(cancel));
    ++press_id;
    CHECK(options.send_cursor(true, cancel).handled);
    CHECK_FALSE(options.is_active());
    CHECK(Setting<BGMVolume>::get().load() == 50);
    CHECK(settings_packets.empty());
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
    click(options.ok_point());
    REQUIRE(settings_packets.size() == 1);
    CHECK(settings_packets[0][3] == 50);
    CHECK(settings_packets[0][4] == 100);
    CHECK(settings_packets[0][5] == 1);
    CHECK(settings_packets[0][9] == 0);
    CHECK_FALSE(options.is_active());
}

TEST_CASE("HUD selector keeps keyboard choices as a draft until OK and discards Cancel and Escape")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    set_hud_style(HudStyle::MODERN);
    GameSettings{}.store();
    GameSettings::ready = true;
    GameSettings::loading = false;
    settings_packets.clear();

    ProbeGameOptions cancelled;
    for (int i = 0; i < 6; ++i) cancelled.send_key(KeyAction::TAB, true, false);
    cancelled.send_key(KeyAction::RIGHT, true, false);
    CHECK(hud_style() == HudStyle::MODERN);
    cancelled.press_button(1);
    CHECK(hud_style() == HudStyle::MODERN);

    ProbeGameOptions escaped;
    for (int i = 0; i < 6; ++i) escaped.send_key(KeyAction::TAB, true, false);
    escaped.send_key(KeyAction::SPACE, true, false);
    escaped.send_key(0, true, true);
    CHECK(escaped.is_active());
    escaped.send_key(0, true, true);
    CHECK_FALSE(escaped.is_active());
    CHECK(hud_style() == HudStyle::MODERN);
    CHECK(settings_packets.empty());
}

TEST_CASE("HUD selector mouse choice is committed once by OK")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    set_hud_style(HudStyle::MODERN);
    GameSettings{}.store();
    GameSettings::ready = true;
    GameSettings::loading = false;
    settings_packets.clear();
    ProbeGameOptions options;
    const auto click = [&](Point<int16_t> local)
    {
        ++press_id;
        const auto point = options.location() + local;
        CHECK(options.send_cursor(true, point).handled);
        options.send_cursor(false, point);
    };

    click({100, 155});
    const Point<int16_t> classic_row{190, 132};
    ++press_id;
    const auto choice = options.location() + classic_row;
    CHECK(options.send_cursor(true, choice).handled);
    CHECK(options.send_cursor(true, choice).handled);
    CHECK(options.send_cursor(true, choice + Point<int16_t>(20, 0)).handled);
    options.send_cursor(false, choice);
    CHECK(Setting<MPThreshold>::get().load() == 50);
    CHECK(hud_style() == HudStyle::MODERN);
    options.press_button(0);
    CHECK(hud_style() == HudStyle::CLASSIC);
    CHECK(Setting<MPThreshold>::get().load() == 50);
    REQUIRE(settings_packets.size() == 1);
    options.press_button(0);
    CHECK(settings_packets.size() == 1);
    set_hud_style(HudStyle::MODERN);
}

TEST_CASE("HUD selector choice survives late settings and can commit without account settings")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    set_hud_style(HudStyle::MODERN);
    GameSettings{}.store();
    GameSettings::ready = false;
    GameSettings::loading = false;
    settings_packets.clear();

    ProbeGameOptions loaded;
    shown_options = &loaded;
    for (int i = 0; i < 6; ++i) loaded.send_key(KeyAction::TAB, true, false);
    loaded.send_key(KeyAction::RIGHT, true, false);
    auto response = GameSettingsPacket(GameSettings{{30, 40, 20, 10}, false, true}).data();
    response.erase(response.begin(), response.begin() + 2);
    response[0] = 0;
    receive_settings(response);
    CHECK(loaded.is_active());
    CHECK(hud_style() == HudStyle::MODERN);
    loaded.press_button(0);
    CHECK(hud_style() == HudStyle::CLASSIC);
    CHECK(settings_packets.size() == 2);
    shown_options = nullptr;

    set_hud_style(HudStyle::MODERN);
    GameSettings::ready = false;
    GameSettings::loading = false;
    settings_packets.clear();
    ProbeGameOptions unavailable;
    for (int i = 0; i < 6; ++i) unavailable.send_key(KeyAction::TAB, true, false);
    unavailable.send_key(KeyAction::RIGHT, true, false);
    receive_settings({2});
    unavailable.press_button(0);
    CHECK(hud_style() == HudStyle::CLASSIC);
    CHECK_FALSE(unavailable.is_active());
    CHECK(settings_packets.size() == 1);
    set_hud_style(HudStyle::MODERN);
    GameSettings::ready = true;
    GameSettings::loading = false;
}

TEST_CASE("Legacy quickslot handler preserves expanded saved slots")
{
    using namespace jrc;
    Keyboard::Quickslots saved(24, 99);
    REQUIRE(UI::get().get_keyboard().set_quickslots(saved));
    std::vector<int8_t> bytes{1};
    for (int32_t key : {42, 82, 71, 73, 29, 83, 79, 81})
        for (int shift = 0; shift < 32; shift += 8)
            bytes.push_back(static_cast<int8_t>(static_cast<uint32_t>(key) >> shift));
    receive_legacy_quickslots(bytes);
    const auto& actual = UI::get().get_keyboard().get_quickslots();
    CHECK(std::vector<uint8_t>(actual.begin(), actual.begin() + 8) ==
        (std::vector<uint8_t>{42, 82, 71, 73, 29, 83, 79, 81}));
    CHECK(std::all_of(actual.begin() + 8, actual.end(), [](uint8_t key) { return key == 99; }));
}

TEST_CASE("Extended quickslot acknowledgements retain dirty state after errors and stale saves")
{
    using namespace jrc;
    Keyboard& keyboard = UI::get().get_keyboard();
    Keyboard::Quickslots saved = Keyboard::DEFAULT_QUICKSLOTS;
    saved[0] = 15;
    REQUIRE(keyboard.set_quickslots(saved));
    Keyboard::Quickslots newer = saved;
    newer[0] = 16;
    REQUIRE(keyboard.set_quickslots(newer));

    std::vector<int8_t> ack{1, static_cast<int8_t>(saved.size())};
    for (uint8_t key : saved) ack.push_back(static_cast<int8_t>(key));
    receive_extended_quickslots(ack);
    CHECK(keyboard.get_quickslots() == newer);
    CHECK(keyboard.get_quickslots_needs_save());

    receive_extended_quickslots({2});
    CHECK(keyboard.get_quickslots_needs_save());
}

TEST_CASE("Late legacy quickslot init cannot replace a newer acknowledged account layout")
{
    using namespace jrc;
    Keyboard& keyboard = UI::get().get_keyboard();
    Keyboard::Quickslots saved(24, 99);
    REQUIRE(keyboard.set_quickslots(saved));
    request_extended_quickslots_load();

    std::vector<int8_t> loaded{0, static_cast<int8_t>(saved.size())};
    for (uint8_t key : saved) loaded.push_back(static_cast<int8_t>(key));
    receive_extended_quickslots(loaded);

    // A later v83 init has no request ID and must not replace the extended result.
    std::vector<int8_t> legacy{1};
    for (int32_t key : {42, 82, 71, 73, 29, 83, 79, 81})
        for (int shift = 0; shift < 32; shift += 8)
            legacy.push_back(static_cast<int8_t>(static_cast<uint32_t>(key) >> shift));
    receive_legacy_quickslots(legacy);
    CHECK(keyboard.get_quickslots() == saved);

    Keyboard::Quickslots newer = saved;
    newer[0] = 16;
    REQUIRE(keyboard.set_quickslots(newer));
    std::vector<int8_t> ack{1, static_cast<int8_t>(newer.size())};
    for (uint8_t key : newer) ack.push_back(static_cast<int8_t>(key));
    receive_extended_quickslots(ack);
    CHECK_FALSE(keyboard.get_quickslots_needs_save());

    receive_legacy_quickslots(legacy);
    CHECK(keyboard.get_quickslots() == newer);
    CHECK_FALSE(keyboard.get_quickslots_needs_save());
}

TEST_CASE("Modern minimap pins expanded header and restores the saved Classic state")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    test_support::NxFile strings("String.nx", nl::nx::string);
    Constants::set_viewsize(1067, 600);
    Setting<MiniMapType>::get().save(0);
    set_hud_style(HudStyle::CLASSIC);

    StatsEntry entry{};
    entry.name = "minimap";
    CharStats stats(entry);
    ProbeMiniMap minimap(stats);
    minimap.set_location({123, 77});
    minimap.classic_type = UIMiniMap::MIN;
    minimap.type = UIMiniMap::MIN;
    minimap.user_type = UIMiniMap::MAX;
    minimap.min_dimensions = {140, 20};
    minimap.normal_dimensions = {190, 120};
    minimap.max_dimensions = {220, 180};
    minimap.has_map = true;

    set_hud_style(HudStyle::MODERN);
    minimap.update_hud_layout();
    CHECK(minimap.type == UIMiniMap::MAX);
    CHECK(minimap.size().x() == UIHudLayout::RIGHT_PANEL_WIDTH);
    CHECK(minimap.size().y() > 0);
    CHECK(minimap.location() == Point<int16_t>(839, 8));
    CHECK(minimap.get_bounds().r() <= Constants::viewwidth() - 8);
    CHECK(minimap.get_bounds().b() <= Constants::viewheight() - 8);
    Constants::set_viewsize(1920, 865);
    minimap.update_hud_layout();
    CHECK(minimap.location() == Point<int16_t>(1692, 8));
    CHECK(minimap.buttons_inactive());
    minimap.send_key(0, true, false);
    CHECK(minimap.type == UIMiniMap::MAX);

    set_hud_style(HudStyle::CLASSIC);
    minimap.update_hud_layout();
    CHECK(minimap.type == UIMiniMap::MIN);
    CHECK(minimap.location() == Point<int16_t>(123, 77));

    set_hud_style(HudStyle::MODERN);
    minimap.update_hud_layout();
    minimap.update_type_for_map(true, true);
    CHECK(minimap.classic_type == UIMiniMap::MAX);
    CHECK(minimap.type == UIMiniMap::MAX);
    minimap.update_type_for_map(false, false);
    minimap.has_map = false;
    CHECK(minimap.classic_type == UIMiniMap::MIN);
    CHECK(minimap.type == UIMiniMap::MAX);
    set_hud_style(HudStyle::CLASSIC);
    minimap.update_hud_layout();
    CHECK(minimap.type == UIMiniMap::MIN);

    set_hud_style(HudStyle::MODERN);
}

TEST_CASE("Modern minimap keeps a shared width and scales only oversized canvases")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    test_support::NxFile strings("String.nx", nl::nx::string);
    Constants::set_viewsize(1067, 600);
    Setting<MiniMapType>::get().save(0);
    set_hud_style(HudStyle::CLASSIC);

    StatsEntry entry{};
    entry.name = "fixed minimap";
    CharStats stats(entry);
    ProbeMiniMap minimap(stats);

    struct MapCase { int32_t id; const char* category; const char* name; };
    const MapCase cases[] = {
        {1000000, "Map0", "001000000.img"}, // Amherst
        {100000000, "Map1", "100000000.img"} // Henesys
    };
    int16_t classic_widths[2]{};
    int16_t earlier_canvas_width = 0;
    for (size_t i = 0; i < std::size(cases); ++i)
    {
        auto source = nl::nx::map["Map"][cases[i].category][cases[i].name];
        REQUIRE(source["miniMap"]["canvas"]);
        minimap.load_map_for_test(cases[i].id, source);
        minimap.classic_type = UIMiniMap::MIN;
        minimap.type = UIMiniMap::MIN;
        minimap.update_dimensions();
        const int16_t source_width = minimap.canvas_width();
        const int16_t source_height = minimap.canvas_height();
        REQUIRE(source_width > 0);
        REQUIRE(source_height > 0);
        if (i > 0) CHECK(source_width > earlier_canvas_width);
        earlier_canvas_width = source_width;
        classic_widths[i] = minimap.normal_width();

        set_hud_style(HudStyle::MODERN);
        minimap.update_hud_layout();
        CHECK(minimap.size().x() == UIHudLayout::RIGHT_PANEL_WIDTH);
        CHECK(minimap.canvas_scale() <= 1.0f);
        CHECK(minimap.canvas_scale() > 0.0f);
        CHECK(minimap.region_text.width() <= UIHudLayout::RIGHT_PANEL_WIDTH - 58);
        CHECK(minimap.town_text.width() <= UIHudLayout::RIGHT_PANEL_WIDTH - 58);
        if (source_width > UIHudLayout::RIGHT_PANEL_WIDTH - 20)
            CHECK(minimap.canvas_scale() < 1.0f);
        else
            CHECK(minimap.canvas_scale() == 1.0f);

        const auto canvas_id = source["miniMap"]["canvas"].get_bitmap().id();
        minimap.set_map_visible(false); // Draw the panel/canvas without stage markers.
        test_support::draws.clear();
        minimap.draw(1.0f);
        const auto* canvas_draw = find_draw(canvas_id);
        REQUIRE(canvas_draw);
        CHECK(canvas_draw->bounds.width() <= UIHudLayout::RIGHT_PANEL_WIDTH - 20);
        CHECK(std::abs(canvas_draw->bounds.width() - source_width * minimap.canvas_scale()) <= 1.0f);
        CHECK(std::abs(canvas_draw->bounds.height() - source_height * minimap.canvas_scale()) <= 1.0f);
        test_support::snapshot(test_support::artifact(i == 0 ? "minimap-amherst-modern.ppm" : "minimap-henesys-modern.ppm"),
            1067, 600);
        minimap.set_map_visible(true);

        set_hud_style(HudStyle::CLASSIC);
        minimap.update_hud_layout();
        CHECK(minimap.normal_width() == classic_widths[i]);
        CHECK(minimap.canvas_scale() == 1.0f);
    }
    CHECK(classic_widths[0] != classic_widths[1]);
    set_hud_style(HudStyle::MODERN);
}

TEST_CASE("Quest Helper restores Classic controls and keeps quest links in Modern")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map_data("Map.nx", nl::nx::map);
    test_support::NxFile quests("Quest.nx", nl::nx::quest);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile npcs("Npc.nx", nl::nx::npc);
    Constants::set_viewsize(800, 600);
    Setting<MiniMapType>::get().save(0);
    Setting<PosQUESTHELPER>::get().save({-1, -1});
    set_hud_style(HudStyle::CLASSIC);

    StatsEntry entry{};
    entry.name = "quest helper";
    CharStats stats(entry);
    ProbeMiniMap minimap(stats);
    minimap.max_dimensions = {220, 180};
    minimap.has_map = true;
    shown_minimap = &minimap;
    set_hud_style(HudStyle::MODERN);
    minimap.update_hud_layout();

    Inventory inventory;
    Questlog questlog;
    questlog.add_started(1021, "");
    ProbeQuestTracker tracker(inventory, questlog);
    CHECK(tracker.size().x() == UIHudLayout::RIGHT_PANEL_WIDTH);
    CHECK_FALSE(tracker.button_active(UIQuestTracker::BT_JOURNAL));
    CHECK_FALSE(tracker.button_active(UIQuestTracker::BT_AUTO));
    CHECK_FALSE(tracker.button_active(UIQuestTracker::BT_MIN));
    CHECK_FALSE(tracker.button_active(UIQuestTracker::BT_MAX));
    REQUIRE_FALSE(tracker.tracked.empty());
    CHECK(tracker.button_active(UIQuestTracker::BT_QUEST0));
    CHECK(tracker.location().y() == minimap.get_bounds().b() + 4);

    const Point<int16_t> saved_position = tracker.classic_position;
    set_hud_style(HudStyle::CLASSIC);
    tracker.update();
    CHECK(tracker.size().x() == 223);
    CHECK(tracker.button_active(UIQuestTracker::BT_JOURNAL));
    CHECK(tracker.button_active(UIQuestTracker::BT_AUTO));
    tracker.press(UIQuestTracker::BT_MIN);
    CHECK(tracker.minimized);

    set_hud_style(HudStyle::MODERN);
    tracker.update();
    CHECK(tracker.size().x() == UIHudLayout::RIGHT_PANEL_WIDTH);
    CHECK_FALSE(tracker.minimized);
    CHECK_FALSE(tracker.button_active(UIQuestTracker::BT_JOURNAL));
    CHECK_FALSE(tracker.button_active(UIQuestTracker::BT_AUTO));
    CHECK_FALSE(tracker.button_active(UIQuestTracker::BT_MIN));
    CHECK_FALSE(tracker.button_active(UIQuestTracker::BT_MAX));
    CHECK(tracker.button_active(UIQuestTracker::BT_QUEST0));

    set_hud_style(HudStyle::CLASSIC);
    tracker.update();
    CHECK(tracker.minimized);
    CHECK(tracker.location() == saved_position);
    CHECK(tracker.button_active(UIQuestTracker::BT_JOURNAL));
    CHECK(tracker.button_active(UIQuestTracker::BT_AUTO));
    CHECK_FALSE(tracker.button_active(UIQuestTracker::BT_QUEST0));
    shown_minimap = nullptr;
    set_hud_style(HudStyle::MODERN);
}

TEST_CASE("Touch map and quest popovers have independent tap bounds and destinations")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map_data("Map.nx", nl::nx::map);
    test_support::NxFile quests("Quest.nx", nl::nx::quest);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile npcs("Npc.nx", nl::nx::npc);
    Constants::set_viewsize(800, 600);
    Setting<MiniMapType>::get().save(UIMiniMap::MIN);
    set_hud_style(HudStyle::CLASSIC);
    StatsEntry entry{};
    CharStats stats(entry);
    ProbeMiniMap minimap(stats);
    minimap.set_location({123, 77});
    Inventory inventory;
    Questlog questlog;
    questlog.add_started(1021, "");
    ProbeQuestTracker tracker(inventory, questlog);
    UIQuestLog journal(stats, inventory, questlog);
    shown_journal = &journal;
    journal.deactivate();
    opened_panels.clear();
    opened_quest = -1;

    touch_landscape();
    minimap.update_screen(Constants::viewwidth(), Constants::viewheight());
    tracker.update_screen(Constants::viewwidth(), Constants::viewheight());
    const auto layout = TouchHudLayout::current();
    const auto map_body = midpoint(layout.map_panel);
    const auto quest_body = midpoint(layout.quest_panel);
    const auto tap = [](UIWindow& window, Point<int16_t> at) {
        ++press_id;
        const bool handled = window.send_cursor(true, at).handled;
        window.send_cursor(false, at);
        return handled;
    };
    CHECK_FALSE(minimap.is_in_range(map_body));
    CHECK_FALSE(tracker.is_in_range(quest_body));
    CHECK(tap(minimap, midpoint(layout.map)));
    CHECK(minimap.is_in_range(map_body));
    CHECK_FALSE(tracker.is_in_range(quest_body));
    CHECK(tap(tracker, midpoint(layout.quest)));
    CHECK(tracker.is_in_range(quest_body));
    CHECK(tap(minimap, map_body));
    CHECK(tap(tracker, quest_body));
    CHECK(opened_panels.empty());
    CHECK_FALSE(journal.is_active());
    CHECK(tap(minimap, midpoint(minimap.touch_world_button())));
    CHECK((opened_panels == std::vector<UIElement::Type>{UIElement::WORLDMAP}));
    CHECK(tap(tracker, midpoint(tracker.touch_journal_button())));
    CHECK(journal.is_active());
    CHECK(opened_quest == 1021);

    questlog.complete(1021, 0);
    tracker.refresh();
    CHECK(tracker.is_in_range(quest_body));
    CHECK(tap(tracker, midpoint(layout.quest)));
    CHECK_FALSE(tracker.is_in_range(quest_body));
    CHECK(minimap.is_in_range(map_body));
    CHECK(tap(minimap, midpoint(layout.map)));
    CHECK_FALSE(minimap.is_in_range(map_body));

    Constants::set_viewsize(800, 600);
    minimap.update_screen(800, 600);
    CHECK(minimap.location() == Point<int16_t>(123, 77));
    CHECK(minimap.type == UIMiniMap::MIN);
    CHECK(Setting<MiniMapType>::get().load() == UIMiniMap::MIN);
    shown_journal = nullptr;
}

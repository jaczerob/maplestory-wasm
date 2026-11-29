#include "support/hud_doubles.h"
#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>
#include "client/IO/UI.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIHudMenus.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Audio/Audio.h"
#include "client/Configuration.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIGameOptions.h"
#include "client/IO/UITypes/UIQuickSlot.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Graphics/RgbaTexture.h"
#include "client/Net/Buddy.h"
#include "client/Net/Channel.h"
#include "client/Net/Family.h"
#include "client/Net/GmTools.h"
#include "client/Net/Guild.h"
#include "client/Net/Messenger.h"
#include "client/Net/Mailbox.h"
#include "client/Net/MonsterBook.h"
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
#include <map>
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
    std::map<int32_t, Keyboard::Mapping> menu_keys;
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

    // One press: a new press ID, down, then release at the same point.
    bool tap(UIElement& element, Point<int16_t> at)
    {
        ++press_id;
        const bool handled = element.send_cursor(true, at).handled;
        element.send_cursor(false, at);
        return handled;
    }

    class ProbeMainMenu : public UIMainMenu
    {
    public:
        ProbeMainMenu() { set_type(TYPE); }

        Rectangle<int16_t> button_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }
        Point<int16_t> button_center(uint16_t id) const { return midpoint(button_bounds(id)); }
        bool button_active(uint16_t id) const { return buttons.at(id)->is_active(); }
        void disable(uint16_t id) { buttons.at(id)->set_state(Button::DISABLED); }
        Rectangle<int16_t> panel_bounds() const { return get_bounds(); }
        Rectangle<int16_t> content_bounds() const { return content(); }
        Rectangle<int16_t> drawer_bounds() const { return drawer(); }
        using UIMainMenu::key_name;
        Point<int16_t> close_point() const
        {
            const int16_t inset = Constants::ui_pixels(26);
            return {static_cast<int16_t>(position.x() + dimension.x() - inset), static_cast<int16_t>(position.y() + inset)};
        }
    };

    class ProbeGameOptions : public UIGameOptions
    {
    public:
        using UIGameOptions::UIGameOptions;
        using UIGameOptions::bands;
        using UIGameOptions::mute_label_rect;
        using UIGameOptions::selected_tab;
        using UIGameOptions::tab_bounds;
        using UIGameOptions::track;
        using UIGameOptions::OK;
        using UIGameOptions::CANCEL;
        using UIGameOptions::MUTE_BGM;
        using UIGameOptions::MUTE_SFX;

        Rectangle<int16_t> panel_bounds() const { return get_bounds(); }
        Rectangle<int16_t> content_bounds() const { return content(); }
        void press_button(uint16_t id) { button_pressed(id); }
        void press_tab(size_t tab) { tap(*this, midpoint(tab_bounds(tab))); }
        bool button_active(uint16_t id) const { return buttons.at(id)->is_active(); }
        Rectangle<int16_t> button_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }
        Point<int16_t> button_point(uint16_t id) const { return midpoint(button_bounds(id)); }
        Point<int16_t> slider_point(int row, int16_t dx) const
        {
            const auto area = track(row);
            return {static_cast<int16_t>(area.l() + dx), area.get_vertical().center()};
        }
    };

    class ProbeMiniMap : public UIMiniMap
    {
    public:
        using UIMiniMap::UIMiniMap;
        Point<int16_t> location() const { return position; }
        Point<int16_t> size() const { return dimension; }
        void load_map_for_test(int32_t id, nl::node source)
        {
            load_assets();
            mapid = id;
            map_node = source;
            has_map = static_cast<bool>(source["miniMap"]);
            update_text();
            update_canvas();
            update_static_markers();
        }
        int16_t canvas_width() const { return map_sprite.width(); }
        int16_t canvas_height() const { return map_sprite.height(); }
        float canvas_scale() const { return map_sprite_scale; }
        void set_map_visible(bool visible) { has_map = visible; }
        bool has_buttons() const { return !buttons.empty(); }
    };

    using ProbeQuestTracker = UIQuestTracker;

    const test_support::Draw* find_draw(uint32_t id)
    {
        auto found = std::find_if(test_support::draws.begin(), test_support::draws.end(),
            [id](const auto& draw) { return draw.bitmap.id() == id; });
        return found == test_support::draws.end() ? nullptr : &*found;
    }

    // Menu entries this build hides because they need the typed wire.
    bool typed_only(uint16_t id)
    {
        return (id == UIMainMenu::CHANNEL && !channel::SUPPORTED) || (id == UIMainMenu::BUDDIES && !buddy::SUPPORTED) ||
            (id == UIMainMenu::GUILD && !guild::SUPPORTED) || (id == UIMainMenu::MESSENGER && !messenger::SUPPORTED) ||
            (id == UIMainMenu::MONSTER_BOOK && !monster_book::SUPPORTED) ||
            (id == UIMainMenu::MAILBOX && !mailbox::SUPPORTED) || (id == UIMainMenu::FAMILY && !family::SUPPORTED) ||
            (id == UIMainMenu::GM_TOOLS && !gm_tools::shown());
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
    CharLook& Char::get_look() { throw std::logic_error("unexpected quest log player access"); }
    UIWorldMap::UIWorldMap() : UIPanel("World Map") {}
    void UIWorldMap::update() {}
    void UIWorldMap::toggle_active() {}
    void UIWorldMap::send_key(int32_t, bool, bool) {}
    void UIWorldMap::close() {}
    void UIWorldMap::load_art() {}
    void UIWorldMap::layout_content() {}
    void UIWorldMap::draw_content(float) const {}
    void UIWorldMap::tab_changed(size_t) {}
    bool UIWorldMap::remove_window_cursor(bool, Point<int16_t>) { return false; }
    UIElement::CursorResult UIWorldMap::send_window_cursor(bool, Point<int16_t>) { return {}; }
    Button::State UIWorldMap::button_pressed(uint16_t) { return Button::NORMAL; }
    UIQuestLog::UIQuestLog(const CharStats& stats, const Inventory& inventory, const Questlog& questlog,
        const CharLook* look) : UIPanel("Quests"), stats(stats), inventory(inventory), questlog(questlog), look(look) {}
    void UIQuestLog::update() {}
    void UIQuestLog::send_scroll(double) {}
    void UIQuestLog::load_art() {}
    void UIQuestLog::layout_content() {}
    void UIQuestLog::draw_content(float) const {}
    void UIQuestLog::tab_changed(size_t) {}
    UIElement::CursorResult UIQuestLog::send_window_cursor(bool, Point<int16_t>) { return {}; }
    bool UIQuestLog::remove_window_cursor(bool, Point<int16_t>) { return false; }
    void UIQuestLog::refresh() {}
    void UIQuestLog::show_quest(int16_t qid) { opened_quest = qid; }
    Button::State UIQuestLog::button_pressed(uint16_t) { return Button::NORMAL; }
    void OutPacket::dispatch() { settings_packets.push_back(data()); }
    // Quick Slot editor dependencies.
    bool Keyboard::is_bindable_key(uint8_t) { return false; }
    std::string Keyboard::display_name(uint8_t key) { return menu_keys.count(key) ? "K" + std::to_string(key) : ""; }
    std::map<int32_t, Keyboard::Mapping> Keyboard::get_maplekeys() const { return menu_keys; }
    std::optional<uint8_t> Keyboard::get_maple_key(int32_t) const { return {}; }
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

TEST_CASE("Menu drawer holds every action as a 44 px target at the right of the screen at every size")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    struct Size { int16_t width; int16_t height; bool touch; const char* capture; };
    const std::vector<uint16_t> tiles{UIMainMenu::CHARACTER, UIMainMenu::INVENTORY, UIMainMenu::EQUIPMENT,
        UIMainMenu::SKILLS, UIMainMenu::QUESTS, UIMainMenu::WORLD_MAP, UIMainMenu::PARTY, UIMainMenu::QUICK_SLOTS};
    for (const auto& size : {Size{568, 320, true, "menu-panel-touch.ppm"}, Size{1280, 720, false, "menu-panel.ppm"},
         Size{1920, 1080, false, nullptr}, Size{2560, 1440, false, nullptr}})
    {
        CAPTURE(size.width);
        Constants::set_viewport_metrics(size.width, size.height, 1);
        Constants::set_usable_ui(0, 0, size.width, size.height, size.touch, false);
        ProbeMainMenu menu;
        const auto usable = Constants::usable_ui();

        // The drawer: clamp(40% of W, 300, 520) CSS px wide, full height, at the right edge.
        const auto drawer = menu.drawer_bounds();
        CHECK(drawer.width() == std::clamp<int>(usable.width() * 40 / 100, Constants::ui_pixels(300),
            Constants::ui_pixels(520)));
        CHECK(drawer.r() == usable.r());
        CHECK(drawer.t() == usable.t());
        CHECK(drawer.b() == usable.b());

        // The Channel, Buddies, Guild, Messenger, Monster Book, Mailbox and Family tiles show only in the typed build.
        CHECK(menu.button_active(UIMainMenu::CHANNEL) == channel::SUPPORTED);
        CHECK(menu.button_active(UIMainMenu::BUDDIES) == buddy::SUPPORTED);
        CHECK(menu.button_active(UIMainMenu::GUILD) == guild::SUPPORTED);
        CHECK(menu.button_active(UIMainMenu::MESSENGER) == messenger::SUPPORTED);
        CHECK(menu.button_active(UIMainMenu::MONSTER_BOOK) == monster_book::SUPPORTED);
        CHECK(menu.button_active(UIMainMenu::MAILBOX) == mailbox::SUPPORTED);
        CHECK(menu.button_active(UIMainMenu::FAMILY) == family::SUPPORTED);
        // GM Tools needs a GM level, which only a typed field carries.
        CHECK(menu.button_active(UIMainMenu::GM_TOOLS) == gm_tools::shown());
        const int16_t target = Constants::ui_pixels(44);
        for (uint16_t id = 0; id < UIMainMenu::ENTRY_COUNT; ++id)
        {
            CAPTURE(id);
            if (typed_only(id)) continue;
            REQUIRE(menu.button_active(id));
            const auto bounds = menu.button_bounds(id);
            CHECK(bounds.width() >= target);
            CHECK(bounds.height() >= target);
            CHECK(drawer.contains(bounds.getlt()));
            CHECK(drawer.contains(bounds.getrb()));
            for (uint16_t other = 0; other < id; ++other)
                CHECK_FALSE(bounds.overlaps(menu.button_bounds(other)));
        }

        // Tiles form a four-column grid between the top glyphs and the system glyphs.
        for (size_t i = 0; i < tiles.size(); ++i)
        {
            CAPTURE(i);
            const auto tile = menu.button_bounds(tiles[i]);
            CHECK(tile.t() > menu.button_bounds(UIMainMenu::CASH_SHOP).b());
            CHECK(tile.b() < menu.button_bounds(UIMainMenu::OPTIONS).t());
            CHECK(tile.t() == menu.button_bounds(tiles[i - i % 4]).t());
            if (i >= 4) CHECK(tile.t() > menu.button_bounds(tiles[i - 4]).b());
            if (i % 4) CHECK(tile.l() > menu.button_bounds(tiles[i - 1]).r());
            else CHECK(tile.l() == menu.button_bounds(tiles[0]).l());
        }
        // The system row lines Options, Keys, and Quit up from the right.
        CHECK(menu.button_bounds(UIMainMenu::OPTIONS).r() < menu.button_bounds(UIMainMenu::KEY_CONFIG).l());
        CHECK(menu.button_bounds(UIMainMenu::KEY_CONFIG).r() < menu.button_bounds(UIMainMenu::QUIT).l());
        CHECK(menu.button_bounds(UIMainMenu::OPTIONS).t() == menu.button_bounds(UIMainMenu::QUIT).t());

        // Entries draw code-drawn glyphs, not the old keycap bitmaps: tiles at 28 CSS px over the label,
        // top and system glyphs at the GlyphButton size.
        const auto stats_icon = nl::nx::ui["UIWindow.img"]["KeyConfig"]["icon"]["2"].get_bitmap().id();
        menu.update();
        test_support::draws.clear();
        test_support::rgba_draws.clear();
        menu.draw(1.0f);
        CHECK_FALSE(find_draw(stats_icon));
        const UIIcons::Glyph glyphs[] = {UIIcons::Glyph::CHARACTER, UIIcons::Glyph::INVENTORY,
            UIIcons::Glyph::EQUIPMENT, UIIcons::Glyph::SKILLS, UIIcons::Glyph::QUESTS, UIIcons::Glyph::WORLD_MAP,
            UIIcons::Glyph::PARTY, UIIcons::Glyph::KEY_CONFIG, UIIcons::Glyph::QUICK_SLOTS,
            UIIcons::Glyph::OPTIONS, UIIcons::Glyph::CASH_SHOP, UIIcons::Glyph::TRADE, UIIcons::Glyph::QUIT,
            UIIcons::Glyph::CHANNEL, UIIcons::Glyph::BUDDY, UIIcons::Glyph::GUILD, UIIcons::Glyph::TALK,
            UIIcons::Glyph::BOOK, UIIcons::Glyph::MAIL, UIIcons::Glyph::FAMILY, UIIcons::Glyph::SHIELD};
        static_assert(std::size(glyphs) == UIMainMenu::ENTRY_COUNT);
        for (uint16_t id = 0; id < UIMainMenu::ENTRY_COUNT; ++id)
        {
            CAPTURE(id);
            if (!menu.button_active(id)) continue;
            const auto bounds = menu.button_bounds(id);
            const bool tile = std::find(tiles.begin(), tiles.end(), id) != tiles.end();
            const Rectangle<int16_t> face(bounds.l(), bounds.r(), bounds.t(),
                static_cast<int16_t>(bounds.b() - Constants::ui_pixels(16) - Constants::ui_pixels(6)));
            const auto glyph = tile ? UIIcons::centered_square(face, Constants::ui_pixels(28)) :
                UIIcons::glyph_bounds(bounds);
            const auto drew = [&](UIIcons::Glyph which) {
                const auto before = test_support::rgba_draws;
                UIIcons::draw_glyph_in(which, glyph);
                const auto expected = test_support::rgba_draws.back();
                test_support::rgba_draws = before;
                return std::any_of(before.begin(), before.end(), [&](const auto& draw) {
                    return draw.id == expected.id && draw.bounds == expected.bounds;
                });
            };
            CHECK(drew(glyphs[id]));
            CHECK_FALSE(drew(glyphs[(id + 1) % UIMainMenu::ENTRY_COUNT]));
        }
        if (size.capture)
            test_support::snapshot(test_support::artifact(size.capture), Constants::viewwidth(), Constants::viewheight());
    }
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Menu entries dispatch their action exactly once and close the menu")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    actions.clear();
    opened_panels.clear();

    const std::vector<KeyAction::Id> expected_actions{KeyAction::CHARSTATS, KeyAction::INVENTORY, KeyAction::EQUIPS,
        KeyAction::SKILLBOOK, KeyAction::QUESTLOG, KeyAction::WORLDMAP, KeyAction::PARTY, KeyAction::KEYCONFIG,
        KeyAction::CASHSHOP, KeyAction::MTS};
    const std::vector<UIElement::Type> expected_panels{UIElement::QUICKSLOTCONFIG, UIElement::GAMEOPTIONS,
        UIElement::NOTICE};
    ProbeMainMenu menu;
    for (uint16_t id = 0; id < UIMainMenu::ENTRY_COUNT; ++id)
    {
        CAPTURE(id);
        if (typed_only(id)) continue;
        menu.makeactive();
        const auto before = actions.size() + opened_panels.size();
        ++press_id;
        CHECK(menu.send_cursor(true, menu.button_center(id)).handled);
        CHECK(menu.send_cursor(true, menu.button_center(id)).handled);
        menu.send_cursor(false, menu.button_center(id));
        CHECK(actions.size() + opened_panels.size() == before + 1);
        CHECK_FALSE(menu.is_active());
    }
    CHECK(actions == expected_actions);
    CHECK(opened_panels == expected_panels);
}

TEST_CASE("Menu tiles show the key bound to their window on desktop only")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    menu_keys = {{37, {KeyType::MENU, KeyAction::SKILLBOOK}}, {18, {KeyType::MENU, KeyAction::QUESTLOG}}};
    Constants::set_viewsize(1280, 720);
    Constants::set_usable_ui(0, 0, 1280, 720, false, false);
    ProbeMainMenu desktop;
    CHECK(desktop.key_name(UIMainMenu::SKILLS) == Keyboard::display_name(37));
    CHECK(desktop.key_name(UIMainMenu::QUESTS) == Keyboard::display_name(18));
    CHECK(desktop.key_name(UIMainMenu::CHARACTER).empty());

    touch_landscape();
    ProbeMainMenu touch;
    CHECK(touch.key_name(UIMainMenu::SKILLS).empty());
    menu_keys.clear();
    Constants::set_viewsize(800, 600);
    Constants::set_usable_ui(0, 0, 800, 600, false, false);
}

TEST_CASE("Hidden, disabled, and blank Menu areas dispatch nothing, outside taps, X, and Escape close the menu")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    actions.clear();
    opened_panels.clear();

    // A software keyboard can leave room for one tile row; the rest are hidden, not squeezed below 44 px.
    touch_landscape(190);
    ProbeMainMenu short_menu;
    REQUIRE(short_menu.button_active(UIMainMenu::CHARACTER));
    REQUIRE(short_menu.button_active(UIMainMenu::QUIT));
    REQUIRE_FALSE(short_menu.button_active(UIMainMenu::QUESTS));
    CHECK(short_menu.button_bounds(UIMainMenu::CHARACTER).height() >= Constants::ui_pixels(44));
    tap(short_menu, short_menu.button_center(UIMainMenu::QUESTS));
    CHECK(actions.empty());
    CHECK(opened_panels.empty());

    Constants::set_viewsize(800, 600);
    ProbeMainMenu menu;
    menu.disable(UIMainMenu::INVENTORY);
    CHECK(tap(menu, menu.button_center(UIMainMenu::INVENTORY)) == false);
    // Blank drawer space between the grid and the system row.
    const auto blank = Point<int16_t>(menu.drawer_bounds().l() + Constants::ui_pixels(4),
        static_cast<int16_t>(menu.button_bounds(UIMainMenu::QUIT).t() - Constants::ui_pixels(6)));
    CHECK_FALSE(tap(menu, blank));
    CHECK(actions.empty());
    CHECK(menu.is_active());

    menu.send_key(0, false, true);
    menu.send_key(KeyAction::RETURN, true, false);
    CHECK(menu.is_active());
    menu.send_key(0, true, true);
    CHECK_FALSE(menu.is_active());

    menu.toggle_active();
    REQUIRE(menu.is_active());
    CHECK(tap(menu, menu.close_point()));
    CHECK_FALSE(menu.is_active());

    // A tap on the game left of the drawer closes it and goes no further.
    menu.toggle_active();
    REQUIRE(menu.is_active());
    CHECK(tap(menu, {static_cast<int16_t>(menu.drawer_bounds().l() - 10), menu.drawer_bounds().get_vertical().center()}));
    CHECK_FALSE(menu.is_active());
    CHECK(actions.empty());
    CHECK(opened_panels.empty());
}

TEST_CASE("Opening Game Options or the Quick Slot editor closes the Menu panel")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    GameSettings{}.store();
    GameSettings::ready = true;

    ProbeMainMenu menu;
    {
        ProbeGameOptions options(OptionsSection::SOUND);
        CHECK_FALSE(menu.is_active());
        options.send_key(KeyAction::RIGHT, true, false);
        REQUIRE(Setting<BGMVolume>::get().load() == 51);

        // Reopening the menu closes Options, which discards its unconfirmed edits.
        menu.toggle_active();
        CHECK(menu.is_active());
        CHECK_FALSE(options.is_active());
        CHECK(Setting<BGMVolume>::get().load() == 50);
    }
    UIQuickSlot editor(UI::get().get_keyboard());
    CHECK_FALSE(menu.is_active());
    CHECK(editor.is_active());
    GameSettings{}.store();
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
    UIGameOptions options(OptionsSection::SOUND);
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
    UIGameOptions first(OptionsSection::SOUND);
    first.send_key(KeyAction::RIGHT, true, false);
    first.send_key(KeyAction::RETURN, true, false);
    REQUIRE(settings_packets.size() == 1);
    const auto old_save = settings_packets.front();
    UIGameOptions second(OptionsSection::SOUND);
    second.send_key(KeyAction::RIGHT, true, false);
    second.send_key(KeyAction::RETURN, true, false);
    CHECK(Setting<BGMVolume>::get().load() == 52);
    UIGameOptions reopened(OptionsSection::SOUND);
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
    UIGameOptions cancelled(OptionsSection::SOUND);
    const auto previous_audio_updates = audio_updates;
    cancelled.send_key(KeyAction::RIGHT, true, false);
    for (int i = 0; i < 2; ++i) cancelled.send_key(KeyAction::TAB, true, false);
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

    UIGameOptions options(OptionsSection::SOUND);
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
    ProbeGameOptions options(OptionsSection::SOUND);

    // The whole 44 px row grabs the slider, not just the thin groove.
    CHECK(options.track(0).height() >= Constants::ui_pixels(44));
    const auto start = options.slider_point(0, 2) + Point<int16_t>(0, static_cast<int16_t>(options.track(0).height() / 2 - 2));
    const auto end = options.slider_point(0, static_cast<int16_t>(options.track(0).width()));
    CHECK(options.send_cursor(false, start).state == Cursor::CANGRAB);
    ++press_id;
    CHECK(options.send_cursor(true, start).handled);
    CHECK(Setting<BGMVolume>::get().load() <= 2);
    CHECK(options.send_cursor(true, end).handled);
    CHECK(options.send_cursor(false, end).handled);
    CHECK(Setting<BGMVolume>::get().load() == 100);

    Constants::set_usable_ui(84, 70, 500, 280, true, false);
    options.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK(Setting<BGMVolume>::get().load() == 100);
    const auto cancel = options.button_point(ProbeGameOptions::CANCEL);
    CHECK(Constants::usable_ui().contains(cancel));
    CHECK(options.button_bounds(ProbeGameOptions::CANCEL).height() >= Constants::ui_pixels(44));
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
        UIGameOptions replaced(OptionsSection::SOUND);
        replaced.send_key(KeyAction::RIGHT, true, false);
    }
    CHECK(Setting<BGMVolume>::get().load() == 50);
    {
        UIGameOptions cancelled(OptionsSection::SOUND);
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
    UIGameOptions options(OptionsSection::SOUND);
    for (int i = 0; i < 2; ++i) options.send_key(KeyAction::TAB, true, false);
    options.send_key(KeyAction::SPACE, true, false);
    options.send_key(KeyAction::RETURN, true, false);
    REQUIRE(settings_packets.size() == 1);
    CHECK(settings_packets[0][3] == 50);
    CHECK(settings_packets[0][5] == 1);
    CHECK(Setting<BGMMuted>::get().load());

    GameSettings::ready = false;
    GameSettings::loading = false;
    settings_packets.clear();
    UIGameOptions loading(OptionsSection::SOUND);
    REQUIRE(settings_packets.size() == 1);
    CHECK(settings_packets[0].size() == 3);
    loading.send_key(KeyAction::RIGHT, true, false);
    receive_settings({2});
    CHECK_FALSE(GameSettings::loading);
    loading.send_key(KeyAction::RETURN, true, false);
    CHECK_FALSE(loading.is_active());
    CHECK(settings_packets.size() == 1);
    CHECK(Setting<BGMVolume>::get().load() == 50);
    UIGameOptions retry(OptionsSection::SOUND);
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
    UIGameOptions options(OptionsSection::SOUND);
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
    ProbeGameOptions options(OptionsSection::SOUND);
    const auto previous_audio_updates = audio_updates;
    CHECK(tap(options, options.button_point(ProbeGameOptions::MUTE_BGM)));
    CHECK(Setting<BGMMuted>::get().load());
    CHECK(audio_updates == previous_audio_updates + 1);
    const auto slider = options.slider_point(1, 2);
    ++press_id;
    auto cursor = options.send_cursor(true, slider);
    CHECK(cursor.state == Cursor::CLICKING);
    cursor = options.send_cursor(cursor.state == Cursor::CLICKING, slider + Point<int16_t>(3, 0));
    CHECK(cursor.state == Cursor::CLICKING);
    const auto outside = slider + Point<int16_t>(static_cast<int16_t>(options.track(1).width() + 100), 0);
    CHECK(options.remove_cursor(cursor.state == Cursor::CLICKING, outside));
    cursor = options.send_cursor(false, outside);
    CHECK(cursor.state == Cursor::IDLE);
    CHECK(Setting<SFXVolume>::get().load() == 100);
    test_support::draws.clear();
    options.draw(1.0f);
    test_support::snapshot(test_support::artifact("game-options-checked.ppm"), 800, 600);
    ++press_id;
    CHECK_FALSE(options.send_cursor(true, options.content_bounds().getlt() +
        Point<int16_t>(2, static_cast<int16_t>(options.content_bounds().height() - 2))).handled);
    CHECK(tap(options, options.button_point(ProbeGameOptions::OK)));
    REQUIRE(settings_packets.size() == 1);
    CHECK(settings_packets[0][3] == 50);
    CHECK(settings_packets[0][4] == 100);
    CHECK(settings_packets[0][5] == 1);
    CHECK(settings_packets[0][9] == 0);
    CHECK_FALSE(options.is_active());
}

TEST_CASE("Options shows Game, the key groups, and Sound with bands, labelled toggles, and full-width sliders")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    GameSettings{{0, 100, 50, 50}, false, false}.store();
    GameSettings::ready = true;
    GameSettings::loading = false;
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(1920, 1080)})
    {
        CAPTURE(size.x());
        Constants::set_viewport_metrics(size.x(), size.y(), 1);
        Constants::set_usable_ui(0, 0, size.x(), size.y(), size.x() == 568, false);
        settings_packets.clear();
        actions.clear();

        // Game: the auto-potion band and sliders only; no empty Graphics section.
        ProbeGameOptions game;
        CHECK(game.panel_bounds() == Constants::screen_ui());
        CHECK(Constants::usable_ui().contains(game.content_bounds().getlt()));
        CHECK(Constants::usable_ui().contains(game.content_bounds().getrb()));
        CHECK(options_sections() == std::vector<std::string>{"Game", "Keys", "Quick Slots", "Hotkeys", "Chat Keys",
            "Sound"});
        CHECK(game.bands().size() == 1);
        for (int row : {GameSettings::HP, GameSettings::MP})
        {
            CHECK_FALSE(game.track(row).empty());
            CHECK(game.content_bounds().contains(game.track(row).getlt()));
            CHECK(game.track(row).t() >= game.bands().front().b());
        }
        for (int row : {GameSettings::BGM, GameSettings::SFX})
            CHECK(game.track(row).empty());
        CHECK_FALSE(game.button_active(ProbeGameOptions::MUTE_BGM));
        CHECK_FALSE(game.button_active(ProbeGameOptions::MUTE_SFX));
        // TAB cycles the two Game sliders.
        game.send_key(KeyAction::TAB, true, false);
        game.send_key(KeyAction::TAB, true, false);
        game.send_key(KeyAction::RIGHT, true, false);
        CHECK(Setting<PetHPThreshold>::get().load() == 51);

        // Sound: Music and Effects bands, each with a volume slider and a labelled Mute toggle on its row.
        game.press_tab(static_cast<size_t>(OptionsSection::SOUND));
        CHECK(game.is_active());
        CHECK(game.bands().size() == 2);
        for (int row : {GameSettings::HP, GameSettings::MP})
            CHECK(game.track(row).empty());
        const uint16_t toggles[] = {ProbeGameOptions::MUTE_BGM, ProbeGameOptions::MUTE_SFX};
        for (int box = 0; box < 2; ++box)
        {
            const int row = box == 0 ? GameSettings::BGM : GameSettings::SFX;
            const auto toggle = game.button_bounds(toggles[box]);
            REQUIRE(game.button_active(toggles[box]));
            CHECK(toggle.height() >= Constants::ui_pixels(size.x() == 568 ? 44 : 36));
            const auto label = game.mute_label_rect(box);
            CHECK(label.r() < toggle.l());
            CHECK(game.content_bounds().contains(toggle.getrb()));
            CHECK(game.track(row).r() < toggle.l());
            CHECK(game.track(row).t() == toggle.t());
            // The slider fills the row between its label and the value, Mute label, and toggle.
            CHECK(game.track(row).width() > game.content_bounds().width() / 2);
            CHECK(game.track(row).t() >= game.bands()[box].b());
        }
        for (uint16_t id : {ProbeGameOptions::OK, ProbeGameOptions::CANCEL})
        {
            const auto bounds = game.button_bounds(id);
            CHECK(bounds.height() >= Constants::ui_pixels(size.x() == 568 ? 44 : 26));
            CHECK(game.content_bounds().contains(bounds.getrb()));
            CHECK(bounds.t() >= game.track(GameSettings::SFX).b());
        }
        CHECK(game.button_bounds(ProbeGameOptions::CANCEL).r() < game.button_bounds(ProbeGameOptions::OK).l());

        // TAB cycles the Sound section's four controls; a fifth press returns to the music slider.
        for (int i = 0; i < 4; ++i) game.send_key(KeyAction::TAB, true, false);
        game.send_key(KeyAction::RIGHT, true, false);
        CHECK(Setting<BGMVolume>::get().load() == 1);
        for (int i = 0; i < 2; ++i) game.send_key(KeyAction::TAB, true, false);
        game.send_key(KeyAction::SPACE, true, false);
        CHECK(Setting<BGMMuted>::get().load());

        // Keys keeps the applied edits, closes Options, and opens the key config.
        game.press_tab(static_cast<size_t>(OptionsSection::KEYS));
        CHECK_FALSE(game.is_active());
        REQUIRE(settings_packets.size() == 1);
        CHECK(actions == std::vector<KeyAction::Id>{KeyAction::KEYCONFIG});
        CHECK(Setting<BGMMuted>::get().load());
        GameSettings{{0, 100, 50, 50}, false, false}.store();

        // Every key group opens the key config too.
        for (const auto group : {OptionsSection::QUICK_SLOTS, OptionsSection::HOTKEYS, OptionsSection::CHAT})
        {
            actions.clear();
            ProbeGameOptions options;
            options.press_tab(static_cast<size_t>(group));
            CHECK_FALSE(options.is_active());
            CHECK(actions == std::vector<KeyAction::Id>{KeyAction::KEYCONFIG});
        }
        GameSettings{{0, 100, 50, 50}, false, false}.store();

        ProbeGameOptions sound(OptionsSection::SOUND);
        CHECK(sound.selected_tab() == static_cast<size_t>(OptionsSection::SOUND));
        CHECK_FALSE(sound.track(GameSettings::BGM).empty());
        sound.press_button(ProbeGameOptions::CANCEL);
    }
    actions.clear();
    Constants::set_viewsize(800, 600);
    Constants::set_usable_ui(0, 0, 800, 600, false, false);
    GameSettings{}.store();
}

TEST_CASE("Game options X button discards unconfirmed edits like Cancel")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    GameSettings{}.store();
    GameSettings::ready = true;
    settings_packets.clear();

    ProbeGameOptions options(OptionsSection::SOUND);
    options.send_key(KeyAction::RIGHT, true, false);
    REQUIRE(Setting<BGMVolume>::get().load() == 51);
    const int16_t inset = Constants::ui_pixels(26);
    // Close is at the top right of the window card.
    const auto card = jrc::PanelFrame::compute(jrc::Constants::usable_ui(), jrc::Constants::ui_per_css(), false, false, jrc::Constants::touch_first()).card;
    const Point<int16_t> close(static_cast<int16_t>(card.r() - inset), static_cast<int16_t>(card.t() + inset));
    CHECK(tap(options, close));
    CHECK_FALSE(options.is_active());
    CHECK(Setting<BGMVolume>::get().load() == 50);
    CHECK(settings_packets.empty());
    GameSettings{}.store();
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

namespace
{
    using namespace jrc;

    // One click: press then release with a fresh press id.
    bool tap(UIWindow& window, Point<int16_t> at)
    {
        ++press_id;
        const bool handled = window.send_cursor(true, at).handled;
        window.send_cursor(false, at);
        return handled;
    }

    void desktop()
    {
        Constants::set_viewport_metrics(1280, 720, 1);
        Constants::set_usable_ui(0, 0, 1280, 720, false, false);
    }

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& rect)
    {
        return !rect.empty() && rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() &&
            rect.b() <= outer.b();
    }
}

TEST_CASE("Minimap holds the map row from its first frame and stays closed until toggled")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    test_support::NxFile strings("String.nx", nl::nx::string);
    desktop();
    const auto layout = UnifiedHudLayout::current();
    StatsEntry entry{};
    CharStats stats(entry);
    ProbeMiniMap minimap(stats);
    CHECK(minimap.location() == layout.map_row.getlt());
    CHECK(minimap.size() == layout.map_row.getrb() - layout.map_row.getlt());
    CHECK_FALSE(minimap.expanded);
    CHECK(minimap.card().empty());
    CHECK_FALSE(minimap.has_buttons());

    minimap.load_map_for_test(1000000, nl::nx::map["Map"]["Map0"]["001000000.img"]);
    REQUIRE_FALSE(minimap.area_name.empty());
    CHECK(minimap.title.get_text() == minimap.area_name);
    test_support::draws.clear();
    test_support::rgba_draws.clear();
    minimap.draw(1.0f);
    // Closed: the two round buttons only, no card and no map canvas.
    CHECK(test_support::draws.empty());
    for (const auto& draw : test_support::rgba_draws) CHECK(inside(layout.map_row, draw.bounds));
    const auto circle = layout.minimap_face;
    CHECK(circle == UIIcons::centered_square(layout.minimap_button, Constants::hud_pixels(32)));
    CHECK(std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(), [&](const auto& draw) {
        return draw.bounds == circle && draw.color.r() == UIStyle::HUD_BUTTON.r();
    }));
    CHECK(test_support::drew_glyph(UIIcons::Glyph::QUICK_SLOTS, circle));
    CHECK(test_support::drew_glyph(UIIcons::Glyph::WORLD_MAP, layout.worldmap_face));
    Constants::set_viewsize(800, 600);
}

TEST_CASE("The toggle opens a card fitted to the map's aspect inside the layout card and closes it again")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    test_support::NxFile strings("String.nx", nl::nx::string);
    StatsEntry entry{};
    CharStats stats(entry);
    ProbeMiniMap minimap(stats);
    struct MapCase { int32_t id; const char* category; const char* name; };
    const MapCase cases[] = {
        {1000000, "Map0", "001000000.img"}, // Amherst
        {100000000, "Map1", "100000000.img"} // Henesys
    };
    for (const auto size : {std::pair<int16_t, int16_t>{1280, 720}, {1920, 1080}, {568, 320}})
        for (size_t i = 0; i < std::size(cases); ++i)
        {
            CAPTURE(size.first);
            CAPTURE(cases[i].id);
            Constants::set_viewport_metrics(size.first, size.second, 1);
            Constants::set_usable_ui(0, 0, size.first, size.second, size.first == 568, false);
            minimap.update_screen(size.first, size.second);
            const auto layout = UnifiedHudLayout::current();
            auto source = nl::nx::map["Map"][cases[i].category][cases[i].name];
            REQUIRE(source["miniMap"]["canvas"]);
            minimap.load_map_for_test(cases[i].id, source);

            CHECK(tap(minimap, midpoint(layout.minimap_button)));
            REQUIRE(minimap.expanded);
            const auto card = minimap.card(), canvas = minimap.canvas();
            CHECK(inside(layout.minimap_card, card));
            CHECK(card.r() == layout.minimap_card.r());
            CHECK(card.t() == layout.minimap_card.t());
            const int16_t inset = Constants::hud_pixels(6);
            CHECK(canvas == Rectangle<int16_t>(static_cast<int16_t>(card.l() + inset),
                static_cast<int16_t>(card.r() - inset), static_cast<int16_t>(card.t() + inset),
                static_cast<int16_t>(card.b() - inset)));
            CHECK(minimap.canvas_scale() <= 1.0f);
            CHECK(minimap.canvas_scale() > 0.0f);
            CHECK(std::abs(canvas.width() - minimap.canvas_width() * minimap.canvas_scale()) <= 1.0f);
            CHECK(std::abs(canvas.height() - minimap.canvas_height() * minimap.canvas_scale()) <= 1.0f);
            CHECK(minimap.is_in_range(midpoint(card)));
            CHECK(minimap.get_bounds().b() == card.b());

            const auto canvas_id = source["miniMap"]["canvas"].get_bitmap().id();
            minimap.set_map_visible(false);
            test_support::draws.clear();
            test_support::rgba_draws.clear();
            minimap.draw(1.0f);
            // Without stage markers the only bitmap is the canvas, drawn in place.
            const auto* canvas_draw = find_draw(canvas_id);
            REQUIRE(canvas_draw);
            CHECK(inside(card, canvas_draw->bounds));
            CHECK(std::abs(canvas_draw->bounds.width() - canvas.width()) <= 1);
            CHECK(std::abs(canvas_draw->bounds.height() - canvas.height()) <= 1);
            minimap.set_map_visible(true);
            // The toggle draws at its face: 32 px on desktop, MSM's 21 px on touch.
            CHECK(test_support::drew_glyph(UIIcons::Glyph::CLOSE, layout.minimap_face));
            CHECK(layout.minimap_face.width() == Constants::hud_pixels(size.first == 568 ? 21 : 32));
            if (i == 1 && size.first == 1280)
                test_support::snapshot(test_support::artifact("minimap-henesys.ppm"), 1067, 600);

            CHECK(tap(minimap, midpoint(layout.minimap_button)));
            CHECK_FALSE(minimap.expanded);
            CHECK(minimap.card().empty());
            CHECK_FALSE(minimap.is_in_range(midpoint(card)));
            minimap.send_key(0, true, false);
            CHECK(minimap.expanded);
            minimap.send_key(0, false, false);
            CHECK(minimap.expanded);
            minimap.send_key(0, true, false);
            CHECK_FALSE(minimap.expanded);
        }
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Minimap without a map shows a message card and keeps the World Map action")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    desktop();
    const auto layout = UnifiedHudLayout::current();
    StatsEntry entry{};
    CharStats stats(entry);
    ProbeMiniMap minimap(stats);
    minimap.load_assets();
    minimap.set_map_visible(false);
    CHECK(minimap.missing_map.get_text() == "No local map available.");
    CHECK(tap(minimap, midpoint(layout.minimap_button)));
    REQUIRE(minimap.expanded);
    CHECK(minimap.canvas().empty());
    CHECK(minimap.card().height() == Constants::hud_pixels(64));
    CHECK(minimap.card().width() == layout.minimap_card.width());

    test_support::rgba_draws.clear();
    minimap.draw(1.0f);
    for (const auto& draw : test_support::rgba_draws) CHECK(inside(minimap.get_bounds(), draw.bounds));

    opened_panels.clear();
    CHECK(tap(minimap, midpoint(layout.worldmap_button)));
    CHECK((opened_panels == std::vector<UIElement::Type>{UIElement::WORLDMAP}));
    CHECK_FALSE(minimap.expanded);
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Map row taps outside its buttons are claimed without opening anything, the playfield below is not")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    desktop();
    const auto layout = UnifiedHudLayout::current();
    StatsEntry entry{};
    CharStats stats(entry);
    ProbeMiniMap minimap(stats);
    opened_panels.clear();
    CHECK(tap(minimap, midpoint(layout.map_name)));
    CHECK(opened_panels.empty());
    CHECK_FALSE(minimap.expanded);
    CHECK_FALSE(minimap.is_in_range(midpoint(layout.minimap_card)));
    CHECK_FALSE(tap(minimap, midpoint(layout.minimap_card)));
    CHECK_FALSE(tap(minimap, {0, 0}));
    CHECK(opened_panels.empty());

    // The row follows resizes and the title fits the name area (asset tests load no fonts, so no shortening).
    minimap.area_name = std::string(80, 'W');
    touch_landscape();
    minimap.update_screen(Constants::viewwidth(), Constants::viewheight());
    const auto touch = UnifiedHudLayout::current();
    CHECK(minimap.location() == touch.map_row.getlt());
    CHECK(minimap.title.width() <= touch.map_name.width());
    Constants::set_viewsize(800, 600);
}

namespace
{
    using namespace jrc;

    bool same_rgb(const Color& a, const Color& b)
    {
        return a.r() == b.r() && a.g() == b.g() && a.b() == b.b();
    }

    // Draws in color whose bounds equal area.
    size_t draws_over(const Rectangle<int16_t>& area, const Color& color)
    {
        return std::count_if(test_support::rgba_draws.begin(), test_support::rgba_draws.end(),
            [&](const auto& draw) { return draw.bounds == area && same_rgb(draw.color, color); });
    }

    // The 2 px ORANGE stripe at a row's left edge.
    bool striped(const Rectangle<int16_t>& row)
    {
        return draws_over({row.l(), static_cast<int16_t>(row.l() + Constants::hud_pixels(2)), row.t(), row.b()},
            UIStyle::ORANGE) == 1;
    }

    struct TrackerAssets
    {
        test_support::NxFile ui{"UI.nx", nl::nx::ui};
        test_support::NxFile quests{"Quest.nx", nl::nx::quest};
        test_support::NxFile strings{"String.nx", nl::nx::string};
        test_support::NxFile npcs{"Npc.nx", nl::nx::npc};
    };
}

TEST_CASE("Quest tracker draws a Quests tab chip, a collapse button, and fading rows that open their quest")
{
    using namespace jrc;
    TrackerAssets assets;
    desktop();
    const auto layout = UnifiedHudLayout::current();
    StatsEntry entry{};
    CharStats stats(entry);
    Inventory inventory;
    Questlog questlog;
    questlog.add_started(1021, "");
    ProbeQuestTracker tracker(inventory, questlog);
    tracker.update();
    UIQuestLog journal(stats, inventory, questlog);
    shown_journal = &journal;
    journal.deactivate();
    opened_quest = -1;

    REQUIRE_FALSE(tracker.forced);
    CHECK(tracker.open);
    REQUIRE(tracker.tracked.size() == 1);
    CHECK_FALSE(tracker.tracked.front().objective.get_text().empty());
    // Tab row: chip at the quest rect's top left, the collapse button right after it, one row tall.
    const auto chip = tracker.chip(), toggle = tracker.toggle();
    CHECK(chip.getlt() == layout.quest.getlt());
    CHECK(toggle.l() > chip.r());
    CHECK(toggle.width() == toggle.height());
    CHECK(chip.height() == Constants::hud_pixels(28));
    CHECK(toggle.r() <= layout.quest.r());
    // Rows below it inside the quest rect.
    REQUIRE(tracker.shown_rows() == 1);
    const auto row = tracker.row(0);
    CHECK(row.t() > chip.b());
    CHECK(inside(layout.quest, row));
    CHECK(row.width() == layout.quest.width());

    test_support::rgba_draws.clear();
    tracker.draw(1.0f);
    CHECK(std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(),
        [](const auto& draw) { return same_rgb(draw.color, UIStyle::HUD_TAB); }));
    // The row is one fading HUD_FILL texture with the ORANGE stripe on the first row.
    CHECK(draws_over(row, UIStyle::HUD_FILL) == 1);
    CHECK(striped(row));

    CHECK(tap(tracker, midpoint(row)));
    CHECK(journal.is_active());
    CHECK(opened_quest == 1021);
    shown_journal = nullptr;
    Constants::set_viewsize(800, 600);
}

TEST_CASE("The collapse button hides the rows and the tab row brings them back, nothing else is claimed")
{
    using namespace jrc;
    TrackerAssets assets;
    desktop();
    Inventory inventory;
    Questlog questlog;
    questlog.add_started(1021, "");
    ProbeQuestTracker tracker(inventory, questlog);
    tracker.update();
    const auto row = tracker.row(0);
    const auto toggle = tracker.toggle();
    REQUIRE(tracker.is_in_range(midpoint(row)));

    CHECK(tap(tracker, midpoint(toggle)));
    CHECK_FALSE(tracker.open);
    CHECK(tracker.shown_rows() == 0);
    CHECK_FALSE(tracker.is_in_range(midpoint(row)));
    CHECK_FALSE(tap(tracker, midpoint(row)));
    CHECK(tracker.get_bounds() == Rectangle<int16_t>(tracker.chip().l(), toggle.r(), toggle.t(), toggle.b()));
    test_support::rgba_draws.clear();
    tracker.draw(1.0f);
    CHECK(draws_over(row, UIStyle::HUD_FILL) == 0);
    // Space on the tab row right of the button falls through to the world.
    CHECK_FALSE(tracker.is_in_range({static_cast<int16_t>(toggle.r() + 4), toggle.get_vertical().center()}));

    CHECK(tap(tracker, midpoint(tracker.chip())));
    CHECK(tracker.open);
    CHECK(tracker.shown_rows() == 1);
    // Later updates keep the player's choice.
    tracker.update();
    CHECK(tracker.open);
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Hovering a row moves the ORANGE stripe to it, leaving returns it to the first row")
{
    using namespace jrc;
    TrackerAssets assets;
    desktop();
    Inventory inventory;
    Questlog questlog;
    questlog.add_started(1021, "");
    questlog.add_started(1031, "");
    ProbeQuestTracker tracker(inventory, questlog);
    tracker.update();
    REQUIRE(tracker.shown_rows() == 2);
    const auto first = tracker.row(0), second = tracker.row(1);
    CHECK(second.t() > first.b());

    tracker.send_cursor(false, midpoint(second));
    test_support::rgba_draws.clear();
    tracker.draw(1.0f);
    CHECK(striped(second));
    CHECK_FALSE(striped(first));

    tracker.remove_cursor(false, {0, 0});
    test_support::rgba_draws.clear();
    tracker.draw(1.0f);
    CHECK(striped(first));
    CHECK_FALSE(striped(second));
    Constants::set_viewsize(800, 600);
}

TEST_CASE("A tracker with no quests shows one muted row that opens nothing")
{
    using namespace jrc;
    TrackerAssets assets;
    desktop();
    StatsEntry entry{};
    CharStats stats(entry);
    Inventory inventory;
    Questlog questlog;
    ProbeQuestTracker tracker(inventory, questlog);
    tracker.update();
    UIQuestLog journal(stats, inventory, questlog);
    shown_journal = &journal;
    journal.deactivate();
    opened_quest = -1;

    CHECK(tracker.tracked.empty());
    REQUIRE(tracker.shown_rows() == 1);
    const auto row = tracker.row(0);
    CHECK(tap(tracker, midpoint(row)));
    CHECK_FALSE(journal.is_active());
    CHECK(opened_quest == -1);
    test_support::rgba_draws.clear();
    tracker.draw(1.0f);
    CHECK(draws_over(row, UIStyle::HUD_FILL) == 1);
    CHECK_FALSE(striped(row));
    shown_journal = nullptr;
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Touch minimap card and quest popover have independent tap bounds and destinations")
{
    using namespace jrc;
    test_support::NxFile map_data("Map.nx", nl::nx::map);
    TrackerAssets assets;
    Constants::set_viewsize(800, 600);
    StatsEntry entry{};
    CharStats stats(entry);
    ProbeMiniMap minimap(stats);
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
    tracker.update();
    const auto layout = UnifiedHudLayout::current();
    REQUIRE(layout.quest_collapsed);
    // Short screens start collapsed: only the 44 px tab row shows, and its rows open in the popover.
    CHECK(tracker.forced);
    CHECK_FALSE(tracker.open);
    CHECK(tracker.chip().height() == Constants::hud_pixels(44));
    CHECK(tracker.toggle().width() >= Constants::hud_pixels(44));
    minimap.load_assets();
    const auto map_body = midpoint(layout.minimap_card);
    const auto quest_body = midpoint(tracker.row(0));
    CHECK(inside(layout.quest_panel, tracker.row(0)));
    CHECK_FALSE(minimap.is_in_range(map_body));
    CHECK_FALSE(tracker.is_in_range(quest_body));
    CHECK(tap(minimap, midpoint(layout.minimap_button)));
    CHECK(minimap.card().contains(midpoint(minimap.card())));
    CHECK(minimap.is_in_range(midpoint(minimap.card())));
    CHECK_FALSE(tracker.is_in_range(quest_body));
    CHECK(tap(tracker, midpoint(tracker.toggle())));
    CHECK(tracker.is_in_range(quest_body));
    CHECK(opened_panels.empty());
    CHECK_FALSE(journal.is_active());
    CHECK(tap(minimap, midpoint(layout.worldmap_button)));
    CHECK((opened_panels == std::vector<UIElement::Type>{UIElement::WORLDMAP}));
    CHECK(tap(tracker, quest_body));
    CHECK(journal.is_active());
    CHECK(opened_quest == 1021);

    questlog.complete(1021, 0);
    tracker.refresh();
    tracker.update();
    CHECK(tracker.tracked.empty());
    CHECK(tracker.is_in_range(quest_body));
    CHECK(tap(tracker, midpoint(tracker.chip())));
    CHECK_FALSE(tracker.is_in_range(quest_body));

    Constants::set_viewsize(800, 600);
    minimap.update_screen(800, 600);
    tracker.update();
    CHECK(minimap.location() == UnifiedHudLayout::current().map_row.getlt());
    CHECK_FALSE(tracker.forced);
    CHECK(tracker.open);
    shown_journal = nullptr;
}

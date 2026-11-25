#include "support/assets.h"
#include "support/inventory_stub.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Character/CharStats.h"
#include "client/Character/ExpTable.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/HudStyle.h"
#include "client/IO/UITypes/UIHudMenus.h"
#include "client/IO/UITypes/UIKeyConfig.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Audio/Audio.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>
#include <vector>

namespace
{
    using namespace jrc;

    struct AssignedQuickslot
    {
        uint8_t key;
        Keyboard::Mapping mapping;
    };

    std::vector<AssignedQuickslot> assigned;
    std::vector<std::string> drawn_text;
    struct TextPlacement
    {
        std::string text;
        Point<int16_t> position;
        int16_t height;
        int16_t width;
    };
    std::vector<TextPlacement> text_placements;
    struct DrawnRectangle
    {
        Rectangle<int16_t> bounds;
        float opacity;
    };
    std::vector<DrawnRectangle> drawn_rectangles;
    Point<int16_t> chat_position;
    std::vector<KeyAction::Id> sent_menus;
    struct SlotAction
    {
        Keyboard::Mapping mapping;
        bool pressed;
    };
    std::vector<SlotAction> sent_slot_actions;
    uint64_t touch_press_id = 0;

    class ProbeIconType : public Icon::Type
    {
    public:
        explicit ProbeIconType(Keyboard::Mapping mapping) : mapping(mapping) {}
        void drop_on_stage() const override {}
        void drop_on_equips(Equipslot::Id) const override {}
        void drop_on_items(InventoryType::Id, Equipslot::Id, int16_t, bool) const override {}
        Keyboard::Mapping get_key_mapping() const override { return mapping; }

    private:
        Keyboard::Mapping mapping;
    };

    class ProbeStatusbar : public UIStatusbar
    {
    public:
        using UIStatusbar::UIStatusbar;

        Point<int16_t> slot_point(int slot, uint32_t quickslot_bitmap) const
        {
            const auto found = std::find_if(test_support::draws.begin(), test_support::draws.end(),
                [quickslot_bitmap](const auto& draw) { return draw.bitmap.id() == quickslot_bitmap; });
            REQUIRE(found != test_support::draws.end());
            const auto& rect = found->bounds;
            return {
                static_cast<int16_t>(rect.l() + 7 + slot % 4 * 33 + 15),
                static_cast<int16_t>(rect.t() + 16 + slot / 4 * 33 + 15)
            };
        }

        void render() const
        {
            test_support::draws.clear();
            drawn_rectangles.clear();
            text_placements.clear();
            draw(1.0f);
        }

        std::vector<Rectangle<int16_t>> visible_button_bounds() const
        {
            std::vector<Rectangle<int16_t>> result;
            for (const auto& button : buttons)
            {
                if (button.second->is_visible())
                    result.push_back(button.second->bounds(position));
            }
            return result;
        }

        std::vector<Rectangle<int16_t>> all_button_bounds() const
        {
            std::vector<Rectangle<int16_t>> result;
            for (const auto& button : buttons)
                result.push_back(button.second->bounds(position));
            return result;
        }

        int16_t dock_right() const
        {
            int16_t result = 0;
            for (const auto& button : all_button_bounds())
                result = std::max(result, button.r());
            return result;
        }

        Rectangle<int16_t> shop_bounds() const { return buttons.at(2)->bounds(position); }
        Button::State press_character_button() { return button_pressed(6); } // BT_CHARACTER
    };

    size_t draw_index(uint32_t bitmap_id)
    {
        const auto found = std::find_if(test_support::draws.begin(), test_support::draws.end(),
            [bitmap_id](const auto& draw) { return draw.bitmap.id() == bitmap_id; });
        return found == test_support::draws.end()
            ? test_support::draws.size()
            : static_cast<size_t>(found - test_support::draws.begin());
    }

    CharStats make_stats(const std::string& name = "quickslot")
    {
        StatsEntry entry{};
        entry.name = name;
        entry.stats[Maplestat::LEVEL] = 10;
        entry.stats[Maplestat::MAXHP] = 100;
        entry.stats[Maplestat::MAXMP] = 100;
        entry.stats[Maplestat::HP] = 100;
        entry.stats[Maplestat::MP] = 100;
        return CharStats(entry);
    }
}

TEST_CASE("Status identity grows with labels and gauges end at the shop dock at narrow width")
{
    using namespace jrc;
    set_hud_style(HudStyle::CLASSIC);
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    test_support::NxFile item("Item.nx", nl::nx::item);
    Constants::set_viewsize(853, 720);
    UI::get().get_keyboard().set_quickslots(Keyboard::DEFAULT_QUICKSLOTS);
    CharStats short_stats = make_stats("Name");
    CharStats long_stats = make_stats("CharacterName");
    long_stats.change_job(212);
    long_stats.set_stat(Maplestat::HP, 32767);
    long_stats.set_stat(Maplestat::MP, 32767);
    long_stats.set_total(Equipstat::HP, 30000);
    long_stats.set_total(Equipstat::MP, 30000);
    ProbeStatusbar short_bar(short_stats);
    ProbeStatusbar long_bar(long_stats);
    const auto mainbar = nl::nx::ui["StatusBar2.img"]["mainBar"];
    const auto identity_id = mainbar["lvBacktrnd"].get_bitmap().id();
    const auto gauge_id = mainbar["gaugeBackgrd"].get_bitmap().id();

    short_bar.render();
    const auto short_identity = std::find_if(test_support::draws.begin(), test_support::draws.end(),
        [identity_id](const auto& draw) { return draw.bitmap.id() == identity_id; });
    REQUIRE(short_identity != test_support::draws.end());
    const auto short_left = short_identity->bounds.l();
    const int short_width = std::max_element(test_support::draws.begin(), test_support::draws.end(),
        [identity_id](const auto& left, const auto& right) {
            return (left.bitmap.id() == identity_id ? left.bounds.r() : 0) <
                (right.bitmap.id() == identity_id ? right.bounds.r() : 0);
        })->bounds.r() - short_left;

    long_bar.render();
    const auto long_identity = std::find_if(test_support::draws.begin(), test_support::draws.end(),
        [identity_id](const auto& draw) { return draw.bitmap.id() == identity_id; });
    REQUIRE(long_identity != test_support::draws.end());
    const auto long_right = std::max_element(test_support::draws.begin(), test_support::draws.end(),
        [identity_id](const auto& left, const auto& right) {
            return (left.bitmap.id() == identity_id ? left.bounds.r() : 0) <
                (right.bitmap.id() == identity_id ? right.bounds.r() : 0);
        })->bounds.r();
    CHECK(long_right - long_identity->bounds.l() > short_width);
    CHECK(std::any_of(drawn_text.begin(), drawn_text.end(), [](const auto& text) { return text.rfind("Arch", 0) == 0; }));
    CHECK(long_identity->bounds.l() == chat_position.x() - 10);
    const auto mp_track = std::find_if(test_support::draws.begin(), test_support::draws.end(),
        [gauge_id](const auto& draw)
        {
            return draw.bitmap.id() == gauge_id && draw.source_left == 199 && draw.source_right == 339;
        });
    REQUIRE(mp_track != test_support::draws.end());
    CHECK(mp_track->bounds.r() == long_bar.shop_bounds().l());
    const auto hp_track = std::find_if(test_support::draws.begin(), test_support::draws.end(),
        [gauge_id](const auto& draw)
        {
            return draw.bitmap.id() == gauge_id && draw.source_left == 28 && draw.source_right == 168;
        });
    REQUIRE(hp_track != test_support::draws.end());
    const auto exp_track_left = std::find_if(test_support::draws.begin(), test_support::draws.end(),
        [gauge_id](const auto& draw)
        {
            return draw.bitmap.id() == gauge_id && draw.source_left == 0 && draw.source_right == 28;
        });
    REQUIRE(exp_track_left != test_support::draws.end());
    for (const auto& label : text_placements)
    {
        if (label.text == "[32767/30000]")
        {
            CHECK(label.width + 6 <= hp_track->bounds.r() - hp_track->bounds.l());
            CHECK(label.width + 6 <= mp_track->bounds.r() - mp_track->bounds.l());
        }
        else if (label.text == "0[0.00%]")
        {
            CHECK(label.width + 6 <= long_bar.shop_bounds().l() - exp_track_left->bounds.r());
        }
        else if (label.text.rfind("Char", 0) == 0 || label.text.rfind("Arch", 0) == 0)
        {
            CHECK(label.position.x() >= long_identity->bounds.l());
            CHECK(label.position.x() + label.width <= long_right);
            CHECK(label.position.x() + label.width <= exp_track_left->bounds.l());
        }
    }
    CHECK(std::count_if(text_placements.begin(), text_placements.end(), [](const auto& label) {
        return label.text.rfind("Char", 0) == 0 || label.text.rfind("Arch", 0) == 0;
    }) == 2);
    CHECK(std::count(drawn_text.begin(), drawn_text.end(), "[32767/30000]") == 2);
    CHECK(chat_position.y() - 35 == 720 - Constants::VIEWYOFFSET);
}

TEST_CASE("Status shrinks chat before HP and MP tracks or their large values")
{
    using namespace jrc;
    set_hud_style(HudStyle::CLASSIC);
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    test_support::NxFile item("Item.nx", nl::nx::item);
    const auto gauge_id = nl::nx::ui["StatusBar2.img"]["mainBar"]["gaugeBackgrd"].get_bitmap().id();
    for (const int16_t hp_mp : {100, 32767})
    {
        CharStats stats = make_stats("jacob");
        stats.set_stat(Maplestat::HP, hp_mp);
        stats.set_stat(Maplestat::MP, hp_mp);
        stats.set_total(Equipstat::HP, hp_mp);
        stats.set_total(Equipstat::MP, hp_mp);
        int16_t wide_chat_width = 0;
        for (const int16_t width : {1707, 1067, 853})
        {
            INFO("viewport=" << width << ", HP/MP=" << hp_mp);
            Constants::set_viewsize(width, 720);
            ProbeStatusbar bar(stats);
            bar.render();
            const int16_t chat_width = static_cast<int16_t>(chat_position.x() - 10);
            if (width == 1707)
                wide_chat_width = chat_width;
            else
                CHECK(chat_width < wide_chat_width);
            for (const int16_t track_left : {28, 199})
            {
                const auto track = std::find_if(test_support::draws.begin(), test_support::draws.end(),
                    [gauge_id, track_left](const auto& draw) {
                        return draw.bitmap.id() == gauge_id && draw.source_left == track_left;
                    });
                REQUIRE(track != test_support::draws.end());
                CHECK(track->bounds.width() >= 137);
                CHECK(track->bounds.r() <= bar.shop_bounds().l());
                for (const auto& label : text_placements)
                    if (!label.text.empty() && label.text.front() == '[')
                        CHECK(label.width + 6 <= track->bounds.width());
            }
        }
    }
}

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
    Text::Layout GraphicsGL::createlayout(const std::string& text, Text::Font font, Text::Alignment, int16_t, bool)
    {
        const int16_t advance = font == Text::A13M ? 8 : 7;
        std::vector<int16_t> advances(text.size(), advance);
        const int16_t width = static_cast<int16_t>(text.size() * advance);
        return {{}, advances, width, static_cast<int16_t>(font == Text::A13M ? 18 : 15), width, 0};
    }
    void GraphicsGL::drawtext(const DrawArgument& args, const std::string& text, const Text::Layout& layout, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*)
    {
        drawn_text.push_back(text);
        text_placements.push_back({text, args.getpos(), layout.height(), layout.width()});
    }
    void GraphicsGL::drawrectangle(int16_t x, int16_t y, int16_t width, int16_t height,
        float, float, float, float opacity)
    {
        drawn_rectangles.push_back({{x, static_cast<int16_t>(x + width), y,
            static_cast<int16_t>(y + height)}, opacity});
    }

    UI::UI() : cursor_press_id(0), enabled(true), quitted(false) {}
    Keyboard& UI::get_keyboard() { return keyboard; }
    uint64_t UI::get_cursor_press_id() const { return cursor_press_id + touch_press_id; }
    void UI::send_menu(KeyAction::Id action) { sent_menus.push_back(action); }
    bool UI::send_action(KeyType::Id type, int32_t action, bool pressed)
    {
        sent_slot_actions.push_back({{type, action}, pressed});
        return true;
    }

    UISystemMenu::UISystemMenu(Point<int16_t>) : UIWindow({1, 0}) {}
    void UISystemMenu::update_screen(int16_t, int16_t) {}
    void UISystemMenu::send_key(int32_t, bool, bool) {}
    void UISystemMenu::draw(float) const {}
    Button::State UISystemMenu::button_pressed(uint16_t) { return Button::NORMAL; }

    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    Sound::Sound(nl::node) : id(0) {}
    Sound::Sound() : id(0) {}
    void Sound::play() const {}

    Textfield::Textfield() = default;
    Textfield::~Textfield() = default;
    Slider::Slider() = default;
    UIChatbar::UIChatbar(Point<int16_t> position) : UIElement(position, {}) {}
    void UIChatbar::draw(float) const {}
    void UIChatbar::update() {}
    void UIChatbar::set_position(Point<int16_t> pos) { position = pos; chat_position = pos; }
    void UIChatbar::set_width(int16_t, bool) {}
    void UIChatbar::set_touch_layout(const TouchHudLayout&) {}
    void UIChatbar::clear_touch_layout() {}
    bool UIChatbar::is_touch_tray_open() const { return false; }
    void UIChatbar::dismiss_touch_tray() {}
    bool UIChatbar::is_editing() const { return false; }
    bool UIChatbar::is_in_range(Point<int16_t>) const { return false; }
    bool UIChatbar::remove_cursor(bool, Point<int16_t>) { return false; }
    UIElement::CursorResult UIChatbar::send_cursor(bool, Point<int16_t>) { return {}; }
    void UIChatbar::send_scroll(double) {}
    void UIChatbar::send_line(const std::string&, LineType) {}
    void UIChatbar::focus_chatfield() {}
    void UIChatbar::set_chat_target(ChatTarget) {}
    void UIChatbar::cycle_chat_target() {}
    void UIChatbar::set_pending_party_invite(int32_t, const std::string&) {}
    void UIChatbar::clear_pending_party_invite() {}
    void UIChatbar::set_party_state(int32_t, int32_t, const std::vector<PartyMember>&) {}
    void UIChatbar::clear_party_state() {}
    void UIChatbar::set_party_leader(int32_t) {}
    void UIChatbar::update_party_member_hp(int32_t, int32_t, int32_t) {}
    int32_t UIChatbar::get_party_id() const { return 0; }
    int32_t UIChatbar::get_party_leader_id() const { return 0; }
    int32_t UIChatbar::get_pending_party_invite_id() const { return 0; }
    const std::string& UIChatbar::get_pending_party_inviter() const { static const std::string empty; return empty; }
    const std::vector<UIChatbar::PartyMember>& UIChatbar::get_party_members() const
    {
        static const std::vector<UIChatbar::PartyMember> empty;
        return empty;
    }
    Button::State UIChatbar::button_pressed(uint16_t) { return Button::NORMAL; }

    void UIKeyConfig::assign_quickslot_mapping(uint8_t key, Keyboard::Mapping mapping)
    {
        assigned.push_back({key, mapping});
    }
}

TEST_CASE("Touch HUD pages bindings around a fixed potion and dispatches only valid taps")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    test_support::NxFile item("Item.nx", nl::nx::item);
    set_hud_style(HudStyle::MODERN);
    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(16, 0, 552, 320, true, false);

    const auto stats = make_stats();
    const Inventory inventory;
    test_support::InventoryFixture items;
    test_support::held_items = {{2000000, 25}, {2000001, 11}, {2000003, 6}};
    auto& keyboard = UI::get().get_keyboard();
    keyboard.set_quickslots(Keyboard::DEFAULT_QUICKSLOTS);
    const auto keys = keyboard.get_quickslots();
    for (const auto key : keys) keyboard.remove(key);
    const Keyboard::Mapping mana(KeyType::ITEM, 2000003);
    const Keyboard::Mapping health(KeyType::ITEM, 2000000);
    const Keyboard::Mapping skill_mapping(KeyType::SKILL, 1001004);
    const Keyboard::Mapping jump(KeyType::ACTION, KeyAction::JUMP);
    keyboard.assign(keys[0], mana.type, mana.action);
    keyboard.assign(keys[1], health.type, health.action);
    keyboard.assign(keys[2], health.type, health.action);
    keyboard.assign(keys[4], skill_mapping.type, skill_mapping.action);
    keyboard.assign(keys[5], jump.type, jump.action);
    int32_t cooldown = 9;
    ProbeStatusbar bar(stats, nullptr, &inventory, [&](int32_t skill_id) {
        return skill_id == skill_mapping.action ? cooldown : 0;
    });
    bar.render();

    auto layout = TouchHudLayout::current();
    REQUIRE(layout.slot_count == 4);
    const auto has_label = [](const Rectangle<int16_t>& cell, const std::string& label) {
        return std::any_of(text_placements.begin(), text_placements.end(), [&](const auto& text) {
            return text.text == label && cell.contains(text.position);
        });
    };
    const auto center = [](const Rectangle<int16_t>& cell) {
        return cell.getlt() + Point<int16_t>(cell.width() / 2, cell.height() / 2);
    };
    auto tap = [&](const Rectangle<int16_t>& cell) {
        ++touch_press_id;
        const auto point = center(cell);
        bar.begin_touch_quickslot(point);
        CHECK(bar.send_cursor(true, point));
        bar.send_cursor(true, point);
        bar.send_cursor(false, point);
    };
    const auto check_press = [](size_t index, Keyboard::Mapping expected) {
        REQUIRE(sent_slot_actions.size() > index);
        CHECK(sent_slot_actions[index].mapping == expected);
        CHECK(sent_slot_actions[index].pressed);
    };
    CHECK(has_label(layout.potion, "25"));
    CHECK(has_label(layout.quickslots[3], "9"));
    sent_slot_actions.clear();
    tap(layout.potion);
    tap(layout.quickslots[0]);
    tap(layout.quickslots[1]);
    tap(layout.quickslots[2]);
    tap(layout.quickslots[3]);
    REQUIRE(sent_slot_actions.size() == 3);
    check_press(0, health);
    check_press(1, mana);
    check_press(2, health);

    cooldown = 0;
    tap(layout.quickslots[3]);
    REQUIRE(sent_slot_actions.size() == 4);
    check_press(3, skill_mapping);
    tap(layout.page);
    tap(layout.potion);
    tap(layout.quickslots[0]);
    REQUIRE(sent_slot_actions.size() == 7);
    check_press(4, health);
    check_press(5, jump);
    CHECK(sent_slot_actions[6].mapping == jump);
    CHECK_FALSE(sent_slot_actions[6].pressed);

    Constants::set_viewport_metrics(568, 250, 1);
    Constants::set_usable_ui(16, 0, 552, 250, true, false);
    bar.update();
    layout = TouchHudLayout::current();
    REQUIRE(layout.slot_count == 2);
    tap(layout.quickslots[0]);
    check_press(7, jump);
    REQUIRE(sent_slot_actions.size() == 9);

    test_support::held_items[health.action] = 0;
    bar.render();
    CHECK(has_label(layout.potion, "0"));
    tap(layout.potion);
    CHECK(sent_slot_actions.size() == 9);
    test_support::held_items[health.action] = 25;
    const auto potion = center(layout.potion);
    bar.begin_touch_quickslot(potion);
    bar.validate_touch_quickslot(center(layout.chat));
    CHECK(bar.send_cursor(true, potion));
    CHECK(sent_slot_actions.size() == 9);
    bar.begin_touch_quickslot(potion);
    keyboard.assign(keys[1], KeyType::ITEM, 2000001);
    CHECK(bar.send_cursor(true, potion));
    CHECK(sent_slot_actions.size() == 9);
    bar.update();
    tap(layout.potion);
    check_press(9, {KeyType::ITEM, 2000001});
    keyboard.remove(keys[1]);
    keyboard.remove(keys[2]);
    bar.update();
    tap(layout.potion);
    check_press(10, mana);

    Keyboard::Quickslots expanded = keys;
    for (int key = 1; expanded.size() < Keyboard::MAX_QUICKSLOTS && key < 256; ++key)
        if (Keyboard::is_bindable_key(static_cast<uint8_t>(key)) &&
            std::find(expanded.begin(), expanded.end(), key) == expanded.end())
            expanded.push_back(static_cast<uint8_t>(key));
    REQUIRE(expanded.size() == Keyboard::MAX_QUICKSLOTS);
    keyboard.set_quickslots(expanded);
    for (size_t slot = 0; slot < expanded.size(); ++slot)
        keyboard.assign(expanded[slot], KeyType::FACE, static_cast<int32_t>(slot));
    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(16, 0, 552, 320, true, false);
    bar.update();
    layout = TouchHudLayout::current();
    REQUIRE(layout.slot_count == 4);
    CHECK_FALSE(bar.is_in_range(center(layout.potion)));
    sent_slot_actions.clear();
    for (size_t page = 0; page < expanded.size() / layout.slot_count; ++page)
    {
        for (const auto& cell : layout.quickslots) tap(cell);
        tap(layout.page);
    }
    REQUIRE(sent_slot_actions.size() == expanded.size());
    std::vector<int32_t> seen_bindings;
    for (const auto& action : sent_slot_actions)
    {
        CHECK(action.mapping.type == KeyType::FACE);
        CHECK(action.pressed);
        seen_bindings.push_back(action.mapping.action);
    }
    std::sort(seen_bindings.begin(), seen_bindings.end());
    for (size_t slot = 0; slot < expanded.size(); ++slot)
        CHECK(seen_bindings[slot] == static_cast<int32_t>(slot));
    const auto loop_start = sent_slot_actions.front().mapping;
    tap(layout.quickslots[0]);
    check_press(expanded.size(), loop_start);

    for (const auto key : expanded) keyboard.remove(key);
    keyboard.set_quickslots(keys);
    Constants::set_viewsize(800, 600);
    Constants::set_usable_ui(0, 0, 800, 600, false, false);
}

TEST_CASE("Status HUD controls and open quickslots stay inside resized viewports")
{
    using namespace jrc;
    set_hud_style(HudStyle::CLASSIC);
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    test_support::NxFile item("Item.nx", nl::nx::item);
    Keyboard& keyboard = UI::get().get_keyboard();
    keyboard.set_quickslots(Keyboard::DEFAULT_QUICKSLOTS);
    CharStats stats = make_stats();
    ProbeStatusbar bar(stats);

    for (const auto [width, height] : {std::pair<int16_t, int16_t>{800, 600}, {1280, 720}, {1600, 900}, {1707, 779}, {2293, 960}})
    {
        Constants::set_viewsize(width, height);
        bar.update();
        const int16_t first_dock_right = bar.dock_right();
        bar.update();
        CHECK(bar.dock_right() == first_dock_right);
        CHECK(bar.dock_right() <= width);
        CHECK(chat_position.y() - 35 == height - Constants::VIEWYOFFSET);
        for (const auto& bounds : bar.visible_button_bounds())
        {
            CHECK(bounds.l() >= 0);
            CHECK(bounds.r() <= width);
            CHECK(bounds.t() >= 0);
            CHECK(bounds.b() <= height);
        }
        for (const auto& bounds : bar.all_button_bounds())
        {
            CHECK(bounds.l() >= 0);
            CHECK(bounds.r() <= width);
        }

        bar.toggle_quickslot();
        bar.render();
        const auto mainbar = nl::nx::ui["StatusBar2.img"]["mainBar"];
        const auto icon_size = mainbar["BtStat"]["normal"]["0"].get_bitmap();
        const auto hitboxes = bar.visible_button_bounds();
        int16_t previous_right = -1, row_top = 0;
        for (const char* name : {"BtChat", "BtClaim", "notice", "BtCharacter", "BtStat", "BtQuest", "BtInven", "BtEquip", "BtSkill"})
        {
            const bool notification = std::string(name) == "notice";
            const auto source = notification ? mainbar[name] : mainbar[name]["normal"]["0"];
            const auto id = source.get_bitmap().id();
            const auto icon = std::find_if(test_support::draws.begin(), test_support::draws.end(),
                [id](const auto& draw) { return draw.bitmap.id() == id; });
            REQUIRE(icon != test_support::draws.end());
            const auto bounds = icon->bounds;
            CHECK(bounds.width() == icon_size.width());
            CHECK(bounds.height() == icon_size.height());
            if (previous_right >= 0)
            {
                CHECK(bounds.l() == previous_right);
                CHECK(bounds.t() == row_top);
            }
            previous_right = bounds.r();
            row_top = bounds.t();
            if (!notification)
                CHECK(std::any_of(hitboxes.begin(), hitboxes.end(), [bounds](const auto& hit) {
                    return hit.getlt() == bounds.getlt() && hit.getrb() == bounds.getrb();
                }));
        }
        CHECK(std::none_of(test_support::draws.begin(), test_support::draws.end(),
            [&](const auto& draw) { return draw.bitmap.id() == mainbar["backgrnd"].get_bitmap().id(); }));
        const auto gauge = std::find_if(test_support::draws.begin(), test_support::draws.end(),
            [&](const auto& draw) { return draw.bitmap.id() == mainbar["gaugeBackgrd"].get_bitmap().id(); });
        REQUIRE(gauge != test_support::draws.end());
        for (const auto& label : text_placements)
        {
            if (label.text != "[100/100]" && label.text != "0[0.00%]") continue;
            const bool exp = label.text == "0[0.00%]";
            const int track_height = mainbar["gauge"][exp ? "exp" : "hp"]["1"].get_bitmap().height();
            const int track_top = exp ? gauge->bounds.b() - track_height : gauge->bounds.t() + 2;
            CHECK(label.position.y() + label.height >= track_top);
            CHECK(label.position.y() + label.height <= track_top + track_height);
            CHECK(label.position.y() + label.height + Constants::VIEWYOFFSET <= height);
        }
        const auto background = std::find_if(test_support::draws.begin(), test_support::draws.end(),
            [&](const auto& draw)
            {
                return draw.bitmap.id() == nl::nx::ui["StatusBar2.img"]["mainBar"]["quickSlot"]
                    ["quickSlot"].get_bitmap().id();
            });
        REQUIRE(background != test_support::draws.end());
        CHECK(background->bounds.r() == width);
        const Point<int16_t> center = {
            static_cast<int16_t>((background->bounds.l() + background->bounds.r()) / 2),
            static_cast<int16_t>((background->bounds.t() + background->bounds.b()) / 2)};
        CHECK(bar.is_in_range(center));
        CHECK(bar.send_cursor(false, center).handled);
        bar.toggle_quickslot();
    }
}

TEST_CASE("Character HUD button opens the character stats panel")
{
    using namespace jrc;
    set_hud_style(HudStyle::CLASSIC);
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    test_support::NxFile item("Item.nx", nl::nx::item);
    sent_menus.clear();
    ProbeStatusbar bar(make_stats());
    CHECK(bar.press_character_button() == Button::NORMAL);
    REQUIRE(sent_menus.size() == 1);
    CHECK(sent_menus.front() == KeyAction::CHARSTATS);
}

TEST_CASE("Status values use readable text for full, empty, and capped stats")
{
    using namespace jrc;
    set_hud_style(HudStyle::CLASSIC);
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    test_support::NxFile item("Item.nx", nl::nx::item);
    Constants::set_viewsize(853, 720);
    Keyboard& keyboard = UI::get().get_keyboard();
    keyboard.set_quickslots(Keyboard::DEFAULT_QUICKSLOTS);
    CharStats stats = make_stats();
    ProbeStatusbar bar(stats);

    drawn_text.clear();
    bar.render();
    CHECK(std::count(drawn_text.begin(), drawn_text.end(), "[100/100]") == 2);
    CHECK(std::find(drawn_text.begin(), drawn_text.end(), "10") != drawn_text.end());
    CHECK(std::find(drawn_text.begin(), drawn_text.end(), "quickslot") != drawn_text.end());

    stats.set_stat(Maplestat::HP, 0);
    stats.set_stat(Maplestat::MP, 0);
    stats.set_total(Equipstat::HP, 0);
    stats.set_total(Equipstat::MP, 0);
    stats.set_stat(Maplestat::LEVEL, ExpTable::LEVELCAP);
    stats.set_exp(0);
    bar.update();
    drawn_text.clear();
    bar.render();
    CHECK(std::count(drawn_text.begin(), drawn_text.end(), "[0/0]") == 2);
    CHECK(std::find(drawn_text.begin(), drawn_text.end(), std::to_string(ExpTable::LEVELCAP)) != drawn_text.end());
    CHECK(std::find(drawn_text.begin(), drawn_text.end(), "0[0.00%]") != drawn_text.end());
}

TEST_CASE("Status bar quick slots draw beneath HUD controls and reflect current skill bindings")
{
    using namespace jrc;
    set_hud_style(HudStyle::CLASSIC);
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile item("Item.nx", nl::nx::item);
    Constants::set_viewsize(800, 600);

    Keyboard& keyboard = UI::get().get_keyboard();
    keyboard.set_quickslots(Keyboard::DEFAULT_QUICKSLOTS);
    keyboard.assign(42, KeyType::SKILL, 1001005);
    CharStats stats = make_stats();
    ProbeStatusbar bar(stats);
    bar.toggle_quickslot();
    drawn_text.clear();
    bar.render();

    const auto mainbar = nl::nx::ui["StatusBar2.img"]["mainBar"];
    const auto quickslot_src = mainbar["quickSlot"];
    const uint32_t background_id = quickslot_src["quickSlot"].get_bitmap().id();
    const uint32_t icon_id = nl::nx::skill["100.img"]["skill"]["1001005"]["icon"]
        .get_bitmap().id();
    const uint32_t bar_id = mainbar["gaugeBackgrd"].get_bitmap().id();
    const uint32_t close_id = quickslot_src["BtClose"]["normal"]["0"].get_bitmap().id();

    REQUIRE(background_id > 0);
    REQUIRE(icon_id > 0);
    REQUIRE(bar_id > 0);
    REQUIRE(close_id > 0);
    CHECK(draw_index(background_id) < draw_index(icon_id));
    CHECK(std::find(drawn_text.begin(), drawn_text.end(), "Shift") != drawn_text.end());
    CHECK(draw_index(bar_id) < draw_index(close_id));
    test_support::snapshot(test_support::artifact("quickslot-hud.ppm"), 800, 600);

    keyboard.assign(42, KeyType::SKILL, 1001004);
    bar.update();
    bar.render();
    const uint32_t changed_icon_id = nl::nx::skill["100.img"]["skill"]["1001004"]["icon"]
        .get_bitmap().id();
    REQUIRE(changed_icon_id > 0);
    CHECK(changed_icon_id != icon_id);
    CHECK(draw_index(changed_icon_id) < draw_index(bar_id));
}

TEST_CASE("Status bar only forwards skill and item drops onto open quick slot cells")
{
    using namespace jrc;
    set_hud_style(HudStyle::CLASSIC);
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile item("Item.nx", nl::nx::item);
    Constants::set_viewsize(800, 600);

    Keyboard& keyboard = UI::get().get_keyboard();
    keyboard.set_quickslots(Keyboard::DEFAULT_QUICKSLOTS);
    CharStats stats = make_stats();
    ProbeStatusbar bar(stats);
    bar.toggle_quickslot();
    bar.render();
    const uint32_t background_id = nl::nx::ui["StatusBar2.img"]["mainBar"]["quickSlot"]["quickSlot"]
        .get_bitmap().id();
    const Point<int16_t> slot = bar.slot_point(0, background_id);
    const Point<int16_t> outside = {static_cast<int16_t>(slot.x() - 24), slot.y()};

    Icon skill_icon(std::make_unique<ProbeIconType>(Keyboard::Mapping{KeyType::SKILL, 1001005}), {}, -1);
    Icon item_icon(std::make_unique<ProbeIconType>(Keyboard::Mapping{KeyType::ITEM, 2000000}), {}, -1);
    Icon unsupported(std::make_unique<ProbeIconType>(Keyboard::Mapping{KeyType::MENU, KeyAction::INVENTORY}), {}, -1);
    assigned.clear();

    bar.send_icon(skill_icon, slot);
    REQUIRE(assigned.size() == 1);
    CHECK(assigned.back().key == Keyboard::DEFAULT_QUICKSLOTS[0]);
    CHECK(assigned.back().mapping == (Keyboard::Mapping{KeyType::SKILL, 1001005}));
    bar.send_icon(item_icon, slot);
    REQUIRE(assigned.size() == 2);
    CHECK(assigned.back().mapping == (Keyboard::Mapping{KeyType::ITEM, 2000000}));

    bar.send_icon(skill_icon, outside);
    bar.send_icon(unsupported, slot);
    CHECK(assigned.size() == 2);

    bar.toggle_quickslot();
    bar.send_icon(skill_icon, slot);
    CHECK(assigned.size() == 2);
}

TEST_CASE("Modern status HUD shows twelve quickslots and limits input to visible controls")
{
    using namespace jrc;
    set_hud_style(HudStyle::MODERN);
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    test_support::NxFile item("Item.nx", nl::nx::item);
    Keyboard& keyboard = UI::get().get_keyboard();
    keyboard.set_quickslots(Keyboard::DEFAULT_QUICKSLOTS);
    CharStats stats = make_stats("A long modern character name");
    stats.set_stat(Maplestat::HP, 32767);
    stats.set_stat(Maplestat::MP, 32767);
    stats.set_total(Equipstat::HP, 30000);
    stats.set_total(Equipstat::MP, 30000);
    test_support::NxFile characters("Character.nx", nl::nx::character);
    CharLook::init();
    LookEntry look_entry{};
    look_entry.skin = 0;
    look_entry.faceid = 20000;
    look_entry.hairid = 30000;
    CharLook look(look_entry);
    const uint32_t background_id = nl::nx::ui["StatusBar2.img"]["mainBar"]["quickSlot"]["quickSlot"]
        .get_bitmap().id();
    const uint32_t gauge_background_id = nl::nx::ui["StatusBar2.img"]["mainBar"]["gaugeBackgrd"]
        .get_bitmap().id();
    const uint32_t minimap_background_id = nl::nx::ui["UIWindow2.img"]["MiniMap"]["MaxMap"]["n"]
        .get_bitmap().id();
    const auto& panel_frame = nl::nx::ui["UIToolTip.img"]["Item"]["Frame2"];
    std::vector<uint32_t> panel_frame_ids;
    for (const char* part : {"e", "ne", "n", "nw", "w", "sw", "s", "se"})
        panel_frame_ids.push_back(panel_frame[part].get_bitmap().id());
    test_support::draws.clear();
    MapleFrame(panel_frame).draw({200, 100}, UIHudLayout::PLAYER_WIDTH, UIHudLayout::PLAYER_HEIGHT);
    CHECK(std::any_of(test_support::draws.begin(), test_support::draws.end(), [&](const auto& draw) {
        return draw.bitmap.id() == panel_frame["c"].get_bitmap().id();
    }));
    for (const int16_t width : {1067, 1422})
    {
        Constants::set_viewsize(width, 720);
        ProbeStatusbar bar(stats, &look);
        bar.update();
        drawn_rectangles.clear();
        bar.render();

        CHECK(std::count_if(test_support::draws.begin(), test_support::draws.end(), [background_id](const auto& draw) {
            return draw.bitmap.id() == background_id;
        }) == 12);
        CHECK(bar.visible_button_bounds().size() == 4);
        const auto panel = bar.player_panel_bounds();
        CHECK(panel.l() >= 0);
        CHECK(panel.r() <= width);
        CHECK(panel.width() == UIHudLayout::PLAYER_WIDTH);
        CHECK(panel.height() == UIHudLayout::PLAYER_HEIGHT);
        CHECK(panel.t() >= 0);
        CHECK(panel.b() < 720 - Constants::VIEWYOFFSET);
        size_t panel_frame_draws = 0;
        for (const auto& draw : test_support::draws)
        {
            if (std::find(panel_frame_ids.begin(), panel_frame_ids.end(), draw.bitmap.id()) == panel_frame_ids.end())
                continue;
            ++panel_frame_draws;
            CHECK(draw.bounds.l() >= panel.l());
            CHECK(draw.bounds.r() <= panel.r());
            CHECK(draw.bounds.t() >= panel.t());
            CHECK(draw.bounds.b() <= panel.b());
        }
        CHECK(panel_frame_draws > 0);
        const Rectangle<int16_t> portrait_clip{static_cast<int16_t>(panel.l() + 10),
            static_cast<int16_t>(panel.l() + 58), static_cast<int16_t>(panel.t() + 8),
            static_cast<int16_t>(panel.t() + 56)};
        CHECK(portrait_clip.width() == 48);
        CHECK(portrait_clip.height() == 48);
        CHECK(std::none_of(drawn_rectangles.begin(), drawn_rectangles.end(), [&](const auto& box) {
            return box.opacity >= 1.0f && box.bounds.overlaps(panel);
        }));
        const auto panel_background = std::find_if(test_support::draws.begin(), test_support::draws.end(),
            [minimap_background_id](const auto& draw) { return draw.bitmap.id() == minimap_background_id; });
        REQUIRE(panel_background != test_support::draws.end());
        CHECK(panel_background->opacity == doctest::Approx(1.0f));
        CHECK(panel_background->bounds.l() >= panel.l());
        CHECK(panel_background->bounds.r() <= panel.r());
        CHECK(panel_background->bounds.t() >= panel.t());
        CHECK(panel_background->bounds.b() <= panel.b());
        CHECK(panel_background->bounds.contains({static_cast<int16_t>(panel.l() + 34),
            static_cast<int16_t>(panel.t() + 32)}));
        CHECK(panel_background->bounds.contains({static_cast<int16_t>(panel.l() + 168),
            static_cast<int16_t>(panel.t() + 32)}));
        CHECK(std::count_if(test_support::draws.begin(), test_support::draws.end(),
            [minimap_background_id](const auto& draw) { return draw.bitmap.id() == minimap_background_id; }) == 1);
        CHECK(std::none_of(test_support::draws.begin(), test_support::draws.end(), [&](const auto& draw) {
            return draw.bitmap.id() == panel_frame["c"].get_bitmap().id();
        }));
        size_t portrait_layers = 0;
        for (const auto& draw : test_support::draws)
        {
            if (draw.bitmap.id() == minimap_background_id ||
                std::find(panel_frame_ids.begin(), panel_frame_ids.end(), draw.bitmap.id()) != panel_frame_ids.end())
                continue;
            if (!draw.bounds.overlaps(portrait_clip)) continue;
            ++portrait_layers;
            CHECK(std::min(draw.bounds.l(), draw.bounds.r()) >= portrait_clip.l());
            CHECK(std::max(draw.bounds.l(), draw.bounds.r()) <= portrait_clip.r());
            CHECK(std::min(draw.bounds.t(), draw.bounds.b()) >= portrait_clip.t());
            CHECK(std::max(draw.bounds.t(), draw.bounds.b()) <= portrait_clip.b());
        }
        CHECK(portrait_layers > 0);
        using PortraitDraw = std::tuple<uint32_t, int16_t, int16_t, int16_t, int16_t,
            int, int, int, int>;
        const auto capture_portrait = [&]() {
            std::vector<PortraitDraw> result;
            for (const auto& draw : test_support::draws)
            {
                if (draw.bitmap.id() == minimap_background_id ||
                    std::find(panel_frame_ids.begin(), panel_frame_ids.end(), draw.bitmap.id()) != panel_frame_ids.end() ||
                    !draw.bounds.overlaps(portrait_clip))
                    continue;
                result.emplace_back(draw.bitmap.id(), draw.bounds.l(), draw.bounds.r(), draw.bounds.t(), draw.bounds.b(),
                    draw.source_left, draw.source_right, draw.source_top, draw.source_bottom);
            }
            return result;
        };
        const auto right_facing_portrait = capture_portrait();
        CHECK(std::find(drawn_text.begin(), drawn_text.end(), "A long modern character name") == drawn_text.end());
        const auto player_name = std::find_if(text_placements.begin(), text_placements.end(), [](const auto& text) {
            return text.text.rfind("A long", 0) == 0;
        });
        const auto level = std::find_if(text_placements.begin(), text_placements.end(), [](const auto& text) {
            return text.text == "Lv. 10";
        });
        REQUIRE(player_name != text_placements.end());
        REQUIRE(level != text_placements.end());
        CHECK(player_name->position.y() == level->position.y());
        const int16_t gauge_center = static_cast<int16_t>(panel.l() + 67 + 203 / 2);
        CHECK(std::abs(player_name->position.x() + player_name->width / 2 - gauge_center) <= 1);
        CHECK(player_name->position.x() + player_name->width < level->position.x());
        const auto hp_mp = std::find_if(text_placements.begin(), text_placements.end(), [](const auto& text) {
            return text.text == "[32767/30000]";
        });
        REQUIRE(hp_mp != text_placements.end());
        const int16_t mp_top = static_cast<int16_t>(panel.b() - 23);
        const int16_t hp_top = static_cast<int16_t>(mp_top - 19);
        CHECK(hp_mp->position.y() + hp_mp->height > hp_top);
        CHECK(hp_mp->position.y() + hp_mp->height < hp_top + 16);
        const auto mp = std::find_if(hp_mp + 1, text_placements.end(), [](const auto& text) {
            return text.text == "[32767/30000]";
        });
        REQUIRE(mp != text_placements.end());
        CHECK(mp->position.y() + mp->height > mp_top);
        CHECK(mp->position.y() + mp->height < mp_top + 16);
        std::vector<Rectangle<int16_t>> hp_mp_tracks;
        for (const auto& draw : test_support::draws)
            if (draw.bitmap.id() == gauge_background_id && draw.source_left == 199 &&
                draw.source_right == 339 && draw.source_top == 0 && draw.source_bottom == 16)
                hp_mp_tracks.push_back(draw.bounds);
        REQUIRE(hp_mp_tracks.size() == 2);
        CHECK(hp_mp_tracks[0].l() == panel.l() + 67);
        CHECK(hp_mp_tracks[0].t() == hp_top);
        CHECK(hp_mp_tracks[0].width() == 203);
        CHECK(hp_mp_tracks[1].l() == panel.l() + 67);
        CHECK(hp_mp_tracks[1].t() == mp_top);
        CHECK(hp_mp_tracks[1].width() == 203);
        const auto exp = std::find_if(text_placements.begin(), text_placements.end(), [](const auto& text) {
            return text.text == "0[0.00%]";
        });
        REQUIRE(exp != text_placements.end());
        CHECK(exp->position.x() - exp->width / 2 == width / 2);
        const int16_t exp_top = static_cast<int16_t>(720 - Constants::VIEWYOFFSET - 8 - UIHudLayout::EXP_HEIGHT);
        CHECK(exp->position.y() >= exp_top);
        CHECK(exp->position.y() + exp->height <= exp_top + UIHudLayout::EXP_HEIGHT);
        CHECK(exp->position.y() + exp->height <= 720 - Constants::VIEWYOFFSET - 8);

        const auto exp_track = std::find_if(test_support::draws.begin(), test_support::draws.end(),
            [gauge_background_id](const auto& draw) {
                return draw.bitmap.id() == gauge_background_id && draw.source_left == 199 &&
                    draw.source_right == 339 && draw.source_top == 16;
            });
        REQUIRE(exp_track != test_support::draws.end());
        CHECK(exp_track->source_top == 16);
        CHECK(exp_track->source_bottom == 31);
        CHECK(exp_track->bounds.t() == exp_top);
        CHECK(exp_track->bounds.b() == exp_top + UIHudLayout::EXP_HEIGHT);
        CHECK(exp_track->bounds.l() == 8);
        CHECK(exp_track->bounds.r() == width - 8);

        const int16_t quickslot_left = static_cast<int16_t>(width / 2 - 99);
        const int16_t quickslot_top = static_cast<int16_t>(720 - Constants::VIEWYOFFSET - 8 -
            UIHudLayout::EXP_HEIGHT - 4 - 66);
        std::vector<Rectangle<int16_t>> actual_cells;
        for (const auto& draw : test_support::draws)
            if (draw.bitmap.id() == background_id) actual_cells.push_back(draw.bounds);
        REQUIRE(actual_cells.size() == 12);
        for (int slot = 0; slot < 12; ++slot)
        {
            const int16_t x = static_cast<int16_t>(quickslot_left + slot % 6 * 33);
            const int16_t y = static_cast<int16_t>(quickslot_top + slot / 6 * 33);
            CHECK(actual_cells[slot].l() == x);
            CHECK(actual_cells[slot].t() == y);
            CHECK(actual_cells[slot].r() == x + 30);
            CHECK(actual_cells[slot].b() == y + 30);
            CHECK(bar.is_in_range({static_cast<int16_t>(x + 15), static_cast<int16_t>(y + 15)}));
        }

        for (const auto& bounds : bar.visible_button_bounds())
        {
            CHECK(bounds.l() >= 0);
            CHECK(bounds.r() <= width);
            CHECK(bounds.b() == exp_top - 4);
        }
        look.set_direction(true);
        look.set_stance(Stance::ROPE);
        bar.render();
        size_t fixed_front_layers = 0;
        for (const auto& draw : test_support::draws)
        {
            if (draw.bitmap.id() == minimap_background_id ||
                std::find(panel_frame_ids.begin(), panel_frame_ids.end(), draw.bitmap.id()) != panel_frame_ids.end())
                continue;
            if (!draw.bounds.overlaps(portrait_clip)) continue;
            ++fixed_front_layers;
            CHECK(std::min(draw.bounds.l(), draw.bounds.r()) >= portrait_clip.l());
            CHECK(std::max(draw.bounds.l(), draw.bounds.r()) <= portrait_clip.r());
            CHECK(std::min(draw.bounds.t(), draw.bounds.b()) >= portrait_clip.t());
            CHECK(std::max(draw.bounds.t(), draw.bounds.b()) <= portrait_clip.b());
        }
        CHECK(fixed_front_layers > 0);
        CHECK(capture_portrait() == right_facing_portrait);
        const Point<int16_t> slot{static_cast<int16_t>(quickslot_left + 5), static_cast<int16_t>(quickslot_top + 5)};
        const Point<int16_t> gap{static_cast<int16_t>(quickslot_left + 31), slot.y()};
        const Point<int16_t> outside{-300, -300};
        CHECK(bar.is_in_range(slot));
        CHECK_FALSE(bar.is_in_range(gap));
        CHECK_FALSE(bar.is_in_range(outside));

        Icon skill_icon(std::make_unique<ProbeIconType>(Keyboard::Mapping{KeyType::SKILL, 1001005}), {}, -1);
        assigned.clear();
        bar.send_icon(skill_icon, slot);
        REQUIRE(assigned.size() == 1);
        CHECK(assigned.back().key == Keyboard::DEFAULT_QUICKSLOTS[0]);
        bar.send_icon(skill_icon, gap);
        bar.send_icon(skill_icon, outside);
        CHECK(assigned.size() == 1);
    }
}

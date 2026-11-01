#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Character/CharStats.h"
#include "client/Character/ExpTable.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIHudMenus.h"
#include "client/IO/UITypes/UIKeyConfig.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Audio/Audio.h"
#include "nlnx/nx.hpp"

#include <algorithm>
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
    Point<int16_t> chat_position;
    std::vector<KeyAction::Id> sent_menus;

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
    void GraphicsGL::drawrectangle(int16_t, int16_t, int16_t, int16_t, float, float, float, float) {}

    UI::UI() : cursor_press_id(0), enabled(true), quitted(false) {}
    Keyboard& UI::get_keyboard() { return keyboard; }
    uint64_t UI::get_cursor_press_id() const { return cursor_press_id; }
    void UI::send_menu(KeyAction::Id action) { sent_menus.push_back(action); }

    UISystemMenu::UISystemMenu(Point<int16_t>) : UIWindow({1, 0}) {}
    void UISystemMenu::update_screen(int16_t, int16_t) {}
    void UISystemMenu::send_key(int32_t, bool, bool) {}
    void UISystemMenu::draw(float) const {}
    Button::State UISystemMenu::button_pressed(uint16_t) { return Button::NORMAL; }

    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}

    Textfield::Textfield() = default;
    Textfield::~Textfield() = default;
    Slider::Slider() = default;
    UIChatbar::UIChatbar(Point<int16_t> position) : UIElement(position, {}) {}
    void UIChatbar::draw(float) const {}
    void UIChatbar::update() {}
    void UIChatbar::set_position(Point<int16_t> pos) { position = pos; chat_position = pos; }
    void UIChatbar::set_width(int16_t) {}
    bool UIChatbar::is_in_range(Point<int16_t>) const { return false; }
    bool UIChatbar::remove_cursor(bool, Point<int16_t>) { return false; }
    UIElement::CursorResult UIChatbar::send_cursor(bool, Point<int16_t>) { return {}; }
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

TEST_CASE("Status HUD controls and open quickslots stay inside resized viewports")
{
    using namespace jrc;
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

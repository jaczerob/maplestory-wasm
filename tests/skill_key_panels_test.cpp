#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Audio/Audio.h"
#include "client/Constants.h"
#include "client/Data/JobData.h"
#include "client/Data/SkillData.h"
#include "client/Graphics/Geometry.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Graphics/RgbaTexture.h"
#include "client/IO/UI.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIKeyConfig.h"
#include "client/IO/UITypes/UISkillBook.h"
#include "client/Net/PetRules.h"
#include "client/Net/TypedField.h"
#include "nlnx/nx.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace
{
    using namespace jrc;

    // Boundary recorders; panels, shell, input dispatch, seams, and NX data are production code.
    // TypedField commands, e.g. "spend_sp 1001004", "change_keys" or "save_quickslots".
    std::vector<std::string> commands;
    // The last change_keys batch.
    std::vector<std::tuple<int32_t, uint8_t, int32_t>> key_updates;
    std::vector<std::pair<std::string, Rectangle<int16_t>>> rendered_text;
    std::vector<Rectangle<int16_t>> shapes;

    std::vector<std::string> tooltips;
    std::vector<UIElement::Type> added;
    Icon* dragged = nullptr;
    UIElement* open_key_config = nullptr;
    uint64_t press_id = 0;
    int disables = 0;

    // Each case starts with empty recorders, also when one process runs the whole file (ctest runs cases alone).
    struct RecorderReset : doctest::IReporter
    {
        explicit RecorderReset(const doctest::ContextOptions&) {}
        void test_case_start(const doctest::TestCaseData&) override { reset(); }
        void test_case_reenter(const doctest::TestCaseData&) override { reset(); }
        void report_query(const doctest::QueryData&) override {}
        void test_run_start() override {}
        void test_run_end(const doctest::TestRunStats&) override {}
        void test_case_end(const doctest::CurrentTestCaseStats&) override {}
        void test_case_exception(const doctest::TestCaseException&) override {}
        void subcase_start(const doctest::SubcaseSignature&) override {}
        void subcase_end() override {}
        void log_assert(const doctest::AssertData&) override {}
        void log_message(const doctest::MessageData&) override {}
        void test_case_skipped(const doctest::TestCaseData&) override {}

        static void reset()
        {
            commands.clear();
            key_updates.clear();
            rendered_text.clear();
            shapes.clear();
            tooltips.clear();
            added.clear();
            disables = 0;
        }
    };
    REGISTER_LISTENER("recorder_reset", 1, RecorderReset);

    // Resolves the key config for icon drops and records which elements the panels try to open.
    class TestState : public UIStateNull
    {
        UIElement* get(UIElement::Type type) override { return type == UIElement::KEYCONFIG ? open_key_config : nullptr; }
        Iterator pre_add(UIElement::Type type, bool, bool) override
        {
            added.push_back(type);
            return {nullptr, UIElement::NUM_TYPES};
        }
    };

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool drawn(const std::string& text)
    {
        return std::any_of(rendered_text.begin(), rendered_text.end(), [&](const auto& entry) { return entry.first == text; });
    }

    std::string spend_sp(int32_t skill_id) { return "spend_sp " + std::to_string(skill_id); }

    void viewport(double width, double height, bool touch)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    struct Assets
    {
        test_support::NxFile ui{"UI.nx", nl::nx::ui};
        test_support::NxFile skill{"Skill.nx", nl::nx::skill};
        test_support::NxFile strings{"String.nx", nl::nx::string};
    };

    template <class Panel>
    bool click(Panel& panel, Point<int16_t> at)
    {
        ++press_id;
        const bool handled = panel.send_cursor(true, at).handled;
        panel.send_cursor(false, at);
        return handled;
    }

    // Draws the panel and checks that everything it painted stays on the canvas (windows bleed to its edges).
    template <class Panel>
    void check_contained(const Panel& panel)
    {
        rendered_text.clear();
        shapes.clear();
        panel.draw(0.0f);
        const auto bounds = Constants::screen_ui();
        CHECK_FALSE(shapes.empty());
        for (const auto& shape : shapes)
        {
            CHECK(bounds.contains(shape.getlt()));
            CHECK(bounds.contains(shape.getrb()));
        }
        for (const auto& text : rendered_text)
            CHECK(bounds.contains(text.second.getlt()));
    }

    // The UI sizes Revision 2 designs for: 800x450, 800x500, and 800x600 desktops and a 710x400 phone.
    struct View
    {
        double width;
        double height;
        bool touch;
    };
    constexpr View VIEWS[] = {{640, 360, false}, {640, 400, false}, {640, 480, false}, {568, 320, true}};

    bool inside(const Rectangle<int16_t>& inner, const Rectangle<int16_t>& outer)
    {
        return inner.l() >= outer.l() && inner.r() <= outer.r() && inner.t() >= outer.t() && inner.b() <= outer.b();
    }

    // Overlap with area, unlike Rectangle::overlaps, which counts shared edges.
    bool intersect(const Rectangle<int16_t>& a, const Rectangle<int16_t>& b)
    {
        return a.l() < b.r() && b.l() < a.r() && a.t() < b.b() && b.t() < a.b();
    }

    bool drawn_prefix(const std::string& prefix)
    {
        return std::any_of(rendered_text.begin(), rendered_text.end(),
            [&](const auto& entry) { return entry.first.rfind(prefix, 0) == 0; });
    }

    std::optional<Point<int16_t>> drawn_at(const std::string& text)
    {
        for (const auto& [drawn_text, box] : rendered_text)
            if (drawn_text == text)
                return box.getlt();
        return {};
    }

    // The first words of a skill description, past a leading "[Master Level : N]" line.
    std::string first_words(std::string desc)
    {
        if (desc.rfind("[Master Level", 0) == 0)
        {
            desc.erase(0, desc.find(']') + 1);
            desc.erase(0, desc.find_first_not_of(" \r\n\\nr"));
        }
        return desc.substr(0, 8);
    }

    class SkillsProbe : public UISkillbook
    {
    public:
        using UISkillbook::UISkillbook;
        using UISkillbook::CELLS;
        using UISkillbook::EQUIP0;
        using UISkillbook::LEVEL0;
        using UISkillbook::TAB_ACTIVE;
        using UISkillbook::TAB_PASSIVE;
        using UISkillbook::attack_bounds;
        using UISkillbook::card_bounds;
        using UISkillbook::cell_bounds;
        using UISkillbook::cell_count;
        using UISkillbook::cell_slot;
        using UISkillbook::dots_bounds;
        using UISkillbook::page_count;
        using UISkillbook::equipped;
        using UISkillbook::expanded;
        using UISkillbook::first_card;
        using UISkillbook::icon_bounds;
        using UISkillbook::list_bounds;
        using UISkillbook::show_passive;
        using UISkillbook::showing_passive;
        using UISkillbook::skill_count;
        using UISkillbook::skill_id;
        using UISkillbook::sp_bounds;
        using UISkillbook::stat_rows;
        using UISkillbook::unbind_bounds;
        using UISkillbook::well_bounds;
        using UIPanel::body;
        using UIPanel::content;
        using UIPanel::select_tab;
        using UIPanel::selected_tab;
        using UIPanel::tab_bounds;

        Point<int16_t> button_center(uint16_t id) const { return center(buttons.at(id)->bounds(position)); }
        bool button_shown(uint16_t id) const { return buttons.at(id)->is_visible(); }
        Button::State button_state(uint16_t id) const { return buttons.at(id)->get_state(); }
        Rectangle<int16_t> button_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        // Cards on screen.
        size_t visible() const
        {
            size_t count = 0;
            for (size_t index = 0; index < skill_count(); ++index)
                count += !card_bounds(index).empty();
            return count;
        }
        // A point on a card's name, clear of its tile and buttons.
        Point<int16_t> text(size_t index) const
        {
            const auto card = card_bounds(index);
            return {static_cast<int16_t>(icon_bounds(index).r() + 4), static_cast<int16_t>(card.t() + 14)};
        }
        bool level_up(size_t index)
        {
            return click(*this, button_center(static_cast<uint16_t>(LEVEL0 + index - first_card())));
        }
        void press(uint16_t id) { click(*this, button_center(id)); }
    };

    // Raises every skill of one job to the level, with the master level as the cap.
    void learn(Skillbook& book, int32_t job, int32_t level, int32_t master)
    {
        for (int32_t id : JobData::get(job).get_skills())
            book.set_skill(id, level, master, 0);
    }

    // First visible card whose skill can be used from the quickslots.
    size_t usable_slot(const SkillsProbe& panel)
    {
        for (size_t slot = 0; slot < panel.visible(); ++slot)
            if (!SkillData::get(panel.skill_id(slot)).is_passive())
                return slot;
        FAIL("no usable skill in the first visible rows");
        return 0;
    }

    void clear_quickslot_bindings(Keyboard& keyboard)
    {
        for (uint8_t key : keyboard.get_quickslots())
            keyboard.remove(key);
    }

    // Part of the server's default keymap, as the client receives it at login; Z still holds the retired Pick Up.
    void default_keys(Keyboard& keyboard)
    {
        using Binding = std::tuple<uint8_t, KeyType::Id, int32_t>;
        for (const auto& [key, type, action] : {Binding{KeyConfig::LEFT_ALT, KeyType::ACTION, KeyAction::JUMP},
                 Binding{KeyConfig::RIGHT_ALT, KeyType::ACTION, KeyAction::JUMP},
                 Binding{KeyConfig::LEFT_CONTROL, KeyType::ACTION, KeyAction::ATTACK},
                 Binding{KeyConfig::RIGHT_CONTROL, KeyType::ACTION, KeyAction::ATTACK},
                 Binding{KeyConfig::Z, KeyType::ACTION, KeyAction::PICKUP}, Binding{KeyConfig::X, KeyType::ACTION, KeyAction::SIT},
                 Binding{KeyConfig::K, KeyType::MENU, KeyAction::SKILLBOOK},
                 Binding{KeyConfig::I, KeyType::MENU, KeyAction::INVENTORY},
                 Binding{KeyConfig::F1, KeyType::FACE, KeyAction::FACE1}})
            keyboard.assign(key, type, action);
    }

    CharStats make_stats(uint16_t job, uint16_t level, uint16_t sp)
    {
        CharStats stats;
        stats.set_stat(Maplestat::JOB, job);
        stats.set_stat(Maplestat::LEVEL, level);
        stats.set_stat(Maplestat::SP, sp);
        return stats;
    }

    class KeyConfigProbe : public UIKeyConfig
    {
    public:
        using UIKeyConfig::UIKeyConfig;
        using UIKeyConfig::BUTTON_COUNT;
        using UIKeyConfig::DELETE_ALL;
        using UIKeyConfig::RESET;
        using UIKeyConfig::SAVE;
        using UIKeyConfig::clear_bindings;
        using UIKeyConfig::finish_close;
        using UIKeyConfig::fixed;
        using UIKeyConfig::has_unsaved_changes;
        using UIKeyConfig::key_bounds;
        using UIKeyConfig::key_label;
        using UIKeyConfig::reset_to_defaults;
        using UIKeyConfig::row_bounds;
        using UIKeyConfig::row_count;
        using UIKeyConfig::row_label;
        using UIKeyConfig::selected_row;
        using UIKeyConfig::staged_mapping;
        using UIKeyConfig::staged_quickslots;
        using UIPanel::content;
        using UIPanel::selected_tab;
        using UIPanel::tab_bounds;

        Rectangle<int16_t> button_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        void press(uint16_t id) { click(*this, center(button_area(id))); }
        // Close, at the top right of the window card.
        Point<int16_t> close_button() const
        {
            const auto card = jrc::PanelFrame::compute(jrc::Constants::usable_ui(), jrc::Constants::ui_per_css(), false, false, jrc::Constants::touch_first()).card;
            return {static_cast<int16_t>(card.r() - Constants::ui_pixels(26)),
                static_cast<int16_t>(card.t() + Constants::ui_pixels(26))};
        }
        int row_of(const std::string& label) const
        {
            for (size_t row = 0; row < row_count(); ++row)
                if (row_label(row) == label)
                    return static_cast<int>(row);
            return -1;
        }
    };
}

namespace jrc
{
    UI::UI() : state(std::make_unique<TestState>()), cursor_press_id(0), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return press_id; }
    Keyboard& UI::get_keyboard() { return keyboard; }
    void UI::drag_icon(Icon* icon) { dragged = icon; }
    void UI::disable() { ++disables; }
    bool UI::send_action(KeyType::Id, int32_t action, bool pressed)
    {
        tooltips.push_back("action:" + std::to_string(action) + (pressed ? ":down" : ":up"));
        return true;
    }
    void UI::show_skill(Tooltip::Parent, int32_t id, int32_t level, int32_t, int64_t)
    {
        tooltips.push_back("skill:" + std::to_string(id) + ":" + std::to_string(level));
    }
    void UI::clear_tooltip(Tooltip::Parent) { tooltips.push_back("clear"); }
    void UI::send_menu(KeyAction::Id action) { tooltips.push_back("menu:" + std::to_string(action)); }
    void UI::apply_audio_settings() {}

    GraphicsGL::GraphicsGL() : locked(false) {}
    Text::Layout GraphicsGL::createlayout(const std::string& text, Text::Font, Text::Alignment, int16_t, bool)
    {
        return {{}, {}, static_cast<int16_t>(text.size() * 6), 15, 0, 0};
    }
    void GraphicsGL::drawtext(const DrawArgument& args, const std::string& text, const Text::Layout& layout, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*)
    {
        rendered_text.emplace_back(text, Rectangle<int16_t>(args.getpos(), args.getpos() + layout.get_dimensions()));
    }
    void draw_rgba(size_t, int16_t, int16_t, const uint8_t*, const Rectangle<int16_t>& rect, const Color&)
    {
        shapes.push_back(rect);
    }
    void draw_solid(const Rectangle<int16_t>& rect, const Color&)
    {
        shapes.push_back(rect);
    }
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
    game::TypedField& game::TypedField::get()
    {
        static game::TypedField field;
        return field;
    }
    void game::TypedField::spend_sp(int32_t skill_id) { commands.push_back(::spend_sp(skill_id)); }
    void game::TypedField::change_keys(const std::vector<std::tuple<int32_t, uint8_t, int32_t>>& updates)
    {
        commands.push_back("change_keys");
        key_updates = updates;
    }
    void game::TypedField::save_quickslots(const std::vector<uint8_t>&) { commands.push_back("save_quickslots"); }
    void game::TypedField::load_settings(kitty_game_v1_SettingsGroup) { commands.push_back("load_settings"); }
    void game::TypedField::save_options(const GameSettings&) { commands.push_back("save_options"); }
    ColorBox::ColorBox() : width(0), height(0), color(BLACK), opacity(0) {}
    ColorBox::ColorBox(int16_t width, int16_t height, Geometry::Color color, float opacity)
        : width(width), height(height), color(color), opacity(opacity) {}
    void ColorBox::draw(const DrawArgument&) const {}
}

TEST_CASE("skills window shows tiers up to the job tier and keeps locked tiers inert")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(110, 30, 5);
    Skillbook book;
    SkillsProbe panel(stats, book);

    CHECK(panel.skill_count() == 0);
    panel.update();
    CHECK(panel.selected_tab() == 2);
    REQUIRE(panel.skill_count() > 0);
    CHECK(panel.skill_id(0) / 10000 == 110);

    panel.select_tab(1);
    panel.update();
    CHECK(panel.selected_tab() == 1);
    REQUIRE(panel.skill_count() > 0);
    CHECK(panel.skill_id(0) / 10000 == 100);

    panel.select_tab(3);
    panel.update();
    CHECK(panel.selected_tab() == 1);
    CHECK(panel.skill_id(0) / 10000 == 100);

    // Tapping a locked tier changes nothing; it still shows its label.
    const auto locked = panel.tab_bounds(4);
    REQUIRE(locked.width() > 0);
    click(panel, center(locked));
    CHECK(panel.selected_tab() == 1);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("4th"));

    panel.select_tab(0);
    panel.update();
    CHECK(panel.selected_tab() == 0);
    CHECK(panel.skill_id(0) / 10000 == 0);
}

TEST_CASE("skill cards show level and max level, Active and Passive split the skills, and Skill Points show")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(100, 30, 7);
    Skillbook book;
    learn(book, 100, 2, 5);
    SkillsProbe panel(stats, book);
    panel.update_skills(1000000);
    panel.update_stat(Maplestat::SP, 7);
    CHECK(panel.skill_count() == 0);

    panel.update();
    REQUIRE(panel.skill_count() > 0);
    rendered_text.clear();
    panel.draw(0.0f);
    for (const auto& label : {"Skills", "Skill Points", "7", "Lv. 2", "Max Lv. 5", "Active", "Passive", "Equip",
             "Level Up", "Beginner", "1st", "2nd", "3rd", "4th"})
        CHECK_MESSAGE(drawn(label), label);
    CHECK(drawn(SkillData::get(panel.skill_id(0)).get_name()));
    // Collapsed cards carry no description.
    CHECK_FALSE(drawn_prefix(first_words(SkillData::get(panel.skill_id(0)).get_desc())));

    const size_t active = panel.skill_count();
    for (size_t i = 0; i < active; ++i)
        CHECK_FALSE(SkillData::get(panel.skill_id(i)).is_passive());
    CHECK_FALSE(panel.showing_passive());
    panel.press(SkillsProbe::TAB_PASSIVE);
    CHECK(panel.showing_passive());
    panel.update();
    REQUIRE(panel.skill_count() > 0);
    for (size_t i = 0; i < panel.skill_count(); ++i)
        CHECK(SkillData::get(panel.skill_id(i)).is_passive());
    rendered_text.clear();
    panel.draw(0.0f);
    // Each tab counts its skills.
    CHECK(drawn(std::to_string(active)));
    CHECK(drawn(std::to_string(panel.skill_count())));

    // Beginner skills are paid from level-based SP, not the stat.
    panel.select_tab(0);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("6"));
    CHECK_FALSE(drawn("7"));

    book.set_skill(1000, 2, 3, 0);
    panel.update_skills(1000);
    panel.update_stat(Maplestat::LEVEL, 30);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("4"));
}

TEST_CASE("an empty skill list shows a centred message")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(0, 10, 0);
    Skillbook book;
    SkillsProbe panel(stats, book);
    panel.show_passive(true);
    panel.update();
    REQUIRE(panel.skill_count() == 0);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("No passive skills"));
    panel.show_passive(false);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK_FALSE(drawn("No active skills"));
}

TEST_CASE("Level Up spends SP once, is disabled without SP, and shows a disabled Max at the cap")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    learn(book, 100, 0, 5);
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.visible() > 1);
    const auto id = panel.skill_id(0);
    REQUIRE(panel.button_shown(SkillsProbe::LEVEL0));

    // No SP.
    CHECK(panel.button_state(SkillsProbe::LEVEL0) == Button::DISABLED);
    panel.level_up(0);
    CHECK(commands.empty());
    CHECK(disables == 0);
    CHECK(panel.button_state(SkillsProbe::LEVEL0) == Button::DISABLED);

    // SP available.
    panel.update_stat(Maplestat::SP, 3);
    panel.update();
    CHECK(panel.button_state(SkillsProbe::LEVEL0) != Button::DISABLED);
    CHECK(panel.level_up(0));
    CHECK(commands == std::vector<std::string>{spend_sp(id)});
    CHECK(disables == 1);

    // At the skill's master level: a disabled Max.
    book.set_skill(id, 5, 5, 0);
    panel.update_skills(id);
    panel.update();
    CHECK(panel.button_state(SkillsProbe::LEVEL0) == Button::DISABLED);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("Max"));
    panel.level_up(0);
    CHECK(commands.size() == 1);

    // The next card is still raisable.
    CHECK(panel.level_up(1));
    CHECK(commands == std::vector<std::string>{spend_sp(id), spend_sp(panel.skill_id(1))});
}

TEST_CASE("Level Up falls back to the data master level")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(100, 30, 3);
    Skillbook book;
    // Servers send master level 0 for skills that were never advanced.
    learn(book, 100, 0, 0);
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.skill_count() > 0);
    const auto id = panel.skill_id(0);
    const auto master = SkillData::get(id).get_masterlevel();
    REQUIRE(master > 0);

    book.set_skill(id, master, 0, 0);
    panel.update_skills(id);
    panel.update();
    panel.level_up(0);
    CHECK(commands.empty());

    book.set_skill(id, master - 1, 0, 0);
    panel.update_skills(id);
    panel.update();
    CHECK(panel.level_up(0));
    CHECK(commands.size() == 1);
}

TEST_CASE("Equip binds an active skill to the first free quickslot, keeps an existing binding, and shows Equipped")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    learn(book, 100, 3, 5);
    SkillsProbe panel(stats, book);
    Keyboard& keyboard = UI::get().get_keyboard();
    clear_quickslot_bindings(keyboard);
    panel.update();
    const auto slot = usable_slot(panel);
    const auto id = panel.skill_id(slot);
    const auto keys = keyboard.get_quickslots();
    CHECK_FALSE(panel.equipped(id));
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK_FALSE(drawn("Equipped"));

    REQUIRE(panel.button_shown(SkillsProbe::EQUIP0 + slot));
    panel.press(SkillsProbe::EQUIP0 + slot);
    REQUIRE(commands.size() == 1);
    CHECK(keyboard.get_maple_mapping(keys[0]) == Keyboard::Mapping{ KeyType::SKILL, id });
    panel.update();
    CHECK(panel.equipped(id));
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("Equipped on " + Keyboard::display_name(keys[0])));
    // The pill sits on the equipped card's top right.
    const auto pill = drawn_at("Equipped");
    REQUIRE(pill.has_value());
    CHECK(panel.card_bounds(slot).contains(*pill));
    CHECK(pill->x() > panel.card_bounds(slot).get_horizontal().center());

    // Pressing again keeps the existing slot and sends nothing.
    panel.press(SkillsProbe::EQUIP0 + slot);
    CHECK(commands.size() == 1);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("Already on " + Keyboard::display_name(keys[0])));

    // Another skill takes the next free key.
    const size_t other = slot + 1;
    REQUIRE(other < panel.skill_count());
    panel.press(SkillsProbe::EQUIP0 + other);
    CHECK(commands.size() == 2);
    CHECK(keyboard.get_maple_mapping(keys[1]) == Keyboard::Mapping{ KeyType::SKILL, panel.skill_id(other) });
    CHECK(keyboard.get_maple_mapping(keys[0]) == Keyboard::Mapping{ KeyType::SKILL, id });
}

TEST_CASE("Equip refuses when no quickslot is free and is unavailable for passive and unlearned skills")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    SkillsProbe panel(stats, book);
    Keyboard& keyboard = UI::get().get_keyboard();
    panel.update();
    REQUIRE(panel.skill_count() > 0);

    // Unlearned: disabled.
    CHECK(panel.button_state(SkillsProbe::EQUIP0) == Button::DISABLED);
    panel.press(SkillsProbe::EQUIP0);
    CHECK(commands.empty());

    // Learned, but every quickslot is taken.
    learn(book, 100, 3, 5);
    panel.update_skills(0);
    panel.update();
    const Keyboard::Mapping taken{ KeyType::ITEM, 2000000 };
    for (uint8_t key : keyboard.get_quickslots())
        keyboard.assign(key, taken.type, taken.action);
    panel.press(SkillsProbe::EQUIP0 + usable_slot(panel));
    CHECK(commands.empty());
    for (uint8_t key : keyboard.get_quickslots())
        CHECK(keyboard.get_maple_mapping(key) == taken);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("No free quickslot"));

    // Passive skills have no Equip button.
    panel.show_passive(true);
    panel.update();
    REQUIRE(panel.visible() > 0);
    for (size_t slot = 0; slot < panel.visible(); ++slot)
    {
        CHECK_FALSE(panel.button_shown(SkillsProbe::EQUIP0 + slot));
        CHECK(panel.button_shown(SkillsProbe::LEVEL0 + slot));
    }
    CHECK(commands.empty());
}

TEST_CASE("Quickslot cells show their keys, a cell's unbind badge clears it, and a dropped skill binds")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    learn(book, 100, 3, 5);
    Keyboard& keyboard = UI::get().get_keyboard();
    clear_quickslot_bindings(keyboard);
    const auto keys = keyboard.get_quickslots();
    SkillsProbe panel(stats, book);
    panel.update();
    const auto id = panel.skill_id(usable_slot(panel));
    keyboard.assign(keys[0], KeyType::SKILL, id);
    panel.update();

    for (size_t cell = 0; cell < SkillsProbe::CELLS; ++cell)
    {
        CAPTURE(cell);
        REQUIRE(panel.cell_bounds(cell).width() > 0);
        for (size_t other = cell + 1; other < SkillsProbe::CELLS; ++other)
            CHECK_FALSE(intersect(panel.cell_bounds(cell), panel.cell_bounds(other)));
    }
    CHECK(panel.cell_bounds(SkillsProbe::CELLS).width() == 0);
    rendered_text.clear();
    panel.draw(0.0f);
    for (size_t cell = 0; cell < SkillsProbe::CELLS; ++cell)
        CHECK(drawn(Keyboard::display_name(keys[cell])));

    // Only bound cells have a badge, and it sits on the cell's top right.
    const auto mark = panel.unbind_bounds(0);
    REQUIRE(mark.width() > 0);
    CHECK(center(mark).x() > center(panel.cell_bounds(0)).x());
    CHECK(center(mark).y() < center(panel.cell_bounds(0)).y());
    CHECK(panel.unbind_bounds(1).width() == 0);
    CHECK(click(panel, center(mark)));
    REQUIRE(commands.size() == 1);
    CHECK(keyboard.get_maple_mapping(keys[0]).type == KeyType::NONE);
    panel.update();
    CHECK(panel.unbind_bounds(0).width() == 0);
    // Tapping an empty cell changes nothing.
    click(panel, center(panel.cell_bounds(1)));
    CHECK(commands.size() == 1);

    // A skill dragged from its card onto a cell binds to that cell's key.
    ++press_id;
    panel.send_cursor(true, center(panel.icon_bounds(usable_slot(panel))));
    REQUIRE(dragged != nullptr);
    panel.send_icon(*dragged, center(panel.cell_bounds(2)));
    CHECK(keyboard.get_maple_mapping(keys[2]).type == KeyType::SKILL);
    CHECK(commands.size() == 2);
    // A drop outside the cells binds nothing.
    panel.send_icon(*dragged, panel.body().getlt());
    CHECK(commands.size() == 2);
}

TEST_CASE("dragging a usable skill icon carries its key mapping and drops on the key config's quick slot rows")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    learn(book, 100, 3, 5);
    SkillsProbe panel(stats, book);
    panel.update();
    const auto slot = usable_slot(panel);

    ++press_id;
    CHECK(panel.send_cursor(true, center(panel.icon_bounds(slot))).handled);
    REQUIRE(dragged != nullptr);
    CHECK(dragged->get_key_mapping() == Keyboard::Mapping{ KeyType::SKILL, panel.skill_id(slot) });
    // A drag does not expand the card.
    CHECK(panel.expanded() == -1);

    // A held press keeps the first drag instead of restarting it.
    Icon* first = dragged;
    dragged = nullptr;
    panel.send_cursor(true, center(panel.icon_bounds(slot)));
    CHECK(dragged == nullptr);
    panel.send_cursor(false, center(panel.icon_bounds(slot)));

    Inventory inventory;
    KeyConfigProbe config(inventory, book);
    open_key_config = &config;
    config.show_section(OptionsSection::QUICK_SLOTS);
    config.update();
    const auto slots = config.staged_quickslots();
    config.stage_mapping(center(config.row_bounds(0)), first->get_key_mapping());
    CHECK(config.staged_mapping(slots[0]) == first->get_key_mapping());
    first->drop_on_bindings(center(config.row_bounds(1)), false);
    CHECK(config.staged_mapping(slots[1]) == first->get_key_mapping());
    CHECK(config.staged_mapping(slots[0]) == Keyboard::Mapping{});
    open_key_config = nullptr;
}

TEST_CASE("passive and unlearned skills cannot be dragged")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.skill_count() > 0);

    ++press_id;
    CHECK(panel.send_cursor(true, center(panel.icon_bounds(0))).handled);
    CHECK(dragged == nullptr);

    learn(book, 100, 3, 5);
    panel.show_passive(true);
    panel.update();
    REQUIRE(panel.visible() > 0);
    for (size_t slot = 0; slot < panel.visible(); ++slot)
    {
        ++press_id;
        panel.send_cursor(true, center(panel.icon_bounds(slot)));
        CHECK(dragged == nullptr);
    }
}

TEST_CASE("hovering or tapping a skill card shows its tooltip and leaving clears it")
{
    Assets assets;
    viewport(568, 320, true);
    const auto stats = make_stats(110, 30, 0);
    Skillbook book;
    learn(book, 110, 3, 5);
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.visible() > 1);

    tooltips.clear();
    panel.send_cursor(false, panel.text(0));
    CHECK(tooltips.back() == "skill:" + std::to_string(panel.skill_id(0)) + ":3");

    // A tap on a different card switches to that skill.
    click(panel, panel.text(1));
    CHECK(std::find(tooltips.begin(), tooltips.end(), "skill:" + std::to_string(panel.skill_id(1)) + ":3") != tooltips.end());

    // The header is not a card.
    tooltips.clear();
    panel.send_cursor(false, panel.get_bounds().getlt() + Point<int16_t>(20, 20));
    CHECK(tooltips.back() == "clear");
}

TEST_CASE("selecting a card expands it in place with the description and a current to next level table")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(100, 30, 3);
    Skillbook book;
    learn(book, 100, 1, 5);
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.visible() > 1);
    const auto collapsed = panel.card_bounds(0);
    const auto second = panel.card_bounds(1);
    CHECK(panel.expanded() == -1);
    CHECK(panel.stat_rows() == 0);

    // Expand: taller, the next card moves down, and the detail shows the description, Skill Lv. 1 -> 2, and the
    // level descriptions.
    click(panel, panel.text(0));
    CHECK(panel.expanded() == 0);
    const auto expanded = panel.card_bounds(0);
    CHECK(expanded.t() == collapsed.t());
    CHECK(expanded.height() > collapsed.height());
    CHECK(panel.list_bounds().contains(expanded.getrb()));
    if (!panel.card_bounds(1).empty())
        CHECK(panel.card_bounds(1).t() > second.t());
    REQUIRE(panel.stat_rows() > 0);
    rendered_text.clear();
    panel.draw(0.0f);
    const SkillData& data = SkillData::get(panel.skill_id(0));
    for (const auto& label : {"Skill Lv.", "Lv. 1", "Lv. 2"})
        CHECK_MESSAGE(drawn(label), label);
    CHECK(drawn_prefix(first_words(data.get_desc())));
    CHECK(drawn_prefix("Lv. 1: "));
    CHECK(drawn_prefix("Lv. 2: "));
    // Everything the detail draws stays inside the card.
    for (const auto& [text, box] : rendered_text)
        if (box.t() >= expanded.t() + collapsed.height() && box.t() < expanded.b())
            CHECK(box.b() <= expanded.b());

    // A second tap collapses it; tapping another card moves the expansion there.
    click(panel, panel.text(0));
    CHECK(panel.expanded() == -1);
    CHECK(panel.card_bounds(0) == collapsed);
    click(panel, panel.text(1));
    CHECK(panel.expanded() == 1);
    // A held press toggles once.
    panel.send_cursor(true, panel.text(1));
    CHECK(panel.expanded() == 1);

    // Buttons act without toggling the card.
    CHECK(panel.level_up(1));
    CHECK(panel.expanded() == 1);

    // Switching tabs collapses.
    panel.press(SkillsProbe::TAB_PASSIVE);
    panel.update();
    CHECK(panel.expanded() == -1);
}

TEST_CASE("an expanded card at the end of the list scrolls into view, and a skill at max level has no next column")
{
    Assets assets;
    viewport(568, 320, true);
    const auto stats = make_stats(110, 30, 0);
    Skillbook book;
    learn(book, 110, 5, 5);
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.skill_count() > panel.visible());
    const size_t last = panel.first_card() + panel.visible() - 1;

    click(panel, panel.text(last));
    CHECK(panel.expanded() == static_cast<int>(last));
    REQUIRE(panel.card_bounds(last).width() > 0);
    CHECK(panel.list_bounds().contains(panel.card_bounds(last).getrb()));
    CHECK(panel.first_card() > 0);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("Lv. 5"));
    CHECK_FALSE(drawn("Lv. 6"));
    CHECK_FALSE(drawn_prefix("Lv. 6: "));
}

TEST_CASE("double clicking a learned skill activates it and ignores empty space")
{
    Assets assets;
    viewport(640, 360, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    SkillsProbe panel(stats, book);
    panel.update();
    tooltips.clear();
    panel.doubleclick(panel.text(0));
    CHECK(tooltips.empty());

    learn(book, 100, 1, 5);
    panel.doubleclick(panel.text(0));
    CHECK(tooltips == std::vector<std::string>{ "action:" + std::to_string(panel.skill_id(0)) + ":down" });
    panel.doubleclick(panel.get_bounds().getlt());
    CHECK(tooltips.size() == 1);
}

TEST_CASE("skill cards scroll within bounds and their buttons follow the visible cards")
{
    Assets assets;
    viewport(568, 320, true);
    const auto stats = make_stats(110, 30, 3);
    Skillbook book;
    learn(book, 110, 1, 5);
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.skill_count() > panel.visible());

    panel.send_scroll(1);
    CHECK(panel.first_card() == 0);
    panel.send_scroll(-1);
    CHECK(panel.first_card() == 1);
    CHECK(panel.card_bounds(0).empty());
    for (size_t i = 0; i < panel.skill_count() + 3; ++i)
        panel.send_scroll(-1);
    // The last card is the last visible one.
    const size_t first = panel.first_card();
    CHECK(first + panel.visible() == panel.skill_count());

    // The first button row now acts on the first visible card.
    CHECK(panel.level_up(first));
    CHECK(commands == std::vector<std::string>{spend_sp(panel.skill_id(first))});
    for (size_t i = 0; i < panel.skill_count() + 3; ++i)
        panel.send_scroll(1);
    CHECK(panel.first_card() == 0);
}

TEST_CASE("skills window fills its panes at 800x450, 800x500, 800x600 and the 710x400 phone")
{
    Assets assets;
    const auto stats = make_stats(110, 30, 4);
    Skillbook book;
    learn(book, 110, 1, 5);
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        CAPTURE(view.height);
        viewport(view.width, view.height, view.touch);
        UI::get().get_keyboard().assign(UI::get().get_keyboard().get_quickslots()[0], KeyType::SKILL, 1101004);
        SkillsProbe panel(stats, book);
        panel.update();
        REQUIRE(panel.visible() > 0);
        check_contained(panel);
        // Card names fit untruncated, even on a phone; key chips show on desktop only.
        CHECK(drawn(SkillData::get(panel.skill_id(0)).get_name()));
        CHECK(drawn(Keyboard::display_name(UI::get().get_keyboard().get_quickslots()[1])) == !view.touch);

        // Middle: the well fills its pane; the cells (and on touch the attack outline over the page dots) fill the
        // well above the Skill Points box.
        const auto body = panel.body();
        const auto split = static_cast<int16_t>(body.l() + body.width() * 43 / 100);
        const Rectangle<int16_t> middle(body.l(), split, body.t(), body.b());
        const auto well = panel.well_bounds(), sp = panel.sp_bounds(), attack = panel.attack_bounds();
        const auto dots = panel.dots_bounds();
        CHECK(inside(well, middle));
        CHECK(inside(sp, well));
        CHECK(sp.height() >= Constants::ui_pixels(28));
        CHECK(panel.cell_count() == (view.touch ? UnifiedHudLayout::compute(Constants::usable_ui(),
            Constants::ui_per_css(), true).skill_count : SkillsProbe::CELLS));
        CHECK(attack.empty() == !view.touch);
        CHECK(dots.empty() == !view.touch);
        Rectangle<int16_t> block = view.touch ? attack : panel.cell_bounds(0);
        if (view.touch)
        {
            CHECK(inside(attack, well));
            CHECK(inside(dots, well));
            CHECK(dots.height() >= Constants::ui_pixels(44));
            CHECK(dots.b() < sp.t());
        }
        for (size_t cell = 0; cell < panel.cell_count(); ++cell)
        {
            const auto box = panel.cell_bounds(cell);
            CAPTURE(cell);
            CHECK(inside(box, well));
            CHECK(box.b() < sp.t());
            CHECK(box.width() == box.height());
            CHECK(box.width() >= Constants::ui_pixels(24));
            if (view.touch)
            {
                CHECK(box.b() < dots.t());
                CHECK_FALSE(intersect(box, attack));
            }
            block = {std::min(block.l(), box.l()), std::max(block.r(), box.r()), std::min(block.t(), box.t()),
                std::max(block.b(), box.b())};
            for (size_t other = cell + 1; other < panel.cell_count(); ++other)
                CHECK_FALSE(intersect(box, panel.cell_bounds(other)));
        }
        CHECK(block.width() * 10 >= well.width() * 8);
        CHECK(panel.unbind_bounds(0).width() >= Constants::ui_pixels(view.touch ? 44 : 24));

        // Right: cards inside the list, 72-80 px tall on desktop, with a 60 px tile and the buttons at the bottom right.
        const Rectangle<int16_t> right(split, body.r(), body.t(), body.b());
        CHECK(inside(panel.list_bounds(), right));
        for (size_t slot = 0; slot < panel.visible(); ++slot)
        {
            const size_t index = panel.first_card() + slot;
            const auto card = panel.card_bounds(index);
            CAPTURE(index);
            CHECK(inside(card, panel.list_bounds()));
            if (!view.touch)
            {
                CHECK(card.height() >= 72);
                CHECK(card.height() <= 80);
            }
            if (slot > 0)
                CHECK(card.t() > panel.card_bounds(index - 1).b());
            const auto tile = panel.icon_bounds(index);
            CHECK(tile.width() == Constants::ui_pixels(48));
            CHECK(inside(tile, card));
            std::vector<Rectangle<int16_t>> actions;
            for (uint16_t id : {static_cast<uint16_t>(SkillsProbe::LEVEL0 + slot), static_cast<uint16_t>(SkillsProbe::EQUIP0 + slot)})
            {
                if (!panel.button_shown(id)) continue;
                const auto button = panel.button_area(id);
                actions.push_back(button);
                CHECK(button.height() >= Constants::ui_pixels(view.touch ? 44 : 22.4));
                CHECK(inside(button, card));
                CHECK(button.l() > tile.r());
                CHECK(button.b() > card.get_vertical().center());
            }
            REQUIRE(actions.size() == 2);
            CHECK_FALSE(intersect(actions[0], actions[1]));
            CHECK(actions[0].l() > actions[1].r());
            // The card's text stays inside it and clear of its buttons.
            for (const auto& entry : rendered_text)
            {
                const auto& box = entry.second;
                if (!card.contains(box.getlt()) || inside(box, actions[0]) || inside(box, actions[1])) continue;
                CAPTURE(entry.first);
                CHECK(box.r() <= card.r());
                for (const auto& button : actions)
                    CHECK_FALSE(intersect(box, button));
            }
        }
    }
}

TEST_CASE("the desktop well shows the 12 quickslots in three rows of four in quickslot order with key chips")
{
    Assets assets;
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    const auto sign = [](int value) { return (value > 0) - (value < 0); };
    for (const auto& view : VIEWS)
    {
        if (view.touch) continue;
        CAPTURE(view.height);
        viewport(view.width, view.height, false);
        SkillsProbe panel(stats, book);
        panel.update();
        REQUIRE(panel.cell_count() == SkillsProbe::CELLS);
        CHECK(panel.page_count() == 1);
        CHECK(panel.attack_bounds().empty());
        CHECK(panel.dots_bounds().empty());
        // Every cell shows its own quickslot in reading order: four columns, three rows.
        for (size_t a = 0; a < SkillsProbe::CELLS; ++a)
        {
            CAPTURE(a);
            CHECK(panel.cell_slot(a) == static_cast<int>(a));
            for (size_t b = 0; b < SkillsProbe::CELLS; ++b)
            {
                const int column = sign(static_cast<int>(a % 4) - static_cast<int>(b % 4));
                const int row = sign(static_cast<int>(a / 4) - static_cast<int>(b / 4));
                CHECK(sign(panel.cell_bounds(a).l() - panel.cell_bounds(b).l()) == column);
                CHECK(sign(panel.cell_bounds(a).t() - panel.cell_bounds(b).t()) == row);
                if (a != b) CHECK_FALSE(panel.cell_bounds(a).overlaps(panel.cell_bounds(b)));
            }
        }
        CHECK(panel.cell_bounds(4).l() == panel.cell_bounds(0).l());
        CHECK(panel.cell_bounds(8).t() > panel.cell_bounds(4).b());
        CHECK(panel.cell_slot(SkillsProbe::CELLS) == -1);
        rendered_text.clear();
        panel.draw(0.0f);
        for (uint8_t key : UI::get().get_keyboard().get_quickslots())
            CHECK(drawn(Keyboard::display_name(key)));
        // A tap below the cells turns no page.
        click(panel, {center(panel.cell_bounds(0)).x(), static_cast<int16_t>(panel.cell_bounds(8).b() + 2)});
        CHECK(panel.cell_slot(0) == 0);
    }
}

TEST_CASE("the touch well is the HUD's attack button and skill arc in miniature, in arc order")
{
    Assets assets;
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    // The 710x400 phone and an 800x450 touch screen.
    for (const View& view : {View{568, 320, true}, View{640, 360, true}})
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        SkillsProbe panel(stats, book);
        panel.update();
        const auto hud = UnifiedHudLayout::compute(Constants::usable_ui(), Constants::ui_per_css(), true);
        REQUIRE(hud.skill_count > 0);
        REQUIRE(panel.cell_count() == hud.skill_count);
        const auto attack = panel.attack_bounds();
        REQUIRE(attack.width() > 0);
        CHECK(attack.width() == attack.height());
        CHECK(attack.width() > panel.cell_bounds(0).width());
        CHECK(panel.cell_bounds(hud.skill_count).empty());

        // One scale for every offset from the attack button keeps the arc's shape; the lowest cell, at the attack
        // button's lower left, gives it.
        const auto offset = [](const Rectangle<int16_t>& box, const Rectangle<int16_t>& from) {
            return std::pair{center(box).x() - center(from).x(), center(box).y() - center(from).y()};
        };
        const double scale = offset(panel.cell_bounds(0), attack).first /
            static_cast<double>(offset(hud.skills[0], hud.attack).first);
        // The compact MSM cluster may fill the well at a little over its HUD size.
        CHECK(scale > 0.3);
        CHECK(scale < 1.5);
        for (size_t cell = 0; cell < hud.skill_count; ++cell)
        {
            CAPTURE(cell);
            const auto box = panel.cell_bounds(cell);
            const auto [x, y] = offset(box, attack);
            const auto [hud_x, hud_y] = offset(hud.skills[cell], hud.attack);
            CHECK(std::abs(x - hud_x * scale) <= 2);
            CHECK(std::abs(y - hud_y * scale) <= 2);
            CHECK(std::abs(box.width() - hud.skills[cell].width() * scale) <= 2);
            // Arc order: from the lower left of the attack button round over its top to its upper right.
            if (cell > 0) CHECK(center(box).x() > center(panel.cell_bounds(cell - 1)).x());
            CHECK((cell == 0 || center(box).y() < center(attack).y()));
        }
    }
}

TEST_CASE("the touch well's page dots page through all 12 quickslots, and unbind and Equip save on any page")
{
    Assets assets;
    viewport(568, 320, true);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    learn(book, 100, 3, 5);
    Keyboard& keyboard = UI::get().get_keyboard();
    clear_quickslot_bindings(keyboard);
    const auto keys = keyboard.get_quickslots();
    SkillsProbe panel(stats, book);
    panel.update();
    const size_t per_page = panel.cell_count();
    REQUIRE(per_page > 0);
    REQUIRE(per_page < SkillsProbe::CELLS);
    CHECK(panel.page_count() == (SkillsProbe::CELLS + per_page - 1) / per_page);
    REQUIRE(panel.dots_bounds().height() >= Constants::ui_pixels(44));

    // Each tap on the dots turns one page; the pages show every quickslot once, then wrap to the first.
    std::vector<int> seen;
    for (size_t page = 0; page < panel.page_count(); ++page)
    {
        for (size_t cell = 0; cell < per_page; ++cell)
            if (panel.cell_slot(cell) >= 0)
                seen.push_back(panel.cell_slot(cell));
        CHECK(click(panel, center(panel.dots_bounds())));
    }
    std::sort(seen.begin(), seen.end());
    std::vector<int> all(SkillsProbe::CELLS);
    std::iota(all.begin(), all.end(), 0);
    CHECK(seen == all);
    CHECK(panel.cell_slot(0) == 0);
    // A held press turns one page; a tap on a cell turns none.
    ++press_id;
    panel.send_cursor(true, center(panel.dots_bounds()));
    panel.send_cursor(true, center(panel.dots_bounds()));
    panel.send_cursor(false, center(panel.dots_bounds()));
    CHECK(panel.cell_slot(0) == static_cast<int>(per_page));
    click(panel, center(panel.cell_bounds(0)));
    CHECK(panel.cell_slot(0) == static_cast<int>(per_page));
    CHECK(commands.empty());

    // The last quickslot's cell, on the last page: a dropped skill binds its key and its badge unbinds it.
    size_t last = per_page;
    for (size_t turn = 0; turn < panel.page_count() && last == per_page; ++turn)
    {
        for (size_t cell = 0; cell < per_page; ++cell)
            if (panel.cell_slot(cell) == static_cast<int>(SkillsProbe::CELLS - 1))
                last = cell;
        if (last == per_page)
            click(panel, center(panel.dots_bounds()));
    }
    REQUIRE(last < per_page);
    dragged = nullptr;
    ++press_id;
    panel.send_cursor(true, center(panel.icon_bounds(usable_slot(panel))));
    REQUIRE(dragged != nullptr);
    panel.send_icon(*dragged, center(panel.cell_bounds(last)));
    REQUIRE(commands.size() == 1);
    CHECK(keyboard.get_maple_mapping(keys[SkillsProbe::CELLS - 1]) == dragged->get_key_mapping());
    panel.update();
    const auto mark = panel.unbind_bounds(last);
    REQUIRE(mark.width() >= Constants::ui_pixels(44));
    CHECK(click(panel, center(mark)));
    REQUIRE(commands.size() == 2);
    CHECK(keyboard.get_maple_mapping(keys[SkillsProbe::CELLS - 1]).type == KeyType::NONE);
    panel.update();
    CHECK(panel.unbind_bounds(last).empty());

    // Equip binds to the first free quickslot whatever page shows.
    const size_t slot = usable_slot(panel);
    panel.press(SkillsProbe::EQUIP0 + slot);
    REQUIRE(commands.size() == 3);
    CHECK(keyboard.get_maple_mapping(keys[0]) == Keyboard::Mapping{ KeyType::SKILL, panel.skill_id(slot) });
}

TEST_CASE("key config shows control rows in two columns with key buttons and a footer at every view")
{
    Assets assets;
    Inventory inventory;
    Skillbook book;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        CAPTURE(view.height);
        viewport(view.width, view.height, view.touch);
        for (const auto group : {OptionsSection::KEYS, OptionsSection::QUICK_SLOTS, OptionsSection::HOTKEYS,
                 OptionsSection::CHAT})
        {
            CAPTURE(static_cast<int>(group));
            KeyConfigProbe panel(inventory, book);
            panel.show_section(group);
            panel.update();
            CHECK(panel.selected_tab() == static_cast<size_t>(group));
            REQUIRE(panel.row_count() > 0);
            const auto content = panel.content();
            std::vector<Rectangle<int16_t>> footer;
            for (uint16_t id = 0; id < KeyConfigProbe::BUTTON_COUNT; ++id)
            {
                const auto button = panel.button_area(id);
                footer.push_back(button);
                CHECK(button.height() >= Constants::ui_pixels(view.touch ? 44 : 26));
                CHECK(inside(button, content));
                for (uint16_t other = 0; other < id; ++other)
                    CHECK_FALSE(intersect(button, footer[other]));
            }
            // Reset on the left, Save on the right.
            CHECK(panel.button_area(KeyConfigProbe::RESET).l() == content.l());
            CHECK(panel.button_area(KeyConfigProbe::SAVE).r() == content.r());

            size_t shown = 0;
            for (size_t row = 0; row < panel.row_count(); ++row)
            {
                const auto box = panel.row_bounds(row);
                if (box.empty()) continue;
                ++shown;
                CHECK(inside(box, content));
                CHECK(box.height() >= Constants::ui_pixels(view.touch ? 44 : 36));
                // Two columns that split the width.
                CHECK(box.width() * 2 > content.width() * 9 / 10);
                CHECK(inside(panel.key_bounds(row), box));
                for (const auto& button : footer)
                    CHECK(box.b() < button.t());
                for (size_t other = 0; other < row; ++other)
                    CHECK_FALSE(intersect(box, panel.row_bounds(other)));
            }
            // At least three lines of two, even on the phone.
            CHECK(shown >= std::min<size_t>(panel.row_count(), 6));
            check_contained(panel);
            for (const auto& label : {"Options", "Game", "Keys", "Quick Slots", "Hotkeys", "Chat Keys", "Sound", "Reset",
                     "Delete All", "Save"})
                CHECK_MESSAGE(drawn(label), label);
            CHECK(drawn(panel.row_label(0)));
        }
    }
}

TEST_CASE("key config groups list their actions and keys, with fixed keys marked")
{
    Assets assets;
    default_keys(UI::get().get_keyboard());
    viewport(640, 360, false);
    Inventory inventory;
    Skillbook book;
    KeyConfigProbe panel(inventory, book);
    panel.update();

    // Basic: the movement and Back rows are fixed; the action rows show their keys.
    CHECK(panel.row_label(0) == "Move Up");
    CHECK(panel.fixed(0));
    const auto jump = panel.row_of("Jump");
    REQUIRE(jump >= 0);
    CHECK_FALSE(panel.fixed(jump));
    CHECK(panel.key_label(jump) == "Alt");
    CHECK(panel.key_label(panel.row_of("Attack")) == "Ctrl");
    CHECK(panel.key_label(panel.row_of("Back")) == "Esc");
    CHECK(panel.fixed(panel.row_of("Back")));
    rendered_text.clear();
    panel.draw(0.0f);
    for (const auto& label : {"Jump", "Alt", "Attack", "Ctrl", "Sit", "X", "Back", "Esc"})
        CHECK_MESSAGE(drawn(label), label);
    // Looting is automatic: no Pick Up row, even though the saved keymap still binds Z to it.
    CHECK(panel.row_of("Pick Up") < 0);
    CHECK_FALSE(drawn("Pick Up"));
    CHECK_FALSE(drawn("Z"));

    // Quick Slots: one row per quickslot with its key.
    panel.show_section(OptionsSection::QUICK_SLOTS);
    panel.update();
    const auto& slots = UI::get().get_keyboard().get_quickslots();
    REQUIRE(panel.row_count() == slots.size() + 2);
    CHECK(panel.row_label(slots.size()) == "Pet HP Potion");
    CHECK(panel.row_label(slots.size() + 1) == "Pet MP Potion");
    for (size_t slot = 0; slot < slots.size(); ++slot)
    {
        CHECK(panel.row_label(slot) == "Quick Slot " + std::to_string(slot + 1));
        CHECK(panel.key_label(slot) == Keyboard::display_name(slots[slot]));
        CHECK_FALSE(panel.fixed(slot));
    }

    // Menu hotkeys and chat.
    panel.show_section(OptionsSection::HOTKEYS);
    panel.update();
    CHECK(panel.key_label(panel.row_of("Skills")) == "K");
    CHECK(panel.key_label(panel.row_of("Bag")) == "I");
    panel.show_section(OptionsSection::CHAT);
    panel.update();
    CHECK(panel.key_label(panel.row_of("Emote 1")) == "F1");
    CHECK(panel.row_of("Emote 7") >= 0);
}

TEST_CASE("selecting a key button and pressing a key rebinds the action, and the key's old action loses it")
{
    Assets assets;
    default_keys(UI::get().get_keyboard());
    viewport(640, 360, false);
    Inventory inventory;
    Skillbook book;
    Keyboard& keyboard = UI::get().get_keyboard();
    KeyConfigProbe panel(inventory, book);
    panel.update();
    const auto jump = panel.row_of("Jump"), sit = panel.row_of("Sit");
    const Keyboard::Mapping jump_action{ KeyType::ACTION, KeyAction::JUMP };

    // Selecting highlights the button and asks for a key.
    CHECK_FALSE(panel.is_capturing());
    click(panel, center(panel.key_bounds(jump)));
    CHECK(panel.is_capturing());
    CHECK(panel.selected_row() == jump);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn_prefix("Press a key for Jump"));

    // X held Sit: Jump moves to X (from both Alt keys) and Sit is left without a key.
    CHECK(panel.assign_key(GLFW_KEY_X));
    CHECK_FALSE(panel.is_capturing());
    CHECK(panel.staged_mapping(KeyConfig::X) == jump_action);
    CHECK(panel.staged_mapping(KeyConfig::LEFT_ALT) == Keyboard::Mapping{});
    CHECK(panel.staged_mapping(KeyConfig::RIGHT_ALT) == Keyboard::Mapping{});
    panel.update();
    CHECK(panel.key_label(jump) == "X");
    CHECK(panel.key_label(sit).empty());
    CHECK(panel.has_unsaved_changes());
    // Nothing is sent or applied until Save.
    CHECK(commands.empty());
    CHECK(keyboard.get_maple_mapping(KeyConfig::X) == Keyboard::Mapping{ KeyType::ACTION, KeyAction::SIT });

    // A Ctrl key binds both Ctrl keys.
    click(panel, center(panel.row_bounds(sit)));
    CHECK(panel.assign_key(GLFW_KEY_RIGHT_CONTROL));
    CHECK(panel.staged_mapping(KeyConfig::LEFT_CONTROL) == Keyboard::Mapping{ KeyType::ACTION, KeyAction::SIT });
    CHECK(panel.staged_mapping(KeyConfig::RIGHT_CONTROL) == Keyboard::Mapping{ KeyType::ACTION, KeyAction::SIT });
    panel.update();
    CHECK(panel.key_label(panel.row_of("Attack")).empty());

    // A key press without a selection does nothing; a second tap on the selected button deselects it.
    CHECK_FALSE(panel.assign_key(GLFW_KEY_X));
    click(panel, center(panel.key_bounds(jump)));
    click(panel, center(panel.key_bounds(jump)));
    CHECK_FALSE(panel.is_capturing());

    panel.press(KeyConfigProbe::SAVE);
    CHECK_FALSE(panel.is_active());
    REQUIRE(commands.size() == 1);
    CHECK(keyboard.get_maple_mapping(KeyConfig::X) == jump_action);
    CHECK(keyboard.get_maple_mapping(KeyConfig::LEFT_ALT).type == KeyType::NONE);
    CHECK(keyboard.get_maple_mapping(KeyConfig::RIGHT_CONTROL) == Keyboard::Mapping{ KeyType::ACTION, KeyAction::SIT });
    // The saved keymap keeps the retired Pick Up binding as the server sent it.
    CHECK(keyboard.get_maple_mapping(KeyConfig::Z) == Keyboard::Mapping{ KeyType::ACTION, KeyAction::PICKUP });
}

TEST_CASE("Escape cancels a key selection, and fixed rows and keys refuse to bind")
{
    Assets assets;
    default_keys(UI::get().get_keyboard());
    viewport(640, 360, false);
    Inventory inventory;
    Skillbook book;
    KeyConfigProbe panel(inventory, book);
    panel.update();
    const auto sit = panel.row_of("Sit");
    const auto before = panel.key_label(sit);

    // Escape while selecting cancels the selection and keeps the panel open; the next Escape closes it.
    click(panel, center(panel.key_bounds(sit)));
    REQUIRE(panel.is_capturing());
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.is_capturing());
    CHECK(panel.is_active());
    CHECK(panel.key_label(sit) == before);

    // Fixed rows cannot be selected.
    for (const char* label : {"Move Up", "Move Left", "Back"})
    {
        click(panel, center(panel.key_bounds(panel.row_of(label))));
        CHECK_FALSE(panel.is_capturing());
    }
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("Esc"));

    // Keys the game owns (arrows, Enter, Escape) and unknown keys refuse; the selection stays for another key.
    click(panel, center(panel.key_bounds(sit)));
    for (int32_t key : {GLFW_KEY_LEFT, GLFW_KEY_UP, GLFW_KEY_ENTER, GLFW_KEY_ESCAPE, 0})
    {
        CAPTURE(key);
        CHECK_FALSE(panel.assign_key(key));
        CHECK(panel.is_capturing());
    }
    CHECK_FALSE(panel.has_unsaved_changes());
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("That key cannot be changed"));
    CHECK(panel.assign_key(GLFW_KEY_F12));
    panel.update();
    CHECK(panel.key_label(sit) == "F12");

    panel.send_key(0, true, true);
    CHECK(panel.is_active());
    CHECK(added == std::vector<UIElement::Type>{UIElement::NOTICE});
}

TEST_CASE("quick slot rows rebind a cell's key, swapping with the cell that had it, and save the layout")
{
    Assets assets;
    viewport(640, 360, false);
    Inventory inventory;
    Skillbook book;
    Keyboard& keyboard = UI::get().get_keyboard();
    const auto original = keyboard.get_quickslots();
    KeyConfigProbe panel(inventory, book);
    panel.show_section(OptionsSection::QUICK_SLOTS);
    panel.update();

    // Slot 2 takes slot 1's key; slot 1 takes slot 2's old key.
    click(panel, center(panel.key_bounds(1)));
    CHECK(panel.assign_key(GLFW_KEY_LEFT_SHIFT));
    CHECK(panel.staged_quickslots()[1] == original[0]);
    CHECK(panel.staged_quickslots()[0] == original[1]);
    // A free key just replaces it; the keymap is untouched.
    click(panel, center(panel.key_bounds(2)));
    CHECK(panel.assign_key(GLFW_KEY_Q));
    CHECK(panel.staged_quickslots()[2] == KeyConfig::Q);
    CHECK(panel.has_unsaved_changes());
    CHECK(keyboard.get_quickslots() == original);
    panel.update();
    CHECK(panel.key_label(2) == "Q");

    panel.press(KeyConfigProbe::SAVE);
    CHECK_FALSE(panel.is_active());
    // Only the quickslot layout changed: no keymap change.
    CHECK(commands == std::vector<std::string>{"save_quickslots"});
    CHECK(keyboard.get_quickslots() == panel.staged_quickslots());
    CHECK(keyboard.get_quickslots_needs_save());
}

TEST_CASE("key config pet potion rows take a restoring USE item, clear on click and save as keys 91 and 92")
{
    Assets assets;
    test_support::NxFile items{"Item.nx", nl::nx::item};
    viewport(800, 600, false);
    Inventory inventory;
    Skillbook book;
    pets::potions() = {};
    key_updates.clear();
    KeyConfigProbe panel(inventory, book);
    panel.show_section(OptionsSection::QUICK_SLOTS);
    panel.update();
    for (size_t i = 0; i < panel.row_count(); ++i)
        panel.send_scroll(-1);
    const size_t hp = panel.row_count() - 2, mp = hp + 1;
    REQUIRE_FALSE(panel.row_bounds(mp).empty());
    CHECK(panel.key_label(hp).empty());
    CHECK_FALSE(panel.fixed(hp));

    // Wrong stat, other item kinds and skills are refused; Red Potion fills HP, Blue Potion fills MP.
    panel.stage_mapping(center(panel.row_bounds(hp)), {KeyType::ITEM, 2000003});
    panel.stage_mapping(center(panel.row_bounds(mp)), {KeyType::ITEM, 2000000});
    panel.stage_mapping(center(panel.row_bounds(hp)), {KeyType::ITEM, 4000000});
    panel.stage_mapping(center(panel.row_bounds(hp)), {KeyType::SKILL, 2000000});
    CHECK_FALSE(panel.has_unsaved_changes());
    panel.stage_mapping(center(panel.row_bounds(hp)), {KeyType::ITEM, 2000000});
    panel.stage_mapping(center(panel.row_bounds(mp)), {KeyType::ITEM, 2000003});
    panel.update();
    CHECK(panel.key_label(hp) == "Red Potion");
    CHECK(panel.key_label(mp) == "Blue Potion");
    // Clicking a filled row clears it and never starts key capture.
    click(panel, center(panel.row_bounds(mp)));
    panel.update();
    CHECK(panel.key_label(mp).empty());
    CHECK(panel.selected_row() == -1);

    panel.press(KeyConfigProbe::SAVE);
    CHECK(commands == std::vector<std::string>{"change_keys"});
    CHECK(key_updates == std::vector<std::tuple<int32_t, uint8_t, int32_t>>{{91, 7, 2000000}});
    CHECK(pets::potions() == std::array<int32_t, 2>{2000000, 0});

    // Delete All clears the potions too.
    commands.clear();
    KeyConfigProbe again(inventory, book);
    again.clear_bindings();
    again.press(KeyConfigProbe::SAVE);
    CHECK(std::find(key_updates.begin(), key_updates.end(), std::tuple<int32_t, uint8_t, int32_t>{91, 0, 0}) != key_updates.end());
    CHECK(pets::potions() == std::array<int32_t, 2>{});
    pets::potions() = {};
}

TEST_CASE("key config rows scroll on a short phone")
{
    Assets assets;
    viewport(568, 320, true);
    Inventory inventory;
    Skillbook book;
    KeyConfigProbe panel(inventory, book);
    panel.show_section(OptionsSection::QUICK_SLOTS);
    panel.update();
    REQUIRE(panel.row_count() >= 12);
    CHECK(panel.row_bounds(panel.row_count() - 1).empty());
    CHECK_FALSE(panel.row_bounds(0).empty());
    for (size_t i = 0; i < panel.row_count(); ++i)
        panel.send_scroll(-1);
    CHECK(panel.row_bounds(0).empty());
    CHECK_FALSE(panel.row_bounds(panel.row_count() - 1).empty());
    CHECK(inside(panel.row_bounds(panel.row_count() - 1), panel.content()));
    for (size_t i = 0; i < panel.row_count(); ++i)
        panel.send_scroll(1);
    CHECK_FALSE(panel.row_bounds(0).empty());
}

TEST_CASE("key config Reset and Delete All ask first and stage changes until saved")
{
    Assets assets;
    default_keys(UI::get().get_keyboard());
    viewport(640, 360, false);
    Inventory inventory;
    Skillbook book;
    Keyboard& keyboard = UI::get().get_keyboard();
    keyboard.assign(KeyConfig::Q, KeyType::SKILL, 1001004);
    Keyboard::Quickslots moved = keyboard.get_quickslots();
    std::swap(moved[0], moved[1]);
    REQUIRE(keyboard.set_quickslots(moved));
    KeyConfigProbe panel(inventory, book);
    panel.update();
    REQUIRE(panel.staged_mapping(KeyConfig::Q).type == KeyType::SKILL);

    // The buttons ask first; answering "no" leaves everything as it was.
    panel.press(KeyConfigProbe::RESET);
    panel.press(KeyConfigProbe::DELETE_ALL);
    CHECK(added == std::vector<UIElement::Type>(2, UIElement::NOTICE));
    CHECK_FALSE(panel.has_unsaved_changes());

    // Reset restores the default keymap and quickslot keys.
    panel.reset_to_defaults();
    CHECK(panel.has_unsaved_changes());
    CHECK(panel.staged_mapping(KeyConfig::ESCAPE) == Keyboard::Mapping{ KeyType::MENU, KeyAction::MAINMENU });
    CHECK(panel.staged_mapping(KeyConfig::Q) == Keyboard::Mapping{ KeyType::MENU, KeyAction::QUESTLOG });
    CHECK(panel.staged_mapping(KeyConfig::X) == Keyboard::Mapping{ KeyType::ACTION, KeyAction::SIT });
    CHECK(panel.staged_mapping(KeyConfig::Z) == Keyboard::Mapping{});
    CHECK(panel.staged_quickslots() == Keyboard::DEFAULT_QUICKSLOTS);
    CHECK(keyboard.get_maple_mapping(KeyConfig::Q).type == KeyType::SKILL);
    panel.update();
    CHECK(panel.key_label(panel.row_of("Jump")) == "Alt");
    CHECK(commands.empty());

    // Delete All clears every binding.
    panel.clear_bindings();
    panel.update();
    CHECK(panel.staged_mapping(KeyConfig::ESCAPE) == Keyboard::Mapping{});
    CHECK(panel.key_label(panel.row_of("Jump")).empty());
    panel.press(KeyConfigProbe::SAVE);
    // The keymap and the quickslot layout each send one command.
    CHECK(commands == std::vector<std::string>{"change_keys", "save_quickslots"});
    for (const auto& [key, mapping] : keyboard.get_maplekeys())
        CHECK(mapping.type == KeyType::NONE);
    CHECK(keyboard.get_quickslots() == Keyboard::DEFAULT_QUICKSLOTS);
}

TEST_CASE("key config Save without changes sends nothing")
{
    Assets assets;
    viewport(640, 360, false);
    Inventory inventory;
    Skillbook book;
    KeyConfigProbe panel(inventory, book);
    panel.update();
    panel.press(KeyConfigProbe::SAVE);
    CHECK_FALSE(panel.is_active());
    CHECK(commands.empty());
}

TEST_CASE("key config close asks to save only when there are changes")
{
    Assets assets;
    default_keys(UI::get().get_keyboard());
    viewport(640, 360, false);
    Inventory inventory;
    Skillbook book;
    Keyboard& keyboard = UI::get().get_keyboard();

    // Clean: X and Escape close without a prompt.
    {
        KeyConfigProbe panel(inventory, book);
        panel.update();
        click(panel, panel.close_button());
        CHECK_FALSE(panel.is_active());
    }
    {
        KeyConfigProbe panel(inventory, book);
        panel.update();
        panel.send_key(0, true, true);
        CHECK_FALSE(panel.is_active());
    }
    CHECK(added.empty());

    // Dirty: every close path prompts and keeps the panel open until answered.
    KeyConfigProbe panel(inventory, book);
    panel.update();
    click(panel, center(panel.key_bounds(panel.row_of("Sit"))));
    REQUIRE(panel.assign_key(GLFW_KEY_F11));
    click(panel, panel.close_button());
    CHECK(added.size() == 1);
    panel.send_key(0, false, true);
    CHECK(added.size() == 1);
    panel.send_key(0, true, true);
    CHECK(added == std::vector<UIElement::Type>(2, UIElement::NOTICE));
    CHECK(panel.is_active());
    CHECK(panel.staged_mapping(KeyConfig::F11) == Keyboard::Mapping{ KeyType::ACTION, KeyAction::SIT });

    // No discards the edit and closes; Yes saves and closes.
    panel.finish_close(false);
    CHECK_FALSE(panel.is_active());
    CHECK(panel.staged_mapping(KeyConfig::F11) == keyboard.get_maple_mapping(KeyConfig::F11));
    CHECK_FALSE(panel.has_unsaved_changes());
    CHECK(commands.empty());

    KeyConfigProbe saving(inventory, book);
    saving.update();
    click(saving, center(saving.key_bounds(saving.row_of("Sit"))));
    REQUIRE(saving.assign_key(GLFW_KEY_F11));
    saving.finish_close(true);
    CHECK_FALSE(saving.is_active());
    CHECK(keyboard.get_maple_mapping(KeyConfig::F11) == Keyboard::Mapping{ KeyType::ACTION, KeyAction::SIT });
    CHECK(commands.size() == 1);
}

TEST_CASE("key config ignores drops outside the quick slot rows and unbindable mappings")
{
    Assets assets;
    viewport(640, 360, false);
    Inventory inventory;
    Skillbook book;
    KeyConfigProbe panel(inventory, book);
    open_key_config = &panel;
    panel.update();
    const Keyboard::Mapping skill{ KeyType::SKILL, 1001004 };

    // Action groups take no drops; nor do the quick slot rows' gaps or an empty mapping.
    panel.stage_mapping(center(panel.row_bounds(4)), skill);
    panel.show_section(OptionsSection::QUICK_SLOTS);
    panel.update();
    panel.stage_mapping(Point<int16_t>(0, 0), skill);
    panel.stage_mapping(center(panel.row_bounds(0)), Keyboard::Mapping{});
    CHECK_FALSE(panel.has_unsaved_changes());

    // Staging the mapping its key already has is not a change.
    const auto key = panel.staged_quickslots()[0];
    panel.stage_mapping(center(panel.row_bounds(0)), skill);
    CHECK(panel.staged_mapping(key) == skill);
    panel.press(KeyConfigProbe::SAVE);
    REQUIRE(commands.size() == 1);
    KeyConfigProbe again(inventory, book);
    open_key_config = &again;
    again.show_section(OptionsSection::QUICK_SLOTS);
    again.update();
    again.stage_mapping(center(again.row_bounds(0)), skill);
    CHECK_FALSE(again.has_unsaved_changes());

    // Unstaging an empty mapping changes nothing.
    again.unstage_mapping(Keyboard::Mapping{});
    CHECK_FALSE(again.has_unsaved_changes());
    open_key_config = nullptr;
}

TEST_CASE("key config key groups switch rows in place, Game and Sound leave through the save prompt")
{
    Assets assets;
    default_keys(UI::get().get_keyboard());
    viewport(640, 360, false);
    Inventory inventory;
    Skillbook book;
    added.clear();

    // A key group switches the rows without leaving.
    {
        KeyConfigProbe panel(inventory, book);
        panel.update();
        CHECK(panel.selected_tab() == static_cast<size_t>(OptionsSection::KEYS));
        click(panel, center(panel.key_bounds(panel.row_of("Jump"))));
        click(panel, center(panel.tab_bounds(static_cast<size_t>(OptionsSection::HOTKEYS))));
        CHECK(panel.is_active());
        CHECK(panel.selected_tab() == static_cast<size_t>(OptionsSection::HOTKEYS));
        CHECK(panel.row_label(0) == "Menu");
        // The switch drops the selection.
        CHECK_FALSE(panel.is_capturing());
        CHECK(added.empty());

        // Clean: Game closes the panel and opens Options at once.
        click(panel, center(panel.tab_bounds(static_cast<size_t>(OptionsSection::GAME))));
        CHECK_FALSE(panel.is_active());
        CHECK(panel.selected_tab() == static_cast<size_t>(OptionsSection::HOTKEYS));
        CHECK(added == std::vector<UIElement::Type>{UIElement::GAMEOPTIONS});
    }

    // Dirty: Sound asks to save first; Options opens only once answered.
    added.clear();
    KeyConfigProbe panel(inventory, book);
    panel.update();
    click(panel, center(panel.key_bounds(panel.row_of("Sit"))));
    REQUIRE(panel.assign_key(GLFW_KEY_F11));
    click(panel, center(panel.tab_bounds(static_cast<size_t>(OptionsSection::SOUND))));
    CHECK(panel.is_active());
    CHECK(added == std::vector<UIElement::Type>{UIElement::NOTICE});
    panel.finish_close(false);
    CHECK_FALSE(panel.is_active());
    CHECK(added == std::vector<UIElement::Type>{UIElement::NOTICE, UIElement::GAMEOPTIONS});

    // Closing without a section opens nothing else.
    added.clear();
    KeyConfigProbe plain(inventory, book);
    plain.update();
    plain.send_key(0, true, true);
    CHECK(added.empty());
}

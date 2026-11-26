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
#include "client/IO/UITypes/UIKeyConfig.h"
#include "client/IO/UITypes/UISkillBook.h"
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <string>
#include <tuple>
#include <vector>

namespace
{
    using namespace jrc;

    // Boundary recorders; panels, shell, input dispatch, packets, and NX data are production code.
    std::vector<std::vector<int8_t>> packets;
    std::vector<std::pair<std::string, Rectangle<int16_t>>> rendered_text;
    std::vector<Rectangle<int16_t>> shapes;
    std::vector<std::string> tooltips;
    std::vector<UIElement::Type> added;
    Icon* dragged = nullptr;
    UIElement* open_key_config = nullptr;
    uint64_t press_id = 0;
    int disables = 0;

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

    int32_t packet_int(const std::vector<int8_t>& packet, size_t from_end)
    {
        const auto at = packet.size() - from_end;
        return static_cast<uint8_t>(packet[at]) | static_cast<uint8_t>(packet[at + 1]) << 8 |
            static_cast<uint8_t>(packet[at + 2]) << 16 | static_cast<uint8_t>(packet[at + 3]) << 24;
    }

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

    // Draws the panel and checks that everything it painted stays inside it.
    template <class Panel>
    void check_contained(const Panel& panel)
    {
        rendered_text.clear();
        shapes.clear();
        panel.draw(0.0f);
        const auto bounds = panel.get_bounds();
        CHECK_FALSE(shapes.empty());
        for (const auto& shape : shapes)
        {
            CHECK(bounds.contains(shape.getlt()));
            CHECK(bounds.contains(shape.getrb()));
        }
        for (const auto& text : rendered_text)
            CHECK(bounds.contains(text.second.getlt()));
    }

    class SkillsProbe : public UISkillbook
    {
    public:
        using UISkillbook::UISkillbook;
        using UISkillbook::ASSIGN;
        using UISkillbook::SPUP0;
        using UISkillbook::first_visible;
        using UISkillbook::icon_rect;
        using UISkillbook::max_offset;
        using UISkillbook::row_rect;
        using UISkillbook::skill_count;
        using UISkillbook::skill_id;
        using UISkillbook::track_rect;
        using UISkillbook::visible_count;
        using UIPanel::content;
        using UIPanel::select_tab;
        using UIPanel::selected_tab;

        Point<int16_t> button_center(uint16_t id) const { return center(buttons.at(id)->bounds(position)); }
        bool button_shown(uint16_t id) const { return buttons.at(id)->is_visible(); }
        Rectangle<int16_t> button_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool click_plus(size_t slot) { return click(*this, button_center(SPUP0 + slot)); }
        void press(uint16_t id) { click(*this, button_center(id)); }
    };

    // Raises every skill of one job to the level, with the master level as the cap.
    void learn(Skillbook& book, int32_t job, int32_t level, int32_t master)
    {
        for (int32_t id : JobData::get(job).get_skills())
            book.set_skill(id, level, master, 0);
    }

    // First visible slot whose skill can be used from the quickslots.
    size_t usable_slot(const SkillsProbe& panel)
    {
        for (size_t slot = 0; slot < panel.visible_count() && slot < panel.skill_count(); ++slot)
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
        using UIKeyConfig::CANCEL;
        using UIKeyConfig::DEFAULT;
        using UIKeyConfig::DELETE;
        using UIKeyConfig::KEYSETTING;
        using UIKeyConfig::OK;
        using UIKeyConfig::art_rect;
        using UIKeyConfig::clear_bindings;
        using UIKeyConfig::finish_close;
        using UIKeyConfig::has_unsaved_changes;
        using UIKeyConfig::key_rect;
        using UIKeyConfig::palette_rect;
        using UIKeyConfig::reset_to_defaults;
        using UIKeyConfig::staged_mapping;
        using UIPanel::content;
        using UIPanel::selected_tab;
        using UIPanel::tab_bounds;

        Rectangle<int16_t> button_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        void press(uint16_t id) { click(*this, center(button_area(id))); }
        Point<int16_t> close_button() const
        {
            return position + Point<int16_t>(static_cast<int16_t>(dimension.x() - Constants::ui_pixels(26)),
                Constants::ui_pixels(26));
        }
        // First palette action that is still unbound.
        int32_t any_palette_action() const
        {
            for (int32_t action = 0; action <= 106; ++action)
                if (palette_rect(action).width() > 0)
                    return action;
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
        rendered_text.emplace_back(text, Rectangle<int16_t>(args.getpos(), args.getpos() + Point<int16_t>(0, layout.height())));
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
    void OutPacket::dispatch() { packets.push_back(data()); }
    ColorBox::ColorBox() : width(0), height(0), color(BLACK), opacity(0) {}
    ColorBox::ColorBox(int16_t width, int16_t height, Geometry::Color color, float opacity)
        : width(width), height(height), color(color), opacity(opacity) {}
    void ColorBox::draw(const DrawArgument&) const {}
}

TEST_CASE("skills panel shows tabs up to the job tier and keeps locked tabs inert")
{
    Assets assets;
    viewport(1280, 720, false);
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

    panel.select_tab(0);
    panel.update();
    CHECK(panel.selected_tab() == 0);
    CHECK(panel.skill_id(0) / 10000 == 0);
}

TEST_CASE("skills panel builds rows only on update and shows level, max, and SP in the header")
{
    Assets assets;
    viewport(1280, 720, false);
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
    CHECK(drawn("Skills"));
    CHECK(drawn("SP: 7"));
    CHECK(drawn("2/5"));
    for (const auto& label : {"Beginner", "1st", "2nd", "3rd", "4th"})
        CHECK(drawn(label));
    CHECK(drawn(SkillData::get(panel.skill_id(0)).get_name()));

    // Beginner skills are paid from level-based SP, not the stat.
    panel.select_tab(0);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("SP: 6"));
    CHECK_FALSE(drawn("SP: 7"));

    book.set_skill(1000, 2, 3, 0);
    panel.update_skills(1000);
    panel.update_stat(Maplestat::LEVEL, 30);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("SP: 4"));
}

TEST_CASE("plus button spends SP once and is inert with no SP or at max level")
{
    Assets assets;
    viewport(1280, 720, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    learn(book, 100, 0, 5);
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.skill_count() > 1);
    const auto id = panel.skill_id(0);
    REQUIRE(panel.button_shown(SkillsProbe::SPUP0));

    // No SP.
    CHECK(panel.click_plus(0));
    CHECK(packets.empty());
    CHECK(disables == 0);

    // SP available.
    panel.update_stat(Maplestat::SP, 3);
    panel.update();
    CHECK(panel.click_plus(0));
    REQUIRE(packets.size() == 1);
    CHECK(packet_int(packets[0], 4) == id);
    CHECK(disables == 1);

    // At the skill's master level.
    book.set_skill(id, 5, 5, 0);
    panel.update_skills(id);
    panel.update();
    CHECK(panel.click_plus(0));
    CHECK(packets.size() == 1);

    // The next row is still raisable.
    CHECK(panel.click_plus(1));
    REQUIRE(packets.size() == 2);
    CHECK(packet_int(packets[1], 4) == panel.skill_id(1));

    // Clicks past the last row hit nothing.
    const auto below = panel.row_rect(panel.skill_count()).getlt();
    CHECK_FALSE(click(panel, below + Point<int16_t>(4, 4)));
    CHECK(packets.size() == 2);
}

TEST_CASE("plus button falls back to the data master level")
{
    Assets assets;
    viewport(1280, 720, false);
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
    CHECK(panel.click_plus(0));
    CHECK(packets.empty());

    book.set_skill(id, master - 1, 0, 0);
    panel.update_skills(id);
    panel.update();
    CHECK(panel.click_plus(0));
    CHECK(packets.size() == 1);
}

TEST_CASE("assign binds a selected skill to the next free quickslot")
{
    Assets assets;
    viewport(1280, 720, false);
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

    // Assign appears only for a selected, usable skill.
    CHECK_FALSE(panel.button_shown(SkillsProbe::ASSIGN));
    const auto row = panel.row_rect(slot);
    REQUIRE(click(panel, Point<int16_t>(static_cast<int16_t>(row.l() + row.width() / 2), center(row).y())));
    REQUIRE(panel.button_shown(SkillsProbe::ASSIGN));
    CHECK(panel.button_area(SkillsProbe::ASSIGN).height() >= Constants::ui_pixels(44));

    panel.press(SkillsProbe::ASSIGN);
    REQUIRE(packets.size() == 1);
    CHECK(keyboard.get_maple_mapping(keys[0]) == Keyboard::Mapping{ KeyType::SKILL, id });
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("Assigned to " + Keyboard::display_name(keys[0])));

    // Pressing again keeps the existing slot and sends nothing.
    panel.press(SkillsProbe::ASSIGN);
    CHECK(packets.size() == 1);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("Already on " + Keyboard::display_name(keys[0])));

    // Another skill takes the next free key.
    size_t other = slot + 1;
    while (other < panel.skill_count() && SkillData::get(panel.skill_id(other)).is_passive())
        ++other;
    REQUIRE(other < panel.visible_count());
    click(panel, center(panel.row_rect(other)));
    panel.press(SkillsProbe::ASSIGN);
    CHECK(packets.size() == 2);
    CHECK(keyboard.get_maple_mapping(keys[1]) == Keyboard::Mapping{ KeyType::SKILL, panel.skill_id(other) });
    CHECK(keyboard.get_maple_mapping(keys[0]) == Keyboard::Mapping{ KeyType::SKILL, id });
}

TEST_CASE("assign with no free quickslot changes nothing and says so")
{
    Assets assets;
    viewport(1280, 720, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    learn(book, 100, 3, 5);
    SkillsProbe panel(stats, book);
    Keyboard& keyboard = UI::get().get_keyboard();
    const Keyboard::Mapping taken{ KeyType::ITEM, 2000000 };
    for (uint8_t key : keyboard.get_quickslots())
        keyboard.assign(key, taken.type, taken.action);
    panel.update();
    const auto slot = usable_slot(panel);
    click(panel, center(panel.row_rect(slot)));
    panel.press(SkillsProbe::ASSIGN);

    CHECK(packets.empty());
    for (uint8_t key : keyboard.get_quickslots())
        CHECK(keyboard.get_maple_mapping(key) == taken);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("No free quickslot"));
}

TEST_CASE("assign is unavailable for passive and unlearned skills")
{
    Assets assets;
    viewport(1280, 720, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.skill_count() > 0);

    // Unlearned: selecting shows no Assign button.
    click(panel, center(panel.row_rect(0)));
    CHECK_FALSE(panel.button_shown(SkillsProbe::ASSIGN));

    // Learned passive skills are not usable either.
    learn(book, 100, 3, 5);
    panel.update_skills(0);
    panel.update();
    for (size_t slot = 0; slot < panel.skill_count(); ++slot)
    {
        click(panel, center(panel.row_rect(slot)));
        CHECK(panel.button_shown(SkillsProbe::ASSIGN) == !SkillData::get(panel.skill_id(slot)).is_passive());
    }
    CHECK(packets.empty());
}

TEST_CASE("dragging a usable skill icon carries its key mapping and drops on the key config")
{
    Assets assets;
    viewport(1280, 720, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    learn(book, 100, 3, 5);
    SkillsProbe panel(stats, book);
    panel.update();
    const auto slot = usable_slot(panel);

    ++press_id;
    CHECK(panel.send_cursor(true, center(panel.icon_rect(slot))).handled);
    REQUIRE(dragged != nullptr);
    CHECK(dragged->get_key_mapping() == Keyboard::Mapping{ KeyType::SKILL, panel.skill_id(slot) });

    // A held press keeps the first drag instead of restarting it.
    Icon* first = dragged;
    dragged = nullptr;
    panel.send_cursor(true, center(panel.icon_rect(slot)));
    CHECK(dragged == nullptr);
    panel.send_cursor(false, center(panel.icon_rect(slot)));

    Inventory inventory;
    KeyConfigProbe config(inventory, book);
    open_key_config = &config;
    config.update();
    config.stage_mapping(center(config.key_rect(KeyConfig::Q)), first->get_key_mapping());
    CHECK(config.staged_mapping(KeyConfig::Q) == first->get_key_mapping());
    first->drop_on_bindings(center(config.key_rect(KeyConfig::W)), false);
    CHECK(config.staged_mapping(KeyConfig::W) == first->get_key_mapping());
    CHECK(config.staged_mapping(KeyConfig::Q) == Keyboard::Mapping{});
    open_key_config = nullptr;
}

TEST_CASE("passive and unlearned skills cannot be dragged")
{
    Assets assets;
    viewport(1280, 720, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.skill_count() > 0);

    ++press_id;
    CHECK(panel.send_cursor(true, center(panel.icon_rect(0))).handled);
    CHECK(dragged == nullptr);

    learn(book, 100, 3, 5);
    panel.update_skills(0);
    panel.update();
    for (size_t slot = 0; slot < panel.skill_count(); ++slot)
    {
        if (!SkillData::get(panel.skill_id(slot)).is_passive())
            continue;
        ++press_id;
        panel.send_cursor(true, center(panel.icon_rect(slot)));
        CHECK(dragged == nullptr);
    }
}

TEST_CASE("hovering or tapping a skill row shows its tooltip and leaving clears it")
{
    Assets assets;
    viewport(568, 320, true);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    learn(book, 100, 3, 5);
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.skill_count() > 0);

    tooltips.clear();
    panel.send_cursor(false, center(panel.row_rect(0)));
    CHECK(tooltips.back() == "skill:" + std::to_string(panel.skill_id(0)) + ":3");

    // A tap on a different row switches to that skill.
    REQUIRE(panel.skill_count() > 1);
    click(panel, center(panel.row_rect(1)));
    CHECK(std::find(tooltips.begin(), tooltips.end(), "skill:" + std::to_string(panel.skill_id(1)) + ":3") != tooltips.end());

    // The header is not a row.
    tooltips.clear();
    panel.send_cursor(false, panel.get_bounds().getlt() + Point<int16_t>(20, 20));
    CHECK(tooltips.back() == "clear");
}

TEST_CASE("double clicking a learned skill activates it and ignores empty space")
{
    Assets assets;
    viewport(1280, 720, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    SkillsProbe panel(stats, book);
    panel.update();
    tooltips.clear();
    panel.doubleclick(center(panel.row_rect(0)));
    CHECK(tooltips.empty());

    learn(book, 100, 1, 5);
    panel.doubleclick(center(panel.row_rect(0)));
    CHECK(tooltips == std::vector<std::string>{ "action:" + std::to_string(panel.skill_id(0)) + ":down" });
    panel.doubleclick(panel.get_bounds().getlt());
    CHECK(tooltips.size() == 1);
}

TEST_CASE("skill list scrolls within bounds by wheel and scrollbar on a small screen")
{
    Assets assets;
    viewport(568, 320, true);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.max_offset() > 0);
    REQUIRE(panel.visible_count() >= 2);
    CHECK(panel.track_rect().width() >= Constants::ui_pixels(44));
    const auto last = panel.max_offset();

    panel.send_scroll(1);
    CHECK(panel.first_visible() == 0);
    panel.send_scroll(-1);
    CHECK(panel.first_visible() == 1);
    for (size_t i = 0; i < panel.skill_count() + 3; ++i)
        panel.send_scroll(-1);
    CHECK(panel.first_visible() == last);
    for (size_t i = 0; i < panel.skill_count() + 3; ++i)
        panel.send_scroll(1);
    CHECK(panel.first_visible() == 0);

    // Dragging the track jumps to its ends and holds there beyond them.
    const auto track = panel.track_rect();
    ++press_id;
    panel.send_cursor(true, Point<int16_t>(track.get_horizontal().center(), track.b() - 1));
    CHECK(panel.first_visible() == last);
    panel.send_cursor(true, Point<int16_t>(track.get_horizontal().center(), static_cast<int16_t>(track.t() - 20)));
    CHECK(panel.first_visible() == 0);
    panel.send_cursor(false, Point<int16_t>(track.get_horizontal().center(), track.b()));
    CHECK(panel.first_visible() == last);
    // The drag ended on release; later moves do not scroll.
    panel.send_cursor(false, Point<int16_t>(track.get_horizontal().center(), track.t()));
    CHECK(panel.first_visible() == last);

    // Scrolled rows keep working: the first visible row is the one clicked.
    panel.update();
    const auto id = panel.skill_id(panel.first_visible());
    tooltips.clear();
    panel.send_cursor(false, center(panel.row_rect(0)));
    CHECK(tooltips.back() == "skill:" + std::to_string(id) + ":0");
}

TEST_CASE("skill list has no scrollbar and ignores scrolling when everything fits")
{
    Assets assets;
    viewport(1280, 720, false);
    const auto stats = make_stats(100, 30, 0);
    Skillbook book;
    SkillsProbe panel(stats, book);
    panel.update();
    REQUIRE(panel.skill_count() > 0);
    REQUIRE(panel.max_offset() == 0);
    CHECK(panel.track_rect().width() == 0);
    panel.send_scroll(-1);
    CHECK(panel.first_visible() == 0);
}

TEST_CASE("skills panel fits the 568x320 touch and 1280x720 desktop screens")
{
    Assets assets;
    const auto stats = make_stats(110, 30, 4);
    Skillbook book;
    learn(book, 110, 1, 5);
    for (const auto& screen : {std::tuple<double, double, bool>{568, 320, true}, {1280, 720, false}})
    {
        const auto width = std::get<0>(screen);
        const auto height = std::get<1>(screen);
        const auto touch = std::get<2>(screen);
        CAPTURE(width);
        viewport(width, height, touch);
        SkillsProbe panel(stats, book);
        panel.update();
        REQUIRE(panel.skill_count() > 0);
        check_contained(panel);

        const auto content = panel.content();
        for (size_t slot = 0; slot < panel.visible_count() && slot < panel.skill_count(); ++slot)
        {
            const auto row = panel.row_rect(slot);
            CHECK(content.contains(row.getlt()));
            CHECK(content.contains(row.getrb()));
            CHECK(row.height() >= Constants::ui_pixels(44));
            CHECK(panel.icon_rect(slot).width() >= Constants::ui_pixels(44));
            // Each row's text stays inside the row.
            for (const auto& text : rendered_text)
                if (row.contains(text.second.getlt()))
                    CHECK(text.second.getlt().x() < row.r());
            const auto plus = panel.button_area(SkillsProbe::SPUP0 + slot);
            CHECK(plus.width() >= Constants::ui_pixels(44));
            CHECK(plus.height() >= Constants::ui_pixels(44));
            CHECK(row.contains(plus.getlt()));
            CHECK(row.contains(plus.getrb()));
        }
    }
}

TEST_CASE("key config loads art on update and fits the 568x320 and 1280x720 screens")
{
    Assets assets;
    Inventory inventory;
    Skillbook book;
    for (const auto& screen : {std::tuple<double, double, bool>{568, 320, true}, {1280, 720, false}})
    {
        const auto width = std::get<0>(screen);
        const auto height = std::get<1>(screen);
        const auto touch = std::get<2>(screen);
        CAPTURE(width);
        viewport(width, height, touch);
        KeyConfigProbe panel(inventory, book);
        CHECK(panel.art_rect().width() == 0);
        panel.update();

        const auto content = panel.content();
        const auto art = panel.art_rect();
        CHECK(art.width() > 0);
        CHECK(content.contains(art.getlt()));
        CHECK(content.contains(art.getrb()));
        for (const auto key : {KeyConfig::ESCAPE, KeyConfig::Q, KeyConfig::SPACE, KeyConfig::RIGHT_CONTROL})
        {
            CHECK(art.contains(panel.key_rect(key).getlt()));
            CHECK(art.contains(panel.key_rect(key).getrb()));
        }
        for (uint16_t id = 0; id < KeyConfigProbe::BUTTON_COUNT; ++id)
        {
            const auto button = panel.button_area(id);
            CHECK(button.height() >= Constants::ui_pixels(44));
            CHECK(button.width() >= Constants::ui_pixels(44));
            CHECK(content.contains(button.getlt()));
            CHECK(content.contains(button.getrb()));
            CHECK_FALSE(button.overlaps(art));
            for (uint16_t other = id + 1; other < KeyConfigProbe::BUTTON_COUNT; ++other)
                CHECK_FALSE(button.overlaps(panel.button_area(other)));
        }
        check_contained(panel);
        for (const auto& label : {"Options", "Game", "Keys", "Sound", "Cancel", "Default", "Clear", "Quick Slot", "OK"})
            CHECK(drawn(label));
    }
}

TEST_CASE("key config stages edits, saves them on OK, and sends one packet")
{
    Assets assets;
    viewport(1280, 720, false);
    Inventory inventory;
    Skillbook book;
    Keyboard& keyboard = UI::get().get_keyboard();
    KeyConfigProbe panel(inventory, book);
    panel.update();
    const Keyboard::Mapping skill{ KeyType::SKILL, 1001004 };
    const auto before = keyboard.get_maple_mapping(KeyConfig::Q);

    panel.stage_mapping(center(panel.key_rect(KeyConfig::Q)), skill);
    CHECK(panel.has_unsaved_changes());
    CHECK(panel.staged_mapping(KeyConfig::Q) == skill);
    CHECK(keyboard.get_maple_mapping(KeyConfig::Q) == before);
    CHECK(packets.empty());

    panel.press(KeyConfigProbe::OK);
    CHECK_FALSE(panel.is_active());
    CHECK_FALSE(panel.has_unsaved_changes());
    CHECK(keyboard.get_maple_mapping(KeyConfig::Q) == skill);
    REQUIRE(packets.size() == 1);
}

TEST_CASE("key config OK without changes sends nothing")
{
    Assets assets;
    viewport(1280, 720, false);
    Inventory inventory;
    Skillbook book;
    KeyConfigProbe panel(inventory, book);
    panel.update();
    panel.press(KeyConfigProbe::OK);
    CHECK_FALSE(panel.is_active());
    CHECK(packets.empty());
}

TEST_CASE("key config close asks to save only when there are changes")
{
    Assets assets;
    viewport(1280, 720, false);
    Inventory inventory;
    Skillbook book;
    Keyboard& keyboard = UI::get().get_keyboard();
    const Keyboard::Mapping skill{ KeyType::SKILL, 1001004 };

    // Clean: X, Cancel, and Escape close without a prompt.
    {
        KeyConfigProbe panel(inventory, book);
        panel.update();
        click(panel, panel.close_button());
        CHECK_FALSE(panel.is_active());
    }
    {
        KeyConfigProbe panel(inventory, book);
        panel.update();
        panel.press(KeyConfigProbe::CANCEL);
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
    panel.stage_mapping(center(panel.key_rect(KeyConfig::Q)), skill);
    click(panel, panel.close_button());
    panel.press(KeyConfigProbe::CANCEL);
    CHECK(added.size() == 2);
    panel.send_key(0, false, true);
    CHECK(added.size() == 2);
    panel.send_key(0, true, true);
    CHECK(added == std::vector<UIElement::Type>(3, UIElement::NOTICE));
    CHECK(panel.is_active());
    CHECK(panel.staged_mapping(KeyConfig::Q) == skill);

    // No discards the edit and closes; Yes saves and closes.
    panel.finish_close(false);
    CHECK_FALSE(panel.is_active());
    CHECK(panel.staged_mapping(KeyConfig::Q) == keyboard.get_maple_mapping(KeyConfig::Q));
    CHECK(keyboard.get_maple_mapping(KeyConfig::Q) != skill);
    CHECK_FALSE(panel.has_unsaved_changes());
    CHECK(packets.empty());

    KeyConfigProbe saving(inventory, book);
    saving.update();
    saving.stage_mapping(center(saving.key_rect(KeyConfig::Q)), skill);
    saving.finish_close(true);
    CHECK_FALSE(saving.is_active());
    CHECK(keyboard.get_maple_mapping(KeyConfig::Q) == skill);
    CHECK(packets.size() == 1);
}

TEST_CASE("key config default and clear stage changes until saved")
{
    Assets assets;
    viewport(1280, 720, false);
    Inventory inventory;
    Skillbook book;
    Keyboard& keyboard = UI::get().get_keyboard();
    keyboard.assign(KeyConfig::Q, KeyType::SKILL, 1001004);
    KeyConfigProbe panel(inventory, book);
    panel.update();
    REQUIRE(panel.staged_mapping(KeyConfig::Q).type == KeyType::SKILL);

    // The buttons ask first; answering "no" leaves everything as it was.
    panel.press(KeyConfigProbe::DEFAULT);
    panel.press(KeyConfigProbe::DELETE);
    CHECK(added == std::vector<UIElement::Type>(2, UIElement::NOTICE));
    CHECK_FALSE(panel.has_unsaved_changes());

    panel.reset_to_defaults();
    CHECK(panel.has_unsaved_changes());
    CHECK(panel.staged_mapping(KeyConfig::ESCAPE) == Keyboard::Mapping{ KeyType::MENU, KeyAction::MAINMENU });
    CHECK(panel.staged_mapping(KeyConfig::Q) == Keyboard::Mapping{ KeyType::MENU, KeyAction::QUESTLOG });
    CHECK(keyboard.get_maple_mapping(KeyConfig::Q).type == KeyType::SKILL);
    CHECK(packets.empty());

    panel.clear_bindings();
    CHECK(panel.has_unsaved_changes());
    CHECK(panel.staged_mapping(KeyConfig::ESCAPE) == Keyboard::Mapping{});
    panel.press(KeyConfigProbe::OK);
    CHECK(packets.size() == 1);
    for (const auto& [key, mapping] : keyboard.get_maplekeys())
        CHECK(mapping.type == KeyType::NONE);
}

TEST_CASE("key config Quick Slot button opens the quick slot editor")
{
    Assets assets;
    viewport(1280, 720, false);
    Inventory inventory;
    Skillbook book;
    KeyConfigProbe panel(inventory, book);
    panel.update();
    panel.press(KeyConfigProbe::KEYSETTING);
    CHECK(added == std::vector<UIElement::Type>{ UIElement::QUICKSLOTCONFIG });
}

TEST_CASE("key config drags palette actions onto keys and back off")
{
    Assets assets;
    viewport(1280, 720, false);
    Inventory inventory;
    Skillbook book;
    Keyboard& keyboard = UI::get().get_keyboard();
    for (const auto& [key, mapping] : keyboard.get_maplekeys())
        keyboard.remove(static_cast<uint8_t>(key));
    KeyConfigProbe panel(inventory, book);
    open_key_config = &panel;
    panel.update();
    const auto action = panel.any_palette_action();
    REQUIRE(action >= 0);

    ++press_id;
    CHECK(panel.send_cursor(true, center(panel.palette_rect(action))).handled);
    REQUIRE(dragged != nullptr);
    const auto mapping = dragged->get_key_mapping();
    CHECK(mapping.action == action);

    // Drop on a key: staged and removed from the palette.
    Icon* palette_icon = dragged;
    panel.send_icon(*palette_icon, center(panel.key_rect(KeyConfig::F)));
    CHECK(panel.staged_mapping(KeyConfig::F) == mapping);
    CHECK(panel.palette_rect(action).width() == 0);
    CHECK(panel.has_unsaved_changes());

    // Dragging the key's icon and dropping it between the keys does nothing.
    dragged = nullptr;
    ++press_id;
    panel.send_cursor(true, center(panel.key_rect(KeyConfig::F)));
    REQUIRE(dragged != nullptr);
    Icon* key_icon = dragged;
    panel.send_icon(*key_icon, panel.art_rect().getlt() + Point<int16_t>(1, 1));
    CHECK(panel.staged_mapping(KeyConfig::F) == mapping);

    // Dropping on a different key moves the binding.
    panel.send_icon(*key_icon, center(panel.key_rect(KeyConfig::G)));
    CHECK(panel.staged_mapping(KeyConfig::G) == mapping);
    CHECK(panel.staged_mapping(KeyConfig::F) == Keyboard::Mapping{});

    // Dropping on another palette action unbinds it and returns it to the palette.
    int32_t other = action + 1;
    while (other <= 106 && panel.palette_rect(other).width() == 0)
        ++other;
    REQUIRE(other <= 106);
    panel.send_icon(*key_icon, center(panel.palette_rect(other)));
    CHECK(panel.staged_mapping(KeyConfig::G) == Keyboard::Mapping{});
    CHECK(panel.palette_rect(action).width() > 0);
    open_key_config = nullptr;
}

TEST_CASE("key config ignores drops that miss keys and unbindable mappings")
{
    Assets assets;
    viewport(1280, 720, false);
    Inventory inventory;
    Skillbook book;
    KeyConfigProbe panel(inventory, book);
    open_key_config = &panel;
    panel.update();
    const Keyboard::Mapping skill{ KeyType::SKILL, 1001004 };

    // Outside the keyboard art and in the gap between the keys.
    panel.stage_mapping(Point<int16_t>(0, 0), skill);
    panel.stage_mapping(panel.art_rect().getlt() + Point<int16_t>(1, 1), skill);
    CHECK_FALSE(panel.has_unsaved_changes());

    // Staging the same mapping again on the same key is not a change.
    panel.stage_mapping(center(panel.key_rect(KeyConfig::Q)), skill);
    panel.press(KeyConfigProbe::OK);
    REQUIRE(packets.size() == 1);
    KeyConfigProbe again(inventory, book);
    again.update();
    again.stage_mapping(center(again.key_rect(KeyConfig::Q)), skill);
    CHECK_FALSE(again.has_unsaved_changes());

    // Unstaging a mapping that is not staged, or an empty one, changes nothing for the other keys.
    again.unstage_mapping(Keyboard::Mapping{});
    CHECK_FALSE(again.has_unsaved_changes());
    open_key_config = nullptr;
}

TEST_CASE("key config is the Options Keys section and another section leaves through the save prompt")
{
    Assets assets;
    viewport(1280, 720, false);
    Inventory inventory;
    Skillbook book;
    const Keyboard::Mapping skill{ KeyType::SKILL, 1001004 };
    added.clear();

    // Clean: Game closes the panel and opens Options at once.
    {
        KeyConfigProbe panel(inventory, book);
        panel.update();
        CHECK(panel.selected_tab() == static_cast<size_t>(OptionsSection::KEYS));
        click(panel, center(panel.tab_bounds(static_cast<size_t>(OptionsSection::GAME))));
        CHECK_FALSE(panel.is_active());
        CHECK(panel.selected_tab() == static_cast<size_t>(OptionsSection::KEYS));
        CHECK(added == std::vector<UIElement::Type>{UIElement::GAMEOPTIONS});
    }

    // Dirty: Sound asks to save first; Options opens only once answered.
    added.clear();
    KeyConfigProbe panel(inventory, book);
    panel.update();
    panel.stage_mapping(center(panel.key_rect(KeyConfig::Q)), skill);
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

#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Audio/Audio.h"
#include "client/Character/CharStats.h"
#include "client/Character/Inventory/Inventory.h"
#include "client/Character/QuestLog.h"
#include "client/Constants.h"
#include "client/Data/QuestData.h"
#include "client/Gameplay/Stage.h"
#include "client/Graphics/Geometry.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Graphics/RgbaTexture.h"
#include "client/IO/Components/QuestText.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIParty.h"
#include "client/IO/UITypes/UIQuestLog.h"
#include "client/IO/UITypes/UIQuestTracker.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/IO/UITypes/UIWorldMap.h"
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
    using namespace jrc;

    // Boundary recorders; the panels, shell, input dispatch, packets, and NX data are production code.
    std::vector<std::vector<int8_t>> packets;
    std::vector<std::pair<std::string, Rectangle<int16_t>>> rendered_text;
    std::vector<Rectangle<int16_t>> shapes;
    std::vector<std::string> tooltips;
    std::vector<std::string> status_lines;
    std::vector<int16_t> toggled_quests;
    uint64_t press_id = 0;
    int32_t self_id = 1;
    int32_t map_id = -1;
    bool statusbar_present = false;

    // Keeps the elements it is given so prompts open for real; the tracker and status bar are inert stand-ins.
    class TestState : public UIStateNull
    {
        template <class T>
        static UIElement* stand_in()
        {
            alignas(T) static unsigned char storage[sizeof(T)];
            return reinterpret_cast<T*>(storage);
        }

        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override
        {
            if (type == UIElement::QUESTTRACKER) return stand_in<UIQuestTracker>();
            if (type == UIElement::STATUSBAR) return statusbar_present ? stand_in<UIStatusbar>() : nullptr;
            return elements[type].get();
        }

        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };

    uint16_t opcode(const std::vector<int8_t>& packet)
    {
        return static_cast<uint16_t>(static_cast<uint8_t>(packet.at(0)) | (static_cast<uint8_t>(packet.at(1)) << 8));
    }

    // The mode byte that follows the opcode.
    int mode(const std::vector<int8_t>& packet) { return packet.at(2); }

    int32_t packet_int(const std::vector<int8_t>& packet, size_t from_end)
    {
        const auto at = packet.size() - from_end;
        return static_cast<uint8_t>(packet[at]) | static_cast<uint8_t>(packet[at + 1]) << 8 |
            static_cast<uint8_t>(packet[at + 2]) << 16 | static_cast<uint8_t>(packet[at + 3]) << 24;
    }

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool drawn(const std::string& text)
    {
        return std::any_of(rendered_text.begin(), rendered_text.end(), [&](const auto& entry) { return entry.first == text; });
    }

    void viewport(double width, double height, bool touch)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    void reset()
    {
        packets.clear();
        tooltips.clear();
        status_lines.clear();
        toggled_quests.clear();
        self_id = 1;
        map_id = -1;
        statusbar_present = false;
    }

    struct Assets
    {
        Assets() { reset(); }

        test_support::NxFile ui{"UI.nx", nl::nx::ui};
        test_support::NxFile quest{"Quest.nx", nl::nx::quest};
        test_support::NxFile strings{"String.nx", nl::nx::string};
        test_support::NxFile etc{"Etc.nx", nl::nx::etc};
        test_support::NxFile item{"Item.nx", nl::nx::item};
        test_support::NxFile map{"Map.nx", nl::nx::map};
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

    template <class Panel>
    bool inside(const Panel& panel, const Rectangle<int16_t>& rect)
    {
        const auto bounds = panel.get_bounds();
        return bounds.contains(rect.getlt()) && bounds.contains(rect.getrb());
    }

    // --- Quests ---

    class QuestProbe : public UIQuestLog
    {
    public:
        using UIQuestLog::UIQuestLog;
        using UIQuestLog::BT_FORFEIT;
        using UIQuestLog::BT_TRACK;
        using UIQuestLog::TAB_AVAILABLE;
        using UIQuestLog::TAB_COMPLETED;
        using UIQuestLog::TAB_IN_PROGRESS;
        using UIQuestLog::body_rect;
        using UIQuestLog::detail_body;
        using UIQuestLog::detail_first;
        using UIQuestLog::detail_rect;
        using UIQuestLog::detail_scrollable;
        using UIQuestLog::first_row;
        using UIQuestLog::list_rect;
        using UIQuestLog::row_count;
        using UIQuestLog::row_quest;
        using UIQuestLog::row_rect;
        using UIQuestLog::selected_quest;
        using UIQuestLog::stacked;
        using UIQuestLog::visible_rows;
        using UIPanel::content;
        using UIPanel::select_tab;
        using UIPanel::selected_tab;

        Rectangle<int16_t> button_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool button_shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        void press(uint16_t id) { click(*this, center(button_area(id))); }
        // Index of the first quest row, or -1.
        int first_quest_row() const
        {
            for (size_t i = 0; i < row_count(); ++i)
                if (row_quest(i) >= 0)
                    return static_cast<int>(i);
            return -1;
        }
        bool has_quest(int16_t qid) const
        {
            for (size_t i = 0; i < row_count(); ++i)
                if (row_quest(i) == qid)
                    return true;
            return false;
        }
        // Clicks a list row, scrolling it into view first.
        bool click_row(size_t index)
        {
            while (index < first_row()) send_scroll(1);
            while (index >= first_row() + visible_rows()) send_scroll(-1);
            return click(*this, center(row_rect(index - first_row())));
        }
    };

    struct QuestWorld
    {
        CharStats stats;
        Inventory inventory;
        Questlog log;
    };

    constexpr int16_t ROGER = 1021;
    constexpr int16_t EXCAVATION = 2119;
    constexpr int16_t TRAINING = 1041;

    // Two active quests and one completed quest with real data.
    void fill(Questlog& log)
    {
        log.add_started(ROGER, "");
        log.add_started(EXCAVATION, "012034056");
        log.add_completed(TRAINING, 0);
    }

    void check_quest_fit(QuestProbe& panel)
    {
        panel.update();
        const int16_t target = Constants::ui_pixels(44);
        CHECK(inside(panel, panel.list_rect()));
        CHECK(inside(panel, panel.detail_rect()));
        CHECK(panel.visible_rows() >= 1);
        CHECK(panel.row_rect(0).height() >= target);
        CHECK(panel.row_rect(0).width() >= Constants::ui_pixels(40));
        CHECK(panel.list_rect().width() >= Constants::ui_pixels(40));
        CHECK(panel.detail_rect().width() >= Constants::ui_pixels(40));
        check_contained(panel);
    }

    // --- World map ---

    class MapProbe : public UIWorldMap
    {
    public:
        using UIWorldMap::UIWorldMap;
        using UIWorldMap::BT_BACK;
        using UIWorldMap::BT_LINK0;
        using UIWorldMap::at_root;
        using UIWorldMap::has_current_marker;
        using UIWorldMap::link_count;
        using UIWorldMap::map_rect;
        using UIWorldMap::map_scale;
        using UIWorldMap::marker_center;
        using UIWorldMap::marker_count;
        using UIPanel::content;

        Rectangle<int16_t> button_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool button_shown(uint16_t id) const { return buttons.count(id) && buttons.at(id)->is_active(); }
        Point<int16_t> link_center(size_t index) const { return center(button_area(BT_LINK0 + index)); }
        void hover(Point<int16_t> at) { send_cursor(false, at); }
    };

    // Walks Back until the root region.
    void go_root(MapProbe& panel)
    {
        for (int i = 0; i < 8 && !panel.at_root(); ++i)
            click(panel, center(panel.button_area(MapProbe::BT_BACK)));
        REQUIRE(panel.at_root());
    }

    // Map ids tried to find a region whose markers include the player's map.
    const std::vector<int32_t> candidate_maps = {10000, 40000, 1000000, 2000000, 100000000, 101000000, 102000000,
        103000000, 104000000, 105000000, 106000000, 200000000, 220000000, 240000000, 250000000, 260000000, 270000000};

    // --- Party ---

    class PartyProbe : public UIParty
    {
    public:
        using UIParty::UIParty;
        using UIParty::BT_ACCEPT;
        using UIParty::BT_CREATE;
        using UIParty::BT_DENY;
        using UIParty::BT_INVITE;
        using UIParty::BT_KICK0;
        using UIParty::BT_LEAD0;
        using UIParty::BT_LEAVE;
        using UIParty::PARTY_SIZE;
        using UIParty::button_pressed;
        using UIParty::controls_rect;
        using UIParty::first_row;
        using UIParty::invite_rect;
        using UIParty::is_leader;
        using UIParty::list_rect;
        using UIParty::member_count;
        using UIParty::row_rect;
        using UIParty::stacked;
        using UIParty::type_invite;
        using UIParty::visible_rows;
        using UIPanel::content;

        Rectangle<int16_t> button_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool button_shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        bool press(uint16_t id) { return click(*this, center(button_area(id))); }
    };

    std::vector<UIChatbar::PartyMember> members(size_t count)
    {
        std::vector<UIChatbar::PartyMember> result;
        for (size_t i = 0; i < count; ++i)
        {
            UIChatbar::PartyMember member;
            member.id = static_cast<int32_t>(i + 1);
            member.name = "Hero" + std::to_string(i + 1);
            member.job_id = 100;
            member.level = static_cast<int32_t>(20 + i);
            member.channel = 0;
            member.hp = 50;
            member.max_hp = 100;
            result.push_back(member);
        }
        return result;
    }
}

namespace jrc
{
    UI::UI() : state(std::make_unique<TestState>()), cursor_press_id(0), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return press_id; }
    void UI::clear_tooltip(Tooltip::Parent) { tooltips.push_back("clear"); }
    void UI::show_map(Tooltip::Parent, const std::string& title, const std::string&, int32_t, bool, bool)
    {
        tooltips.push_back("map:" + title);
    }
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}

    GraphicsGL::GraphicsGL() : locked(false) {}
    // Six pixels per glyph, fifteen per line, wrapped at the width like the real layout.
    Text::Layout GraphicsGL::createlayout(const std::string& text, Text::Font, Text::Alignment, int16_t maxwidth, bool)
    {
        const int width = maxwidth > 0 ? maxwidth : 800;
        int lines = 0, longest = 0, run = 0;
        const auto end_line = [&]() {
            lines += std::max(1, (run * 6 + width - 1) / width);
            longest = std::max(longest, std::min(run * 6, width));
            run = 0;
        };
        for (char c : text)
        {
            if (c == '\n') end_line();
            else ++run;
        }
        end_line();
        return {{}, {}, static_cast<int16_t>(longest), static_cast<int16_t>(15 * lines), 0, 0};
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

    // The panels only ask the stage who the player is and which map it is on.
    Stage& Stage::get()
    {
        alignas(Stage) static unsigned char storage[sizeof(Stage)];
        return *reinterpret_cast<Stage*>(storage);
    }
    bool Stage::is_player(int32_t cid) const { return cid == self_id; }
    int32_t Stage::get_mapid() const { return map_id; }

    void UIQuestTracker::toggle_quest(int16_t qid) { toggled_quests.push_back(qid); }

    void UIStatusbar::send_chatline(const std::string& line, UIChatbar::LineType) { status_lines.push_back(line); }
    int32_t UIStatusbar::get_party_id() const { return -1; }
    int32_t UIStatusbar::get_party_leader_id() const { return -1; }
    int32_t UIStatusbar::get_pending_party_invite_id() const { return -1; }
    const std::string& UIStatusbar::get_pending_party_inviter() const
    {
        static const std::string none;
        return none;
    }
    const std::vector<UIChatbar::PartyMember>& UIStatusbar::get_party_members() const
    {
        static const std::vector<UIChatbar::PartyMember> none;
        return none;
    }
    void UIStatusbar::clear_pending_party_invite() { status_lines.push_back("pending cleared"); }
}

TEST_CASE("quest plain text drops color controls and escaped newlines")
{
    CHECK(QuestText::plain("#bBlue#k and #rred#k") == "Blue and red");
    CHECK(QuestText::plain("one\\ntwo") == "one\ntwo");
    CHECK(QuestText::plain("#c4000206# stays, #y1# too") == "#c4000206# stays, #y1# too");
    CHECK(QuestText::plain("trailing #") == "trailing #");
    CHECK(QuestText::plain("").empty());
}

TEST_CASE("quest panel loads nothing in the constructor and builds rows on update")
{
    viewport(1280, 720, false);
    QuestWorld world;
    fill(world.log);
    {
        // No NX data is bound: construction must not read any.
        QuestProbe early(world.stats, world.inventory, world.log);
        CHECK(early.row_count() == 0);
        CHECK(early.selected_tab() == QuestProbe::TAB_IN_PROGRESS);
    }
    Assets assets;
    QuestProbe panel(world.stats, world.inventory, world.log);
    CHECK(panel.row_count() == 0);
    panel.update();
    CHECK(panel.has_quest(ROGER));
    CHECK(panel.has_quest(EXCAVATION));
    CHECK_FALSE(panel.has_quest(TRAINING));

    // Packets only mark the list stale.
    world.log.add_started(TRAINING, "");
    panel.refresh();
    CHECK_FALSE(panel.has_quest(TRAINING));
    panel.update();
    CHECK(panel.has_quest(TRAINING));
}

TEST_CASE("quest tabs list available, in progress, and completed quests")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);
    for (const char* label : {"Quests", "Available", "In Progress", "Completed"})
        CHECK(drawn(label));

    panel.select_tab(QuestProbe::TAB_COMPLETED);
    panel.update();
    CHECK(panel.has_quest(TRAINING));
    CHECK_FALSE(panel.has_quest(ROGER));

    panel.select_tab(QuestProbe::TAB_AVAILABLE);
    panel.update();
    CHECK(panel.row_count() > 0);
    CHECK_FALSE(panel.has_quest(ROGER));
    CHECK_FALSE(panel.has_quest(TRAINING));

    panel.select_tab(QuestProbe::TAB_IN_PROGRESS);
    panel.update();
    CHECK(panel.has_quest(ROGER));
    CHECK(panel.selected_quest() == -1);
}

TEST_CASE("empty quest tabs show a message instead of rows")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    CHECK(panel.row_count() == 0);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("No quests in progress."));
    CHECK(drawn("Select a quest to see its details."));

    panel.select_tab(QuestProbe::TAB_COMPLETED);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("No completed quests."));
}

TEST_CASE("selecting a quest shows its title, objectives, and rewards in the details")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    REQUIRE(panel.has_quest(EXCAVATION));

    size_t index = 0;
    for (size_t i = 0; i < panel.row_count(); ++i)
        if (panel.row_quest(i) == EXCAVATION)
            index = i;
    CHECK(panel.click_row(index));
    CHECK(panel.selected_quest() == EXCAVATION);
    CHECK(panel.detail_body().find("Objectives") != std::string::npos);
    CHECK(panel.detail_body().find("\\n") == std::string::npos);
    CHECK(panel.detail_body().find('#') == std::string::npos);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn(QuestData::get(EXCAVATION).get_name()));
    CHECK_FALSE(drawn("Select a quest to see its details."));

    // Rows below the last one and clicks in the margin select nothing.
    const auto before = panel.selected_quest();
    click(panel, panel.list_rect().getlt() + Point<int16_t>(1, 1));
    CHECK(panel.selected_quest() == before);

    // Switching tabs drops the selection.
    panel.select_tab(QuestProbe::TAB_COMPLETED);
    panel.update();
    CHECK(panel.selected_quest() == -1);
}

TEST_CASE("clicking a category heading collapses and expands it")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    REQUIRE(panel.row_quest(0) < 0);
    const size_t rows = panel.row_count();
    REQUIRE(rows > 1);

    CHECK(panel.click_row(0));
    CHECK(panel.row_count() < rows);
    CHECK(panel.selected_quest() == -1);
    CHECK(panel.click_row(0));
    CHECK(panel.row_count() == rows);
}

TEST_CASE("the quest list scrolls within its bounds")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    QuestProbe panel(world.stats, world.inventory, world.log);
    size_t added = 0;
    for (int32_t qid : QuestData::all_quests())
        if (qid < 32000 && QuestData::get(qid).is_valid() && added++ < 60)
            world.log.add_started(static_cast<int16_t>(qid), "");
    panel.update();
    const size_t max_first = panel.row_count() - panel.visible_rows();
    REQUIRE(panel.row_count() > panel.visible_rows());

    CHECK(panel.first_row() == 0);
    panel.send_scroll(1);
    CHECK(panel.first_row() == 0);
    panel.send_scroll(-1);
    CHECK(panel.first_row() == 1);
    for (int i = 0; i < 500; ++i) panel.send_scroll(-1);
    CHECK(panel.first_row() == max_first);
    for (int i = 0; i < 500; ++i) panel.send_scroll(1);
    CHECK(panel.first_row() == 0);
}

TEST_CASE("show_quest opens the panel on the quest's tab and selects it")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    panel.toggle_active();
    REQUIRE_FALSE(panel.is_active());

    panel.show_quest(ROGER);
    CHECK(panel.is_active());
    panel.update();
    CHECK(panel.selected_tab() == QuestProbe::TAB_IN_PROGRESS);
    CHECK(panel.selected_quest() == ROGER);

    panel.show_quest(TRAINING);
    panel.update();
    CHECK(panel.selected_tab() == QuestProbe::TAB_COMPLETED);
    CHECK(panel.selected_quest() == TRAINING);

    // A quest outside the log is not selectable and leaves the panel usable.
    panel.show_quest(ROGER);
    panel.update();
    panel.show_quest(32000);
    panel.update();
    CHECK(panel.selected_quest() == -1);
    CHECK(panel.is_active());
}

TEST_CASE("show_quest keeps a collapsed category from hiding the quest")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    REQUIRE(panel.click_row(0));
    const size_t collapsed = panel.row_count();
    panel.show_quest(ROGER);
    panel.update();
    CHECK(panel.row_count() > collapsed);
    CHECK(panel.selected_quest() == ROGER);
}

TEST_CASE("track and forfeit buttons act only on a selected in-progress quest")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    CHECK_FALSE(panel.button_shown(QuestProbe::BT_TRACK));
    CHECK_FALSE(panel.button_shown(QuestProbe::BT_FORFEIT));

    panel.show_quest(ROGER);
    panel.update();
    REQUIRE(panel.button_shown(QuestProbe::BT_TRACK));
    REQUIRE(panel.button_shown(QuestProbe::BT_FORFEIT));
    CHECK(panel.button_area(QuestProbe::BT_TRACK).width() >= Constants::ui_pixels(44));
    CHECK(panel.button_area(QuestProbe::BT_TRACK).height() >= Constants::ui_pixels(44));

    panel.press(QuestProbe::BT_TRACK);
    REQUIRE(toggled_quests.size() == 1);
    CHECK(toggled_quests[0] == ROGER);
    panel.press(QuestProbe::BT_TRACK);
    CHECK(toggled_quests.size() == 2);

    // Completed quests offer neither action.
    panel.show_quest(TRAINING);
    panel.update();
    CHECK_FALSE(panel.button_shown(QuestProbe::BT_TRACK));
    CHECK_FALSE(panel.button_shown(QuestProbe::BT_FORFEIT));
    CHECK(packets.empty());
}

TEST_CASE("forfeit asks for confirmation and only sends on yes")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    panel.show_quest(ROGER);
    panel.update();

    panel.press(QuestProbe::BT_FORFEIT);
    CHECK(packets.empty());
    auto prompt = UI::get().get_element<UIYesNo>();
    REQUIRE(bool(prompt));
    prompt->send_key(0, true, true);
    CHECK(packets.empty());

    panel.press(QuestProbe::BT_FORFEIT);
    prompt = UI::get().get_element<UIYesNo>();
    REQUIRE(bool(prompt));
    prompt->send_key(KeyAction::RETURN, true, false);
    REQUIRE(packets.size() == 1);
    CHECK(mode(packets[0]) == 3);
    CHECK(static_cast<uint8_t>(packets[0].at(3)) == (ROGER & 0xFF));
}

TEST_CASE("escape closes the quest panel and a second panel closes the first")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    REQUIRE(panel.is_active());
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.is_active());

    QuestProbe first(world.stats, world.inventory, world.log);
    QuestProbe second(world.stats, world.inventory, world.log);
    CHECK_FALSE(first.is_active());
    CHECK(second.is_active());
}

TEST_CASE("quest panel fits phone, desktop, and portrait viewports")
{
    Assets assets;
    QuestWorld world;
    fill(world.log);
    for (const auto& size : {std::pair<double, double>{568, 320}, {1280, 720}, {320, 568}})
    {
        for (bool touch : {false, true})
        {
            viewport(size.first, size.second, touch);
            QuestProbe panel(world.stats, world.inventory, world.log);
            panel.update();
            panel.show_quest(EXCAVATION);
            panel.update();
            check_quest_fit(panel);
            CHECK(panel.selected_quest() == EXCAVATION);
            CHECK(inside(panel, panel.body_rect()));
            CHECK(panel.stacked() == (size.first < 460));
        }
    }
}

TEST_CASE("the quest details scroll when the text is longer than the pane")
{
    Assets assets;
    viewport(568, 320, true);
    QuestWorld world;
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    panel.show_quest(EXCAVATION);
    panel.update();
    REQUIRE(panel.detail_scrollable());
    CHECK(panel.detail_first() == 0);

    // The wheel scrolls the pane under the cursor and stops at both ends.
    panel.send_cursor(false, center(panel.body_rect()));
    for (int i = 0; i < 500; ++i) panel.send_scroll(-1);
    const auto last = panel.detail_first();
    CHECK(last > 0);
    panel.send_scroll(-1);
    CHECK(panel.detail_first() == last);
    for (int i = 0; i < 500; ++i) panel.send_scroll(1);
    CHECK(panel.detail_first() == 0);
}

// --- World map ---

TEST_CASE("world map constructor reads no assets and update loads the region")
{
    viewport(1280, 720, false);
    {
        MapProbe early;
        CHECK(early.marker_count() == 0);
    }
    Assets assets;
    MapProbe panel;
    CHECK(panel.marker_count() == 0);
    panel.update();
    CHECK(panel.marker_count() + panel.link_count() > 0);
}

TEST_CASE("world map art scales to fit the content area and keeps its aspect")
{
    Assets assets;
    for (const auto& size : {std::pair<double, double>{568, 320}, {1280, 720}, {320, 568}, {1920, 400}})
    {
        viewport(size.first, size.second, false);
        MapProbe panel;
        panel.update();
        const auto area = panel.content();
        const auto art = panel.map_rect();
        CHECK(art.width() > 0);
        CHECK(art.l() >= area.l());
        CHECK(art.r() <= area.r());
        CHECK(art.t() >= area.t());
        CHECK(art.b() <= area.b());
        // Fits on at least one axis.
        CHECK((art.width() >= area.width() - 2 || art.height() >= area.height() - 2));
        check_contained(panel);
    }
}

TEST_CASE("the player's map has a current location marker and others do not")
{
    Assets assets;
    viewport(1280, 720, false);
    bool found = false;
    for (int32_t candidate : candidate_maps)
    {
        map_id = candidate;
        MapProbe panel;
        panel.update();
        found = found || panel.has_current_marker();
    }
    CHECK(found);

    map_id = -1;
    MapProbe none;
    none.update();
    CHECK_FALSE(none.has_current_marker());
}

TEST_CASE("region links open a region, Back returns, and Back is inert at the root")
{
    Assets assets;
    viewport(1280, 720, false);
    map_id = 100000000;
    MapProbe panel;
    panel.update();
    go_root(panel);
    CHECK_FALSE(panel.button_shown(MapProbe::BT_BACK));
    const auto root_markers = panel.marker_count();

    // Clicking where Back would be does nothing at the root.
    click(panel, center(panel.button_area(MapProbe::BT_BACK)));
    CHECK(panel.at_root());
    CHECK(panel.is_active());
    panel.send_key(0, true, false);
    CHECK(panel.at_root());

    REQUIRE(panel.link_count() > 0);
    CHECK(click(panel, panel.link_center(0)));
    CHECK_FALSE(panel.at_root());
    CHECK(panel.button_shown(MapProbe::BT_BACK));
    CHECK(panel.button_area(MapProbe::BT_BACK).width() >= Constants::ui_pixels(44));
    check_contained(panel);

    click(panel, center(panel.button_area(MapProbe::BT_BACK)));
    CHECK(panel.at_root());
    CHECK(panel.marker_count() == root_markers);
    CHECK_FALSE(panel.button_shown(MapProbe::BT_BACK));
}

TEST_CASE("escape goes back a region first and closes only at the root")
{
    Assets assets;
    viewport(1280, 720, false);
    map_id = 100000000;
    MapProbe panel;
    panel.update();
    go_root(panel);
    REQUIRE(panel.link_count() > 0);
    click(panel, panel.link_center(0));
    REQUIRE_FALSE(panel.at_root());

    panel.send_key(0, true, true);
    CHECK(panel.at_root());
    CHECK(panel.is_active());
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.is_active());
}

TEST_CASE("closing the world map returns to the player's region")
{
    Assets assets;
    viewport(1280, 720, false);
    map_id = 100000000;
    MapProbe panel;
    panel.update();
    const bool start_root = panel.at_root();
    const auto start_markers = panel.marker_count();
    go_root(panel);
    REQUIRE(panel.link_count() > 0);
    click(panel, panel.link_center(0));
    REQUIRE_FALSE(panel.at_root());

    panel.toggle_active();
    CHECK_FALSE(panel.is_active());
    CHECK(std::count(tooltips.begin(), tooltips.end(), "clear") >= 1);
    panel.toggle_active();
    panel.update();
    CHECK(panel.at_root() == start_root);
    CHECK(panel.marker_count() == start_markers);
}

TEST_CASE("hovering a marker shows its tooltip and leaving clears it")
{
    Assets assets;
    viewport(1280, 720, false);
    map_id = 100000000;
    MapProbe panel;
    panel.update();
    REQUIRE(panel.marker_count() > 0);

    panel.hover(panel.marker_center(0));
    CHECK(std::any_of(tooltips.begin(), tooltips.end(), [](const std::string& t) { return t.rfind("map:", 0) == 0; }));

    tooltips.clear();
    // Empty space inside the art shows nothing new.
    panel.hover({panel.content().l(), panel.content().b()});
    CHECK(std::none_of(tooltips.begin(), tooltips.end(), [](const std::string& t) { return t.rfind("map:", 0) == 0; }));

    // The window fills the screen, so leave it past its corner.
    panel.remove_cursor(false, {-5, -5});
    CHECK(std::count(tooltips.begin(), tooltips.end(), "clear") >= 1);
}

TEST_CASE("world map markers and the Back button fit at phone size with touch")
{
    Assets assets;
    viewport(568, 320, true);
    map_id = 100000000;
    MapProbe panel;
    panel.update();
    REQUIRE(panel.link_count() > 0);
    click(panel, panel.link_center(0));
    check_contained(panel);
    for (size_t i = 0; i < panel.marker_count(); ++i)
        CHECK(panel.map_rect().contains(panel.marker_center(i)));
    CHECK(inside(panel, panel.button_area(MapProbe::BT_BACK)));
}

// --- Party ---

TEST_CASE("party panel shows the empty state with only Create and Invite")
{
    viewport(1280, 720, false);
    Assets assets;
    PartyProbe panel;
    panel.update();
    CHECK(panel.member_count() == 0);
    CHECK_FALSE(panel.is_leader());
    CHECK(panel.button_shown(PartyProbe::BT_CREATE));
    CHECK(panel.button_shown(PartyProbe::BT_INVITE));
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_LEAVE));
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_ACCEPT));
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_DENY));
    for (size_t slot = 0; slot < PartyProbe::PARTY_SIZE; ++slot)
    {
        CHECK_FALSE(panel.button_shown(PartyProbe::BT_KICK0 + slot));
        CHECK_FALSE(panel.button_shown(PartyProbe::BT_LEAD0 + slot));
    }
    rendered_text.clear();
    panel.draw(0.0f);
    for (const char* text : {"Party", "Not currently in a party", "No party members.", "Pending invite: none", "Create", "Invite"})
        CHECK(drawn(text));
    CHECK_FALSE(drawn("Leave"));
}

TEST_CASE("party members show name, job, level, HP bar text, and one leader badge")
{
    viewport(1280, 720, false);
    Assets assets;
    PartyProbe panel;
    panel.set_party_state(7, 2, members(3));
    panel.update();
    CHECK(panel.member_count() == 3);
    rendered_text.clear();
    panel.draw(0.0f);
    for (const char* text : {"Hero1", "Hero2", "Hero3", "Swordsman  Lv.20", "50/100", "Leader: Hero2  Members: 3"})
        CHECK(drawn(text));
    CHECK(std::count_if(rendered_text.begin(), rendered_text.end(),
        [](const auto& entry) { return entry.first == "Leader"; }) == 1);
    CHECK_FALSE(drawn("No party members."));

    panel.update_party_member_hp(3, 25, 200);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("25/200"));
    // Unknown members are ignored.
    panel.update_party_member_hp(99, 1, 2);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK_FALSE(drawn("1/2"));

    panel.set_party_leader(3);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("Leader: Hero3  Members: 3"));

    panel.clear_party_state();
    CHECK(panel.member_count() == 0);
    CHECK(panel.button_shown(PartyProbe::BT_CREATE));
}

TEST_CASE("create, leave, and invite send their packets only when valid")
{
    viewport(1280, 720, false);
    Assets assets;
    statusbar_present = true;
    PartyProbe panel;
    panel.update();

    CHECK(panel.press(PartyProbe::BT_CREATE));
    REQUIRE(packets.size() == 1);
    CHECK(mode(packets[0]) == 1);
    CHECK(status_lines.back() == "[Party] Sent create request.");

    // In a party, Create is gone and a direct press sends nothing.
    panel.set_party_state(7, 1, members(2));
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_CREATE));
    panel.button_pressed(PartyProbe::BT_CREATE);
    CHECK(packets.size() == 1);
    CHECK(panel.press(PartyProbe::BT_LEAVE));
    REQUIRE(packets.size() == 2);
    CHECK(mode(packets[1]) == 2);

    // Leave is inert outside a party.
    panel.clear_party_state();
    panel.button_pressed(PartyProbe::BT_LEAVE);
    CHECK(packets.size() == 2);

    // An empty or blank name is refused.
    panel.press(PartyProbe::BT_INVITE);
    CHECK(status_lines.back() == "[Party] Enter a character name to invite.");
    panel.type_invite("   ");
    panel.press(PartyProbe::BT_INVITE);
    CHECK(packets.size() == 2);

    panel.type_invite("  Bob ");
    panel.press(PartyProbe::BT_INVITE);
    REQUIRE(packets.size() == 3);
    CHECK(mode(packets[2]) == 4);
    CHECK(std::string(packets[2].end() - 3, packets[2].end()) == "Bob");
    // The field clears after sending.
    panel.press(PartyProbe::BT_INVITE);
    CHECK(packets.size() == 3);
}

TEST_CASE("Enter sends the typed invite")
{
    viewport(1280, 720, false);
    Assets assets;
    PartyProbe panel;
    panel.update();
    panel.send_key(KeyAction::RETURN, true, false);
    CHECK(packets.empty());
    panel.type_invite("Alice");
    panel.send_key(KeyAction::RETURN, false, false);
    CHECK(packets.empty());
    panel.send_key(KeyAction::RETURN, true, false);
    REQUIRE(packets.size() == 1);
    CHECK(mode(packets[0]) == 4);
}

TEST_CASE("the leader can kick and pass leadership to others but not to themselves")
{
    viewport(1280, 720, false);
    Assets assets;
    statusbar_present = true;
    self_id = 1;
    PartyProbe panel;
    panel.set_party_state(7, 1, members(3));
    panel.update();
    REQUIRE(panel.is_leader());
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_KICK0));
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_LEAD0));
    REQUIRE(panel.button_shown(PartyProbe::BT_KICK0 + 1));
    REQUIRE(panel.button_shown(PartyProbe::BT_LEAD0 + 1));
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_KICK0 + 3));
    CHECK(panel.button_area(PartyProbe::BT_KICK0 + 1).width() >= Constants::ui_pixels(44));
    CHECK(panel.button_area(PartyProbe::BT_KICK0 + 1).height() >= Constants::ui_pixels(44));

    CHECK(panel.press(PartyProbe::BT_KICK0 + 1));
    REQUIRE(packets.size() == 1);
    CHECK(mode(packets[0]) == 5);
    CHECK(packet_int(packets[0], 4) == 2);
    CHECK(status_lines.back() == "[Party] Sent expel request for Hero2.");

    CHECK(panel.press(PartyProbe::BT_LEAD0 + 2));
    REQUIRE(packets.size() == 2);
    CHECK(mode(packets[1]) == 6);
    CHECK(packet_int(packets[1], 4) == 3);

    // The leader's own row never kicks, even by a direct press.
    panel.button_pressed(PartyProbe::BT_KICK0);
    panel.button_pressed(PartyProbe::BT_LEAD0);
    CHECK(packets.size() == 2);
}

TEST_CASE("a member who is not the leader cannot kick or pass leadership")
{
    viewport(1280, 720, false);
    Assets assets;
    self_id = 2;
    PartyProbe panel;
    panel.set_party_state(7, 1, members(3));
    panel.update();
    CHECK_FALSE(panel.is_leader());
    for (size_t slot = 0; slot < PartyProbe::PARTY_SIZE; ++slot)
    {
        CHECK_FALSE(panel.button_shown(PartyProbe::BT_KICK0 + slot));
        CHECK_FALSE(panel.button_shown(PartyProbe::BT_LEAD0 + slot));
        panel.button_pressed(PartyProbe::BT_KICK0 + slot);
        panel.button_pressed(PartyProbe::BT_LEAD0 + slot);
    }
    CHECK(packets.empty());
    // They can still leave.
    CHECK(panel.press(PartyProbe::BT_LEAVE));
    CHECK(packets.size() == 1);

    // Out-of-range slots and leaders who left the party stay inert.
    self_id = 1;
    panel.set_party_state(7, 1, members(1));
    panel.button_pressed(PartyProbe::BT_KICK0 + 3);
    CHECK(packets.size() == 1);
}

TEST_CASE("pending invites enable Accept and Deny and clear after an answer")
{
    viewport(1280, 720, false);
    Assets assets;
    statusbar_present = true;
    PartyProbe panel;
    panel.update();
    panel.button_pressed(PartyProbe::BT_ACCEPT);
    panel.button_pressed(PartyProbe::BT_DENY);
    CHECK(packets.empty());
    CHECK(status_lines.back() == "[Party] There is no pending invitation.");

    panel.set_pending_party_invite(42, "Carol");
    CHECK(panel.button_shown(PartyProbe::BT_ACCEPT));
    CHECK(panel.button_shown(PartyProbe::BT_DENY));
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("Pending invite: Carol"));

    CHECK(panel.press(PartyProbe::BT_ACCEPT));
    REQUIRE(packets.size() == 1);
    CHECK(mode(packets[0]) == 3);
    CHECK(packet_int(packets[0], 4) == 42);

    CHECK(panel.press(PartyProbe::BT_DENY));
    CHECK(packets.size() == 2);
    CHECK(opcode(packets[1]) != opcode(packets[0]));

    panel.clear_pending_party_invite();
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_ACCEPT));
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_DENY));

    // Joining the invited party clears the invite.
    panel.set_pending_party_invite(9, "Dan");
    panel.set_party_state(9, 1, members(2));
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_ACCEPT));
}

TEST_CASE("the party list scrolls when the panel is short")
{
    viewport(568, 320, true);
    Assets assets;
    self_id = 1;
    PartyProbe panel;
    panel.set_party_state(7, 1, members(6));
    panel.update();
    REQUIRE(panel.visible_rows() < 6);
    const size_t max_first = 6 - panel.visible_rows();

    CHECK(panel.first_row() == 0);
    panel.send_scroll(1);
    CHECK(panel.first_row() == 0);
    for (int i = 0; i < 20; ++i) panel.send_scroll(-1);
    CHECK(panel.first_row() == max_first);
    // Kick buttons follow the rows that are on screen.
    CHECK(panel.button_shown(PartyProbe::BT_KICK0));
    CHECK(panel.press(PartyProbe::BT_KICK0));
    REQUIRE(packets.size() == 1);
    CHECK(packet_int(packets[0], 4) == static_cast<int32_t>(max_first + 1));
    for (int i = 0; i < 20; ++i) panel.send_scroll(1);
    CHECK(panel.first_row() == 0);
}

TEST_CASE("party panel fits phone, desktop, and portrait viewports")
{
    Assets assets;
    for (const auto& size : {std::pair<double, double>{568, 320}, {1280, 720}, {320, 568}})
    {
        for (bool touch : {false, true})
        {
            viewport(size.first, size.second, touch);
            self_id = 1;
            PartyProbe panel;
            panel.set_party_state(7, 1, members(6));
            panel.set_pending_party_invite(3, "Eve");
            panel.update();
            check_contained(panel);
            CHECK(inside(panel, panel.list_rect()));
            CHECK(inside(panel, panel.controls_rect()));
            CHECK(inside(panel, panel.invite_rect()));
            CHECK(panel.stacked() == (size.first < 460));
            CHECK(panel.invite_rect().height() >= Constants::ui_pixels(44));
            CHECK(panel.list_rect().width() >= Constants::ui_pixels(40));
            CHECK(panel.visible_rows() >= 1);
            for (uint16_t id : {PartyProbe::BT_CREATE, PartyProbe::BT_ACCEPT, PartyProbe::BT_DENY, PartyProbe::BT_INVITE})
                if (panel.button_shown(id))
                {
                    CHECK(inside(panel, panel.button_area(id)));
                    CHECK(panel.button_area(id).width() >= Constants::ui_pixels(44));
                    CHECK(panel.button_area(id).height() >= Constants::ui_pixels(44));
                }
            for (size_t slot = 0; slot < panel.visible_rows(); ++slot)
                if (panel.button_shown(PartyProbe::BT_KICK0 + slot))
                    CHECK(inside(panel, panel.button_area(PartyProbe::BT_KICK0 + slot)));
        }
    }
}

TEST_CASE("escape closes the party panel")
{
    viewport(1280, 720, false);
    Assets assets;
    PartyProbe panel;
    panel.update();
    REQUIRE(panel.is_active());
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.is_active());
}

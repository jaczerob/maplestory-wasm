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
#include "client/IO/Components/UIStyle.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIParty.h"
#include "client/IO/UITypes/UIQuestLog.h"
#include "client/IO/UITypes/UIQuestTracker.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/IO/UITypes/UIWorldMap.h"
#include "client/Net/OutPacket.h"
#include "client/Util/Misc.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{
    using namespace jrc;

    // Boundary recorders; the panels, shell, input dispatch, packets, and NX data are production code.
    std::vector<std::vector<int8_t>> packets;
    std::vector<std::pair<std::string, Rectangle<int16_t>>> rendered_text;
    std::vector<Rectangle<int16_t>> shapes;
    std::vector<std::pair<Rectangle<int16_t>, Color>> fills;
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
        fills.clear();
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
        using UIQuestLog::band_rect;
        using UIQuestLog::body_rect;
        using UIQuestLog::detail_body;
        using UIQuestLog::detail_first;
        using UIQuestLog::detail_rect;
        using UIQuestLog::detail_scrollable;
        using UIQuestLog::list_rect;
        using UIQuestLog::preview_rect;
        using UIQuestLog::quest_list;
        using UIQuestLog::reward_bounds;
        using UIQuestLog::reward_tiles;
        using UIQuestLog::row_count;
        using UIQuestLog::row_quest;
        using UIQuestLog::selected_quest;
        using UIPanel::content;
        using UIPanel::select_tab;
        using UIPanel::selected_tab;
        using UIPanel::tab_bounds;

        Rectangle<int16_t> button_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool button_shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        void press(uint16_t id) { click(*this, center(button_area(id))); }
        Rectangle<int16_t> panel_body() const { return UIPanel::body(); }
        size_t first_row() const { return quest_list().first(); }
        size_t visible_rows() const { return quest_list().visible(); }
        bool has_quest(int16_t qid) const
        {
            for (size_t i = 0; i < row_count(); ++i)
                if (row_quest(i) == qid)
                    return true;
            return false;
        }
        // Clicks a quest card, scrolling it into view first.
        bool click_row(size_t index)
        {
            while (index < first_row()) send_scroll(1);
            while (index >= first_row() + visible_rows()) send_scroll(-1);
            return click(*this, center(quest_list().row_bounds(index)));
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

    // CSS viewports giving the UI sizes every device gets: 800x450, 800x500, 800x600, and a 710x400 phone.
    struct View
    {
        double width, height;
        bool touch;
    };
    constexpr View VIEWS[] = {{640, 360, false}, {640, 400, false}, {640, 480, false}, {568, 320, true}};

    bool contains(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& inner)
    {
        return !inner.empty() && inner.l() >= outer.l() && inner.r() <= outer.r() && inner.t() >= outer.t() &&
            inner.b() <= outer.b();
    }

    // A fill of color spans rect's height inside it (a rounded rectangle's middle strip).
    bool filled(const Rectangle<int16_t>& rect, const Color& color)
    {
        return std::any_of(fills.begin(), fills.end(), [&](const auto& fill) {
            const auto& area = fill.first;
            return area.t() == rect.t() && area.b() == rect.b() && area.l() >= rect.l() && area.r() <= rect.r() &&
                fill.second.r() == color.r() && fill.second.g() == color.g() && fill.second.b() == color.b() &&
                fill.second.a() == color.a();
        });
    }

    // Tiles the details should show for a quest: EXP, mesos (a fee is not a reward), and items either gender of a
    // beginner can receive.
    size_t expected_rewards(int16_t qid)
    {
        const auto& data = QuestData::get(qid);
        size_t count = (data.get_exp_reward() > 0) + (data.get_meso_reward() > 0);
        for (const auto& reward : data.get_item_rewards())
            count += reward.count > 0 && (QuestData::is_reward_eligible(reward, false, 0) ||
                QuestData::is_reward_eligible(reward, true, 0));
        return count;
    }

    // First valid quest whose reward tile count passes the test.
    template <class Test>
    int16_t quest_with(Test test)
    {
        for (int32_t qid : QuestData::all_quests())
            if (qid < 32000 && QuestData::get(qid).is_valid() && test(expected_rewards(static_cast<int16_t>(qid))))
                return static_cast<int16_t>(qid);
        return -1;
    }

    void check_quest_fit(QuestProbe& panel)
    {
        panel.update();
        const auto body = panel.panel_body(), list = panel.list_rect(), detail = panel.detail_rect();
        const int16_t target = Constants::ui_pixels(44);
        // Cards fill the list pane beside a 35% detail pane, both inside the body.
        CHECK(contains(body, list));
        CHECK(contains(body, detail));
        CHECK(list.r() <= detail.l());
        CHECK(detail.r() == body.r());
        CHECK(std::abs(detail.width() - body.width() * 35 / 100) <= 1);
        CHECK(panel.visible_rows() >= 4);
        const auto card = panel.quest_list().row_bounds(0);
        CHECK(contains(list, card));
        CHECK(card.height() >= body.height() * 13 / 100);
        if (Constants::touch_first()) CHECK(card.height() >= target);

        // Details, top down and inside the pane: preview, title band, reward row, description, buttons.
        const auto tile = panel.reward_bounds(0), text = panel.body_rect();
        for (const auto& part : {panel.preview_rect(), panel.band_rect(), tile, text})
            CHECK(contains(detail, part));
        CHECK(panel.preview_rect().b() <= panel.band_rect().t());
        CHECK(panel.band_rect().b() < tile.t());
        CHECK(tile.b() <= text.t());
        CHECK(text.height() >= Constants::ui_pixels(16));
        for (size_t i = 1; panel.reward_bounds(i).width() > 0; ++i)
        {
            CHECK(contains(detail, panel.reward_bounds(i)));
            CHECK(panel.reward_bounds(i).l() > panel.reward_bounds(i - 1).r());
        }
        for (uint16_t id : {QuestProbe::BT_FORFEIT, QuestProbe::BT_TRACK})
        {
            const auto button = panel.button_area(id);
            CHECK(contains(detail, button));
            CHECK(button.t() >= text.b());
            CHECK(button.height() >= target);
        }
        check_contained(panel);
    }

    // --- World map ---

    class MapProbe : public UIWorldMap
    {
    public:
        using UIWorldMap::UIWorldMap;
        using UIWorldMap::BT_LINK0;
        using UIWorldMap::at_root;
        using UIWorldMap::card_rect;
        using UIWorldMap::has_current_marker;
        using UIWorldMap::info_rect;
        using UIWorldMap::link_count;
        using UIWorldMap::map_rect;
        using UIWorldMap::map_scale;
        using UIWorldMap::marker_center;
        using UIWorldMap::marker_count;
        using UIWorldMap::mob_lines;
        using UIWorldMap::npc_lines;
        using UIWorldMap::region_count;
        using UIWorldMap::selected_marker;
        using UIWorldMap::shown_map;
        using UIPanel::content;
        using UIPanel::selected_tab;
        using UIPanel::tab_bounds;

        Rectangle<int16_t> button_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        Point<int16_t> link_center(size_t index) const { return center(button_area(BT_LINK0 + index)); }
        void hover(Point<int16_t> at) { send_cursor(false, at); }
    };

    // Opens the whole world through the first navigation row.
    void go_root(MapProbe& panel)
    {
        click(panel, center(panel.tab_bounds(0)));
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
        using UIParty::BT_CREATE;
        using UIParty::BT_INVITE;
        using UIParty::BT_KICK;
        using UIParty::BT_LEAD;
        using UIParty::BT_LEAVE;
        using UIParty::button_pressed;
        using UIParty::first_row;
        using UIParty::invite_rect;
        using UIParty::is_leader;
        using UIParty::list_rect;
        using UIParty::member_count;
        using UIParty::row_rect;
        using UIParty::selected_member;
        using UIParty::type_invite;
        using UIParty::visible_rows;
        using UIPanel::content;

        Rectangle<int16_t> button_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool button_shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        bool press(uint16_t id) { return click(*this, center(button_area(id))); }
        // Taps a visible member card.
        void select_slot(size_t slot)
        {
            const auto card = row_rect(slot);
            click(*this, {static_cast<int16_t>(card.l() + 20), card.get_vertical().center()});
        }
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
    void draw_rgba(size_t, int16_t, int16_t, const uint8_t*, const Rectangle<int16_t>& rect, const Color& color)
    {
        shapes.push_back(rect);
        fills.emplace_back(rect, color);
    }
    void draw_solid(const Rectangle<int16_t>& rect, const Color& color)
    {
        shapes.push_back(rect);
        fills.emplace_back(rect, color);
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

TEST_CASE("quest navigation lists in progress, available, and completed quests")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);
    for (const char* label : {"Quests", "In Progress", "Available", "Completed"})
        CHECK(drawn(label));
    // Navigation rows, in that order down the left.
    CHECK(panel.tab_bounds(QuestProbe::TAB_IN_PROGRESS).b() <= panel.tab_bounds(QuestProbe::TAB_AVAILABLE).t());
    CHECK(panel.tab_bounds(QuestProbe::TAB_AVAILABLE).b() <= panel.tab_bounds(QuestProbe::TAB_COMPLETED).t());
    CHECK(panel.tab_bounds(QuestProbe::TAB_IN_PROGRESS).r() <= panel.list_rect().l());

    click(panel, center(panel.tab_bounds(QuestProbe::TAB_COMPLETED)));
    panel.update();
    CHECK(panel.selected_tab() == QuestProbe::TAB_COMPLETED);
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

TEST_CASE("quest cards show a region tag over the title, and the progress")
{
    Assets assets;
    viewport(1280, 720, false);
    QuestWorld world;
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);
    const auto text_at = [](const std::string& text) {
        const auto at = std::find_if(rendered_text.begin(), rendered_text.end(), [&](const auto& entry) {
            return entry.first == text;
        });
        return at == rendered_text.end() ? Rectangle<int16_t>() : at->second;
    };
    for (size_t i = 0; i < panel.row_count(); ++i)
    {
        const int16_t qid = panel.row_quest(i);
        const auto card = panel.quest_list().row_bounds(i);
        const auto tag = text_at("[" + QuestText::category(qid) + "]"), title = text_at(QuestData::get(qid).get_name());
        CHECK(card.contains(tag.getlt()));
        CHECK(card.contains(title.getlt()));
        CHECK(tag.t() < title.t());
    }
    // Excavation needs items or kills, so its card counts them.
    CHECK(std::any_of(rendered_text.begin(), rendered_text.end(), [](const auto& entry) {
        return entry.first.find('/') != std::string::npos || entry.first == "Ready";
    }));
    // Completed quests have no progress, so their cards keep the whole width for the title.
    panel.select_tab(QuestProbe::TAB_COMPLETED);
    panel.update();
    REQUIRE(panel.has_quest(TRAINING));
    CHECK(panel.quest_list().action_bounds(0).empty());
    // Cards are grouped by region, then sorted by name.
    for (size_t i = 1; i < panel.row_count(); ++i)
        CHECK(QuestText::category(panel.row_quest(i - 1)) <= QuestText::category(panel.row_quest(i)));
}

TEST_CASE("empty quest sections show a message instead of cards")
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
    CHECK(panel.quest_list().selected() == static_cast<int>(index));
    CHECK(panel.detail_body().find("Objectives") != std::string::npos);
    CHECK(panel.detail_body().find("\\n") == std::string::npos);
    CHECK(panel.detail_body().find('#') == std::string::npos);
    rendered_text.clear();
    fills.clear();
    panel.draw(0.0f);
    // The card and the detail band both name the quest.
    CHECK(std::count_if(rendered_text.begin(), rendered_text.end(), [](const auto& entry) {
        return entry.first == QuestData::get(EXCAVATION).get_name();
    }) == 2);
    CHECK_FALSE(drawn("Select a quest to see its details."));
    // Only the selected card fills SELECTED; the others stay white.
    CHECK(filled(panel.quest_list().row_bounds(index), UIStyle::SELECTED));
    CHECK_FALSE(filled(panel.quest_list().row_bounds(index), UIStyle::CARD));
    for (size_t i = 0; i < panel.row_count(); ++i)
        if (i != index)
        {
            CHECK(filled(panel.quest_list().row_bounds(i), UIStyle::CARD));
            CHECK_FALSE(filled(panel.quest_list().row_bounds(i), UIStyle::SELECTED));
        }

    // Clicks below the last card select nothing.
    const auto before = panel.selected_quest();
    click(panel, {static_cast<int16_t>(panel.list_rect().l() + 2), static_cast<int16_t>(panel.list_rect().b() - 2)});
    CHECK(panel.selected_quest() == before);

    // Switching sections drops the selection.
    panel.select_tab(QuestProbe::TAB_COMPLETED);
    panel.update();
    CHECK(panel.selected_quest() == -1);
    CHECK(panel.quest_list().selected() == -1);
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

TEST_CASE("show_quest opens the panel on the quest's section and selects it")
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
    // Forfeit and Track split the bottom of the details evenly, Track on the right.
    const auto track = panel.button_area(QuestProbe::BT_TRACK), forfeit = panel.button_area(QuestProbe::BT_FORFEIT);
    CHECK(contains(panel.detail_rect(), track));
    CHECK(contains(panel.detail_rect(), forfeit));
    CHECK(track.height() >= Constants::ui_pixels(44));
    CHECK(forfeit.r() < track.l());
    CHECK(std::abs(track.width() - forfeit.width()) <= 1);
    CHECK(track.t() == forfeit.t());
    const auto text_bottom = panel.body_rect().b();
    CHECK(text_bottom <= track.t());

    panel.press(QuestProbe::BT_TRACK);
    REQUIRE(toggled_quests.size() == 1);
    CHECK(toggled_quests[0] == ROGER);
    panel.press(QuestProbe::BT_TRACK);
    CHECK(toggled_quests.size() == 2);

    // Completed quests offer neither action, and their description takes the buttons' space.
    panel.show_quest(TRAINING);
    panel.update();
    CHECK_FALSE(panel.button_shown(QuestProbe::BT_TRACK));
    CHECK_FALSE(panel.button_shown(QuestProbe::BT_FORFEIT));
    CHECK(panel.body_rect().b() > track.t());
    CHECK(contains(panel.detail_rect(), panel.body_rect()));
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

TEST_CASE("quest panel lays out inside its body at 800x450, 800x500, 800x600, and 710x400")
{
    Assets assets;
    QuestWorld world;
    fill(world.log);
    const int16_t rewarded = quest_with([](size_t count) { return count >= 2; });
    REQUIRE(rewarded > 0);
    world.log.add_started(rewarded, "");
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.height);
        viewport(view.width, view.height, view.touch);
        QuestProbe panel(world.stats, world.inventory, world.log);
        panel.update();
        panel.show_quest(rewarded);
        panel.update();
        REQUIRE(panel.selected_quest() == rewarded);
        check_quest_fit(panel);
        // At least four reward tiles fit side by side.
        CHECK(panel.reward_bounds(1).width() > 0);
        CHECK(panel.detail_rect().width() - 2 * Constants::ui_pixels(8) >= 4 * panel.reward_bounds(0).width());
    }
}

TEST_CASE("quest details show the character, title band, starting level, and reward tiles")
{
    Assets assets;
    viewport(640, 360, false);
    StatsEntry entry{};
    entry.name = "berry";
    QuestWorld world{CharStats(entry)};
    const int16_t rewarded = quest_with([](size_t count) { return count >= 2 && count <= 4; });
    REQUIRE(rewarded > 0);
    world.log.add_started(rewarded, "");
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    panel.show_quest(rewarded);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);

    const auto& data = QuestData::get(rewarded);
    CHECK(drawn("berry"));
    CHECK(drawn("Starting Lv."));
    CHECK(drawn("Lv. " + std::to_string(std::max<int>(1, data.get_min_level()))));
    CHECK(drawn("Rewards"));
    CHECK_FALSE(drawn("No rewards listed"));
    // The title sits in its band, under the preview.
    CHECK(std::any_of(rendered_text.begin(), rendered_text.end(), [&](const auto& entry) {
        return entry.first == data.get_name() && panel.band_rect().contains(entry.second.getlt());
    }));

    // One tile per reward, EXP first and then mesos, each with its count.
    const auto& tiles = panel.reward_tiles();
    REQUIRE(tiles.size() == expected_rewards(rewarded));
    CHECK(tiles.front().exp == (data.get_exp_reward() > 0));
    if (data.get_exp_reward() > 0)
        CHECK(drawn("EXP"));
    if (data.get_meso_reward() > 0)
        CHECK(tiles[data.get_exp_reward() > 0].count.get_text().front() == 'x');
    for (size_t i = 0; i < tiles.size(); ++i)
    {
        CHECK(drawn(tiles[i].count.get_text()));
        CHECK(panel.reward_bounds(i).width() > 0);
    }
    CHECK_FALSE(drawn("+1"));
    CHECK(panel.reward_bounds(tiles.size()).empty());
    // Rewards are tiles now, not description text.
    CHECK(panel.detail_body().find("Rewards") == std::string::npos);
}

TEST_CASE("a quest without rewards says so, and extra rewards collapse into a count tile")
{
    Assets assets;
    viewport(640, 360, false);
    QuestWorld world;
    const int16_t bare = quest_with([](size_t count) { return count == 0; });
    const int16_t generous = quest_with([](size_t count) { return count > 4; });
    REQUIRE(bare > 0);
    REQUIRE(generous > 0);
    world.log.add_started(bare, "");
    world.log.add_started(generous, "");
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();

    panel.show_quest(bare);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(panel.reward_tiles().empty());
    CHECK(panel.reward_bounds(0).empty());
    CHECK(drawn("No rewards listed"));
    CHECK(drawn("Starting Lv."));

    // Tiles fill the row; the last one counts itself and the rewards that did not fit.
    panel.show_quest(generous);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);
    const size_t total = panel.reward_tiles().size();
    size_t shown = 0;
    while (panel.reward_bounds(shown).width() > 0) ++shown;
    REQUIRE(shown >= 4);
    REQUIRE(total > shown);
    CHECK(drawn("+" + std::to_string(total - shown + 1)));
    CHECK_FALSE(drawn("No rewards listed"));
    CHECK(panel.reward_bounds(shown - 1).r() <= panel.detail_rect().r());
}

TEST_CASE("the quest details show the character and a hint before a quest is selected")
{
    Assets assets;
    viewport(568, 320, true);
    StatsEntry entry{};
    entry.name = "berry";
    QuestWorld world{CharStats(entry)};
    fill(world.log);
    QuestProbe panel(world.stats, world.inventory, world.log);
    panel.update();
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(panel.selected_quest() == -1);
    CHECK(drawn("berry"));
    CHECK(drawn("Select a quest to see its details."));
    CHECK_FALSE(drawn("Starting Lv."));
    CHECK_FALSE(drawn("Rewards"));
    CHECK(panel.reward_bounds(0).empty());
    CHECK(contains(panel.detail_rect(), panel.preview_rect()));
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

TEST_CASE("world map constructor reads no assets and update loads the region and navigation")
{
    viewport(1280, 720, false);
    {
        MapProbe early;
        CHECK(early.marker_count() == 0);
        CHECK(early.region_count() == 0);
        CHECK(early.tab_bounds(0).empty());
    }
    Assets assets;
    MapProbe panel;
    CHECK(panel.marker_count() == 0);
    panel.update();
    CHECK(panel.marker_count() + panel.link_count() > 0);
    REQUIRE(panel.region_count() > 1);
    for (size_t tab = 0; tab < panel.region_count(); ++tab)
        if (!panel.tab_bounds(tab).empty())
            CHECK(panel.tab_bounds(tab).r() <= panel.card_rect().l());
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("Map"));
    CHECK(drawn("Maple World"));
}

TEST_CASE("world map art scales to fit its card and keeps its aspect")
{
    Assets assets;
    for (const auto& size : {std::pair<double, double>{568, 320}, {1280, 720}, {1920, 1080}, {1920, 400}})
    {
        CAPTURE(size.first);
        viewport(size.first, size.second, false);
        MapProbe panel;
        panel.update();
        const auto card = panel.card_rect();
        const auto art = panel.map_rect();
        CHECK(art.width() > 0);
        CHECK(art.l() >= card.l());
        CHECK(art.r() <= card.r());
        CHECK(art.t() >= card.t());
        CHECK(art.b() <= card.b());
        // Fits on at least one axis, inside the card's inset.
        CHECK((art.width() >= card.width() - 2 * Constants::ui_pixels(6) - 2 ||
            art.height() >= card.height() - 2 * Constants::ui_pixels(6) - 2));
        CHECK(card.r() <= panel.info_rect().l());
        CHECK(inside(panel, panel.info_rect()));
        check_contained(panel);
    }
}

TEST_CASE("the player's map has a current location marker, selected by default, and others do not")
{
    Assets assets;
    viewport(1280, 720, false);
    bool found = false;
    for (int32_t candidate : candidate_maps)
    {
        map_id = candidate;
        MapProbe panel;
        panel.update();
        if (!panel.has_current_marker()) continue;
        found = true;
        CHECK(panel.selected_marker() >= 0);
    }
    CHECK(found);

    map_id = -1;
    MapProbe none;
    none.update();
    CHECK_FALSE(none.has_current_marker());
    CHECK(none.selected_marker() == -1);
}

TEST_CASE("region navigation opens the world and its regions, and links open sub-regions")
{
    Assets assets;
    viewport(1280, 720, false);
    map_id = 100000000;
    MapProbe panel;
    panel.update();
    REQUIRE(panel.region_count() > 1);
    go_root(panel);
    CHECK(panel.selected_tab() == 0);
    const auto root_markers = panel.marker_count();
    const auto root = panel.shown_map();

    // A region row opens that region and stays selected.
    click(panel, center(panel.tab_bounds(1)));
    CHECK_FALSE(panel.at_root());
    CHECK(panel.shown_map() != root);
    CHECK(panel.selected_tab() == 1);
    check_contained(panel);

    go_root(panel);
    CHECK(panel.marker_count() == root_markers);

    // A link in the art opens its region, which the navigation follows.
    REQUIRE(panel.link_count() > 0);
    CHECK(click(panel, panel.link_center(0)));
    CHECK_FALSE(panel.at_root());
    CHECK(panel.selected_tab() != 0);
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
    // The card's corner shows nothing new.
    panel.hover({static_cast<int16_t>(panel.card_rect().l() + 1), static_cast<int16_t>(panel.card_rect().b() - 1)});
    CHECK(std::none_of(tooltips.begin(), tooltips.end(), [](const std::string& t) { return t.rfind("map:", 0) == 0; }));

    // The window fills the screen, so leave it past its corner.
    panel.remove_cursor(false, {-5, -5});
    CHECK(std::count(tooltips.begin(), tooltips.end(), "clear") >= 1);
}

TEST_CASE("tapping a marker shows that map, its NPCs, and its monsters in the info pane")
{
    Assets assets;
    viewport(1280, 720, false);
    map_id = 100000000;
    MapProbe panel;
    panel.update();
    REQUIRE(panel.has_current_marker());
    panel.update();
    const int current = panel.selected_marker();
    REQUIRE(current >= 0);
    // The player's town has NPCs.
    CHECK_FALSE(panel.npc_lines().empty());
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("NPCs"));
    CHECK(drawn(panel.npc_lines().front().get_text()));

    // Another marker takes over the pane; empty card space keeps the selection.
    REQUIRE(panel.marker_count() > 1);
    const size_t other = current == 0 ? 1 : 0;
    click(panel, panel.marker_center(other));
    CHECK(panel.selected_marker() == static_cast<int>(other));
    click(panel, {static_cast<int16_t>(panel.card_rect().l() + 1), static_cast<int16_t>(panel.card_rect().b() - 1)});
    CHECK(panel.selected_marker() == static_cast<int>(other));
    panel.update();
    check_contained(panel);
}

TEST_CASE("world map markers and the info pane fit at phone size with touch")
{
    Assets assets;
    viewport(568, 320, true);
    map_id = 100000000;
    MapProbe panel;
    panel.update();
    REQUIRE(panel.link_count() > 0);
    click(panel, panel.link_center(0));
    panel.update();
    check_contained(panel);
    for (size_t i = 0; i < panel.marker_count(); ++i)
        CHECK(panel.map_rect().contains(panel.marker_center(i)));
    CHECK(inside(panel, panel.info_rect()));
    CHECK(panel.tab_bounds(0).height() >= Constants::ui_pixels(40));
}

// --- Party ---

TEST_CASE("party panel shows the empty state with Create and the invite field")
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
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_KICK));
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_LEAD));
    rendered_text.clear();
    panel.draw(0.0f);
    for (const char* text : {"Party", "Not in a party.", "Character name", "Create", "Invite"})
        CHECK(drawn(text));
    CHECK_FALSE(drawn("Leave"));
}

TEST_CASE("party member cards show name, level, job, map, and HP")
{
    viewport(1280, 720, false);
    Assets assets;
    PartyProbe panel;
    auto party = members(3);
    party[1].map_id = 100000000;
    party[2].channel = -2;
    panel.set_party_state(7, 2, party);
    panel.update();
    CHECK(panel.member_count() == 3);
    rendered_text.clear();
    panel.draw(0.0f);
    for (const char* text : {"Hero1", "Hero2", "Hero3", "Lv. 20", "Lv. 22", "Swordsman", "50 / 100"})
        CHECK(drawn(text));
    CHECK(drawn(NxHelper::Map::get_map_info_by_id(100000000).full_name));
    CHECK_FALSE(drawn("Not in a party."));

    panel.update_party_member_hp(3, 25, 200);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK(drawn("25 / 200"));
    // Unknown members are ignored.
    panel.update_party_member_hp(99, 1, 2);
    rendered_text.clear();
    panel.draw(0.0f);
    CHECK_FALSE(drawn("1 / 2"));

    // Each card sits inside the list, one under the other.
    for (size_t slot = 1; slot < 3; ++slot)
    {
        CHECK(panel.row_rect(slot).t() > panel.row_rect(slot - 1).b());
        CHECK(panel.list_rect().contains(panel.row_rect(slot).getrb()));
    }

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

TEST_CASE("the leader gets Kick and Make Leader on a selected member but not on themselves")
{
    viewport(1280, 720, false);
    Assets assets;
    statusbar_present = true;
    self_id = 1;
    PartyProbe panel;
    panel.set_party_state(7, 1, members(3));
    panel.update();
    REQUIRE(panel.is_leader());
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_KICK));
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_LEAD));

    // Their own card offers nothing.
    panel.select_slot(0);
    CHECK(panel.selected_member() == 0);
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_KICK));
    panel.button_pressed(PartyProbe::BT_KICK);
    panel.button_pressed(PartyProbe::BT_LEAD);
    CHECK(packets.empty());

    panel.select_slot(1);
    CHECK(panel.selected_member() == 1);
    REQUIRE(panel.button_shown(PartyProbe::BT_KICK));
    REQUIRE(panel.button_shown(PartyProbe::BT_LEAD));
    for (uint16_t id : {PartyProbe::BT_KICK, PartyProbe::BT_LEAD})
    {
        const auto area = panel.button_area(id);
        CHECK(area.height() >= Constants::ui_pixels(44));
        CHECK(area.width() >= Constants::ui_pixels(96));
        CHECK(panel.row_rect(1).contains(area.getlt()));
        CHECK(panel.row_rect(1).contains(area.getrb()));
    }
    CHECK(panel.button_area(PartyProbe::BT_LEAD).r() < panel.button_area(PartyProbe::BT_KICK).l());

    CHECK(panel.press(PartyProbe::BT_KICK));
    REQUIRE(packets.size() == 1);
    CHECK(mode(packets[0]) == 5);
    CHECK(packet_int(packets[0], 4) == 2);
    CHECK(status_lines.back() == "[Party] Sent expel request for Hero2.");

    panel.select_slot(2);
    CHECK(panel.press(PartyProbe::BT_LEAD));
    REQUIRE(packets.size() == 2);
    CHECK(mode(packets[1]) == 6);
    CHECK(packet_int(packets[1], 4) == 3);
}

TEST_CASE("a member who is not the leader never sees Kick or Make Leader")
{
    viewport(1280, 720, false);
    Assets assets;
    self_id = 2;
    PartyProbe panel;
    panel.set_party_state(7, 1, members(3));
    panel.update();
    CHECK_FALSE(panel.is_leader());
    for (size_t slot = 0; slot < 3; ++slot)
    {
        panel.select_slot(slot);
        CHECK(panel.selected_member() == static_cast<int>(slot));
        CHECK_FALSE(panel.button_shown(PartyProbe::BT_KICK));
        CHECK_FALSE(panel.button_shown(PartyProbe::BT_LEAD));
        panel.button_pressed(PartyProbe::BT_KICK);
        panel.button_pressed(PartyProbe::BT_LEAD);
    }
    CHECK(packets.empty());
    // They can still leave.
    CHECK(panel.press(PartyProbe::BT_LEAVE));
    CHECK(packets.size() == 1);

    // A selection beyond a shrunken party clears, and stays inert.
    self_id = 1;
    panel.set_party_state(7, 1, members(1));
    CHECK(panel.selected_member() == -1);
    panel.button_pressed(PartyProbe::BT_KICK);
    CHECK(packets.size() == 1);
}

TEST_CASE("a received invite opens a dialog that accepts or declines once")
{
    viewport(1280, 720, false);
    Assets assets;
    statusbar_present = true;

    UIParty::show_invite(42, "Carol");
    auto dialog = UI::get().get_element<UIYesNo>();
    REQUIRE(bool(dialog));
    rendered_text.clear();
    dialog->draw(0.0f);
    for (const char* text : {"Party Invite", "Carol invited you to a party.", "Accept", "Decline"})
        CHECK(drawn(text));
    dialog->send_key(KeyAction::RETURN, true, false);
    REQUIRE(packets.size() == 1);
    CHECK(mode(packets[0]) == 3);
    CHECK(packet_int(packets[0], 4) == 42);
    CHECK(status_lines.back() == "pending cleared");
    CHECK_FALSE(dialog->is_active());

    UIParty::show_invite(9, "Dan");
    dialog = UI::get().get_element<UIYesNo>();
    REQUIRE(bool(dialog));
    dialog->send_key(0, true, true);
    REQUIRE(packets.size() == 2);
    CHECK(opcode(packets[1]) != opcode(packets[0]));
    CHECK(std::string(packets[1].end() - 3, packets[1].end()) == "Dan");
    dialog->send_key(0, true, true);
    CHECK(packets.size() == 2);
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
    // Kick follows the selected card on screen and hides when it scrolls out.
    panel.select_slot(0);
    REQUIRE(panel.button_shown(PartyProbe::BT_KICK));
    CHECK(panel.row_rect(0).contains(panel.button_area(PartyProbe::BT_KICK).getlt()));
    CHECK(panel.press(PartyProbe::BT_KICK));
    REQUIRE(packets.size() == 1);
    CHECK(packet_int(packets[0], 4) == static_cast<int32_t>(max_first + 1));
    for (int i = 0; i < 20; ++i) panel.send_scroll(1);
    CHECK(panel.first_row() == 0);
    CHECK_FALSE(panel.button_shown(PartyProbe::BT_KICK));
}

TEST_CASE("party panel fits 568x320, 1280x720, and 1920x1080")
{
    Assets assets;
    for (const auto& size : {std::pair<double, double>{568, 320}, {1280, 720}, {1920, 1080}})
    {
        for (bool touch : {false, true})
        {
            CAPTURE(size.first);
            CAPTURE(touch);
            viewport(size.first, size.second, touch);
            self_id = 1;
            PartyProbe panel;
            panel.set_party_state(7, 1, members(6));
            panel.update();
            panel.select_slot(1);
            check_contained(panel);
            CHECK(inside(panel, panel.list_rect()));
            CHECK(inside(panel, panel.invite_rect()));
            CHECK(panel.invite_rect().height() >= Constants::ui_pixels(44));
            CHECK(panel.list_rect().width() >= Constants::ui_pixels(40));
            CHECK(panel.visible_rows() >= 1);
            CHECK(panel.invite_rect().t() >= panel.list_rect().b());
            for (uint16_t id : {PartyProbe::BT_LEAVE, PartyProbe::BT_INVITE, PartyProbe::BT_KICK, PartyProbe::BT_LEAD})
            {
                CAPTURE(id);
                REQUIRE(panel.button_shown(id));
                CHECK(inside(panel, panel.button_area(id)));
                CHECK(panel.button_area(id).height() >= Constants::ui_pixels(44));
            }
            CHECK_FALSE(panel.button_area(PartyProbe::BT_INVITE).overlaps(panel.button_area(PartyProbe::BT_LEAVE)));
            CHECK(panel.invite_rect().r() < panel.button_area(PartyProbe::BT_INVITE).l());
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

#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Audio/Audio.h"
#include "client/Gameplay/Stage.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIItemInventory.h"
#include "client/IO/UITypes/UIKeyConfig.h"
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <stdexcept>

namespace jrc
{
    Configuration::Configuration() = default;
    Configuration::~Configuration() = default;
    Point<int16_t> Configuration::PointEntry::load() const { return {-1, -1}; }
    void Configuration::PointEntry::save(Point<int16_t>) {}
    UI::UI() : cursor_press_id(0), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return cursor_press_id; }
    void UI::clear_tooltip(Tooltip::Parent) {}
    void UI::show_equip(Tooltip::Parent, int16_t) { throw std::logic_error("unexpected tooltip"); }
    void UI::show_item(Tooltip::Parent, int32_t) { throw std::logic_error("unexpected tooltip"); }
    void UI::drag_icon(Icon*) { throw std::logic_error("unexpected drag"); }
    Keyboard::Keyboard() {}
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
    ColorBox::ColorBox() : width(0), height(0), color(BLACK), opacity(0) {}
    GraphicsGL::GraphicsGL() : locked(false) {}
    void GraphicsGL::addbitmap(const nl::bitmap&) {}
    void GraphicsGL::draw(const nl::bitmap& bitmap, const Rectangle<int16_t>& bounds, const Color& color, float)
    {
        test_support::draws.push_back({bitmap, bounds, color.a()});
    }
    void GraphicsGL::draw_region(const nl::bitmap& bitmap, const Rectangle<int16_t>& bounds,
        const Color& color, Rectangle<int16_t>) { draw(bitmap, bounds, color, 0.0f); }
    Text::Layout GraphicsGL::createlayout(const std::string&, Text::Font, Text::Alignment, int16_t, bool) { return {}; }
    void GraphicsGL::drawtext(const DrawArgument&, const std::string&, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*) {}
    Stage& Stage::get() { throw std::logic_error("unexpected stage access"); }
    Player& Stage::get_player() { throw std::logic_error("unexpected player access"); }
    void Player::equip_item(int16_t, Equipslot::Id) const { throw std::logic_error("unexpected equip"); }
    void UIKeyConfig::stage_mapping(Point<int16_t>, Keyboard::Mapping) { throw std::logic_error("unexpected binding"); }
    void UIKeyConfig::unstage_mapping(Keyboard::Mapping) { throw std::logic_error("unexpected binding"); }
    void OutPacket::dispatch() { throw std::logic_error("unexpected packet"); }
}

namespace
{
    using namespace jrc;
    constexpr uint16_t EQUIP_TAB = 0, USE_TAB = 1, ETC_TAB = 2, SETUP_TAB = 3;

    class InventoryWindow : public UIItemInventory
    {
    public:
        using UIItemInventory::UIItemInventory;
        void select(uint16_t id) { buttons.at(id)->set_state(button_pressed(id)); }
        Rectangle<int16_t> tab_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }

        std::vector<test_support::Draw> highlights() const
        {
            test_support::draws.clear();
            draw(1.0f);
            std::vector<test_support::Draw> result;
            const auto frames = nl::nx::ui["UIWindow2.img"]["Item"]["New"]["Tab0"];
            for (const auto& draw : test_support::draws)
                for (const auto frame : frames)
                    if (frame.data_type() == nl::node::type::bitmap && frame.get_bitmap().id() == draw.bitmap.id())
                    {
                        result.push_back(draw);
                        break;
                    }
            return result;
        }
    };
}

TEST_CASE("New items highlight their own inventory tab and stop flashing once viewed")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile item("Item.nx", nl::nx::item);
    test_support::NxFile strings("String.nx", nl::nx::string);
    for (const auto type : {InventoryType::ETC, InventoryType::SETUP})
    {
        CAPTURE(static_cast<int>(type));
        Inventory inventory;
        inventory.set_slotmax(type, 24);
        inventory.add_item(type, 1, type == InventoryType::ETC ? 4000019 : 3010000, false, -1, 1, "", 0);
        InventoryWindow window(inventory);
        CHECK(window.highlights().empty());

        window.modify(type, 1, Inventory::ADD, 1);
        const auto highlights = window.highlights();
        REQUIRE(highlights.size() == 1);
        const auto& bounds = highlights.front().bounds;
        const Point<int16_t> center((bounds.l() + bounds.r()) / 2, (bounds.t() + bounds.b()) / 2);
        const auto target = type == InventoryType::ETC ? ETC_TAB : SETUP_TAB;
        CHECK(window.tab_bounds(target).contains(center));
        CHECK_FALSE(window.tab_bounds(type == InventoryType::ETC ? SETUP_TAB : ETC_TAB).contains(center));

        window.select(USE_TAB);
        CHECK(window.highlights().size() == 1);
        window.select(target);
        CHECK(window.highlights().empty());
        window.select(EQUIP_TAB);
        CHECK(window.highlights().empty());

        window.select(target);
        window.modify(type, 1, Inventory::ADDCOUNT, 2);
        window.select(EQUIP_TAB);
        CHECK(window.highlights().empty());
    }
}

TEST_CASE("Removing a new item clears its inventory tab notification")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Inventory inventory;
    InventoryWindow window(inventory);
    window.modify(InventoryType::ETC, 1, Inventory::ADD, 1);
    REQUIRE(window.highlights().size() == 1);
    window.modify(InventoryType::ETC, 1, Inventory::REMOVE, 0);
    CHECK(window.highlights().empty());
}

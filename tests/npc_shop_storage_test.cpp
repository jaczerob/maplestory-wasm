#include "support/assets.h"
#include <doctest/doctest.h>

#include "client/Audio/Audio.h"
#include "client/Constants.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIShop.h"
#include "client/IO/UITypes/UIStorage.h"
#include "client/Net/Packets/NpcInteractionPackets.h"
#include "nlnx/nx.hpp"

namespace
{
    using namespace jrc;

    class TransactionState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override { return elements[type].get(); }

        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };

    uint64_t press_id = 0;
    std::vector<std::vector<int8_t>> packets;
    Textfield* quantity = nullptr;

    template<class Window>
    class WindowProbe : public Window
    {
    public:
        using Window::Window;

        void click(Point<int16_t> local)
        {
            ++press_id;
            this->send_cursor(true, this->position + local);
            this->send_cursor(false, this->position + local);
        }

        void click_action(uint16_t action)
        {
            const auto& button = this->buttons.at(action);
            const auto art = button->bounds({});
            const auto touch = button->touch_bounds({});
            const auto point = Point<int16_t>(art.l() + art.width() / 2, touch.t() + 2);
            REQUIRE(touch.contains(point));
            CHECK_FALSE(art.contains(point));
            click(point);
        }

        Rectangle<int16_t> target(uint16_t action) const
        {
            return this->buttons.at(action)->touch_bounds({});
        }
    };

    void set_compact_viewport()
    {
        Constants::set_viewport_metrics(568, 320, 1);
        Constants::set_usable_ui(14, 0, 554, 320, true, false);
        packets.clear();
    }
}

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
    Text::Layout GraphicsGL::createlayout(const std::string&, Text::Font,
        Text::Alignment, int16_t, bool) { return {}; }
    void GraphicsGL::drawtext(const DrawArgument&, const std::string&, const Text::Layout&,
        Text::Font, Text::Color, Text::Background, const Range<int16_t>*) {}
    UI::UI() : state(std::make_unique<TransactionState>()), cursor_press_id(0), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return press_id; }
    void UI::clear_tooltip(Tooltip::Parent) {}
    void UI::show_item(Tooltip::Parent, int32_t) {}
    void UI::show_equip(Tooltip::Parent, int16_t) {}
    void UI::focus_textfield(Textfield* field) { quantity = field; }
    void UI::blur_textfield(Textfield* field) { if (quantity == field) quantity = nullptr; }
    void UI::remove_textfield() { quantity = nullptr; }
    Keyboard::Keyboard() {}
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
    void OutPacket::dispatch() { packets.push_back(data()); }
}

TEST_CASE("Touch shop requires Buy after selection and rejects out of range quantities")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile item("Item.nx", nl::nx::item);
    test_support::NxFile strings("String.nx", nl::nx::string);
    set_compact_viewport();
    const CharLook look;
    const Inventory inventory;
    WindowProbe<UIShop> shop(look, inventory);
    shop.reset(0);
    shop.update_screen(Constants::viewwidth(), Constants::viewheight());
    shop.add_item(2000000, 10, 0, 0, 5);

    constexpr uint16_t BUY_ACTION = 0;
    CHECK_FALSE(shop.target(0).overlaps(shop.target(2)));
    CHECK_FALSE(shop.target(1).overlaps(shop.target(6)));
    CHECK_FALSE(shop.target(1).overlaps(shop.target(7)));
    shop.click({50, 130});
    shop.click({50, 130});
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>());
    CHECK(packets.empty());

    shop.click_action(BUY_ACTION);
    auto dialog = UI::get().get_element<UIEnterNumber>();
    REQUIRE(dialog);
    REQUIRE(quantity);
    quantity->change_text("6");
    dialog->send_key(KeyAction::RETURN, true, false);
    CHECK(packets.empty());
    CHECK(dialog->is_active());
    dialog->send_key(0, true, true);
    CHECK(packets.empty());

    shop.click_action(BUY_ACTION);
    dialog = UI::get().get_element<UIEnterNumber>();
    REQUIRE(dialog);
    REQUIRE(quantity);
    quantity->change_text("5");
    dialog->send_key(KeyAction::RETURN, true, false);
    CHECK_FALSE(dialog->is_active());
    REQUIRE(packets.size() == 1);
    CHECK(packets.front() == NpcShopActionPacket(0, 2000000, 5, true).data());
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Touch storage selection and scrolling preserve the selected item until explicit Get")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    set_compact_viewport();
    const Inventory inventory;
    WindowProbe<UIStorage> storage(inventory);
    storage.open(0, 8, 0);
    storage.set_items_for_tab(InventoryType::EQUIP, std::vector<UIStorage::ItemEntry>(6, {1002000, 1}));
    storage.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK_FALSE(storage.target(19).overlaps(storage.target(9)));
    CHECK_FALSE(storage.target(19).overlaps(storage.target(13)));

    storage.click({40, 105});
    storage.send_scroll(-1);
    storage.click({40, 105});
    storage.click({40, 105});
    CHECK(packets.empty());
    Constants::set_usable_ui(22, 0, 540, 320, true, false);
    storage.update_screen(Constants::viewwidth(), Constants::viewheight());

    constexpr uint16_t GET_ACTION = 0;
    storage.click_action(GET_ACTION);
    storage.click_action(GET_ACTION);
    REQUIRE(packets.size() == 1);
    CHECK(packets.front() == StorageActionPacket(InventoryType::EQUIP, 1).data());
    Constants::set_viewsize(800, 600);
}

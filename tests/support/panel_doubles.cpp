#include "panel_doubles.h"

#include "client/Audio/Audio.h"
#include "client/Character/Player.h"
#include "client/Gameplay/Stage.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Graphics/RgbaTexture.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIKeyConfig.h"
#include "client/Net/TypedField.h"

namespace
{
    using namespace jrc;

    class PanelState;
    PanelState* panel_state = nullptr;

    // Keeps the elements it is given, like the game state, so prompts open for real.
    class PanelState : public UIStateNull
    {
    public:
        PanelState() { panel_state = this; }

        void clear()
        {
            for (size_t type = 0; type < UIElement::NUM_TYPES; ++type)
                elements[static_cast<UIElement::Type>(type)].reset();
        }

    private:
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override { return elements[type].get(); }

        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };
}

void test_support::close_elements()
{
    if (panel_state) panel_state->clear();
    focused_field = nullptr;
}

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
    Text::Layout GraphicsGL::createlayout(const std::string&, Text::Font, Text::Alignment, int16_t, bool)
    {
        return {{}, {}, 0, 15, 0, 0};
    }
    void GraphicsGL::drawtext(const DrawArgument&, const std::string& text, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*)
    {
        test_support::rendered_text.push_back(text);
    }
    void draw_rgba(size_t id, int16_t, int16_t, const uint8_t*, const Rectangle<int16_t>& rect, const Color& color)
    {
        test_support::shapes.push_back(rect);
        test_support::texture_draws.push_back({id, rect, color});
    }
    void draw_solid(const Rectangle<int16_t>& rect, const Color&)
    {
        test_support::shapes.push_back(rect);
    }

    UI::UI() : state(std::make_unique<PanelState>()), cursor_press_id(0), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return test_support::press_id; }
    void UI::clear_tooltip(Tooltip::Parent) { test_support::tooltips.push_back("clear"); }
    void UI::show_item(Tooltip::Parent, int32_t id) { test_support::tooltips.push_back("item:" + std::to_string(id)); }
    void UI::show_equip(Tooltip::Parent, int16_t slot) { test_support::tooltips.push_back("equip:" + std::to_string(slot)); }
    void UI::show_text(Tooltip::Parent, const std::string& text) { test_support::tooltips.push_back("text:" + text); }
    void UI::drag_icon(Icon* icon) { test_support::dragged.push_back(icon); }
    void UI::cancel_drag() { ++test_support::cancelled_drags; }
    void UI::send_menu(KeyAction::Id action) { test_support::menus.push_back(action); }
    void UI::disable() { ++test_support::disables; }
    void UI::focus_textfield(Textfield* field) { test_support::focused_field = field; }
    void UI::blur_textfield(Textfield* field)
    {
        if (test_support::focused_field == field) test_support::focused_field = nullptr;
    }
    void UI::remove_textfield() { test_support::focused_field = nullptr; }

    Keyboard::Keyboard() {}
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}

    game::TypedField& game::TypedField::get()
    {
        static game::TypedField field;
        return field;
    }
    uint64_t game::TypedField::send(ClientEnvelope& cmd)
    {
        test_support::commands.push_back(test_support::call("send", cmd.which_body));
        return 0;
    }
    bool game::TypedField::auto_assign_ap(const std::vector<field_actions::Grant>& grants)
    {
        for (const auto& grant : grants)
            test_support::commands.push_back(test_support::call("auto_assign_ap", grant.stat, grant.amount));
        return true;
    }
    void game::TypedField::cancel_buff(int32_t source) { test_support::commands.push_back(test_support::call("cancel_buff", source)); }
    void game::TypedField::set_item_effect(int32_t item_id)
    {
        test_support::commands.push_back(test_support::call("set_item_effect", item_id));
    }

    // The panels only forward requests to the player; its state is never read.
    Stage& Stage::get()
    {
        alignas(Stage) static unsigned char storage[sizeof(Stage)];
        return *reinterpret_cast<Stage*>(storage);
    }
    Player& Stage::get_player()
    {
        alignas(Player) static unsigned char storage[sizeof(Player)];
        return *reinterpret_cast<Player*>(storage);
    }
    void Player::equip_item(int16_t slot, Equipslot::Id eqslot) const { test_support::equips.emplace_back(slot, eqslot); }
    void UIKeyConfig::stage_mapping(Point<int16_t>, Keyboard::Mapping mapping) { test_support::bindings.emplace_back(mapping, false); }
    void UIKeyConfig::unstage_mapping(Keyboard::Mapping mapping) { test_support::bindings.emplace_back(mapping, true); }
}

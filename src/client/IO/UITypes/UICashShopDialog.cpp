#include "UICashShopDialog.h"
#include "ShopLayout.h"
#include "../UI.h"
#include "../KeyAction.h"
#include "../Components/MapleButton.h"
#include "../Components/AreaButton.h"
#include "../../Gameplay/CashShop.h"
#include "../../Graphics/Geometry.h"
#include "../../Constants.h"
#include "nlnx/nx.hpp"

namespace jrc
{
    UICashShopDialog::UICashShopDialog(const std::string& heading, const std::string& description,
        const std::vector<Field>& definitions, bool with_payment, Submit callback, int64_t price)
        : submit(std::move(callback)),
          title(Text::A12B, Text::CENTER, Text::DARKGREY, heading, 224, false),
          detail(Text::A11M, Text::LEFT, Text::DARKGREY, description, 224, false),
          error(Text::A11M, Text::LEFT, Text::DARKRED, "", 224, false), description_text(description),
          payment(with_payment), cost(price)
    {
        const auto basic = nl::nx::ui["Basic.img"];
        top = basic["Notice6"]["t"];
        middle = basic["Notice6"]["box"];
        bottom = basic["Notice6"]["s_box"];
        const auto font = Constants::touch_first() ? Text::A13M : Text::A11M;
        for (const auto& definition : definitions)
        {
            labels.emplace_back(font, Text::LEFT, Text::DARKGREY, definition.label);
            auto field = std::make_unique<Textfield>(font, Text::LEFT, Text::BLACK,
                Rectangle<int16_t>{}, definition.limit);
            field->set_browser_input(definition.browser);
            field->set_key_callback(KeyAction::RETURN, [this] { confirm(); });
            field->set_key_callback(KeyAction::TAB, [this] { focus_next(); });
            fields.push_back(std::move(field));
        }
        buttons[0] = std::make_unique<MapleButton>(basic["BtOK4"]);
        buttons[1] = std::make_unique<MapleButton>(basic["BtCancel4"]);
        if (payment)
        {
            auto& shop = CashShop::get();
            currency = shop.balance(1) ? 1 : shop.balance(4) ? 4 : 2;
        }
        if (!fields.empty())
            fields.front()->set_state(Textfield::FOCUSED);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UICashShopDialog::draw(float alpha) const
    {
        ColorBox(Constants::viewwidth(), Constants::viewheight(), Geometry::BLACK, 0.35f).draw({0, 0});
        top.draw({position, {dimension.x(), 0}});
        middle.draw({position + Point<int16_t>(0, top.height()),
                     Point<int16_t>(dimension.x(), static_cast<int16_t>(dimension.y() - top.height() - bottom.height()))});
        bottom.draw({position + Point<int16_t>(0, dimension.y() - bottom.height()), {dimension.x(), 0}});
        title.draw(position + Point<int16_t>(dimension.x() / 2, 16));
        if (show_detail) detail.draw(position + Point<int16_t>(18, 39));
        for (size_t i = 0; i < fields.size(); ++i)
        {
            auto y = static_cast<int16_t>(fields_y + field_pitch * i);
            labels[i].draw(position + Point<int16_t>(18, y));
            ColorBox(dimension.x() - 36, field_height + 2, Geometry::BLACK, 0.15f).draw(position + Point<int16_t>(17, y + 13));
            ColorBox(dimension.x() - 38, field_height, Geometry::WHITE, 1.0f).draw(position + Point<int16_t>(18, y + 14));
            fields[i]->draw(position);
        }
        if (payment)
        {
            const int32_t currencies[] = {1, 2, 4};
            const char* names[] = {"NX Credit", "Maple Points", "NX Prepaid"};
            for (size_t i = 0; i < 3; ++i)
            {
                auto at = position + Point<int16_t>(18 + i * payment_step, payment_y);
                auto center = static_cast<int16_t>((payment_step - 3) / 2);
                ColorBox(payment_step - 3, 49, Geometry::BLACK, currency == currencies[i] ? 0.22f : 0.08f).draw(at);
                Text(Text::A11B, Text::CENTER, Text::DARKGREY, names[i]).draw(at + Point<int16_t>(center, 2));
                Text(Text::A11M, Text::CENTER, Text::BLUE, std::to_string(CashShop::get().balance(currencies[i]))).draw(at + Point<int16_t>(center, 17));
                const int64_t remaining = CashShop::get().balance(currencies[i]) - cost;
                Text(Text::A11M, Text::CENTER, remaining < 0 ? Text::DARKRED : Text::DARKGREY,
                     "After: " + std::to_string(remaining)).draw(at + Point<int16_t>(center, 32));
            }
        }
        error.draw(position + Point<int16_t>(18, error_y));
        UIElement::draw(alpha);
    }

    void UICashShopDialog::update()
    {
        UIElement::update();
        for (auto& field : fields)
            field->update(position);
    }

    void UICashShopDialog::update_screen(int16_t width, int16_t height)
    {
        const auto& usable = Constants::usable_ui();
        const bool touch = Constants::touch_first();
        const bool short_editor = touch && !fields.empty() && usable.height() < 320;
        const int16_t panel_width = touch ? std::min<int16_t>(usable.width(), std::max<int16_t>(260, Constants::ui_pixels(215))) : 260;
        if (panel_width != dimension.x() && panel_width > 36)
            detail = {touch ? Text::A13M : Text::A11M, Text::LEFT, Text::DARKGREY, description_text,
                static_cast<uint16_t>(panel_width - 36), false};
        show_detail = !short_editor;
        fields_y = short_editor ? 27 : static_cast<int16_t>(45 + detail.height());
        field_pitch = short_editor ? 30 : (touch ? 44 : 38);
        field_height = short_editor ? 15 : (touch ? 24 : 18);
        payment_step = touch ? (panel_width - 36) / 3 : 76;
        payment_y = static_cast<int16_t>(fields_y + fields.size() * field_pitch + 4);
        buttons_y = static_cast<int16_t>(payment_y + (payment ? 58 : 0) + (short_editor ? 19 : 42));
        error_y = buttons_y - (short_editor ? 18 : 37);
        dimension = {panel_width, static_cast<int16_t>(buttons_y + (touch && !short_editor ? 58 : 38))};
        for (size_t i = 0; i < fields.size(); ++i)
        {
            const auto y = static_cast<int16_t>(fields_y + field_pitch * i + 14);
            fields[i]->set_bounds({18, static_cast<int16_t>(panel_width - 20), y, static_cast<int16_t>(y + field_height)});
        }

        buttons[0]->set_position({static_cast<int16_t>(touch ? panel_width / 4 : 85), buttons_y});
        buttons[1]->set_position({static_cast<int16_t>(touch ? panel_width * 3 / 4 - 38 : 135), buttons_y});
        const auto action_top = static_cast<int16_t>(buttons_y - (short_editor ? 6 : 36));
        ShopLayout::pad_inside(*buttons[0], {18, static_cast<int16_t>(panel_width / 2 - 1),
            action_top, dimension.y()});
        ShopLayout::pad_inside(*buttons[1], {static_cast<int16_t>(panel_width / 2 + 1), static_cast<int16_t>(panel_width - 18),
            action_top, dimension.y()});
        if (payment)
        {
            for (uint16_t i = 0; i < 3; ++i)
                buttons[2 + i] = std::make_unique<AreaButton>(Point<int16_t>(18 + i * payment_step, payment_y),
                    Point<int16_t>(payment_step - 2, 50));
        }

        if (touch)
            center_on_screen();
        else
            set_default_position({static_cast<int16_t>((width - dimension.x()) / 2),
                static_cast<int16_t>((height - dimension.y()) / 2)});
    }

    UIElement::CursorResult UICashShopDialog::send_window_cursor(bool down, Point<int16_t> pos)
    {
        for (auto& field : fields)
        {
            const auto state = field->send_cursor(pos, down);
            if (state != Cursor::IDLE)
                return {state, true};
        }
        return UIElement::send_cursor(down, pos);
    }

    void UICashShopDialog::dismiss()
    {
        for (auto& field : fields)
            field->set_state(Textfield::DISABLED);
        active = false;
    }

    void UICashShopDialog::focus_next()
    {
        for (size_t i = 0; i < fields.size(); ++i)
            if (fields[i]->get_state() == Textfield::FOCUSED)
            {
                fields[(i + 1) % fields.size()]->set_state(Textfield::FOCUSED);
                return;
            }
    }

    void UICashShopDialog::confirm()
    {
        std::vector<std::string> values;
        for (const auto& field : fields)
            values.push_back(field->get_text());
        if (submit(values, currency))
            dismiss();
        else
            error.change_text("Please check the fields, balance and item restrictions.");
    }

    void UICashShopDialog::send_key(int32_t key, bool pressed, bool escape)
    {
        if (!pressed) return;
        if (escape) dismiss();
        else if (key == KeyAction::RETURN) confirm();
        else if (key == KeyAction::TAB) focus_next();
    }

    Button::State UICashShopDialog::button_pressed(uint16_t id)
    {
        if (id == 0) confirm();
        else if (id == 1) dismiss();
        else if (id <= 4)
        {
            constexpr int32_t types[] = {1, 2, 4};
            currency = types[id - 2];
        }
        return Button::NORMAL;
    }
}

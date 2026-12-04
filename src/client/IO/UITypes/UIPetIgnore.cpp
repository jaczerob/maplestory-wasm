#include "UIPetIgnore.h"

#include "../UI.h"
#include "../../Constants.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/Pets.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double PAD = 12;
        constexpr double GAP = 4;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }
    }

    void open_pet_ignore(int32_t pet_id)
    {
        if (pet_id) UI::get().emplace<UIPetIgnore>(Stage::get().get_player().get_inventory(), pet_id);
    }

    UIPetIgnore::UIPetIgnore(const Inventory& inventory, int32_t id) : UIPanel("Item Ignore"), pet_id(id)
    {
        if (const auto pet = inventory.get_pet(inventory.find_pet(pet_id))) ignored = pet->ignored;
        items = ignored;
        for (const auto tab : ITEM_TABS)
            for (const auto& item : inventory_items(inventory, tab))
                if (std::find(items.begin(), items.end(), item.id) == items.end()) items.push_back(item.id);
        buttons[BT_SAVE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Save");
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIPetIgnore::update()
    {
        UIPanel::update();
        if (!rows_stale) return;
        rows_stale = false;
        std::vector<PanelList::Row> shown;
        for (const int32_t id : items)
        {
            const bool on = std::find(ignored.begin(), ignored.end(), id) != ignored.end();
            shown.push_back(PanelList::item(id, 0, on ? "Ignored" : ""));
        }
        list.set_rows(shown);
    }

    void UIPetIgnore::toggle(size_t row)
    {
        if (row >= items.size()) return;
        const auto found = std::find(ignored.begin(), ignored.end(), items[row]);
        if (found != ignored.end()) ignored.erase(found);
        else ignored.push_back(items[row]);
        rows_stale = true;
    }

    void UIPetIgnore::layout_content()
    {
        const int target = px(TARGET), pad = px(PAD), gap = px(GAP);
        const auto area = body();
        pane = make_rect(area.l() + pad, area.r() - pad, area.t() + pad, area.b() - pad);
        const auto footer = make_rect(pane.l(), pane.r(), pane.b() - target, pane.b());
        PanelButton::place_row({static_cast<PanelButton*>(buttons[BT_SAVE].get())},
            Rect(footer.getlt() - position, footer.getrb() - position));
        list.set_area(make_rect(pane.l(), pane.r(), pane.t(), footer.t() - gap));
    }

    void UIPetIgnore::draw_content(float) const
    {
        list.draw();
    }

    UIElement::CursorResult UIPetIgnore::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        last_cursor = cursorpos;
        if (list.cursor(cursorpos, down)) return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        if (const int row = list.row_at(cursorpos); row >= 0)
        {
            if (down) toggle(static_cast<size_t>(row));
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIPetIgnore::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (list.cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIPetIgnore::send_scroll(double yoffset)
    {
        if (pane.contains(last_cursor)) list.scroll_wheel(yoffset);
    }

    Button::State UIPetIgnore::button_pressed(uint16_t id)
    {
        if (!active || id != BT_SAVE) return Button::NORMAL;
        pets::set_ignored(pet_id, ignored);
        close();
        return Button::NORMAL;
    }
}

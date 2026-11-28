#include "BagPane.h"

#include "PanelControls.h"
#include "TextFit.h"
#include "UIStyle.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double PAD = 12;
        constexpr double GAP = 8;
        constexpr double CHIP = 28;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        bool same(const std::vector<InventoryItem>& a, const std::vector<InventoryItem>& b)
        {
            return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const InventoryItem& x, const InventoryItem& y) {
                return x.id == y.id && x.count == y.count && x.slot == y.slot;
            });
        }
    }

    BagPane::BagPane(const Inventory& in_inventory)
        : inventory(in_inventory), title(Text::A12B, Text::LEFT, Text::WHITE, "Bag"), mesos(Text::A11B, Text::LEFT, Text::WHITE) {}

    void BagPane::set_area(const Rectangle<int16_t>& value)
    {
        pane = value;
        const int target = px(TARGET), pad = px(PAD), gap = px(GAP);
        const auto inner = make_rect(pane.l() + pad, pane.r() - pad, pane.t() + pad, pane.b() - pad);
        top = make_rect(inner.l(), inner.r(), inner.t(), inner.t() + target);
        bottom = make_rect(inner.l(), inner.r(), inner.b() - target, inner.b());
        slots.set_area(make_rect(inner.l(), inner.r(), top.b() + gap, bottom.t() - gap));
    }

    void BagPane::set_tab(InventoryType::Id tab)
    {
        shown = tab;
        loaded = false;
        slots.reset();
    }

    void BagPane::update()
    {
        auto now = inventory_items(inventory, shown);
        if (!loaded || !same(now, held))
        {
            loaded = true;
            held = std::move(now);
            std::vector<SlotGrid::Slot> shown_slots;
            for (const auto& item : held)
                shown_slots.push_back({ItemData::get(item.id).get_icon(false), shown == InventoryType::EQUIP ? 0 : item.count});
            slots.set_slots(shown_slots);
            slots.select(-1);
        }
        if (const auto text = PanelList::mesos(inventory.get_meso()); mesos.get_text() != text) mesos.change_text(text);
    }

    void BagPane::draw(int16_t chip_right) const
    {
        UIStyle::draw_rounded(pane, 0, UIStyle::CARD);
        UIStyle::draw_rounded(make_rect(pane.l(), pane.l() + 1, pane.t(), pane.b()), 0, UIStyle::DIVIDER);
        draw_text_in(title, top, Text::LEFT, UIStyle::TEXT);
        const int chip = px(CHIP), chip_top = top.get_vertical().center() - chip / 2;
        draw_chip(make_rect(std::max<int>(top.l(), chip_right - chip_width(mesos, false)), chip_right, chip_top,
            chip_top + chip), mesos);
        slots.draw();
    }

    std::optional<InventoryItem> BagPane::selected() const
    {
        const int index = slots.selected();
        if (index < 0 || index >= static_cast<int>(held.size())) return std::nullopt;
        return held[index];
    }
}

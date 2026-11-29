#include "UIMTS.h"
#include "ShopLayout.h"
#include "UICashShopDialog.h"

#include "../UI.h"
#include "../Components/AreaButton.h"
#include "../Components/PanelShell.h"
#include "../Components/UIStyle.h"
#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Gameplay/CashShop.h"
#include "../../Graphics/Geometry.h"
#include "../../Net/Market.h"
#include "../../Util/Misc.h"

#include <algorithm>
#include <cctype>
#include <climits>

namespace jrc
{
    namespace
    {
        const char* category_names[] = {"All", "Equipment", "Use", "Setup", "Etc", "Cash"};
        const char* view_names[] = {"Browse", "Transfers", "Sales", "Sell"};
        const char* action_names[] = {"Buy", "Claim", "Cancel listing", "List for sale"};
        // The server refuses cash items, so the Sell view offers the other bag tabs.
        constexpr InventoryType::Id SELL_TABS[] = {InventoryType::EQUIP, InventoryType::USE, InventoryType::SETUP,
            InventoryType::ETC};
        constexpr uint16_t VIEW_COUNT = market::ACTIONS ? 4 : 3;
        constexpr Color ROW_SELECTED{0xF6C94480u};

        int16_t view_left(uint16_t index) { return static_cast<int16_t>(ShopLayout::WIDTH / 2 - VIEW_COUNT * 80 + index * 160); }

        // Window-relative rectangle moved to the screen.
        Rectangle<int16_t> at(Point<int16_t> position, int16_t l, int16_t r, int16_t t, int16_t b)
        {
            return {position + Point<int16_t>(l, t), position + Point<int16_t>(r, b)};
        }

        int16_t row_top(size_t index) { return static_cast<int16_t>(ShopLayout::mts_row_y(index) - 2); }

        std::string item_name(int32_t item_id)
        {
            const auto& item = ItemData::get(item_id);
            return item.is_valid() ? item.get_name() : "Item " + std::to_string(item_id);
        }

        std::string stack_name(int32_t item_id, int32_t quantity)
        {
            return item_name(item_id) + " x" + std::to_string(quantity);
        }

        // A whole price in NX: digits only, within int32, at least the minimum.
        int32_t parse_price(const std::string& text)
        {
            if (text.empty() || text.size() > 10 || !std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c); })) return 0;
            const auto value = std::stoll(text);
            return value >= market::MIN_PRICE && value <= INT32_MAX ? static_cast<int32_t>(value) : 0;
        }
    }

    UIMTS::UIMTS(const Inventory& in_inventory)
        : inventory(in_inventory), background(CashShop::get().mts_skin()["Base"]["backgrnd"]),
          page_label(Text::A11M, Text::CENTER, Text::WHITE),
          balance_label(Text::A11M, Text::RIGHT, Text::WHITE),
          status(Text::A11M, Text::LEFT, Text::WHITE),
          selection_line(Text::A11M, Text::LEFT, Text::BLACK),
          seller_label(Text::A11M, Text::RIGHT, Text::BLACK),
          bag(in_inventory), tabs({"Equip", "Use", "Setup", "Etc"})
    {
        set_type(TYPE);
        dimension = {ShopLayout::WIDTH, ShopLayout::HEIGHT};
        buttons[EXIT] = std::make_unique<AreaButton>(Point<int16_t>(690, 548), Point<int16_t>(80, 28));
        buttons[PREVIOUS] = std::make_unique<AreaButton>(Point<int16_t>(318, 548), Point<int16_t>(50, 28));
        buttons[NEXT] = std::make_unique<AreaButton>(Point<int16_t>(430, 548), Point<int16_t>(50, 28));
        for (uint16_t i = 0; i < VIEW_COUNT; ++i)
        {
            buttons[VIEW_FIRST + i] = std::make_unique<AreaButton>(Point<int16_t>(view_left(i), 43), Point<int16_t>(150, 28));
            views[i] = {Text::A11M, Text::CENTER, i == 0 ? Text::YELLOW : Text::WHITE, view_names[i]};
        }
        for (uint16_t i = 0; i < categories.size(); ++i)
        {
            const int16_t x = static_cast<int16_t>(42 + i * 120);
            buttons[CATEGORY_FIRST + i] = std::make_unique<AreaButton>(Point<int16_t>(x, 78), Point<int16_t>(112, 30));
            categories[i] = {Text::A11M, Text::CENTER, i == 0 ? Text::YELLOW : Text::WHITE, category_names[i]};
        }
        for (uint16_t i = 0; i < rows.size(); ++i)
        {
            buttons[ROW_FIRST + i] = std::make_unique<AreaButton>(Point<int16_t>(36, row_top(i)), Point<int16_t>(728, 21));
        }
        if constexpr (market::ACTIONS)
        {
            auto action = std::make_unique<PanelButton>(PanelButton::BUTTON, action_names[0]);
            action->set_area({40, 170, 546, 576});
            buttons[ACTION] = std::move(action);
            auto search = std::make_unique<PanelButton>(PanelButton::BUTTON, "Seller", PanelButton::SECONDARY);
            search->set_area({180, 310, 546, 576});
            buttons[SELLER] = std::move(search);
        }
        bag.set_tab(SELL_TABS[0]);
        page_label.change_text("Page 1 / 1");
        update_page_controls();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIMTS::update_screen(int16_t width, int16_t height)
    {
        position = ShopLayout::panel_position(width, height);
        ShopLayout::pad_inside(*buttons.at(EXIT), {660, 799, 520, 598});
        ShopLayout::pad_inside(*buttons.at(PREVIOUS), {279, 378, 520, 598});
        ShopLayout::pad_inside(*buttons.at(NEXT), {421, 520, 520, 598});
        for (uint16_t i = 0; i < VIEW_COUNT; ++i)
        {
            const int16_t left = view_left(i) - 2;
            ShopLayout::pad_inside(*buttons.at(VIEW_FIRST + i), {left, static_cast<int16_t>(left + 157), 35, 77});
        }
        for (uint16_t i = 0; i < categories.size(); ++i)
        {
            const int16_t left = 40 + i * 120;
            ShopLayout::pad_inside(*buttons.at(CATEGORY_FIRST + i), {left, static_cast<int16_t>(left + 119), 78, 117});
        }
        bag.set_area(at(position, 36, 764, 120, 520));
        tabs.set_area(bag.footer());
    }

    void UIMTS::draw(float alpha) const
    {
        ColorBox(Constants::viewwidth(), Constants::viewheight(), Geometry::BLACK, 1).draw({0, -Constants::VIEWYOFFSET});
        background.draw(position);
        const int16_t center = static_cast<int16_t>(dimension.x() / 2);
        Text(Text::A18M, Text::CENTER, Text::BLACK, "Maple Trading System").draw(position + Point<int16_t>(center, 34));
        for (uint16_t i = 0; i < VIEW_COUNT; ++i)
            views[i].draw(position + Point<int16_t>(view_left(i) + 75, 50));
        if (active_view == BROWSE)
        {
            for (size_t i = 0; i < categories.size(); ++i)
                categories[i].draw(position + Point<int16_t>(center - 302 + i * 120, 86));
            seller_label.draw(position + Point<int16_t>(dimension.x() - 42, 130));
        }
        if (active_view == SELL)
        {
            bag.draw(bag.header().r());
            tabs.draw();
        }
        else
        {
            Text(Text::A11B, Text::LEFT, Text::BLACK, "Item", 0, false).draw(position + Point<int16_t>(70, 130));
            Text(Text::A11B, Text::LEFT, Text::BLACK, "Seller / Price / Fee", 0, false).draw(position + Point<int16_t>(360, 130));
            if (selected >= 0)
                UIStyle::draw_rounded(at(position, 36, 764, row_top(selected), row_top(selected) + 21), 0, ROW_SELECTED);
            for (size_t i = 0; i < rows.size(); ++i)
            {
                const auto y = ShopLayout::mts_row_y(i);
                if (!rows[i].name.empty())
                {
                    rows[i].icon.draw({position + Point<int16_t>(42, y - 1), 0.65f, 0.65f});
                    rows[i].name.draw(position + Point<int16_t>(78, y));
                    rows[i].details.draw(position + Point<int16_t>(360, y));
                }
            }
            Text(Text::A11M, Text::LEFT, Text::WHITE, "< Prev").draw(position + Point<int16_t>(center - 85, dimension.y() - 42));
            Text(Text::A11M, Text::LEFT, Text::WHITE, "Next >").draw(position + Point<int16_t>(center + 26, dimension.y() - 42));
            page_label.draw(position + Point<int16_t>(center, dimension.y() - 42));
        }
        if (!selection_line.empty())
        {
            UIStyle::draw_rounded(at(position, 36, 764, 524, 543), 0, UIStyle::CARD);
            selection_line.draw(position + Point<int16_t>(42, 527));
        }
        balance_label.draw(position + Point<int16_t>(dimension.x() - 130, 34));
        Text(Text::A11M, Text::LEFT, Text::WHITE, "Exit").draw(position + Point<int16_t>(dimension.x() - 86, dimension.y() - 42));
        status.draw(position + Point<int16_t>(42, dimension.y() - 16));
        UIElement::draw(alpha);
    }

    void UIMTS::send_key(int32_t, bool pressed, bool escape)
    {
        if (pressed && escape)
            CashShop::get().leave();
    }

    UIElement::CursorResult UIMTS::send_cursor(bool down, Point<int16_t> pos)
    {
        if (active_view == SELL && CashShop::get().state == CashShop::State::OPEN)
        {
            if (bag.footer().contains(pos))
            {
                if (const int segment = tabs.segment_at(pos); down && segment >= 0 && static_cast<size_t>(segment) != tabs.selected())
                {
                    tabs.select(segment);
                    bag.set_tab(SELL_TABS[segment]);
                }
                return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
            }
            if (bag.grid().cursor(pos, down))
                return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
            if (const int hit = bag.grid().slot_at(pos); hit >= 0)
            {
                // A second press on the selected stack clears it.
                if (const uint64_t press = UI::get().get_cursor_press_id(); down && press != slot_press)
                {
                    slot_press = press;
                    bag.grid().select(hit == bag.grid().selected() ? -1 : hit);
                }
                return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
            }
        }
        return UIElement::send_cursor(down, pos);
    }

    bool UIMTS::remove_cursor(bool down, Point<int16_t> pos)
    {
        if (active_view == SELL && bag.grid().cursor(pos, down)) return down;
        return UIElement::remove_cursor(down, pos);
    }

    void UIMTS::send_scroll(double yoffset)
    {
        if (active_view == SELL) bag.grid().scroll_wheel(yoffset);
    }

    void UIMTS::update()
    {
        UIElement::update();
        const auto& message = CashShop::get().message;
        status.change_text(message);
        status.change_color(!refusal.empty() && message == refusal ? Text::RED : Text::WHITE);
        if (active_view == SELL) bag.update();
        update_page_controls();
        refresh_action();
    }

    void UIMTS::set_page(MTSPage page)
    {
        current_page = std::move(page);
        for (size_t i = 0; i < categories.size(); ++i)
            categories[i].change_color(static_cast<int32_t>(i) == current_page.category ? Text::YELLOW : Text::WHITE);
        if (active_view == BROWSE) rebuild_rows();
        update_page_controls();
    }

    void UIMTS::set_transfers(std::vector<MTSListing> listings)
    {
        transfers = std::move(listings);
        if (active_view == TRANSFERS) rebuild_rows();
    }

    void UIMTS::set_sales(std::vector<MTSListing> listings)
    {
        sales = std::move(listings);
        if (active_view == SALES) rebuild_rows();
    }

    void UIMTS::set_wallet(int32_t nx_prepaid, int32_t maple_points)
    {
        nx = nx_prepaid;
        balance_label.change_text("NX " + std::to_string(nx_prepaid) + "   Maple Points " + std::to_string(maple_points));
    }

    void UIMTS::result(uint64_t request, const std::string& text, bool refused)
    {
        refusal = refused ? text : "";
        if (!request || request != pending) return;
        pending = 0;
        if (!refused && listing.first != InventoryType::NONE)
        {
            listed.insert(listing);
            bag.grid().select(-1);
        }
        listing = {InventoryType::NONE, 0};
    }

    void UIMTS::rebuild_rows()
    {
        selected = -1;
        const auto& listings = active_listings();
        if (active_view != BROWSE)
            local_page = static_cast<int16_t>(std::min<size_t>(local_page, listings.empty() ? 0 : (listings.size() - 1) / rows.size()));
        const size_t offset = active_view == BROWSE ? 0 : static_cast<size_t>(local_page) * rows.size();
        for (size_t i = 0; i < rows.size(); ++i)
        {
            rows[i] = {};
            if (active_view == SELL || i + offset >= listings.size())
                continue;
            const auto& listing = listings[i + offset];
            rows[i].icon = ItemData::get(listing.item_id).get_icon(false);
            rows[i].name = {Text::A11M, Text::LEFT, Text::BLACK, item_name(listing.item_id), 260, false};
            rows[i].details = {Text::A11M, Text::LEFT, Text::BLACK,
                listing.seller + "  |  x" + std::to_string(listing.quantity) + "  |  " +
                std::to_string(listing.price) + " NX  |  fee " + std::to_string(listing.fee), 385, false};
        }
    }

    void UIMTS::request_page()
    {
        if (CashShop::get().state == CashShop::State::OPEN)
            market::browse(current_page.category, current_page.page, seller);
    }

    void UIMTS::update_page_controls()
    {
        const bool open = CashShop::get().state == CashShop::State::OPEN;
        const bool paged = active_view != SELL;
        const int32_t current = active_view == BROWSE ? current_page.page : local_page;
        int32_t pages = active_view == BROWSE ? current_page.total / 16 + (current_page.total % 16 != 0) :
            static_cast<int32_t>((active_listings().size() + 15) / 16);
        pages = std::clamp(pages, 1, 626);
        buttons[EXIT]->set_active(open);
        buttons[PREVIOUS]->set_active(open && paged && current > 0);
        buttons[NEXT]->set_active(open && paged && current + 1 < pages);
        for (uint16_t i = 0; i < VIEW_COUNT; ++i)
            buttons[VIEW_FIRST + i]->set_active(open);
        for (uint16_t i = 0; i < categories.size(); ++i)
            buttons[CATEGORY_FIRST + i]->set_active(open && active_view == BROWSE);
        for (uint16_t i = 0; i < rows.size(); ++i)
            buttons[ROW_FIRST + i]->set_active(open && market::ACTIONS && paged && !rows[i].name.empty());
        page_label.change_text("Page " + std::to_string(current + 1) + " / " + std::to_string(pages));
    }

    void UIMTS::refresh_action()
    {
        if constexpr (!market::ACTIONS) return;
        const bool open = CashShop::get().state == CashShop::State::OPEN;
        auto& action = static_cast<PanelButton&>(*buttons[ACTION]);
        action.set_active(open);
        buttons[SELLER]->set_active(open && active_view == BROWSE);
        std::string line;
        bool problem = false;
        if (active_view == SELL)
        {
            const auto item = bag.selected();
            const auto why = item ? sell_problem() : std::string();
            problem = !why.empty();
            line = !item ? "Pick an item from your bag to sell." : problem ? why :
                stack_name(item->id, bag.tab() == InventoryType::EQUIP ? 1 : item->count) + " - listing costs 5000 mesos.";
            action.set_enabled(open && !pending && item && !problem);
        }
        else if (const auto* l = selected_listing())
        {
            const auto name = stack_name(l->item_id, l->quantity);
            const int64_t total = static_cast<int64_t>(l->price) + l->fee;
            problem = active_view == BROWSE && nx < total;
            if (active_view == BROWSE)
                line = problem ? "Not enough NX Prepaid: " + std::to_string(total) + " NX needed." :
                    name + " from " + l->seller + ": " + std::to_string(total) + " NX (price " + std::to_string(l->price) +
                    " + fee " + std::to_string(l->fee) + ")";
            else
                line = active_view == TRANSFERS ? name + " - claim it to your bag." :
                    name + " - listed for " + std::to_string(l->price) + " NX.";
            action.set_enabled(open && !pending && !problem);
        }
        else
        {
            action.set_enabled(false);
        }
        if (selection_line.get_text() != line) selection_line.change_text(line);
        selection_line.change_color(problem ? Text::DARKRED : Text::BLACK);
    }

    void UIMTS::show_view(uint8_t next)
    {
        active_view = next;
        local_page = 0;
        for (size_t i = 0; i < views.size(); ++i)
            views[i].change_color(i == active_view ? Text::YELLOW : Text::WHITE);
        if constexpr (market::ACTIONS)
            static_cast<PanelButton&>(*buttons[ACTION]).set_label(action_names[next]);
        if (next == SELL)
        {
            tabs.select(0);
            bag.set_tab(SELL_TABS[0]);
        }
        rebuild_rows();
    }

    const std::vector<MTSListing>& UIMTS::active_listings() const
    {
        if (active_view == TRANSFERS) return transfers;
        if (active_view == SALES) return sales;
        return current_page.listings;
    }

    const MTSListing* UIMTS::selected_listing() const
    {
        if (selected < 0 || active_view == SELL) return nullptr;
        const auto& listings = active_listings();
        const size_t index = (active_view == BROWSE ? 0 : static_cast<size_t>(local_page) * rows.size()) + selected;
        return index < listings.size() ? &listings[index] : nullptr;
    }

    std::string UIMTS::sell_problem() const
    {
        const auto item = bag.selected();
        if (item && listed.count({bag.tab(), item->slot}))
            return "Already listed. Your bag updates when you leave the Maple Trading System.";
        if (inventory.get_meso() - static_cast<int64_t>(market::LISTING_FEE) * listed.size() < market::LISTING_FEE)
            return "Listing an item costs 5000 mesos.";
        return {};
    }

    void UIMTS::act()
    {
        using Fields = std::vector<UICashShopDialog::Field>;
        if (pending) return;
        if (active_view == SELL)
        {
            const auto item = bag.selected();
            if (!item || !sell_problem().empty()) return;
            const auto tab = bag.tab();
            const int16_t slot = item->slot;
            const int32_t item_id = item->id, quantity = tab == InventoryType::EQUIP ? 1 : item->count;
            UI::get().emplace<UICashShopDialog>("List for Sale", stack_name(item_id, quantity) +
                ". Listing costs 5000 mesos. Buyers pay your price plus 100 NX and 10%; you receive the price in NX Prepaid when it sells.",
                Fields{{"Price in NX (at least 110)", 10, Textfield::BrowserInput::Number}}, false,
                [this, tab, slot, item_id, quantity](const std::vector<std::string>& fields, int32_t) {
                    const auto price = fields.empty() ? 0 : parse_price(fields[0]);
                    if (!price || pending) return false;
                    listing = {tab, slot};
                    return sent(market::list(tab, slot, item_id, quantity, price));
                });
            return;
        }
        const auto* selected_one = selected_listing();
        if (!selected_one) return;
        const auto l = *selected_one;
        const auto name = stack_name(l.item_id, l.quantity);
        listing = {InventoryType::NONE, 0};
        if (active_view == TRANSFERS)
        {
            sent(market::claim(l.id, l.item_id));
        }
        else if (active_view == BROWSE)
        {
            UI::get().emplace<UICashShopDialog>("Buy Listing", "Buy " + name + " from " + l.seller + " for " +
                std::to_string(static_cast<int64_t>(l.price) + l.fee) + " NX Prepaid (price " + std::to_string(l.price) +
                " + fee " + std::to_string(l.fee) + ")? Claim it from Transfers afterwards.", Fields{}, false,
                [this, l](const std::vector<std::string>&, int32_t) { return !pending && sent(market::buy(l.id, l.price)); });
        }
        else
        {
            UI::get().emplace<UICashShopDialog>("Cancel Listing", "Withdraw " + name +
                " from sale? It moves to Transfers, where you can claim it.", Fields{}, false,
                [this, l](const std::vector<std::string>&, int32_t) { return !pending && sent(market::cancel(l.id)); });
        }
    }

    void UIMTS::search_seller()
    {
        UI::get().emplace<UICashShopDialog>("Search by Seller",
            "Show listings whose seller name contains this text. Leave it empty to show every seller.",
            std::vector<UICashShopDialog::Field>{{"Seller name", market::MAX_SELLER}}, false,
            [this](const std::vector<std::string>& fields, int32_t) {
                seller = fields.empty() ? "" : string_format::trim(fields[0]);
                seller_label.change_text(seller.empty() ? "" : "Seller: " + seller);
                current_page.page = 0;
                request_page();
                return true;
            });
    }

    bool UIMTS::sent(uint64_t request)
    {
        if (request) pending = request;
        return request != 0;
    }

    Button::State UIMTS::button_pressed(uint16_t id)
    {
        if (id == ACTION || id == SELLER)
        {
            if (id == ACTION) act();
            else search_seller();
            return Button::NORMAL;
        }
        if (id >= ROW_FIRST && id < ROW_FIRST + rows.size())
        {
            selected = selected == id - ROW_FIRST ? -1 : id - ROW_FIRST;
            return Button::NORMAL;
        }
        if (id == EXIT)
        {
            CashShop::get().leave();
        }
        else if (id == PREVIOUS || id == NEXT)
        {
            if (active_view == BROWSE)
            {
                current_page.page += id == NEXT ? 1 : -1;
                request_page();
            }
            else
            {
                local_page += id == NEXT ? 1 : -1;
            }
        }
        else if (id >= VIEW_FIRST && id < VIEW_FIRST + VIEW_COUNT)
        {
            show_view(static_cast<uint8_t>(id - VIEW_FIRST));
        }
        else if (id >= CATEGORY_FIRST && id < CATEGORY_FIRST + categories.size())
        {
            show_view(BROWSE);
            current_page.category = id - CATEGORY_FIRST;
            current_page.page = 0;
            request_page();
        }
        rebuild_rows();
        update_page_controls();
        return Button::NORMAL;
    }
}

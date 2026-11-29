#include "UIMTS.h"
#include "ShopLayout.h"
#include "UICashShopDialog.h"

#include "../UI.h"
#include "../Components/AreaButton.h"
#include "../Components/MapleButton.h"
#include "../Components/PanelShell.h"
#include "../Components/TextFit.h"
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
        using Rect = Rectangle<int16_t>;

        const char* category_names[] = {"All", "Equipment", "Use", "Setup", "Etc", "Cash"};
        const char* view_names[] = {"Browse", "Transfers", "Sales", "Cart", "Sell"};
        // The server refuses cash items, so the Sell view offers the other bag tabs.
        constexpr InventoryType::Id SELL_TABS[] = {InventoryType::EQUIP, InventoryType::USE, InventoryType::SETUP,
            InventoryType::ETC};
        constexpr uint16_t VIEW_COUNT = market::ACTIONS ? 5 : 3;
        constexpr Color ROW_SELECTED{0xF6C94480u};

        // Window regions measured from ITC.img/Base/backgrnd. Everything but the currencies and EXIT sits in its
        // right panel (blue interior x 274-779, y 33-492); the left column boxes stay plain artwork.
        constexpr int16_t PANEL_L = 278, PANEL_R = 776;
        constexpr Rect TITLE{282, 774, 17, 32};
        constexpr int16_t VIEW_T = 37, CATEGORY_T = 62, TAB_H = 22;
        // ITC.img/Sell/backgrnd ("For Sale" list): 16 rows of 20 px with column dividers.
        constexpr Point<int16_t> LIST{273, ShopLayout::mts_row_y(0)};
        constexpr Rect HEADINGS{PANEL_L, PANEL_R, 84, LIST.y()};
        constexpr Rect SELL_AREA{PANEL_L, PANEL_R, CATEGORY_T, ShopLayout::mts_row_y(16)};
        constexpr Rect SELECTION{PANEL_L, PANEL_R, 425, 444};
        constexpr Rect SELLER_TEXT{492, 598, 458, 475};
        constexpr Rect PAGE_TEXT{642, 742, 458, 475};
        // Value areas right of the NX, MAPLE POINT and MESOS captions.
        constexpr Rect BALANCES[] = {{340, 452, 530, 546}, {340, 452, 551, 567}, {340, 452, 572, 588}};
        // The blank recess between the currency fields and EXIT.
        constexpr Rect STATUS{480, 626, 531, 589};

        // Row columns between the list's dividers. Names shorten with "..."; amounts shrink so no digit is lost.
        struct Column { int16_t l, r; Text::Alignment align; const char* heading; bool amount; };
        constexpr Column COLUMNS[] = {{300, 562, Text::LEFT, "Item", false}, {568, 645, Text::LEFT, "Seller", false},
            {651, 712, Text::RIGHT, "Price", true}, {718, 773, Text::RIGHT, "Fee", true}};

        // An ITC.img button: its node, window position and size, and the cell its touch padding may fill.
        struct Art { const char* node; Point<int16_t> lt, size; Rect cell; };
        constexpr Art EXIT_ART{"BtExit", {633, 539}, {78, 46}, {632, 798, 527, 598}};
        constexpr Art PREVIOUS_ART{"Sell/down", {630, 461}, {9, 11}, {602, 640, 446, 491}};
        constexpr Art NEXT_ART{"Sell/up", {746, 461}, {9, 11}, {744, 778, 446, 491}};
        constexpr Art SELLER_ART{"BtSearch", {368, 458}, {34, 17}, {366, 404, 446, 491}};
        // The skin has no cart buttons, so Add to Cart and Remove draw a panel button right of SEARCH.
        constexpr Art CART_ART{nullptr, {408, 457}, {80, 19}, {406, 490, 446, 491}};
        // Per view. The skin has no Claim button, so Transfers draws a panel button in that place.
        constexpr Rect ACTION_CELL{PANEL_L, 364, 446, 491};
        constexpr Art ACTION_ART[] = {{"MyPage/BtBuy", {282, 458}, {34, 17}, ACTION_CELL},
            {nullptr, {282, 457}, {80, 19}, ACTION_CELL}, {"Sell/BtCancel", {282, 458}, {80, 17}, ACTION_CELL},
            {"MyPage/BtBuy", {282, 458}, {34, 17}, ACTION_CELL}, {"BtSell", {282, 458}, {33, 17}, ACTION_CELL}};

        // An Art button; art without a node draws a panel button with label.
        std::unique_ptr<Button> art_button(const Art& art, const char* label = "Claim")
        {
            if (!art.node)
            {
                auto button = std::make_unique<PanelButton>(PanelButton::BUTTON, label);
                button->set_area({art.lt, art.lt + art.size});
                return button;
            }
            return std::make_unique<MapleButton>(CashShop::get().mts_skin().resolve(art.node), art.lt, art.size);
        }

        // One of count equal cells across the panel, from top down height.
        Rect tab_cell(size_t index, size_t count, int16_t top, int16_t height = TAB_H)
        {
            const int16_t width = static_cast<int16_t>((PANEL_R - PANEL_L) / count);
            const int16_t left = static_cast<int16_t>(PANEL_L + index * width);
            return {left, static_cast<int16_t>(left + width - 1), top, static_cast<int16_t>(top + height)};
        }

        // A tab hitbox inset by 1 px, so neighbours never touch.
        std::unique_ptr<Button> tab_button(const Rect& cell)
        {
            return std::make_unique<AreaButton>(Point<int16_t>(cell.l() + 1, cell.t()), Point<int16_t>(cell.width() - 2, cell.height()));
        }

        Rect row_area(size_t index)
        {
            const auto top = ShopLayout::mts_row_y(index);
            return {static_cast<int16_t>(LIST.x() + 4), static_cast<int16_t>(LIST.x() + 503), top, static_cast<int16_t>(top + 19)};
        }

        Rect at(Point<int16_t> position, const Rect& rect) { return {rect.getlt() + position, rect.getrb() + position}; }

        // Disables, or restores a disabled button to NORMAL, keeping hover and press states.
        void enable(Button& button, bool enabled)
        {
            if (!enabled) button.set_state(Button::DISABLED);
            else if (button.get_state() == Button::DISABLED) button.set_state(Button::NORMAL);
        }

        std::string grouped(int64_t amount)
        {
            auto text = std::to_string(amount);
            string_format::split_number(text);
            return text;
        }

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
          list(CashShop::get().mts_skin()["Sell"]["backgrnd"]),
          page_label(Text::A11M, Text::CENTER, Text::WHITE),
          status(Text::A11M, Text::LEFT, Text::BLACK, "", static_cast<uint16_t>(STATUS.width())),
          selection_line(Text::A11M, Text::LEFT, Text::BLACK),
          seller_label(Text::A11M, Text::LEFT, Text::WHITE),
          bag(in_inventory), tabs({"Equip", "Use", "Setup", "Etc"})
    {
        set_type(TYPE);
        dimension = {ShopLayout::WIDTH, ShopLayout::HEIGHT};
        buttons[EXIT] = art_button(EXIT_ART);
        buttons[PREVIOUS] = art_button(PREVIOUS_ART);
        buttons[NEXT] = art_button(NEXT_ART);
        for (uint16_t i = 0; i < VIEW_COUNT; ++i)
        {
            buttons[VIEW_FIRST + i] = tab_button(tab_cell(i, VIEW_COUNT, VIEW_T));
            views[i] = {Text::A11M, Text::CENTER, i == 0 ? Text::YELLOW : Text::WHITE, view_names[i]};
        }
        for (uint16_t i = 0; i < categories.size(); ++i)
        {
            buttons[CATEGORY_FIRST + i] = tab_button(tab_cell(i, categories.size(), CATEGORY_T));
            categories[i] = {Text::A11M, Text::CENTER, i == 0 ? Text::YELLOW : Text::WHITE, category_names[i]};
        }
        for (uint16_t i = 0; i < rows.size(); ++i)
        {
            const auto row = row_area(i);
            buttons[ROW_FIRST + i] = std::make_unique<AreaButton>(row.getlt(), row.getrb() - row.getlt());
        }
        for (auto& balance : balances)
            balance = {Text::A11M, Text::RIGHT, Text::BLACK};
        if constexpr (market::ACTIONS)
        {
            buttons[SELLER] = art_button(SELLER_ART);
            buttons[CART_ACTION] = art_button(CART_ART, "Add to Cart");
            place_action();
        }
        bag.set_tab(SELL_TABS[0]);
        page_label.change_text("Page 1 / 1");
        update_page_controls();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIMTS::update_screen(int16_t width, int16_t height)
    {
        position = ShopLayout::panel_position(width, height);
        ShopLayout::pad_inside(*buttons.at(EXIT), EXIT_ART.cell);
        ShopLayout::pad_inside(*buttons.at(PREVIOUS), PREVIOUS_ART.cell);
        ShopLayout::pad_inside(*buttons.at(NEXT), NEXT_ART.cell);
        if constexpr (market::ACTIONS)
        {
            ShopLayout::pad_inside(*buttons.at(SELLER), SELLER_ART.cell);
            ShopLayout::pad_inside(*buttons.at(CART_ACTION), CART_ART.cell);
            ShopLayout::pad_inside(*buttons.at(ACTION), ACTION_CELL);
        }
        // Tab touch cells reach into the gaps above, between and below the two strips without meeting.
        for (uint16_t i = 0; i < VIEW_COUNT; ++i)
            ShopLayout::pad_inside(*buttons.at(VIEW_FIRST + i), tab_cell(i, VIEW_COUNT, VIEW_T - 4, TAB_H + 5));
        for (uint16_t i = 0; i < categories.size(); ++i)
            ShopLayout::pad_inside(*buttons.at(CATEGORY_FIRST + i), tab_cell(i, categories.size(), CATEGORY_T - 1, TAB_H + 1));
        bag.set_area(at(position, SELL_AREA));
        tabs.set_area(bag.footer());
    }

    void UIMTS::place_action()
    {
        if constexpr (!market::ACTIONS) return;
        // Each view has its own action art, so the button is replaced rather than relabelled.
        buttons[ACTION] = art_button(ACTION_ART[active_view]);
        ShopLayout::pad_inside(*buttons[ACTION], ACTION_CELL);
        static_cast<PanelButton&>(*buttons[CART_ACTION]).set_label(active_view == CART ? "Remove" : "Add to Cart");
        refresh_action();
    }

    void UIMTS::draw(float alpha) const
    {
        ColorBox(Constants::viewwidth(), Constants::viewheight(), Geometry::BLACK, 1).draw({0, -Constants::VIEWYOFFSET});
        background.draw(position);
        draw_text_in(Text(Text::A11B, Text::LEFT, Text::WHITE, "Maple Trading System"), at(position, TITLE), Text::LEFT);
        for (uint16_t i = 0; i < VIEW_COUNT; ++i)
            draw_text_in(views[i], buttons.at(VIEW_FIRST + i)->bounds(position), Text::CENTER);
        if (active_view == BROWSE)
        {
            for (uint16_t i = 0; i < categories.size(); ++i)
                draw_text_in(categories[i], buttons.at(CATEGORY_FIRST + i)->bounds(position), Text::CENTER);
            draw_text_in(seller_label, at(position, SELLER_TEXT), Text::LEFT);
        }
        if (active_view == SELL)
        {
            bag.draw(bag.header().r());
            tabs.draw();
        }
        else
        {
            for (const auto& column : COLUMNS)
                draw_text_in(Text(Text::A11B, column.align, Text::WHITE, column.heading),
                    at(position, {column.l, column.r, HEADINGS.t(), HEADINGS.b()}), column.align);
            list.draw(position + LIST);
            if (selected >= 0)
                UIStyle::draw_rounded(at(position, row_area(selected)), 0, ROW_SELECTED);
            for (size_t i = 0; i < rows.size(); ++i)
            {
                if (rows[i].cells[0].empty()) continue;
                const auto area = row_area(i), row = at(position, area);
                // Icons shrink to the row height, centred left of the item name; scaling pivots on the draw point.
                const auto& icon = rows[i].icon;
                if (const auto size = icon.get_dimensions(); size.x() > 0 && size.y() > 0)
                {
                    const float scale = std::min(1.0f, (row.height() - 1) / static_cast<float>(std::max(size.x(), size.y())));
                    const auto origin = icon.get_origin();
                    icon.draw({Point<int16_t>(static_cast<int16_t>(row.l() + 11 + (origin.x() - size.x() / 2.0f) * scale),
                        static_cast<int16_t>(row.get_vertical().center() + (origin.y() - size.y() / 2.0f) * scale)), scale, scale});
                }
                for (size_t c = 0; c < std::size(COLUMNS); ++c)
                {
                    const auto& cell = rows[i].cells[c];
                    const auto box = at(position, {COLUMNS[c].l, COLUMNS[c].r, area.t(), area.b()});
                    draw_text_scaled_in(cell, box, Color::WHITE, std::min(1.0f, text_fit_scale(cell, box)), COLUMNS[c].align);
                }
            }
            draw_text_in(page_label, at(position, PAGE_TEXT), Text::CENTER);
        }
        if (!selection_line.empty())
        {
            const auto card = at(position, SELECTION);
            UIStyle::draw_rounded(card, 0, UIStyle::CARD);
            draw_text_in(selection_line, {static_cast<int16_t>(card.l() + 6), static_cast<int16_t>(card.r() - 6), card.t(), card.b()}, Text::LEFT);
        }
        for (size_t i = 0; i < balances.size(); ++i)
            draw_text_in(balances[i], at(position, BALANCES[i]), Text::RIGHT);
        status.draw(position + STATUS.getlt());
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
        status.change_color(!refusal.empty() && message == refusal ? Text::RED : Text::BLACK);
        if (const auto mesos = grouped(inventory.get_meso()); balances[2].get_text() != mesos) balances[2].change_text(mesos);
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

    void UIMTS::set_cart(std::vector<MTSListing> listings)
    {
        cart = std::move(listings);
        if (active_view == CART) rebuild_rows();
    }

    void UIMTS::set_wallet(int32_t nx_prepaid, int32_t maple_points)
    {
        nx = nx_prepaid;
        balances[0].change_text(grouped(nx_prepaid));
        balances[1].change_text(grouped(maple_points));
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
            const std::string values[] = {stack_name(listing.item_id, listing.quantity), listing.seller,
                grouped(listing.price), grouped(listing.fee)};
            for (size_t c = 0; c < std::size(COLUMNS); ++c)
            {
                rows[i].cells[c] = {Text::A11M, COLUMNS[c].align, Text::WHITE, values[c], 0, false};
                if (!COLUMNS[c].amount) fit_text(rows[i].cells[c], static_cast<int16_t>(COLUMNS[c].r - COLUMNS[c].l));
            }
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
            buttons[ROW_FIRST + i]->set_active(open && market::ACTIONS && paged && !rows[i].cells[0].empty());
        page_label.change_text("Page " + std::to_string(current + 1) + " / " + std::to_string(pages));
    }

    void UIMTS::refresh_action()
    {
        if constexpr (!market::ACTIONS) return;
        const bool open = CashShop::get().state == CashShop::State::OPEN;
        auto& action = *buttons[ACTION];
        action.set_active(open);
        buttons[SELLER]->set_active(open && active_view == BROWSE);
        auto& cart_action = *buttons[CART_ACTION];
        cart_action.set_active(open && (active_view == BROWSE || active_view == CART));
        const auto* picked = selected_listing();
        enable(cart_action, open && !pending && picked && (active_view == CART || cartable(*picked)));
        std::string line;
        bool problem = false;
        if (active_view == SELL)
        {
            const auto item = bag.selected();
            const auto why = item ? sell_problem() : std::string();
            problem = !why.empty();
            line = !item ? "Pick an item from your bag to sell." : problem ? why :
                stack_name(item->id, bag.tab() == InventoryType::EQUIP ? 1 : item->count) + " - listing costs 5000 mesos.";
            enable(action, open && !pending && item && !problem);
        }
        else if (const auto* l = selected_listing())
        {
            const auto name = stack_name(l->item_id, l->quantity);
            const int64_t total = static_cast<int64_t>(l->price) + l->fee;
            const bool buying = active_view == BROWSE || active_view == CART;
            problem = buying && nx < total;
            if (buying)
                line = problem ? "Not enough NX Prepaid: " + std::to_string(total) + " NX needed." :
                    name + " from " + l->seller + ": " + std::to_string(total) + " NX (price " + std::to_string(l->price) +
                    " + fee " + std::to_string(l->fee) + ")";
            else
                line = active_view == TRANSFERS ? name + " - claim it to your bag." :
                    name + " - listed for " + std::to_string(l->price) + " NX.";
            enable(action, open && !pending && !problem);
        }
        else
        {
            enable(action, false);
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
        if (next == SELL)
        {
            tabs.select(0);
            bag.set_tab(SELL_TABS[0]);
        }
        rebuild_rows();
        place_action();
    }

    const std::vector<MTSListing>& UIMTS::active_listings() const
    {
        if (active_view == TRANSFERS) return transfers;
        if (active_view == SALES) return sales;
        if (active_view == CART) return cart;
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
        else if (active_view == BROWSE || active_view == CART)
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

    void UIMTS::toggle_cart()
    {
        const auto* l = pending ? nullptr : selected_listing();
        if (!l || (active_view != CART && (active_view != BROWSE || !cartable(*l)))) return;
        listing = {InventoryType::NONE, 0};
        sent(active_view == CART ? market::remove_from_cart(l->id) : market::add_to_cart(l->id));
    }

    bool UIMTS::cartable(const MTSListing& l) const
    {
        const auto same = [&](const MTSListing& other) { return other.id == l.id; };
        return std::none_of(sales.begin(), sales.end(), same) && std::none_of(cart.begin(), cart.end(), same);
    }

    void UIMTS::search_seller()
    {
        UI::get().emplace<UICashShopDialog>("Search by Seller",
            "Show listings whose seller name contains this text. Leave it empty to show every seller.",
            std::vector<UICashShopDialog::Field>{{"Seller name", market::MAX_SELLER}}, false,
            [this](const std::vector<std::string>& fields, int32_t) {
                seller = fields.empty() ? "" : string_format::trim(fields[0]);
                seller_label.change_text(seller.empty() ? "" : "Seller: " + seller);
                fit_text(seller_label, SELLER_TEXT.width());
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
        if (id == ACTION || id == SELLER || id == CART_ACTION)
        {
            if (id == ACTION) act();
            else if (id == SELLER) search_seller();
            else toggle_cart();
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

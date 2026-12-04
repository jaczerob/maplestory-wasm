#include "UIPlayerShop.h"
#include "UINotice.h"

#include "../UI.h"
#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
#include "../../Constants.h"
#include "../../Net/Messaging.h"

#include <algorithm>
#include <chrono>
#include <limits>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double PAD = 12;
        constexpr double GAP = 4;
        constexpr double LABEL = 20;
        // Visitor avatar band, and the listing height it must leave.
        constexpr double PORTRAIT = 72;
        constexpr double MIN_LISTINGS = 68;

        int64_t now_ms()
        {
            using namespace std::chrono;
            return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        }

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::vector<std::string> labels() { return {ITEM_TAB_LABELS.begin(), ITEM_TAB_LABELS.end()}; }

        Optional<UIPlayerShop> window() { return UI::get().get_element<UIPlayerShop>(); }

        std::string noun(bool merchant) { return merchant ? "merchant" : "shop"; }
    }

    UIPlayerShop::UIPlayerShop(const Inventory& in_inventory, player_shop::Room room, bool is_owner)
        : UIPanel(room.title, labels()), inventory(in_inventory), owner(is_owner), tending(is_owner && room.merchant && room.open),
          shown(std::move(room)), bag(in_inventory),
          heading(Text::A12B, Text::LEFT, Text::WHITE), visitors(Text::A11M, Text::LEFT, Text::WHITE),
          note(Text::A12M, Text::RIGHT, Text::WHITE), empty_text(Text::A11M, Text::CENTER, Text::WHITE, "No items listed yet")
    {
        buttons[BT_LIST] = std::make_unique<PanelButton>(PanelButton::BUTTON, "List");
        buttons[BT_OPEN] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Open");
        buttons[BT_BUY] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Buy");
        buttons[BT_EXIT] = std::make_unique<PanelButton>(PanelButton::BUTTON,
            owner && !tending ? (shown.merchant ? "Cancel" : "Close shop") : "Leave", PanelButton::TERTIARY);
        buttons[BT_CHAT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Chat", PanelButton::TERTIARY);
        buttons[BT_VISITORS] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Visitors");
        buttons[BT_CLOSE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Close merchant");
        buttons[BT_SALES] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Sales", PanelButton::TERTIARY);
        buttons[BT_LIST]->set_active(owner && !tending);
        buttons[BT_BUY]->set_active(!owner);
        buttons[BT_VISITORS]->set_active(tending);
        buttons[BT_CLOSE]->set_active(tending);
        buttons[BT_SALES]->set_active(owner);
        load_looks();
        refresh();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIPlayerShop::set_room(player_shop::Room room)
    {
        shown = std::move(room);
        rows_stale = true;
        load_looks();
        layout_content();
        refresh();
    }

    void UIPlayerShop::update()
    {
        UIPanel::update();
        if (rows_stale)
        {
            rows_stale = false;
            std::vector<PanelList::Row> rows;
            for (const auto& listing : shown.listings)
            {
                auto row = PanelList::item(listing.item_id, listing.per_bundle > 1 ? listing.per_bundle : 0,
                    PanelList::mesos(listing.price));
                row.note = listing.bundles > 0 ? std::to_string(listing.bundles) + " left" : "Sold out";
                rows.push_back(std::move(row));
            }
            listings.set_rows(rows);
        }
        bag.update();
        if (prompt)
        {
            prompt = false;
            prompt_listing();
        }
        refresh();
    }

    void UIPlayerShop::load_looks()
    {
        looks.clear();
        for (const auto& visitor : shown.visitors)
            looks.push_back(visitor.look ? std::optional<CharLook>(CharLook(*visitor.look)) : std::nullopt);
    }

    // Button states and texts from the room, the selections and the pending command.
    void UIPlayerShop::refresh()
    {
        const auto button = [this](uint16_t id) -> PanelButton& { return static_cast<PanelButton&>(*buttons.at(id)); };
        const bool setup = owner && !shown.open;
        button(BT_LIST).set_enabled(setup && !pending && bag.selected() && shown.listings.size() < player_shop::MAX_LISTINGS);
        button(BT_OPEN).set_active(setup);
        button(BT_OPEN).set_enabled(!pending);
        const int selected = listings.selected();
        button(BT_BUY).set_enabled(!owner && !pending && selected >= 0 && selected < static_cast<int>(shown.listings.size()) &&
            shown.listings[selected].bundles > 0);
        button(BT_VISITORS).set_enabled(!pending);
        button(BT_CLOSE).set_enabled(!pending);

        const auto open_time = owner ? player_shop::open_time(shown.opened_unix_ms, now_ms()) : std::string();
        auto title = owner ? "Your " + noun(shown.merchant) + (!shown.open ? " - Setting up" :
            open_time.empty() ? " - Open" : " - " + open_time) : shown.owner_name + "'s " + noun(shown.merchant);
        std::string names;
        for (const auto& visitor : shown.visitors) names += (names.empty() ? "" : ", ") + visitor.name;
        auto seated = names.empty() ? "No visitors" : "Visitors: " + names;
        auto text = message.empty() ? state_text() : message;
        if (title == heading_text && seated == visitors_text && text == note_text) return;
        heading_text = std::move(title);
        visitors_text = std::move(seated);
        note_text = std::move(text);
        fit_labels();
    }

    // The labels keep their full text; each draws shortened to its row.
    void UIPlayerShop::fit_labels()
    {
        const std::pair<Text*, const std::string*> fitted[] = {{&heading, &heading_text}, {&visitors, &visitors_text},
            {&note, &note_text}};
        for (const auto& [label, text] : fitted)
        {
            label->change_text(*text);
            fit_text(*label, label == &note ? header_actions().width() : heading_row.width());
        }
    }

    std::string UIPlayerShop::state_text() const
    {
        if (!owner) return "Pick an item to buy.";
        if (shown.open) return "Your " + noun(shown.merchant) + " is open.";
        return shown.listings.empty() ? "List items from your bag, then open." :
            "Open the " + noun(shown.merchant) + " when you are ready.";
    }

    void UIPlayerShop::layout_content()
    {
        const int target = px(TARGET), pad = px(PAD), gap = px(GAP), label = px(LABEL);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        const auto button = [this](uint16_t id) { return static_cast<PanelButton*>(buttons[id].get()); };
        const auto columns = panes({55, 45});
        pane = columns[0];
        bag.set_area(columns[1]);
        PanelButton::place_row(owner && !tending ? std::vector<PanelButton*>{button(BT_LIST), button(BT_CHAT), button(BT_SALES)} :
            owner ? std::vector<PanelButton*>{button(BT_CHAT), button(BT_SALES)} : std::vector<PanelButton*>{button(BT_CHAT)},
            rel(bag.footer()));

        // Heading and visitors over the listings, then the room's actions.
        const auto inner = make_rect(pane.l() + pad, pane.r() - pad, pane.t() + pad, pane.b() - pad);
        heading_row = make_rect(inner.l(), inner.r(), inner.t(), inner.t() + label);
        visitors_row = make_rect(inner.l(), inner.r(), heading_row.b(), heading_row.b() + label);
        const auto footer = make_rect(inner.l(), inner.r(), inner.b() - target, inner.b());
        PanelButton::place_row(tending ? std::vector<PanelButton*>{button(BT_VISITORS), button(BT_CLOSE), button(BT_EXIT)} :
            owner ? std::vector<PanelButton*>{button(BT_OPEN), button(BT_EXIT)} :
            std::vector<PanelButton*>{button(BT_BUY), button(BT_EXIT)}, rel(footer));
        // Visitor avatars stand between the names and the listings while the listings keep a row.
        const bool any_look = std::any_of(looks.begin(), looks.end(), [](const auto& look) { return look.has_value(); });
        const int band = any_look && footer.t() - visitors_row.b() - 3 * gap - px(PORTRAIT) >= px(MIN_LISTINGS) ?
            px(PORTRAIT) : 0;
        portraits = band ? make_rect(inner.l(), inner.r(), visitors_row.b() + gap, visitors_row.b() + gap + band) : Rect();
        listings.set_area(make_rect(inner.l(), inner.r(), (band ? portraits.b() : visitors_row.b()) + gap, footer.t() - gap));
        fit_labels();
    }

    void UIPlayerShop::draw_content(float) const
    {
        draw_text_in(heading, heading_row, Text::LEFT, UIStyle::TEXT);
        draw_text_in(visitors, visitors_row, Text::LEFT, UIStyle::TEXT_MUTED);
        if (!portraits.empty() && !looks.empty())
        {
            const int cell = portraits.width() / static_cast<int>(looks.size());
            for (size_t i = 0; i < looks.size(); ++i)
                if (looks[i])
                    looks[i]->draw({static_cast<int16_t>(portraits.l() + cell * static_cast<int>(i) + cell / 2), portraits.b()},
                        false, Stance::STAND1, Expression::DEFAULT);
        }
        listings.draw();
        if (shown.listings.empty())
            draw_text_in(empty_text, make_rect(pane.l(), pane.r(), portraits.empty() ? visitors_row.b() : portraits.b(),
                buttons.at(BT_EXIT)->bounds(position).t()),
                Text::CENTER, UIStyle::TEXT_MUTED);
        bag.draw(bag.header().r());
        draw_text_in(note, header_actions(), Text::RIGHT, refused ? UIStyle::HP : UIStyle::NAV_TEXT);
    }

    void UIPlayerShop::tab_changed(size_t tab)
    {
        UI::get().clear_tooltip(Tooltip::SHOP);
        bag.set_tab(ITEM_TABS[tab]);
    }

    UIElement::CursorResult UIPlayerShop::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        last_cursor = cursorpos;
        if (listings.cursor(cursorpos, down) || bag.grid().cursor(cursorpos, down))
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};

        const int row = listings.row_at(cursorpos), slot = bag.grid().slot_at(cursorpos);
        if (row >= 0 || slot >= 0)
        {
            const bool listing = row >= 0;
            if (!down)
            {
                UI::get().show_item(Tooltip::SHOP, listing ? shown.listings[row].item_id : bag.items()[slot].id);
                return {Cursor::CANCLICK, true};
            }
            if (const uint64_t press = UI::get().get_cursor_press_id(); press != row_press)
            {
                // A second click on the selection buys or lists on desktop; touch requires the button.
                row_press = press;
                const bool again = listing ? row == listings.selected() : slot == bag.grid().selected();
                if (listing) listings.select(row);
                else bag.grid().select(slot);
                refresh();
                if (again && !Constants::touch_first()) button_pressed(listing ? BT_BUY : BT_LIST);
            }
            return {Cursor::CLICKING, true};
        }
        UI::get().clear_tooltip(Tooltip::SHOP);
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIPlayerShop::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (listings.cursor(cursorpos, down) || bag.grid().cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIPlayerShop::send_scroll(double yoffset)
    {
        if (bag.area().contains(last_cursor)) bag.grid().scroll_wheel(yoffset);
        else if (pane.contains(last_cursor)) listings.scroll_wheel(yoffset);
    }

    Button::State UIPlayerShop::button_pressed(uint16_t id)
    {
        const auto& pressed = buttons.at(id);
        if (!active || !pressed->is_active() || pressed->get_state() == Button::DISABLED) return Button::NORMAL;
        switch (id)
        {
        case BT_LIST:
            start_listing();
            break;
        case BT_OPEN:
            sent(player_shop::open(shown.merchant));
            opening = pending != 0;
            break;
        case BT_BUY:
            start_buy();
            break;
        case BT_EXIT:
            close();
            break;
        case BT_CHAT:
            UI::get().emplace<UIEnterText>("Shop Chat", "Say something to everyone in the " + noun(shown.merchant) + ".",
                [](const std::string& text) { player_shop::say(text); }, player_shop::MAX_CHAT, "Say");
            break;
        case BT_VISITORS:
            sent(player_shop::view_visitors());
            break;
        case BT_CLOSE:
            sent(player_shop::close(true));
            break;
        case BT_SALES:
            UI::get().emplace<UIOk>(player_shop::sales_text(shown), [] {}, shown.merchant ? "Hired Merchant" : "Player Shop");
            break;
        default:
            break;
        }
        refresh();
        // A press that disabled its button keeps it disabled.
        return pressed->get_state() == Button::DISABLED ? Button::DISABLED : Button::NORMAL;
    }

    void UIPlayerShop::start_listing()
    {
        const auto item = bag.selected();
        if (!item) return;
        draft = {*item, bag.tab() == InventoryType::EQUIP, 1, 1, Draft::PER_BUNDLE};
        prompt_listing();
    }

    void UIPlayerShop::prompt_listing()
    {
        const auto answer = [](int32_t value) {
            if (auto shop = window()) shop->listing_value(value);
        };
        const int32_t count = std::min(draft.item.count, player_shop::MAX_COUNT);
        if (draft.step == Draft::PER_BUNDLE && (draft.equipment || count <= 1)) draft.step = Draft::BUNDLES;
        const int32_t most = std::min(draft.item.count / draft.per_bundle, player_shop::MAX_COUNT);
        if (draft.step == Draft::BUNDLES && (draft.equipment || most <= 1)) draft.step = Draft::PRICE;
        switch (draft.step)
        {
        case Draft::PER_BUNDLE:
            UI::get().emplace<UIEnterNumber>("How many items go in each bundle?", answer, 1, count, 1, draft.item.id, "Next");
            break;
        case Draft::BUNDLES:
            UI::get().emplace<UIEnterNumber>("How many bundles would you like to list?", answer, 1, most, most,
                draft.item.id, "Next");
            break;
        case Draft::PRICE:
            UI::get().emplace<UIEnterNumber>("What is the price of each bundle?", answer, 1,
                std::numeric_limits<int32_t>::max(), 1, draft.item.id, "List");
            break;
        default:
            break;
        }
    }

    void UIPlayerShop::listing_value(int32_t value)
    {
        if (!active || !owner || shown.open || pending) draft.step = Draft::DONE;
        switch (draft.step)
        {
        case Draft::PER_BUNDLE:
            draft.per_bundle = value;
            draft.step = Draft::BUNDLES;
            prompt = true;
            break;
        case Draft::BUNDLES:
            draft.bundles = value;
            draft.step = Draft::PRICE;
            prompt = true;
            break;
        case Draft::PRICE:
            draft.step = Draft::DONE;
            sent(player_shop::list_item(bag.tab(), draft.item.slot, draft.item.id, draft.bundles, draft.per_bundle, value,
                shown.merchant));
            break;
        default:
            break;
        }
        refresh();
    }

    void UIPlayerShop::start_buy()
    {
        const int index = listings.selected();
        if (index < 0 || index >= static_cast<int>(shown.listings.size())) return;
        const auto& listing = shown.listings[index];
        const auto at = static_cast<size_t>(index);
        const int32_t item_id = listing.item_id;
        const auto price = PanelList::mesos(listing.price);
        if (listing.bundles > 1)
            UI::get().emplace<UIEnterNumber>("How many bundles would you like to buy? Each costs " + price + ".",
                [at, item_id](int32_t bundles) {
                    if (auto shop = window()) shop->buy(at, item_id, bundles);
                }, 1, std::min(listing.bundles, player_shop::MAX_COUNT), 1, item_id, "Buy");
        else
            UI::get().emplace<UIYesNo>("Buy this for " + price + "?", [at, item_id](bool yes) {
                if (auto shop = window(); shop && yes) shop->buy(at, item_id, 1);
            }, "Buy", "Cancel", shown.merchant ? "Hired Merchant" : "Player Shop");
    }

    void UIPlayerShop::buy(size_t index, int32_t item_id, int32_t bundles)
    {
        if (active && !owner && !pending) sent(player_shop::buy(static_cast<uint32_t>(index), item_id, bundles, shown.merchant));
        refresh();
    }

    void UIPlayerShop::sent(uint64_t request)
    {
        pending = request;
        refused = !request;
        message = request ? "Sending..." : "The shop command could not be sent.";
    }

    void UIPlayerShop::result(uint64_t request, const std::string& text)
    {
        if (!pending || request != pending) return;
        pending = 0;
        refused = !text.empty();
        opening = opening && !refused;
        message = text;
        refresh();
    }

    std::string UIPlayerShop::exit_text(kitty_game_v1_PlayerShopExit exit) const
    {
        if (tending)
            return exit == kitty_game_v1_PlayerShopExit_PLAYER_SHOP_EXIT_LEFT ? "You stepped out of your merchant. It stays open." :
                "You closed your merchant.";
        return player_shop::exit_text(owner, exit, shown.merchant, opening);
    }

    void UIPlayerShop::close()
    {
        const auto kind = noun(shown.merchant);
        if (active && !(owner && !tending ? player_shop::close(shown.merchant) : player_shop::leave(shown.merchant)))
            messaging::show_status(Text::RED, owner ? "The " + kind + " could not be closed." :
                "You cannot leave the " + kind + " right now.");
        hide();
    }

    void UIPlayerShop::hide()
    {
        UI::get().clear_tooltip(Tooltip::SHOP);
        bag.grid().select(-1);
        listings.select(-1);
        pending = 0;
        prompt = false;
        draft.step = Draft::DONE;
        UIPanel::close();
    }
}

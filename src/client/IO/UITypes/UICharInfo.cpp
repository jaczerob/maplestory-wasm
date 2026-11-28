#include "UICharInfo.h"

#include "UICharInfoData.h"

#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../../Constants.h"
#include "../../Character/Job.h"
#include "../../Data/ItemData.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics.
        constexpr double PAD = 8;
        constexpr double GAP = 6;
        constexpr double LINE = 20;
        constexpr double NOTE = 20;
        constexpr double SLOT_MAX = 44;
        constexpr double SLOT_MIN = 28;
        constexpr double FIGURE = 64;
        constexpr int CARD_PERCENT = 38;
        constexpr const char* TABS[] = {"Equipment", "Pets", "Mount", "Wish List", "Book", "Medal"};

        int16_t px(double css) { return Constants::ui_pixels(css); }
        // Button height: 36 CSS px, 44 on touch.
        int16_t button_height() { return px(Constants::touch_first() ? 44 : 36); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::string count_text(size_t count) { return std::to_string(count) + (count == 1 ? " item" : " items"); }

        // Slots of size, gap apart, that fit in a row of width; at least one.
        int columns(int width, int size, int gap) { return std::max(1, (width + gap) / (size + gap)); }
    }

    UICharInfo::UICharInfo(player_info::Profile profile, bool is_self, std::optional<CharLook> char_look)
        : UIPanel(profile.name.empty() ? "Character" : profile.name, {std::begin(TABS), std::end(TABS)}),
          info(std::move(profile)), self(is_self), look(std::move(char_look)), tab_slots(NUM_TABS),
          note(Text::A12M, Text::CENTER, Text::WHITE)
    {
        // Slots keep their item IDs from the start; names and icons arrive in load_art.
        for (const auto& item : info.equips) tab_slots[EQUIPMENT].push_back({static_cast<int32_t>(item.item_id), {}, {}});
        for (const auto& pet : info.pets) tab_slots[PETS].push_back({static_cast<int32_t>(pet.item_id), {}, {}});
        if (info.mount) tab_slots[MOUNT].push_back({static_cast<int32_t>(info.mount->item_id), {}, {}});
        tab_slots[WISH_LIST].resize(info.wish_list.size());
        if (info.book && info.book->cover_card)
            tab_slots[BOOK].push_back({static_cast<int32_t>(info.book->cover_card), {}, {}});
        if (info.medal) tab_slots[MEDAL].push_back({static_cast<int32_t>(info.medal), {}, {}});

        for (const auto id : {BT_FAME_UP, BT_FAME_DOWN})
        {
            auto button = std::make_unique<PanelButton>(PanelButton::ROUND);
            button->set_glyph(id == BT_FAME_UP ? UIIcons::Glyph::PLUS : UIIcons::Glyph::MINUS);
            button->set_active(!self);
            buttons[id] = std::move(button);
        }
        refresh();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UICharInfo::load_art()
    {
        for (size_t i = 0; i < info.wish_list.size(); ++i)
            tab_slots[WISH_LIST][i].item_id = char_info::wish_item(static_cast<int32_t>(info.wish_list[i]));
        for (auto& tab : tab_slots)
            for (auto& slot : tab)
            {
                if (!slot.item_id) continue;
                const auto& data = ItemData::get(slot.item_id);
                slot.icon = data.get_icon(false);
                slot.name = data.get_name();
            }
        // Without the cover's monster the card's item name stands in.
        if (info.book && info.book->cover_card && info.book->cover_mob)
            cover_name = char_info::mob_name(static_cast<int32_t>(*info.book->cover_mob));
        quest_names.clear();
        for (const auto quest : info.medal_quests) quest_names.push_back(char_info::quest_name(static_cast<int32_t>(quest)));
        layout_content();
    }

    void UICharInfo::fame_answered(const std::string& text, bool accepted, int32_t fame)
    {
        if (!pending) return;
        pending = false;
        refused = !accepted;
        message = text;
        if (accepted) info.fame = fame;
        refresh();
    }

    void UICharInfo::mount_changed(uint32_t level, uint32_t exp, uint32_t tiredness)
    {
        if (!info.mount) return;
        info.mount->level = level;
        info.mount->exp = exp;
        info.mount->tiredness = tiredness;
        layout_content();
    }

    void UICharInfo::refresh()
    {
        for (const auto id : {BT_FAME_UP, BT_FAME_DOWN})
            static_cast<PanelButton&>(*buttons.at(id)).set_enabled(!pending);
        note.change_text(message);
        layout_content();
    }

    void UICharInfo::tab_changed(size_t)
    {
        selected = -1;
        layout_content();
    }

    std::vector<std::string> UICharInfo::card_lines() const
    {
        const auto job = Job(static_cast<uint16_t>(info.job_id)).get_name();
        std::vector<std::string> result{"Lv. " + std::to_string(info.level) + (job.empty() ? "" : " " + job)};
        if (!info.guild.empty()) result.push_back("Guild " + info.guild);
        if (!info.alliance.empty()) result.push_back("Alliance " + info.alliance);
        result.push_back("Fame " + std::to_string(info.fame));
        return result;
    }

    const std::vector<UICharInfo::Slot>& UICharInfo::slots(size_t tab) const
    {
        return tab_slots.at(std::min<size_t>(tab, NUM_TABS - 1));
    }

    std::vector<std::string> UICharInfo::lines(size_t tab) const
    {
        const auto& items = slots(tab);
        const auto named = [](const Slot& slot) {
            return slot.name.empty() ? "Item " + std::to_string(slot.item_id) : slot.name;
        };
        const auto pick = [&]() -> std::vector<std::string> {
            std::vector<std::string> result{count_text(items.size())};
            if (selected >= 0 && static_cast<size_t>(selected) < items.size())
            {
                const auto& slot = items[selected];
                const bool cash = tab == EQUIPMENT && info.equips[selected].cash;
                result.push_back(tab == WISH_LIST && !slot.item_id ? "Unknown item" : named(slot) + (cash ? " (Cash)" : ""));
            }
            return result;
        };
        switch (tab)
        {
        case EQUIPMENT:
            return items.empty() ? std::vector<std::string>{"No visible equipment."} : pick();
        case PETS:
        {
            if (info.pets.empty()) return {"No pets are out."};
            std::vector<std::string> result;
            for (size_t i = 0; i < info.pets.size(); ++i)
            {
                const auto& pet = info.pets[i];
                result.push_back((pet.name.empty() ? named(items[i]) : pet.name) + "  Lv. " + std::to_string(pet.level) +
                    "  Closeness " + std::to_string(pet.tameness) + "  Fullness " + std::to_string(pet.fullness));
            }
            return result;
        }
        case MOUNT:
            if (!info.mount) return {"No mount."};
            return {named(items.front()), "Lv. " + std::to_string(info.mount->level) + "  EXP " +
                std::to_string(info.mount->exp) + "  Tiredness " + std::to_string(info.mount->tiredness)};
        case WISH_LIST:
            if (!info.wish_list_available) return {"The wish list is unavailable."};
            return items.empty() ? std::vector<std::string>{"The wish list is empty."} : pick();
        case BOOK:
        {
            if (!info.book) return {"No monster book."};
            const auto& book = *info.book;
            return {"Book level " + std::to_string(book.level), "Normal cards " + std::to_string(book.normal),
                "Special cards " + std::to_string(book.special), "Total cards " + std::to_string(book.total),
                book.cover_card ? "Cover " + (cover_name.empty() ? named(items.front()) : cover_name) : "No cover"};
        }
        default:
        {
            std::vector<std::string> result{info.medal ? named(items.front()) : "No medal equipped."};
            if (info.medal_quests.empty()) result.push_back("No completed medal quests.");
            else result.push_back("Medal quests");
            for (size_t i = 0; i < info.medal_quests.size(); ++i)
                result.push_back(i < quest_names.size() ? quest_names[i] : "Quest " + std::to_string(info.medal_quests[i]));
            return result;
        }
        }
    }

    // The character card at the left over the whole height (preview, lines, and the fame row with - and + for
    // others) and the tab's slots and lines at the right, above the status line. Lines that do not fit end in
    // "+N more".
    void UICharInfo::layout_content()
    {
        const auto area = content();
        const int pad = px(PAD), gap = px(GAP), line = px(LINE);
        card = make_rect(area.l(), area.l() + area.width() * CARD_PERCENT / 100, area.t(), area.b());
        note_area = make_rect(card.r() + gap, area.r(), area.b() - px(NOTE), area.b());
        detail = make_rect(card.r() + gap, area.r(), area.t(), note_area.t() - gap);

        // Card: the fame row at the bottom, the other lines above it, the preview takes the rest.
        const auto texts = card_lines();
        const int row = button_height(), fame_top = card.b() - pad - row;
        place_button(BT_FAME_DOWN, make_rect(card.l() + pad, card.l() + pad + row, fame_top, fame_top + row));
        place_button(BT_FAME_UP, make_rect(card.r() - pad - row, card.r() - pad, fame_top, fame_top + row));
        int top = fame_top - static_cast<int>(texts.size() - 1) * line;
        preview = make_rect(card.l() + pad, card.r() - pad, card.t() + pad, top - gap);
        card_areas.clear();
        card_texts.clear();
        for (size_t i = 0; i < texts.size(); ++i)
        {
            const bool fame = i + 1 == texts.size();
            card_areas.push_back(fame ? make_rect(card.l() + pad + row, card.r() - pad - row, fame_top, fame_top + row) :
                make_rect(card.l() + pad, card.r() - pad, top, top + line));
            card_texts.emplace_back(fame ? Text::A13B : Text::A12M, Text::CENTER, Text::WHITE, texts[i]);
            fit_text(card_texts.back(), card_areas.back().width());
            top += line;
        }

        // Detail: the largest slot size whose grid leaves room for every line (two on a selectable grid, so a
        // selection keeps the slots in place), then the lines.
        const auto inner = make_rect(detail.l() + pad, detail.r() - pad, detail.t() + pad, detail.b() - pad);
        const auto& items = slots(selected_tab());
        auto strings = lines(selected_tab());
        slot_areas.clear();
        int grid_bottom = inner.t();
        if (!items.empty())
        {
            const bool selectable = selected_tab() == EQUIPMENT || selected_tab() == WISH_LIST;
            const int room = inner.height() - (selectable ? 2 : static_cast<int>(strings.size())) * line - gap;
            const int total = static_cast<int>(items.size());
            int size = px(SLOT_MIN);
            for (int candidate = px(SLOT_MAX); candidate > size; --candidate)
            {
                const int per_row = columns(inner.width(), candidate, gap);
                if ((total + per_row - 1) / per_row * (candidate + gap) - gap <= room)
                {
                    size = candidate;
                    break;
                }
            }
            const int per_row = columns(inner.width(), size, gap);
            for (int i = 0; i < total; ++i)
            {
                const int l = inner.l() + i % per_row * (size + gap), t = inner.t() + i / per_row * (size + gap);
                if (t + size > inner.b()) break;
                slot_areas.push_back(make_rect(l, l + size, t, t + size));
                grid_bottom = t + size + gap;
            }
        }
        const int fits = std::max(0, (inner.b() - grid_bottom) / line);
        if (static_cast<int>(strings.size()) > fits && fits > 0)
        {
            const auto hidden = strings.size() - fits + 1;
            strings.resize(fits - 1);
            strings.push_back("+" + std::to_string(hidden) + " more");
        }
        else if (fits == 0)
        {
            strings.clear();
        }
        row_areas.clear();
        row_texts.clear();
        for (size_t i = 0; i < strings.size(); ++i)
        {
            const int t = grid_bottom + static_cast<int>(i) * line;
            row_areas.push_back(make_rect(inner.l(), inner.r(), t, t + line));
            row_texts.emplace_back(Text::A12M, Text::LEFT, Text::WHITE, strings[i]);
            fit_text(row_texts.back(), row_areas.back().width());
        }
    }

    Button::State UICharInfo::button_pressed(uint16_t id)
    {
        if ((id == BT_FAME_UP || id == BT_FAME_DOWN) && !pending && !self)
        {
            pending = player_info::give_fame(info.character_id, id == BT_FAME_UP);
            refused = !pending;
            message = pending ? "Giving fame..." : "Fame could not be sent.";
            refresh();
        }
        return buttons.at(id)->get_state();
    }

    UIElement::CursorResult UICharInfo::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        const auto tab = selected_tab();
        if (tab == EQUIPMENT || tab == WISH_LIST)
            for (size_t i = 0; i < slot_areas.size(); ++i)
            {
                if (!slot_areas[i].contains(cursorpos)) continue;
                if (down && selected != static_cast<int>(i))
                {
                    selected = static_cast<int>(i);
                    layout_content();
                }
                return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
            }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    void UICharInfo::draw_content(float) const
    {
        UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::CARD);
        draw_backdrop(preview);
        if (look && !preview.empty())
            look->draw({preview.get_horizontal().center(), static_cast<int16_t>(std::min<int>(preview.b() - px(PAD),
                (preview.t() + preview.b() + px(FIGURE)) / 2))}, false, Stance::STAND1, Expression::DEFAULT);
        for (size_t i = 0; i < card_texts.size(); ++i)
            draw_text_in(card_texts[i], card_areas[i], Text::CENTER,
                i + 1 == card_texts.size() ? UIStyle::ORANGE : i == 0 ? UIStyle::TEXT : UIStyle::TEXT_MUTED);

        UIStyle::draw_rounded(detail, UIStyle::CARD_RADIUS, UIStyle::CARD);
        const auto& items = slots(selected_tab());
        for (size_t i = 0; i < slot_areas.size(); ++i)
            draw_slot(slot_areas[i], items[i].icon, no_count, static_cast<int>(i) == selected);
        for (size_t i = 0; i < row_texts.size(); ++i) draw_text_in(row_texts[i], row_areas[i], Text::LEFT, UIStyle::TEXT);

        draw_text_in(note, note_area, Text::CENTER, refused ? UIStyle::HP : pending ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
    }
}

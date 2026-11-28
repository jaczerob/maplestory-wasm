//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                          //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <http://www.gnu.org/licenses/>.    //
//////////////////////////////////////////////////////////////////////////////
#include "UICharSelect.h"
#include "../../Net/TypedLogin.h"

#include "UISoftKey.h"
#include "UICharCreation.h"
#include "UILoginNotice.h"
#include "UINotice.h"

#include "../UI.h"
#include "../KeyAction.h"
#include "../Components/AreaButton.h"
#include "../Components/CharList.h"
#include "../Components/PanelShell.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Configuration.h"
#include "../../Audio/Audio.h"
#include "../../Console.h"
#include "../../Character/Job.h"
#include "../../Net/LoginChannels.h"
#include "../../Net/Handlers/LoginHandlers.h"
#include "../../Net/Packets/SelectCharPackets.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cmath>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

#ifndef KITTY_TYPED_GAME
        constexpr const char* AUTO_PIC = "1010";
#endif

        // Colours from the approved mockup beyond the UIStyle tokens.
        constexpr Color JOB{0x9FD0FFFFu};
        constexpr Color LABEL{0x9FB0C6FFu};
        constexpr Color FOOT{0xC8D3E3FFu};
        constexpr Color NOTE{0xFFB08AFFu};
        constexpr Color CELL{0xFFFFFF14u};
        constexpr Color CHIP{0xFFFFFF17u};
        constexpr Color BAR_TRACK{0xFFFFFF33u};
        constexpr Color PILL{0x0A0E16BFu};
        constexpr Color TAG_FILL{0x30241AE0u};
        constexpr Color TAG_EDGE{0x8A6A43FFu};
        constexpr Color TAG_GOLD_EDGE{0xD6A832FFu};
        constexpr Color TAG_GOLD_TEXT{0x3A2A12FFu};
        constexpr Color TAG_NEW_FILL{0x181D25D1u};
        constexpr Color TAG_NEW_EDGE{0xFFFFFF59u};
        constexpr Color SHADOW{0x00000073u};

        // Sizes in units u: characters stand 1.5 times the town's scale; the light beam is 110 u tall.
        constexpr double CHARACTER_SCALE = 1.5, BEAM_HEIGHT = 110, BEAM_ART_HEIGHT = 166;
        constexpr int GHOST_KEY = 0x47485354;

        Rect make_rect(double l, double t, double w, double h)
        {
            return {static_cast<int16_t>(std::lround(l)), static_cast<int16_t>(std::lround(l + w)),
                static_cast<int16_t>(std::lround(t)), static_cast<int16_t>(std::lround(t + h))};
        }

        Rect inset(const Rect& rect, int16_t amount)
        {
            return {static_cast<int16_t>(rect.l() + amount), static_cast<int16_t>(rect.r() - amount),
                static_cast<int16_t>(rect.t() + amount), static_cast<int16_t>(rect.b() - amount)};
        }

        // Draw scale giving text a glyph box of box UI pixels.
        float text_scale(const Text& text, float box)
        {
            const auto font = text.metrics();
            return font.ascent + font.descent > 0 ? box / (font.ascent + font.descent) : 1.0f;
        }

        // The name tag under a character.
        Text tag(const CharEntry& entry)
        {
            return Text(Text::A12B, Text::LEFT, Text::WHITE,
                "Lv. " + std::to_string(entry.stats.stats[Maplestat::LEVEL]) + " " + entry.stats.name);
        }

        std::vector<int32_t> ids(const std::vector<CharEntry>& characters)
        {
            std::vector<int32_t> result;
            for (const auto& entry : characters) result.push_back(entry.cid);
            return result;
        }

        // A rounded tag with a 1 px edge.
        void draw_tag(const Rect& rect, int16_t radius, const Color& fill, const Color& edge)
        {
            UIStyle::draw_rounded(rect, radius, edge);
            UIStyle::draw_rounded(inset(rect, 1), static_cast<int16_t>(std::max(0, radius - 1)), fill);
        }

        // Inside a silhouette inset by inset: a semicircle over a rectangle with corner radius foot at the bottom.
        bool in_ghost(double x, double y, double w, double h, double foot, double inset)
        {
            x -= inset;
            y -= inset;
            w -= 2 * inset;
            h -= 2 * inset;
            foot = std::max(0.0, foot - inset);
            const double head = w / 2;
            if (x < 0 || x > w || y < 0 || y > h) return false;
            if (y < head) return std::hypot(x - head, y - head) <= head;
            const double dx = std::max({foot - x, x - (w - foot), 0.0}), dy = std::max(0.0, y - (h - foot));
            return dx * dx + dy * dy <= foot * foot;
        }

        // The empty slot's silhouette: a 20 % white fill inside a dashed 90 % white edge.
        void draw_ghost(const Rect& rect, double unit)
        {
            const int16_t w = rect.width(), h = rect.height();
            const double foot = 6 * unit, edge = std::max(1.0, 1.6 * unit), dash = 4 * unit, gap = 3 * unit;
            UIStyle::draw_generated(GHOST_KEY, rect, Color::WHITE, [=]() {
                const auto fill = UIStyle::coverage_mask(w, h, [=](double x, double y) {
                    return in_ghost(x, y, w, h, foot, 0);
                });
                const auto border = UIStyle::coverage_mask(w, h, [=](double x, double y) {
                    if (!in_ghost(x, y, w, h, foot, 0) || in_ghost(x, y, w, h, foot, edge)) return false;
                    // Distance along the outline: the arc above, the sides below, the bottom across.
                    const double head = w / 2.0;
                    const double along = y < head ? head * std::atan2(y - head, x - head) + 4 * head :
                        y > h - foot ? x : y;
                    return std::fmod(along, dash + gap) < dash;
                });
                std::vector<uint8_t> rgba(fill.size() * 4, 255);
                for (size_t i = 0; i < fill.size(); ++i)
                    rgba[i * 4 + 3] = static_cast<uint8_t>(std::min(255.0, 0.2 * fill[i] + 0.7 * border[i]));
                return rgba;
            });
        }
    }

    UICharSelect::UICharSelect(std::vector<CharEntry> cs,
                               uint8_t,
                               uint8_t s,
                               int8_t p,
                               std::vector<int32_t> loads,
                               uint8_t ch)
        : pending_pic_action(PicAction::NONE), pending_pic_cid(-1),
          title(Text::A13B, Text::LEFT, Text::WHITE, "Select Character"),
          create(Text::A12B, Text::LEFT, Text::WHITE, "Create"),
          level(Text::A13B, Text::LEFT, Text::WHITE), name(Text::A13B, Text::LEFT, Text::WHITE),
          job(Text::A12B, Text::LEFT, Text::WHITE),
          channel_label(Text::A11B, Text::LEFT, Text::WHITE, "CHANNEL"),
          note(Text::A11B, Text::LEFT, Text::WHITE, "Channel unavailable"),
          rank(Text::A11B, Text::LEFT, Text::WHITE, "", 0, false), remove(Text::A11B, Text::LEFT, Text::WHITE, "Delete..."),
          pill(Text::A11B, Text::LEFT, Text::WHITE)
    {
        for (const char* stat : {"STR", "INT", "DEX", "LUK"})
        {
            stat_names.emplace_back(Text::A11B, Text::LEFT, Text::WHITE, stat);
            stat_values.emplace_back(Text::A11B, Text::LEFT, Text::WHITE);
        }

        buttons[BT_START] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Start", PanelButton::PRIMARY);
        buttons[BT_BACK] = std::make_unique<GlyphButton>(UIIcons::Glyph::CHEVRON_LEFT);
        buttons[BT_DELETE] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());
        buttons[BT_PAGELEFT] = std::make_unique<GlyphButton>(UIIcons::Glyph::CHEVRON_LEFT);
        buttons[BT_PAGERIGHT] = std::make_unique<GlyphButton>(UIIcons::Glyph::CHEVRON_RIGHT);

        selected = Setting<DefaultCharacter>::get().load();
        replace_list(std::move(cs), s, p, std::move(loads), ch);
        update_screen(Constants::viewwidth(), Constants::viewheight());
        active = true;
    }

    void UICharSelect::replace_list(std::vector<CharEntry> list, uint8_t s, int8_t p,
                                    std::vector<int32_t> loads, uint8_t ch)
    {
        const auto before = ids(characters), after = ids(list);
        charlooks.erase(charlooks.begin() + std::min(charlooks.size(), CharList::kept(before, after)), charlooks.end());
        selected = CharList::reselect(before, selected, after);
        characters = std::move(list);
        tags.clear();
        for (const auto& entry : characters)
            tags.push_back(tag(entry));
        chips.clear();
        for (size_t i = 0; i < loads.size(); ++i)
            chips.emplace_back(Text::A11B, Text::LEFT, Text::WHITE, std::to_string(i + 1));
        channel_loads = std::move(loads);
        channel = ch;
        pending_channel.reset();
        channel_refused = false;
        require_pic = p;
        slots = static_cast<uint8_t>(std::max<size_t>(s, characters.size()));
        layout_controls();
        refresh_card();
        select(selected);
    }

    void UICharSelect::load_art()
    {
        art_loaded = true;
        beam = nl::nx::ui["Login.img"]["CharSelect"]["effect"]["1"];
        // After the town is built, as this replaces the login screen's prefetch of it.
        if (selected < characters.size())
            prefetch.start(characters[selected].stats.mapid);
    }

    void UICharSelect::reveal()
    {
        revealed = true;
        UI::get().remove(UIElement::LOGIN);
        UI::get().remove(UIElement::CHARCREATION);
        UI::get().enable();
    }

    void UICharSelect::update()
    {
        UIElement::update();

        // Builds what is missing (all of it on the first update) before the next draw; NX reads block meanwhile.
        town.update();
        while (charlooks.size() < characters.size())
            charlooks.emplace_back(characters[charlooks.size()].look);
        for (size_t i = 0; i < charlooks.size(); ++i)
        {
            charlooks[i].set_stance(i == selected ? Stance::WALK1 : Stance::STAND1);
            charlooks[i].update(Constants::TIMESTEP);
        }
        if (!art_loaded) load_art();
        beam.update();
        prefetch.update();
        if (!revealed) reveal();
    }

    void UICharSelect::update_screen(int16_t width, int16_t height)
    {
        position = {};
        dimension = {width, height};
        layout_controls();
    }

    bool UICharSelect::is_in_range(Point<int16_t>) const
    {
        return true;
    }

    void UICharSelect::layout_controls()
    {
        const auto compute = [this]() {
            layout = CharSelectLayout::compute(Constants::screen_ui(), Constants::usable_ui(), slots, page,
                channel_loads.size(), town.placement().ground);
        };
        compute();
        const size_t pages = std::max<size_t>(1, (slots + layout.per_page - 1) / layout.per_page);
        if (page >= pages)
        {
            page = pages - 1;
            compute();
        }
        const double u = layout.unit;
        const auto U = [u](double units) { return static_cast<int16_t>(std::lround(units * u)); };

        auto& start = static_cast<PanelButton&>(*buttons[BT_START]);
        start.set_area(layout.start);
        start.set_label_box(static_cast<float>(17 * u));
        start.set_enabled(!characters.empty());
        static_cast<GlyphButton&>(*buttons[BT_BACK]).place(layout.back, U(14));
        static_cast<GlyphButton&>(*buttons[BT_PAGELEFT]).place(page > 0 ? layout.page_left : Rect(), U(14));
        static_cast<GlyphButton&>(*buttons[BT_PAGERIGHT]).place(page + 1 < pages ? layout.page_right : Rect(), U(14));

        auto& remove_button = static_cast<AreaButton&>(*buttons[BT_DELETE]);
        remove_button.set_position(layout.remove.getlt());
        remove_button.set_size({layout.remove.width(), layout.remove.height()});
        remove_button.set_active(selected < characters.size());

        // Chips and slots: one area each.
        buttons.erase(buttons.lower_bound(BT_CHANNEL0), buttons.end());
        for (size_t i = 0; i < layout.chips.size(); ++i)
            buttons[BT_CHANNEL0 + i] = std::make_unique<AreaButton>(layout.chips[i].getlt(),
                Point<int16_t>(layout.chips[i].width(), layout.chips[i].height()));
        const int16_t spacing = layout.slots.size() > 1 ? layout.slots[1] - layout.slots[0] : U(80);
        const int16_t half = std::min<int16_t>(U(32), spacing / 2);
        for (size_t i = 0; i < layout.slots.size(); ++i)
            buttons[BT_SLOT0 + i] = std::make_unique<AreaButton>(
                Point<int16_t>(layout.slots[i] - half, layout.ground - U(72)), Point<int16_t>(2 * half, U(92)));
    }

    void UICharSelect::refresh_card()
    {
        if (selected >= characters.size())
        {
            name.change_text("No characters yet");
            level.change_text({});
            job.change_text({});
            rank.change_text({});
            return;
        }
        const StatsEntry& stats = characters[selected].stats;
        level.change_text("Lv. " + std::to_string(stats.stats[Maplestat::LEVEL]));
        name.change_text(stats.name);
        job.change_text(Job(stats.stats[Maplestat::JOB]).get_name());
        rank.change_text(stats.rank.first > 0 ? "Rank #" + std::to_string(stats.rank.first) : "");
        const Maplestat::Id ids[] = {Maplestat::STR, Maplestat::INT, Maplestat::DEX, Maplestat::LUK};
        for (size_t i = 0; i < 4; ++i)
            stat_values[i].change_text(std::to_string(stats.stats[ids[i]]));
    }

    void UICharSelect::select(size_t index)
    {
        if (characters.empty()) return;
        selected = std::min(index, characters.size() - 1);
        const size_t target = selected / layout.per_page;
        if (target != page)
        {
            page = target;
            layout_controls();
        }
        refresh_card();
        if (art_loaded)
            prefetch.start(characters[selected].stats.mapid);
    }

    void UICharSelect::draw(float alpha) const
    {
        if (!art_loaded) return;
        town.draw(alpha);

        for (size_t i = 0; i < layout.slots.size(); ++i)
            draw_slot(first_slot() + i, layout.slots[i], alpha);

        const double u = layout.unit;
        const auto box = [u](double size) { return static_cast<float>(1.2 * size * u); };
        const int16_t shadow = static_cast<int16_t>(std::max(1.0, u));
        TypeRole::draw_box(title, {layout.title.l(), layout.title.r(), static_cast<int16_t>(layout.title.t() + shadow),
            static_cast<int16_t>(layout.title.b() + shadow)}, box(13), Text::LEFT, UIStyle::SHADOW);
        TypeRole::draw_box(title, layout.title, box(13), Text::LEFT);

        draw_card();
        draw_buttons(alpha);

        if (prefetch.get_percent() < 0) return;
        // "Preparing <map> · NN%" on a pill hanging from the top centre.
        const std::string percent = std::to_string(prefetch.get_percent()) + "%";
        Text left(Text::A11B, Text::LEFT, Text::WHITE, "Preparing " + prefetch.get_name(), 0, false);
        Text right(Text::A11B, Text::LEFT, Text::WHITE, percent);
        const float scale = text_scale(left, box(8));
        const double dot = 2.5 * u, gap = 4 * u, pad = 10 * u;
        const double width = (left.width() + right.width()) * scale + 2 * gap + dot + 2 * pad;
        const double l = layout.pill.l() + (layout.pill.width() - width) / 2;
        const Rect pill_rect = make_rect(l, layout.pill.t() - 8 * u, width, layout.pill.height() + 8 * u);
        UIStyle::draw_rounded(pill_rect, static_cast<int16_t>(8 * u), PILL);
        const Rect row(pill_rect.l(), pill_rect.r(), layout.pill.t(), layout.pill.b());
        const Rect left_rect(static_cast<int16_t>(l + pad), row.r(), row.t(), row.b());
        TypeRole::draw_box(left, left_rect, box(8), Text::LEFT);
        const double dot_x = l + pad + left.width() * scale + gap;
        UIStyle::draw_circle(make_rect(dot_x, (row.t() + row.b() - dot) / 2, dot, dot), Color::WHITE);
        TypeRole::draw_box(right, {static_cast<int16_t>(dot_x + dot + gap), row.r(), row.t(), row.b()}, box(8), Text::LEFT);
    }

    void UICharSelect::draw_slot(size_t slot, int16_t x, float alpha) const
    {
        const double u = layout.unit;
        const int16_t ground = layout.ground;
        const float tag_box = static_cast<float>(1.2 * 8.5 * u);
        const auto tag_rect = [&](const Text& text) {
            const double width = text.width() * text_scale(text, tag_box) + 12 * u;
            return make_rect(x - width / 2, ground + 5 * u, width, 13 * u);
        };

        if (slot >= characters.size())
        {
            const Rect ghost = make_rect(x - 21 * u, ground - 62 * u, 42 * u, 62 * u);
            draw_ghost(ghost, u);
            UIIcons::draw_glyph_in(UIIcons::Glyph::PLUS, UIIcons::centered_square(ghost,
                static_cast<int16_t>(18 * u)), Color::WHITE, true);
            const Rect tag = tag_rect(create);
            draw_tag(tag, static_cast<int16_t>(4 * u), TAG_NEW_FILL, TAG_NEW_EDGE);
            TypeRole::draw_box(create, tag, tag_box, Text::CENTER);
            return;
        }

        UIStyle::draw_shadow(make_rect(x - 20 * u, ground - 3.5 * u, 40 * u, 7 * u), SHADOW);
        const float scene = town.placement().transform.scale;
        const bool chosen = slot == selected;
        if (chosen)
        {
            const float beam_scale = static_cast<float>(BEAM_HEIGHT * u / BEAM_ART_HEIGHT);
            const auto size = beam.get_dimensions(), origin = beam.get_origin();
            set_draw_transform({beam_scale, x - (size.x() / 2.0f - origin.x()) * beam_scale,
                ground - (size.y() - origin.y()) * beam_scale});
            beam.draw(DrawArgument(), alpha);
            set_draw_transform();
        }
        if (slot < charlooks.size())
        {
            set_draw_transform({static_cast<float>(CHARACTER_SCALE * scene), static_cast<float>(x),
                static_cast<float>(ground)});
            charlooks[slot].draw(DrawArgument(), alpha);
            set_draw_transform();
        }

        const Rect tag = tag_rect(tags[slot]);
        if (chosen)
            draw_tag(tag, static_cast<int16_t>(4 * u), UIStyle::SELECTED, TAG_GOLD_EDGE);
        else
            draw_tag(tag, static_cast<int16_t>(4 * u), TAG_FILL, TAG_EDGE);
        TypeRole::draw_box(tags[slot], tag, tag_box, Text::CENTER, chosen ? TAG_GOLD_TEXT : Color(Color::WHITE));
    }

    void UICharSelect::draw_card() const
    {
        const double u = layout.unit;
        const auto box = [u](double size) { return static_cast<float>(1.2 * size * u); };
        const auto U = [u](double units) { return static_cast<int16_t>(std::lround(units * u)); };
        UIStyle::draw_rounded(layout.card, U(9), UIStyle::HUD_STRONG);

        TypeRole::draw_box(level, layout.level, box(13), Text::CENTER, UIStyle::SELECTED);
        TypeRole::draw_box(name, layout.name, box(selected < characters.size() ? 16 : 10), Text::CENTER,
            selected < characters.size() ? Color(Color::WHITE) : LABEL);
        TypeRole::draw_box(job, layout.job, box(9), Text::CENTER, JOB);
        if (selected < characters.size())
            for (size_t i = 0; i < layout.stats.size(); ++i)
            {
                const Rect& cell = layout.stats[i];
                UIStyle::draw_rounded(cell, U(3), CELL);
                const Rect text_rect(static_cast<int16_t>(cell.l() + U(5)), static_cast<int16_t>(cell.r() - U(5)),
                    cell.t(), cell.b());
                TypeRole::draw_box(stat_names[i], text_rect, box(8), Text::LEFT, LABEL);
                TypeRole::draw_box(stat_values[i], text_rect, box(8), Text::RIGHT);
            }

        TypeRole::draw_box(channel_label, layout.label, box(7), Text::LEFT, LABEL);
        for (size_t i = 0; i < layout.chips.size(); ++i)
        {
            const Rect& chip = layout.chips[i];
            const bool current = i == channel, waiting = pending_channel && *pending_channel == i;
            const auto state = buttons.count(BT_CHANNEL0 + i) ? buttons.at(BT_CHANNEL0 + i)->get_state() : Button::NORMAL;
            Color fill = current ? UIStyle::STEEL : waiting ? UIStyle::shade(UIStyle::STEEL, -0.35f) : CHIP;
            if (!current && !waiting && state == Button::MOUSEOVER) fill = UIStyle::shade(UIStyle::SLATE, -0.2f);
            UIStyle::draw_rounded(chip, U(4), fill);
            if (waiting)
                UIStyle::draw_outline(chip, U(4), std::max<int16_t>(1, U(1)), UIStyle::STEEL);
            const Rect number(chip.l(), chip.r(), static_cast<int16_t>(chip.t() + U(2)),
                static_cast<int16_t>(chip.b() - U(7)));
            TypeRole::draw_box(chips[i], number, box(8), Text::CENTER,
                waiting ? Color(1.0f, 1.0f, 1.0f, 0.6f) : Color(Color::WHITE));
            const Rect bar(static_cast<int16_t>(chip.l() + U(4)), static_cast<int16_t>(chip.r() - U(4)),
                static_cast<int16_t>(chip.b() - U(6)), static_cast<int16_t>(chip.b() - U(3)));
            const float load = std::clamp(channel_loads[i] / static_cast<float>(FULL_LOAD), 0.0f, 1.0f);
            UIStyle::draw_rounded(bar, static_cast<int16_t>(bar.height() / 2), BAR_TRACK);
            if (load > 0)
                UIStyle::draw_rounded({bar.l(), static_cast<int16_t>(bar.l() + std::max<int>(bar.height(),
                    std::lround(bar.width() * load))), bar.t(), bar.b()}, static_cast<int16_t>(bar.height() / 2), UIStyle::EXP);
        }
        if (channel_refused)
            TypeRole::draw_box(note, layout.note, box(7.5), Text::LEFT, NOTE);

        TypeRole::draw_box(rank, layout.rank, box(7.5), Text::LEFT, FOOT);
        if (selected < characters.size())
        {
            const bool hovered = buttons.at(BT_DELETE)->get_state() == Button::MOUSEOVER;
            TypeRole::draw_box(remove, layout.remove, box(7.5), Text::RIGHT, hovered ? NOTE : FOOT);
        }
    }

    bool UICharSelect::switch_channel(uint8_t ch)
    {
        if (!LoginChannels::get().request(ch)) return false;
        pending_channel = ch;
        channel_refused = false;
        UI::get().disable();
        return true;
    }

    void UICharSelect::channel_rejected()
    {
        pending_channel.reset();
        channel_refused = true;
        UI::get().enable();
    }

    void UICharSelect::doubleclick(Point<int16_t> cursorpos)
    {
        for (size_t i = 0; i < layout.slots.size(); ++i)
        {
            const size_t slot = first_slot() + i;
            const auto found = buttons.find(BT_SLOT0 + i);
            if (slot < characters.size() && found != buttons.end() && found->second->bounds(position).contains(cursorpos))
            {
                select(slot);
                send_selection();
                return;
            }
        }
    }

    void UICharSelect::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (!pressed || escape || characters.empty()) return;
        switch (keycode)
        {
        case KeyAction::LEFT:
            if (selected > 0) select(selected - 1);
            break;
        case KeyAction::RIGHT:
            select(selected + 1);
            break;
        case KeyAction::RETURN:
            send_selection();
            break;
        default:
            break;
        }
    }

    Button::State UICharSelect::button_pressed(uint16_t bid)
    {
        if (bid >= BT_SLOT0)
        {
            const size_t slot = first_slot() + (bid - BT_SLOT0);
            if (slot < characters.size())
                select(slot);
            else if (slot < slots)
            {
#ifdef KITTY_TYPED_GAME
                if (!game::TypedLogin::get().can_create())
                {
                    UI::get().emplace<UILoginNotice>(std::string("Character creation is unavailable."));
                    return Button::NORMAL;
                }
#endif
                active = false;
                UI::get().emplace<UICharcreation>();
            }
            return Button::NORMAL;
        }
        if (bid >= BT_CHANNEL0)
        {
            const auto ch = static_cast<uint8_t>(bid - BT_CHANNEL0);
            if (ch != channel && !pending_channel) switch_channel(ch);
            return Button::NORMAL;
        }

        switch (bid)
        {
        case BT_START:
            send_selection();
            return Button::NORMAL;
        case BT_DELETE:
            confirm_deletion();
            return Button::NORMAL;
        case BT_BACK:
            // The login screen replaces this one; the next character list replaces this element.
            active = false;
            return_to_login();
            return Button::NORMAL;
        case BT_PAGELEFT:
        case BT_PAGERIGHT:
            page = bid == BT_PAGELEFT ? page - 1 : page + 1;
            layout_controls();
            if (first_slot() < characters.size()) select(first_slot());
            return Button::NORMAL;
        default:
            return Button::NORMAL;
        }
    }

    void UICharSelect::dispatch_pic_action(PicAction action, int32_t cid, const std::string& pic, bool auto_submit)
    {
        UI::get().disable();

        if (auto_submit)
        {
            pending_pic_action = action;
            pending_pic_cid = cid;
        }
        else
        {
            clear_pending_pic_request();
        }

        switch (action)
        {
        case PicAction::REGISTER:
#ifdef KITTY_TYPED_GAME
            game::TypedLogin::get().register_code(cid, pic);
#else
            RegisterPicPacket(cid, pic).dispatch();
#endif
            break;
        case PicAction::SELECT:
#ifdef KITTY_TYPED_GAME
            game::TypedLogin::get().select_character(cid, pic);
#else
            SelectCharPicPacket(pic, cid).dispatch();
#endif
            break;
        case PicAction::DELETE_CHARACTER:
#ifdef KITTY_TYPED_GAME
            game::TypedLogin::get().delete_character(cid, pic);
#else
            DeleteCharPacket(pic, cid).dispatch();
#endif
            break;
        case PicAction::NONE:
            clear_pending_pic_request();
            UI::get().enable();
            break;
        }
    }

    void UICharSelect::prompt_pic_entry(PicAction action, int32_t cid)
    {
        clear_pending_pic_request();
        UI::get().emplace<UISoftkey>([this, action, cid](const std::string& pic) {
            dispatch_pic_action(action, cid, pic, false);
        });
    }

    bool UICharSelect::handle_pic_failure(int8_t message, int32_t cid)
    {
        if (pending_pic_action == PicAction::NONE)
        {
            return false;
        }

        if (cid != -1 && pending_pic_cid != cid)
        {
            return false;
        }

        switch (message)
        {
        case UILoginNotice::SECOND_PASSWORD_INCORRECT:
        case UILoginNotice::SECOND_PASSWORD_NOT_DIFFERENT:
            Console::get().print("Auto PIC was rejected. Prompting for manual PIC entry.");
            prompt_pic_entry(pending_pic_action, pending_pic_cid);
            return true;
        default:
            clear_pending_pic_request();
            return false;
        }
    }

    void UICharSelect::clear_pending_pic_request()
    {
        pending_pic_action = PicAction::NONE;
        pending_pic_cid = -1;
    }

    void UICharSelect::send_selection()
    {
        if (selected >= characters.size()) return;

        Setting<DefaultCharacter>::get().save(static_cast<uint8_t>(selected));
        int32_t cid = characters[selected].cid;
        switch (require_pic)
        {
        case 0:
#ifdef KITTY_TYPED_GAME
            prompt_pic_entry(PicAction::REGISTER, cid);
#else
            dispatch_pic_action(PicAction::REGISTER, cid, AUTO_PIC, true);
#endif
            break;
        case 1:
#ifdef KITTY_TYPED_GAME
            prompt_pic_entry(PicAction::SELECT, cid);
#else
            dispatch_pic_action(PicAction::SELECT, cid, AUTO_PIC, true);
#endif
            break;
        case 2:
            clear_pending_pic_request();
            UI::get().disable();
            Sound(Sound::SELECTCHAR).play();
#ifdef KITTY_TYPED_GAME
            game::TypedLogin::get().select_character(cid);
#else
            SelectCharPacket(cid).dispatch();
#endif
            break;
        default:
            Console::get().print("require_pic = " + std::to_string(require_pic));
            break;
        }
    }

    void UICharSelect::confirm_deletion()
    {
        if (selected >= characters.size()) return;
        UI::get().emplace<UIYesNo>("Delete " + characters[selected].stats.name + "? This cannot be undone.",
            [this](bool yes) { if (yes) send_deletion(); }, "Delete", "Cancel", "Delete character");
    }

    void UICharSelect::send_deletion()
    {
        if (selected >= characters.size()) return;
#ifdef KITTY_TYPED_GAME
        if (game::TypedLogin::get().delete_requires_code())
            prompt_pic_entry(PicAction::DELETE_CHARACTER, characters[selected].cid);
        else
            dispatch_pic_action(PicAction::DELETE_CHARACTER, characters[selected].cid, "", false);
#else
        dispatch_pic_action(PicAction::DELETE_CHARACTER, characters[selected].cid, AUTO_PIC, true);
#endif
    }

    void UICharSelect::add_character(CharEntry&& character)
    {
        characters.emplace_back(std::move(character));
        tags.push_back(tag(characters.back()));
        revealed = false;
        slots = static_cast<uint8_t>(std::max<size_t>(slots, characters.size()));
        layout_controls();
        select(characters.size() - 1);
    }

    void UICharSelect::remove_char(int32_t cid)
    {
        const auto found = std::find_if(characters.begin(), characters.end(),
            [cid](const CharEntry& character) { return character.cid == cid; });
        if (found == characters.end()) return;

        const auto index = static_cast<size_t>(found - characters.begin());
        characters.erase(found);
        tags.erase(tags.begin() + index);
        if (index < charlooks.size()) charlooks.erase(charlooks.begin() + index);
        if (index < selected) --selected;
        if (characters.empty())
        {
            selected = 0;
            prefetch.start(-1);
            refresh_card();
        }
        else
            select(selected);
        layout_controls();
    }

    const CharEntry& UICharSelect::get_character(int32_t cid)
    {
        for (const auto& character : characters)
        {
            if (character.cid == cid)
            {
                return character;
            }
        }

        Console::get().print(
            __func__,
            "Warning: Invalid cid (" + std::to_string(cid) + ")"
        );

        static const CharEntry null_entry{ {}, {}, 0 };
        return null_entry;
    }
}

#ifdef KITTY_TYPED_GAME
#include "UIGuild.h"
#include "UIGuildParts.h"

#include "../Components/TextFit.h"
#include "../../Net/Guild.h"
#include "../../Util/Misc.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cstdio>

// The Guild panel's Settings tab: the notice for the leader and jr. masters; the rank titles, the emblem, the capacity
// and Disband for the leader.
namespace jrc
{
    using namespace guild_ui;

    namespace
    {
        constexpr guild::EmblemPart PARTS[] = {guild::EmblemPart::BACKGROUND, guild::EmblemPart::BACKGROUND_COLOR,
            guild::EmblemPart::MARK, guild::EmblemPart::MARK_COLOR};
        // GuildMark.img art is 17 px square.
        constexpr double PREVIEW = 88;

        std::string padded(int32_t id)
        {
            char text[16];
            std::snprintf(text, sizeof(text), "%08d", static_cast<int>(id));
            return text;
        }
    }

    bool UIGuild::section_shown(Section shown) const
    {
        return member && (shown == NOTICE ? guild::may_edit_notice(guild_state()) : guild::may_manage(guild_state()));
    }

    UIGuild::Section UIGuild::section() const
    {
        return guild::may_manage(guild_state()) ? static_cast<Section>(sections.selected()) : NOTICE;
    }

    void UIGuild::show_section(Section shown)
    {
        if (!section_shown(shown) || shown == section()) return;
        release_focus();
        sections.select(shown);
        layout_content();
    }

    Rectangle<int16_t> UIGuild::segment_rect(Section shown) const { return sections.segment_bounds(shown); }

    // Drafts start from the guild as last reported.
    void UIGuild::prefill()
    {
        const auto& guild = guild_state();
        notice_field.set_text(str(guild.notice));
        for (size_t i = 0; i < titles.size(); ++i)
            titles[i].set_text(i < guild.rank_titles_count ? str(guild.rank_titles[i]) : "");
        emblem_draft = guild::step_emblem(guild.emblem, guild::EmblemPart::BACKGROUND, 0);
    }

    void UIGuild::save_titles()
    {
        std::array<std::string, 5> drafts;
        for (size_t i = 0; i < titles.size(); ++i)
        {
            drafts[i] = string_format::trim(titles[i].text());
            // The domain takes 4-12 characters.
            if (drafts[i].size() < 4 || drafts[i].size() > guild::TITLE_LIMIT)
                return refuse("Rank titles are 4 to 12 characters.");
        }
        sent(guild::set_titles(drafts));
    }

    // Loads the preview's art on the main loop when the draft changes.
    void UIGuild::reload_emblem()
    {
        const std::pair<int32_t, int32_t> key{emblem_draft.logo_bg * 100 + emblem_draft.logo_bg_color,
            emblem_draft.logo * 100 + emblem_draft.logo_color};
        if (key == emblem_loaded) return;
        emblem_loaded = key;
        const auto mark = nl::nx::ui["GuildMark.img"];
        emblem_background = Texture(mark["BackGround"][padded(emblem_draft.logo_bg)][std::to_string(emblem_draft.logo_bg_color)]);
        const char* family = guild::mark_family(emblem_draft.logo);
        emblem_mark = family ? Texture(mark["Mark"][family][padded(emblem_draft.logo)][std::to_string(emblem_draft.logo_color)]) :
            Texture();
    }

    void UIGuild::layout_settings()
    {
        const auto area = content();
        const int target = px(TARGET), gap = px(GAP);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        const auto row = [&](int top) { return make_rect(area.l(), area.r(), top, top + target); };
        const auto button = [&](uint16_t id) -> PanelButton& {
            buttons.at(id)->set_active(true);
            return panel_button(buttons.at(id));
        };
        // A row with a field at the left and its button at the right.
        const auto field_row = [&](PanelField& field, uint16_t id, const Rect& line) {
            const int left = position.x() + PanelButton::place_row({&button(id)}, rel(line));
            field.place(make_rect(line.l(), left - gap, line.t(), line.b()), position);
        };

        const bool manage = guild::may_manage(guild_state());
        segment_area = manage ? row(area.t()) : Rect();
        sections.set_area(segment_area);
        const int top = manage ? segment_area.b() + gap : area.t();
        emblem_preview = {};
        for (auto& rect : emblem_rows) rect = {};
        manage_rows[0] = manage_rows[1] = {};

        switch (section())
        {
        case NOTICE:
            field_row(notice_field, BT_SAVE_NOTICE, row(top));
            break;
        case TITLES:
        {
            // Ranks 1-3 in the first row, 4-5 and Save in the second.
            const int third = (area.width() - 2 * gap) / 3;
            const auto cell = [&](size_t index) {
                const int left = area.l() + static_cast<int>(index % 3) * (third + gap);
                const int y = top + static_cast<int>(index / 3) * (target + gap);
                return make_rect(left, left + third, y, y + target);
            };
            for (size_t i = 0; i < titles.size(); ++i) titles[i].place(cell(i), position);
            PanelButton::place_row({&button(BT_SAVE_TITLES)}, rel(cell(titles.size())));
            break;
        }
        case EMBLEM:
        {
            // The preview with Save below it at the left; steppers in two rows of two (background, then mark).
            const int size = px(PREVIEW);
            emblem_preview = make_rect(area.l(), area.l() + size, top, top + size);
            button(BT_SAVE_EMBLEM).set_area(rel(make_rect(area.l(), area.l() + size, emblem_preview.b() + gap,
                emblem_preview.b() + gap + target)));
            const int start = emblem_preview.r() + 2 * gap, half = (area.r() - start - gap) / 2;
            for (size_t part = 0; part < emblem_rows.size(); ++part)
            {
                const int y = top + static_cast<int>(part / 2) * (target + gap);
                const int left = start + static_cast<int>(part % 2) * (half + gap);
                emblem_rows[part] = make_rect(left, left + half, y, y + target);
                button(static_cast<uint16_t>(BT_EMBLEM + 2 * part)).set_area(rel(make_rect(left, left + target, y, y + target)));
                PanelButton::place_row({&button(static_cast<uint16_t>(BT_EMBLEM + 2 * part + 1))}, rel(emblem_rows[part]));
                emblem_labels[part].change_text(guild::emblem_label(emblem_draft, PARTS[part]));
            }
            break;
        }
        case MANAGE:
        {
            const auto& guild = guild_state();
            capacity_line.change_text(guild.capacity < guild::MAX_CAPACITY ?
                "Holds " + std::to_string(guild.capacity) + " members, up to " + std::to_string(guild::MAX_CAPACITY) + "." :
                "Holds " + std::to_string(guild.capacity) + " members, the most a guild can.");
            manage_rows[0] = row(top);
            manage_rows[1] = row(top + target + gap);
            auto& grow = button(BT_GROW);
            grow.set_enabled(guild::may_grow(guild));
            const int text_right = position.x() + PanelButton::place_row({&grow}, rel(manage_rows[0])) - gap;
            PanelButton::place_row({&button(BT_DISBAND)}, rel(manage_rows[1]));
            fit_text(capacity_line, static_cast<int16_t>(text_right - area.l()));
            fit_text(disband_line, static_cast<int16_t>(text_right - area.l()));
            break;
        }
        }
    }

    void UIGuild::draw_settings() const
    {
        if (!segment_area.empty()) sections.draw();
        switch (section())
        {
        case NOTICE:
            notice_field.draw(position);
            break;
        case TITLES:
            for (const auto& field : titles) field.draw(position);
            break;
        case EMBLEM:
        {
            UIStyle::draw_rounded(emblem_preview, UIStyle::SLOT_RADIUS, UIStyle::CARD);
            const float scale = static_cast<float>(emblem_preview.width() - 2 * px(PAD)) / 17;
            const Point<int16_t> at(emblem_preview.l() + px(PAD), emblem_preview.t() + px(PAD));
            for (const auto* art : {&emblem_background, &emblem_mark})
                if (art->is_valid()) art->draw(DrawArgument(at, scale, scale));
            for (size_t part = 0; part < emblem_rows.size(); ++part)
                draw_text_in(emblem_labels[part], emblem_rows[part], Text::CENTER, UIStyle::TEXT);
            break;
        }
        case MANAGE:
            draw_text_in(capacity_line, manage_rows[0], Text::LEFT, UIStyle::TEXT);
            draw_text_in(disband_line, manage_rows[1], Text::LEFT, UIStyle::TEXT_MUTED);
            break;
        }
    }

    UIElement::CursorResult UIGuild::settings_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (!segment_area.empty() && segment_area.contains(cursorpos))
        {
            if (const int segment = sections.segment_at(cursorpos); down && segment >= 0)
                show_section(static_cast<Section>(segment));
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }
}
#endif

#pragma once
#include "../Components/GuildMark.h"
#include "../Components/PanelList.h"
#include "../Components/PanelShell.h"

#include "../../Net/Guild.h"

#include <vector>

namespace jrc
{
    // An NPC's guild ranking board (v83 guild ranks): each guild's place, emblem, name and points, highest first.
    // TypedField opens it from GuildRankingShown; closing it sends nothing.
    class UIGuildRanking : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::GUILDRANKING;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        explicit UIGuildRanking(std::vector<guild::RankedGuild> guilds);

        void update() override;
        void send_scroll(double yoffset) override;

    protected:
        void layout_content() override;
        void draw_content(float alpha) const override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        const std::vector<guild::RankedGuild>& guilds() const { return shown; }
        const PanelList& guild_list() const { return list; }

    private:
        std::vector<guild::RankedGuild> shown;
        std::vector<GuildMark> marks;
        PanelList list;
        bool rows_stale = true;
        Text empty_text;
        Point<int16_t> last_cursor;
    };
}

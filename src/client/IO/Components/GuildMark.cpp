#include "GuildMark.h"

#include "../../Net/Guild.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cstdio>

namespace jrc::guild
{
    // GuildMark.img ids in UI.meta.
    const std::array<MarkFamily, 5> MARK_FAMILIES{{{2000, 2020, "Animal"}, {3000, 3006, "Plant"}, {4000, 4021, "Pattern"},
        {5000, 5035, "Letter"}, {9000, 9026, "Etc"}}};

    const char* mark_family(int32_t logo)
    {
        for (const auto& family : MARK_FAMILIES)
            if (logo >= family.first && logo <= family.last) return family.name;
        return nullptr;
    }
}

namespace jrc
{
    namespace
    {
        std::string padded(int32_t id)
        {
            char text[16];
            std::snprintf(text, sizeof(text), "%08d", static_cast<int>(id));
            return text;
        }
    }

    GuildMark::GuildMark(const kitty_game_v1_GuildEmblem& emblem)
    {
        const auto art = nl::nx::ui["GuildMark.img"];
        background = Texture(art["BackGround"][padded(emblem.logo_bg)][std::to_string(emblem.logo_bg_color)]);
        if (const char* family = guild::mark_family(emblem.logo))
            mark = Texture(art["Mark"][family][padded(emblem.logo)][std::to_string(emblem.logo_color)]);
    }

    bool GuildMark::empty() const { return !background.is_valid() && !mark.is_valid(); }

    void GuildMark::draw(const Rectangle<int16_t>& bounds) const
    {
        const float scale = static_cast<float>(std::min(bounds.width(), bounds.height())) / SIZE;
        if (scale <= 0) return;
        for (const auto* art : {&background, &mark})
            if (art->is_valid()) art->draw(DrawArgument(bounds.getlt(), scale, scale));
    }
}

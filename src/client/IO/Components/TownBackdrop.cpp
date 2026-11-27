#include "TownBackdrop.h"

#include "../../Configuration.h"
#include "../../Constants.h"
#include "../../Graphics/RgbaTexture.h"
#include "../../Util/Misc.h"
#include "../../Util/Randomizer.h"

#include "nlnx/nx.hpp"

#include <cmath>
#include <limits>
#include <optional>

namespace jrc
{
    namespace
    {
        std::optional<size_t> visit;

        // Shown above backgrounds that end below the screen top when no background has an opaque top.
        constexpr Color DEFAULT_SKY{0x7EC8F0FFu};

        // The top-centre pixel of the first background whose top is opaque: the colour above the scene.
        Color sky_color(nl::node backs)
        {
            for (size_t i = 0; nl::node back = backs[std::to_string(i)]; ++i)
            {
                nl::node art = nl::nx::map["Back"][back["bS"] + ".img"][back["ani"].get_bool() ? "ani" : "back"][back["no"]];
                nl::bitmap bitmap = art.data_type() == nl::node::type::bitmap ? art.get_bitmap() : art["0"].get_bitmap();
                const auto* pixels = static_cast<const uint8_t*>(bitmap.data());
                if (!pixels || back["front"].get_bool() || bitmap.width() == 0) continue;
                const uint8_t* bgra = pixels + 4 * (bitmap.width() / 2);
                if (bgra[3] == 255) return Color(bgra[2], bgra[1], bgra[0], uint8_t{255});
            }
            return DEFAULT_SKY;
        }
    }

    size_t TownBackdrop::pick(size_t last, size_t roll)
    {
        const size_t count = TOWNS.size();
        if (last >= count) return roll % count;
        const size_t other = roll % (count - 1);
        return other >= last ? other + 1 : other;
    }

    void TownBackdrop::new_visit()
    {
        visit = pick(Setting<LastTown>::get().load(), Randomizer().next_int<size_t>(std::numeric_limits<uint16_t>::max()));
        Setting<LastTown>::get().save(static_cast<uint8_t>(*visit));
    }

    size_t TownBackdrop::visit_town()
    {
        if (!visit) new_visit();
        return *visit;
    }

    TownBackdrop::Placement TownBackdrop::place(const Town& town, const Rectangle<int16_t>& screen)
    {
        const double width = screen.width(), height = screen.height();
        const double scale = MAP_UNITS * Constants::ui_zoom_for(width, height);
        // Scene y = -VIEWYOFFSET is the screen top, as in the game world.
        const double top = -Constants::VIEWYOFFSET;
        const Point<int16_t> view(static_cast<int16_t>(std::ceil(width / scale)), static_cast<int16_t>(std::ceil(height / scale)));
        const Point<int16_t> offset(static_cast<int16_t>(std::lround(width / scale / 2 - town.camera_x)),
            static_cast<int16_t>(std::lround(top + GROUND * height / scale - town.ground_y)));
        const ScreenTransform transform{static_cast<float>(scale), static_cast<float>(screen.l()),
            static_cast<float>(screen.t() - top * scale)};
        return {transform, view, offset, transform.apply_y(town.ground_y + offset.y())};
    }

    TownBackdrop::TownBackdrop(size_t index) : town(TOWNS[index % TOWNS.size()]), sky(DEFAULT_SKY) {}

    void TownBackdrop::load()
    {
        loaded = true;
        nl::node map = NxHelper::Map::get_map_node_name(town.mapid);
        backgrounds = MapBackgrounds(map["back"]);
        tilesobjs = MapTilesObjs(map);
        sky = sky_color(map["back"]);
    }

    void TownBackdrop::update()
    {
        if (!loaded) load();
        backgrounds.update();
        tilesobjs.update();
    }

    TownBackdrop::Placement TownBackdrop::placement() const
    {
        return place(town, Constants::screen_ui());
    }

    void TownBackdrop::draw(float alpha) const
    {
        draw_solid(Constants::screen_ui(), sky);
        if (!loaded) return;

        const auto scene = placement();
        set_draw_transform(scene.transform);
        backgrounds.drawbackgrounds(scene.offset.x(), scene.offset.y(), alpha, scene.view);
        for (auto id : Layer::IDs)
            tilesobjs.draw(id, scene.offset, alpha);
        backgrounds.drawforegrounds(scene.offset.x(), scene.offset.y(), alpha, scene.view);
        set_draw_transform();
    }
}

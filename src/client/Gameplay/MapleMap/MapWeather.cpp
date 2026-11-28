#include "MapWeather.h"

#include "../../Constants.h"

#include <algorithm>
#include <iterator>

namespace jrc
{
    namespace
    {
        // Pixels a flake may sit beyond the screen edge before it wraps or falls again.
        constexpr double MARGIN = 32;
        // Pixels per client tick.
        constexpr double MIN_FALL = 0.6, MAX_FALL = 1.4, MAX_DRIFT = 0.3;
    }

    MapWeather::MapWeather(const std::vector<Texture>& art)
    {
        std::copy_if(art.begin(), art.end(), std::back_inserter(frames), [](const Texture& t) { return t.is_valid(); });
        if (frames.empty()) return;
        for (size_t i = 0; i < FLAKES; ++i) flakes.push_back(drop(true));
    }

    MapWeather::Flake MapWeather::drop(bool anywhere)
    {
        const auto screen = Constants::screen_ui();
        auto between = [this](double low, double high) { return std::uniform_real_distribution<double>(low, high)(random); };
        return {
            std::uniform_int_distribution<size_t>(0, frames.size() - 1)(random),
            between(screen.l(), screen.r()),
            anywhere ? between(screen.t(), screen.b()) : screen.t() - MARGIN,
            between(MIN_FALL, MAX_FALL),
            between(-MAX_DRIFT, MAX_DRIFT)
        };
    }

    void MapWeather::update()
    {
        const auto screen = Constants::screen_ui();
        const double width = screen.width() + 2 * MARGIN;
        for (auto& flake : flakes)
        {
            flake.y += flake.fall;
            flake.x += flake.drift;
            if (flake.x < screen.l() - MARGIN) flake.x += width;
            else if (flake.x > screen.r() + MARGIN) flake.x -= width;
            if (flake.y > screen.b() + MARGIN) flake = drop(false);
        }
    }

    void MapWeather::draw() const
    {
        for (const auto& flake : flakes)
            frames[flake.frame].draw(Point<int16_t>(static_cast<int16_t>(flake.x), static_cast<int16_t>(flake.y)));
    }
}

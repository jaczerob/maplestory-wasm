#pragma once

#include "../../Graphics/Texture.h"

#include <cstdint>
#include <random>
#include <vector>

namespace jrc
{
    // A cash weather item's sprites (v83 BLOW_WEATHER) falling across the screen until replaced.
    class MapWeather
    {
    public:
        static constexpr size_t FLAKES = 40;

        struct Flake
        {
            size_t frame;
            double x, y, fall, drift;
        };

        MapWeather() = default;
        // Invalid frames are skipped; without a valid one the weather stays inactive.
        explicit MapWeather(const std::vector<Texture>& frames);

        void update();
        void draw() const;

        bool active() const { return !flakes.empty(); }
        const std::vector<Flake>& get_flakes() const { return flakes; }

    private:
        // A fresh flake at a random x, at a random height or just above the screen.
        Flake drop(bool anywhere);

        std::vector<Texture> frames;
        std::vector<Flake> flakes;
        std::minstd_rand random;
    };
}

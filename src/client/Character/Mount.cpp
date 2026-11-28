#include "Mount.h"

#include "../Constants.h"

#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

#include <unordered_set>

namespace jrc
{
    namespace
    {
        nl::node taming_mob(int32_t id) { return nl::nx::character["TamingMob"]["0" + std::to_string(id) + ".img"]; }
    }

    Mount::Mount(int32_t mount, int32_t saddle) : mount_id(mount), saddle_id(saddle)
    {
        const nl::node art = taming_mob(mount);
        const nl::node seat = saddle ? taming_mob(saddle)[std::to_string(mount)] : nl::node();
        for (const Stance::Id id : STANCES)
        {
            const std::string& name = Stance::names[id];
            std::vector<Frame> frames;
            for (uint8_t i = 0; nl::node src = art[name][i]; ++i)
            {
                Frame f{{}, {}, static_cast<uint16_t>(src["delay"].get_integer(100)), false};
                if (f.delay == 0) f.delay = 100;
                add_layers(src, f);
                add_layers(seat[name][i], f);
                frames.push_back(std::move(f));
            }
            if (!frames.empty()) actions.emplace(id, std::move(frames));
        }
    }

    void Mount::add_layers(nl::node src, Frame& f)
    {
        for (nl::node layer : src)
        {
            if (layer.data_type() != nl::node::type::bitmap) continue;
            f.layers.push_back({layer, covers_rider(layer["z"])});
            if (!f.has_navel && layer["map"]["navel"])
            {
                f.navel = layer["map"]["navel"];
                f.has_navel = true;
            }
        }
    }

    void Mount::set_stance(Stance::Id next)
    {
        if (!actions.count(next)) next = Stance::STAND1;
        if (next == stance) return;
        stance = next;
        frame = 0;
        elapsed = 0;
    }

    void Mount::update()
    {
        const auto action = actions.find(stance);
        if (action == actions.end()) return;
        const auto& frames = action->second;
        elapsed += Constants::TIMESTEP;
        while (elapsed >= frames[frame].delay)
        {
            elapsed -= frames[frame].delay;
            frame = (frame + 1) % frames.size();
        }
    }

    Point<int16_t> Mount::seat(Point<int16_t> rider_navel, bool flip) const
    {
        const Frame* f = current();
        return f && f->has_navel ? offset(f->navel, rider_navel, flip) : Point<int16_t>();
    }

    void Mount::draw(bool front, Point<int16_t> feet, bool flip) const
    {
        if (const Frame* f = current())
            for (const auto& layer : f->layers)
                if (layer.front == front) layer.texture.draw({feet, flip});
    }

    const Mount::Frame* Mount::current() const
    {
        const auto action = actions.find(stance);
        return action == actions.end() ? nullptr : &action->second[frame];
    }

    Stance::Id Mount::rider(Stance::Id stance)
    {
        return Stance::is_climbing(stance) ? stance : Stance::SIT;
    }

    bool Mount::covers_rider(const std::string& z)
    {
        static const std::unordered_set<std::string> front{"mobEquipFront", "tamingMobFront", "mobEquipMid",
            "saddleFront", "mobEquipUnderSaddle", "tamingMobMid", "saddleMid", "backSaddleFront"};
        return front.count(z) > 0;
    }

    Point<int16_t> Mount::offset(Point<int16_t> mount_navel, Point<int16_t> rider_navel, bool flip)
    {
        const Point<int16_t> shift = mount_navel - rider_navel;
        return {static_cast<int16_t>(flip ? -shift.x() : shift.x()), shift.y()};
    }
}

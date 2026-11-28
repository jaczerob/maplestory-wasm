#pragma once
#include "Look/Stance.h"

#include "../Graphics/Texture.h"

#include <map>
#include <string>
#include <vector>

namespace jrc
{
    // What an actor rides and transforms into (FieldActor.mount); zero IDs show nothing.
    struct MountLook
    {
        int32_t mount_id = 0, saddle_id = 0, morph_id = 0;

        bool operator==(const MountLook& o) const
        {
            return mount_id == o.mount_id && saddle_id == o.saddle_id && morph_id == o.morph_id;
        }
    };

    // A riding mount's art (Character TamingMob/<mount>.img) and its saddle's (TamingMob/<saddle>.img/<mount>),
    // drawn around the rider. Each frame's layers share one delay and one navel, where the rider's navel goes.
    class Mount
    {
    public:
        Mount() = default;
        Mount(int32_t mount_id, int32_t saddle_id);

        int32_t get_mount_id() const { return mount_id; }
        int32_t get_saddle_id() const { return saddle_id; }
        // False without art, so nothing is drawn and the rider keeps its own pose.
        explicit operator bool() const { return !actions.empty(); }

        // Plays the rider's stance; stances without art play stand1.
        void set_stance(Stance::Id stance);
        void update();
        // The rider's draw shift: its navel moves onto the current frame's navel, if it has one.
        Point<int16_t> seat(Point<int16_t> rider_navel, bool flip) const;
        // Draws the layers behind the rider, or those covering it, anchored at the feet.
        void draw(bool front, Point<int16_t> feet, bool flip) const;

        // Stances with mount art; the rest play stand1.
        static constexpr Stance::Id STANCES[] = {Stance::STAND1, Stance::WALK1, Stance::JUMP, Stance::PRONE,
                                                 Stance::FLY, Stance::LADDER, Stance::ROPE};
        // Rider stance on a mount: climbing keeps its pose, anything else sits.
        static Stance::Id rider(Stance::Id stance);
        // zmap.img layers above characterStart cover the rider; the rest are drawn behind it.
        static bool covers_rider(const std::string& z);
        // Shift that puts the rider's navel on the mount's navel; a flipped draw mirrors it.
        static Point<int16_t> offset(Point<int16_t> mount_navel, Point<int16_t> rider_navel, bool flip);

    private:
        struct Layer
        {
            Texture texture;
            bool front;
        };

        // A frame without a navel leaves the rider in place.
        struct Frame
        {
            std::vector<Layer> layers;
            Point<int16_t> navel;
            uint16_t delay;
            bool has_navel;
        };

        // Adds a frame's bitmaps; the first navel found is the frame's.
        static void add_layers(nl::node src, Frame& f);
        const Frame* current() const;

        std::map<Stance::Id, std::vector<Frame>> actions;
        Stance::Id stance = Stance::STAND1;
        size_t frame = 0;
        uint16_t elapsed = 0;
        int32_t mount_id = 0;
        int32_t saddle_id = 0;
    };
}

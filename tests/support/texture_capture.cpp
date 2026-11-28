#include "render_capture.h"
#include "client/Graphics/Texture.h"

#include <limits>

namespace jrc
{
    // These composition tests observe draw placement without a graphics atlas.
    // Separate button tests link Texture.cpp to cover production source lookup.
    Texture::Texture() {}
    Texture::Texture(nl::node source)
    {
        if (source.data_type() != nl::node::type::bitmap)
            return;
        origin = source["origin"];
        const std::string link = source["source"];
        if (!link.empty())
            source = source.root().resolve(link.substr(link.find('/') + 1));
        bitmap = source.get_bitmap();
        dimensions = {static_cast<int16_t>(bitmap.width()), static_cast<int16_t>(bitmap.height())};
    }
    Texture::~Texture() {}
    void Texture::draw(const DrawArgument& args) const
    {
        if (!bitmap.id()) return;
        const auto bounds = args.get_rectangle(origin, dimensions);
        if (args.has_clip())
        {
            const auto clipped = clip_texture_region(bounds, dimensions, args.get_clip());
            if (clipped.visible)
                test_support::draws.push_back({bitmap, clipped.destination, args.get_color().a(),
                    clipped.source.t(), clipped.source.b(), clipped.source.l(), clipped.source.r()});
            return;
        }
        test_support::draws.push_back({bitmap, test_support::transformed(bounds), args.get_color().a()});
    }
    void Texture::shift(Point<int16_t> amount) { origin -= amount; }
    void Texture::draw_clipped(const DrawArgument& args, Range<int16_t> vertical) const
    {
        const auto rect = args.get_rectangle(origin, dimensions);
        const int16_t top = std::max(rect.t(), vertical.first());
        const int16_t bottom = std::min(rect.b(), vertical.second());
        if (bitmap.id() && top < bottom)
            test_support::draws.push_back({bitmap, {rect.l(), rect.r(), top, bottom}, args.get_color().a(),
                bitmap.height() * (top - rect.t()) / rect.height(), bitmap.height() * (bottom - rect.t()) / rect.height()});
    }
    void Texture::draw_region(const DrawArgument& args, Rectangle<int16_t> source) const
    {
        const int32_t left = source.l(), right = source.r();
        const int32_t top = source.t(), bottom = source.b();
        if (!bitmap.id() || left < 0 || top < 0 || right <= left || bottom <= top ||
            right > bitmap.width() || bottom > bitmap.height()) return;
        const int32_t origin_x = static_cast<int32_t>(origin.x()) - left;
        const int32_t origin_y = static_cast<int32_t>(origin.y()) - top;
        if (origin_x < std::numeric_limits<int16_t>::min() || origin_x > std::numeric_limits<int16_t>::max() ||
            origin_y < std::numeric_limits<int16_t>::min() || origin_y > std::numeric_limits<int16_t>::max())
            return;
        const Point<int16_t> region_origin{static_cast<int16_t>(origin_x), static_cast<int16_t>(origin_y)};
        const Point<int16_t> region_size{static_cast<int16_t>(right - left),
            static_cast<int16_t>(bottom - top)};
        test_support::draws.push_back({bitmap, args.get_rectangle(region_origin, region_size), args.get_color().a(),
            source.t(), source.b(), source.l(), source.r()});
    }
    bool Texture::is_valid() const { return bitmap.id() > 0; }
    int16_t Texture::width() const { return dimensions.x(); }
    int16_t Texture::height() const { return dimensions.y(); }
    Point<int16_t> Texture::get_origin() const { return origin; }
    Point<int16_t> Texture::get_dimensions() const { return dimensions; }
}

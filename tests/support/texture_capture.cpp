#include "render_capture.h"
#include "client/Graphics/Texture.h"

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
        if (bitmap.id())
            test_support::draws.push_back({bitmap, args.get_rectangle(origin, dimensions), args.get_color().a()});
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
    bool Texture::is_valid() const { return bitmap.id() > 0; }
    int16_t Texture::width() const { return dimensions.x(); }
    int16_t Texture::height() const { return dimensions.y(); }
    Point<int16_t> Texture::get_origin() const { return origin; }
    Point<int16_t> Texture::get_dimensions() const { return dimensions; }
}

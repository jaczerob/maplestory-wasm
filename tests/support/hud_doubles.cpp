#include "hud_doubles.h"

#include "client/Audio/Audio.h"
#include "client/Character/Look/CharLook.h"
#include "client/Data/ItemData.h"
#include "client/Data/SkillData.h"
#include "client/Graphics/Geometry.h"
#include "client/Graphics/RgbaTexture.h"
#include "client/Graphics/Sprite.h"
#include "client/Graphics/Text.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIKeyConfig.h"
#include "nlnx/nx.hpp"

#include <algorithm>

namespace nl
{
    // NX nodes resolve to empty nodes; HUD code must tolerate missing artwork.
    node::node(node const& other) : m_data(other.m_data), m_file(other.m_file) {}
    node::operator bool() const { return false; }
    node node::operator[](char const*) const { return {}; }
    node node::operator[](std::string const&) const { return {}; }
    node node::resolve(std::string) const { return {}; }
    namespace nx { node ui; }
}

namespace jrc
{
    void draw_rgba(size_t id, int16_t width, int16_t height, const uint8_t*,
        const Rectangle<int16_t>& rect, const Color& color)
    {
        test_support::rgba_draws.push_back({id, width, height, rect, color});
    }
    // Solid fills record as id 0 with the rectangle's size.
    void draw_solid(const Rectangle<int16_t>& rect, const Color& color)
    {
        test_support::rgba_draws.push_back({0, rect.width(), rect.height(), rect, color});
    }

    // Every texture is a 16x16 placeholder so buttons and icons have bounds.
    Texture::Texture(nl::node) : dimensions(16, 16) {}
    Texture::Texture() {}
    Texture::~Texture() {}
    void Texture::draw(const DrawArgument&) const {}
    void Texture::draw_clipped(const DrawArgument&, Range<int16_t>) const {}
    void Texture::draw_region(const DrawArgument&, Rectangle<int16_t>) const {}
    bool Texture::is_valid() const { return dimensions.x() > 0; }
    int16_t Texture::width() const { return dimensions.x(); }
    int16_t Texture::height() const { return dimensions.y(); }
    Point<int16_t> Texture::get_origin() const { return origin; }
    Point<int16_t> Texture::get_dimensions() const { return dimensions; }

    Text::Layout::Layout() {}
    Text::Text(Font font, Alignment alignment, Color color, Background background,
        const std::string& value, uint16_t maxwidth, bool formatted)
        : font(font), alignment(alignment), color(color), background(background), maxwidth(maxwidth),
          formatted(formatted), text(value) {}
    Text::Text(Font font, Alignment alignment, Color color, const std::string& value,
        uint16_t maxwidth, bool formatted)
        : Text(font, alignment, color, NONE, value, maxwidth, formatted) {}
    Text::Text() : Text(A11M, LEFT, BLACK) {}
    void Text::draw(const DrawArgument& args) const
    {
        test_support::drawn_text.push_back(text);
        test_support::text_positions.push_back(args.getpos());
        test_support::text_scales.push_back(args.get_xscale());
        test_support::text_alignments.push_back(alignment);
    }
    void Text::draw_clipped(const DrawArgument& args, Range<int16_t>) const { draw(args); }
    void Text::change_text(const std::string& value) { text = value; }
    bool Text::empty() const { return text.empty(); }
    int16_t Text::width() const { return static_cast<int16_t>(text.size() * 6); }
    int16_t Text::height() const { return text.empty() ? 0 : 12; }
    const std::string& Text::get_text() const { return text; }
    Text::Alignment Text::get_alignment() const { return alignment; }
    // The double's 12 px glyph box starts at the draw position.
    Text::Metrics Text::metrics() const { return {9, 3, 9}; }

    ColorBox::ColorBox(int16_t w, int16_t h, Geometry::Color c, float o) : width(w), height(h), color(c), opacity(o) {}
    ColorBox::ColorBox() : ColorBox(0, 0, Geometry::BLACK, 0.0f) {}
    void ColorBox::draw(const DrawArgument&) const {}

    Icon::Icon(std::unique_ptr<Type> icon_type, Texture icon_texture, int32_t icon_count)
        : type(std::move(icon_type)), texture(icon_texture), showcount(icon_count > -1), count(icon_count),
          dragged(false) {}
    void Icon::draw(Point<int16_t>) const {}
    void Icon::draw_scaled(Point<int16_t>, float) const {}
    Keyboard::Mapping Icon::get_key_mapping() const { return type->get_key_mapping(); }

    ItemData::ItemData(int32_t id) : itemid(id), price(0), valid(id > 0)
    {
        restores_health = test_support::hp_potions.count(id) > 0;
        restores_mana = test_support::mp_potions.count(id) > 0;
    }
    bool ItemData::is_valid() const { return valid; }
    ItemData::operator bool() const { return valid; }
    const Texture& ItemData::get_icon(bool raw) const { return icons[raw]; }

    SkillData::SkillData(int32_t) : reqweapon{}, masterlevel(0), flags(0), passive(false), invisible(false)
    {
        icons.fill(Texture(nl::node()));
    }
    const Texture& SkillData::get_icon(Icon icon) const { return icons[icon]; }

    void UIKeyConfig::assign_quickslot_mapping(uint8_t key, Keyboard::Mapping mapping)
    {
        test_support::bound_quickslots.emplace_back(key, mapping);
    }

    UI::UI() : state(std::make_unique<UIStateNull>()), cursor_press_id(1), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return test_support::cursor_press_id; }
    bool UI::send_action(KeyType::Id type, int32_t action, bool pressed)
    {
        test_support::sent_actions.emplace_back(type, action, pressed);
        return true;
    }

    void UI::show_skill(Tooltip::Parent, int32_t id, int32_t level, int32_t, int64_t)
    {
        test_support::tooltips.push_back("skill:" + std::to_string(id) + ":" + std::to_string(level));
    }
    void UI::show_item(Tooltip::Parent, int32_t id) { test_support::tooltips.push_back("item:" + std::to_string(id)); }
    void UI::clear_tooltip(Tooltip::Parent) { test_support::tooltips.push_back("clear"); }
    void UI::show_text(Tooltip::Parent, const std::string& text) { test_support::tooltips.push_back("text:" + text); }

    void Sprite::draw(Point<int16_t>, float) const {}
    bool Sprite::update() { return false; }

    void CharLook::draw_head(const DrawArgument&, float) const {}

    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    Animation::Animation() {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name name) : id(name) {}
    void Sound::play() const { test_support::played_sounds.push_back(id); }
}

#include "../Audio/Audio.h"
#include "../Constants.h"
#include "../Graphics/GraphicsGL.h"
#include "../IO/Window.h"

#include <utility>

namespace jrc
{
    namespace
    {
        std::string clipboard;
    }

    Window::Window() = default;
    Window::~Window() = default;

    Error Window::init()
    {
        Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
        return GraphicsGL::get().init();
    }

    void Window::update()
    {
        if (auto complete_fade = std::exchange(fadeprocedure, {}))
            complete_fade();
    }

    void Window::fadeout(float, std::function<void()> complete_fade)
    {
        // Field handlers finish preparing the transition before the callback runs.
        fadeprocedure = std::move(complete_fade);
    }

    bool Window::not_closed() const { return true; }
    void Window::check_events() {}
    void Window::begin() const {}
    void Window::end() const {}
    void Window::setclipboard(const std::string& text) const { clipboard = text; }
    std::string Window::getclipboard() const { return clipboard; }

    void GraphicsGL::clear() {}
    void GraphicsGL::addbitmap(const nl::bitmap&) {}
    void GraphicsGL::set_ui_projection(bool) {}
    void GraphicsGL::draw(const nl::bitmap&, const Rectangle<int16_t>&, const Color&, float) {}
    void GraphicsGL::draw_clipped(const nl::bitmap&, const Rectangle<int16_t>&, const Color&, Range<int16_t>) {}
    void GraphicsGL::draw_region(const nl::bitmap&, const Rectangle<int16_t>&, const Color&, Rectangle<int16_t>) {}
    void GraphicsGL::draw_rgba(size_t, int16_t, int16_t, const uint8_t*, const Rectangle<int16_t>&, const Color&) {}
    void GraphicsGL::drawtext(const DrawArgument&, const std::string&, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*) {}
    void GraphicsGL::drawrectangle(int16_t, int16_t, int16_t, int16_t, float, float, float, float) {}
    void GraphicsGL::drawscreenfill(float, float, float, float) {}
    void GraphicsGL::lock() {}
    void GraphicsGL::unlock() {}

    Sound::Sound() : id(0) {}
    Sound::Sound(Name) : Sound() {}
    Sound::Sound(nl::node) : Sound() {}
    void Sound::play() const {}
    Error Sound::init() { return Error::NONE; }
    void Sound::close() {}
    bool Sound::set_sfxvolume(uint8_t) { return true; }

    Music::Music(const std::string&) {}
    void Music::play() const {}
    Error Music::init() { return Error::NONE; }
    bool Music::set_bgmvolume(uint8_t) { return true; }
}

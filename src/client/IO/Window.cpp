//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                          //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <http://www.gnu.org/licenses/>.    //
//////////////////////////////////////////////////////////////////////////////
#include "Window.h"
#include "InputQueue.h"

#ifdef MS_PLATFORM_WASM
#include <emscripten.h>
#endif

#include "UI.h"

#include "../Console.h"
#include "../Constants.h"
#include "../Configuration.h"
#include "../Graphics/GraphicsGL.h"

#include <cstdlib>

namespace jrc
{
    namespace
    {
        constexpr double DOUBLECLICK_MAX_INTERVAL_SECONDS = 0.35;
        constexpr int16_t DOUBLECLICK_MAX_DISTANCE_PIXELS = 4;
#ifdef MS_PLATFORM_WASM
        InputQueue input_queue;
#endif

        struct DoubleclickState
        {
            double last_left_press_time = -1.0;
            Point<int32_t> last_left_press_position = {};
        };

        DoubleclickState doubleclick_state;

        Point<int16_t> pointer_point(double x, double y)
        {
#ifdef MS_PLATFORM_WASM
            constexpr bool backing_pixels = true;
#else
            constexpr bool backing_pixels = false;
#endif
            auto point = Constants::ui_pointer(x, y, backing_pixels);
            return {point.first, point.second};
        }

        Point<int32_t> displayed_point(double x, double y)
        {
#ifdef MS_PLATFORM_WASM
            constexpr bool backing_pixels = true;
#else
            constexpr bool backing_pixels = false;
#endif
            auto point = Constants::displayed_pointer(x, y, backing_pixels);
            return {point.first, point.second};
        }

#ifndef MS_PLATFORM_WASM
        void update_metrics(double css_width, double css_height, double density, double fb_width, double fb_height)
        {
            Constants::set_viewport_metrics(css_width, css_height, density, fb_width, fb_height);
            glViewport(0, 0, static_cast<GLsizei>(Constants::framebufferwidth()), static_cast<GLsizei>(Constants::framebufferheight()));
            GraphicsGL::get().set_screensize(Constants::viewwidth(), Constants::viewheight());
        }
#endif

        // GLFW does not emit double-click events, so synthesize them from
        // successive left-button presses that happen close together.
        bool is_doubleclick(Point<int32_t> position, double now)
        {
            double elapsed = now - doubleclick_state.last_left_press_time;
            bool in_time_window =
                doubleclick_state.last_left_press_time >= 0.0 &&
                elapsed >= 0.0 &&
                elapsed <= DOUBLECLICK_MAX_INTERVAL_SECONDS;

            Point<int32_t> previous = doubleclick_state.last_left_press_position;
            bool in_distance_window =
                std::abs(position.x() - previous.x()) <= DOUBLECLICK_MAX_DISTANCE_PIXELS &&
                std::abs(position.y() - previous.y()) <= DOUBLECLICK_MAX_DISTANCE_PIXELS;

            doubleclick_state.last_left_press_time = now;
            doubleclick_state.last_left_press_position = position;
            return in_time_window && in_distance_window;
        }

        void dispatch_input(std::function<void()> input)
        {
#ifdef MS_PLATFORM_WASM
            input_queue.push(std::move(input));
#else
            input();
#endif
        }

        void dispatch_mousekey(Point<int16_t> pointer, Point<int32_t> position,
            int button, int action, double event_time)
        {
            UI::get().send_cursor(pointer);
            switch (button)
            {
            case GLFW_MOUSE_BUTTON_LEFT:
                if (action == GLFW_PRESS)
                {
                    UI::get().send_cursor(true);
                    if (is_doubleclick(position, event_time))
                    {
                        UI::get().cancel_drag();
                        UI::get().doubleclick();
                    }
                }
                else if (action == GLFW_RELEASE)
                    UI::get().send_cursor(false);
                break;
            case GLFW_MOUSE_BUTTON_RIGHT:
                if (action == GLFW_PRESS) UI::get().rightclick();
                break;
            }
        }
    }

    Window::Window()
    {
        context = nullptr;
        glwnd = nullptr;
        opacity = 1.0f;
        opcstep = 0.0f;
        f11_down = false;
    }

    Window::~Window()
    {
        glfwTerminate();
    }

    void error_callback(int no, const char* description)
    {
        Console::get()
            .print("glfw error: " + std::string(description) + " (" + std::to_string(no) + ")");
    }

    void key_callback(GLFWwindow*, int key, int, int action, int)
    {
#ifdef MS_PLATFORM_WASM
        if (action != GLFW_RELEASE && EM_ASM_INT({ return Number(window.MapleWasmUI?.input?.editorActive() ?? false); }))
            return;
#endif
        dispatch_input([key, pressed = action != GLFW_RELEASE] {
            UI::get().send_key(key, pressed);
        });
    }

    void mousekey_callback(GLFWwindow* window, int button, int action, int)
    {
        double xpos = 0.0;
        double ypos = 0.0;
        glfwGetCursorPos(window, &xpos, &ypos);
        const Point<int16_t> pointer = pointer_point(xpos, ypos);
        const Point<int32_t> position = displayed_point(xpos, ypos);
        const double event_time = glfwGetTime();
        dispatch_input([pointer, position, button, action, event_time] {
            dispatch_mousekey(pointer, position, button, action, event_time);
        });
    }

    void cursor_callback(GLFWwindow*, double xpos, double ypos)
    {
        const Point<int16_t> pointer = pointer_point(xpos, ypos);
        dispatch_input([pointer] { UI::get().send_cursor(pointer); });
    }

    void scroll_callback(GLFWwindow*, double, double yoffset)
    {
        dispatch_input([yoffset] { UI::get().send_scroll(yoffset); });
    }

    void focus_callback(GLFWwindow*, int focused)
    {
        dispatch_input([focused] { UI::get().send_focus(focused); });
    }

    void close_callback(GLFWwindow* window)
    {
        dispatch_input([] { UI::get().send_close(); });
        glfwSetWindowShouldClose(window, GL_FALSE);
    }

    void framebuffer_size_callback(GLFWwindow* window, int width, int height)
    {
        if (width > 0 && height > 0)
        {
#ifdef MS_PLATFORM_WASM
            glViewport(0, 0, width, height);
#else
            int css_width = 0, css_height = 0;
            glfwGetWindowSize(window, &css_width, &css_height);
            if (css_width > 0 && css_height > 0)
                update_metrics(css_width, css_height, std::min(static_cast<double>(width) / css_width, static_cast<double>(height) / css_height), width, height);
            glViewport(0, 0, width, height);
#endif
#ifdef MS_PLATFORM_WASM
            GraphicsGL::get().set_screensize(Constants::viewwidth(), Constants::viewheight());
#endif
        }
    }

    Error Window::init()
    {
        fullscreen = Setting<Fullscreen>::get().load();

        if (!glfwInit())
        {
            return Error::GLFW;
        }

#ifdef MS_PLATFORM_WASM
        glfwWindowHint(GLFW_RESIZABLE, GL_FALSE);
        glwnd = glfwCreateWindow(
            Constants::VIEWWIDTH,
            Constants::VIEWHEIGHT,
            "Journey",
            fullscreen ? glfwGetPrimaryMonitor() : nullptr,
            nullptr
        );
        if (!glwnd) {
            return Error::WINDOW;
        }
        glfwMakeContextCurrent(glwnd);
        glfwSetErrorCallback(error_callback);
#else
        glfwWindowHint(GLFW_VISIBLE, GL_FALSE);
        context = glfwCreateWindow(1, 1, "", nullptr, nullptr);
        glfwMakeContextCurrent(context);
        glfwSetErrorCallback(error_callback);
        glfwWindowHint(GLFW_VISIBLE, GL_TRUE);
        glfwWindowHint(GLFW_RESIZABLE, GL_FALSE);
#endif

        if (Error error = GraphicsGL::get().init())
        {
            return error;
        }

        return initwindow();
    }

    Error Window::initwindow()
    {
#ifndef MS_PLATFORM_WASM
        if (glwnd)
        {
            glfwDestroyWindow(glwnd);
        }

        glwnd = glfwCreateWindow(
            Constants::VIEWWIDTH,
            Constants::VIEWHEIGHT,
            "Journey",
            fullscreen ? glfwGetPrimaryMonitor() : nullptr,
            context
        );

        if (!glwnd)
        {
            return Error::WINDOW;
        }

        glfwMakeContextCurrent(glwnd);
#endif
#ifndef MS_PLATFORM_WASM
        bool vsync = Setting<VSync>::get().load();
        glfwSwapInterval(vsync ? 1 : 0);
#endif

        glViewport(0, 0, Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
#ifndef MS_PLATFORM_WASM
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();

        glfwSetInputMode(glwnd, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
        glfwSetInputMode(glwnd, GLFW_STICKY_KEYS, 1);
#endif
        glfwSetKeyCallback(glwnd, key_callback);
        glfwSetMouseButtonCallback(glwnd, mousekey_callback);
        glfwSetCursorPosCallback(glwnd, cursor_callback);
        glfwSetWindowFocusCallback(glwnd, focus_callback);
        glfwSetScrollCallback(glwnd, scroll_callback);
        glfwSetWindowCloseCallback(glwnd, close_callback);
        glfwSetFramebufferSizeCallback(glwnd, framebuffer_size_callback);

        int32_t framebuffer_width = 0;
        int32_t framebuffer_height = 0;
        glfwGetFramebufferSize(glwnd, &framebuffer_width, &framebuffer_height);
        if (framebuffer_width > 0 && framebuffer_height > 0)
        {
            framebuffer_size_callback(glwnd, framebuffer_width, framebuffer_height);
        }

        GraphicsGL::get().reinit();

#ifdef MS_PLATFORM_WASM
        // Keep browser default-prevention rules configurable from JS so the input list is easy to extend.
        EM_ASM({
            window.MapleWasmInputGuard = window.MapleWasmInputGuard || {};
            var guard = window.MapleWasmInputGuard;

            if (!Array.isArray(guard.preventedKeys)) {
                guard.preventedKeys =
                    "Tab|Alt|Escape|ArrowLeft|ArrowUp|ArrowRight|ArrowDown|F11".split("|");
            }

            if (!Array.isArray(guard.preventedMouseButtons)) {
                // Right mouse button.
                guard.preventedMouseButtons = [];
                guard.preventedMouseButtons.push(2);
            }

            if (!guard.installed) {
                var preventKeyDefaults = function(event) {
                    if (event.target.id === 'game-editor') return;
                    if (guard.preventedKeys.indexOf(event.key) !== -1) {
                        event.preventDefault();
                    }
                };

                var preventMouseDefaults = function(event) {
                    if (guard.preventedMouseButtons.indexOf(event.button) !== -1) {
                        event.preventDefault();
                    }
                };

                window.addEventListener("keydown", preventKeyDefaults, false);
                window.addEventListener("keyup", preventKeyDefaults, false);
                window.addEventListener("mousedown", preventMouseDefaults, false);
                window.addEventListener("contextmenu", preventMouseDefaults, false);
                guard.installed = true;
            }
        });

        // Ask JS side to sync canvas size with the current viewport/fullscreen state.
        EM_ASM({
            if (window.MapleWasmUI && window.MapleWasmUI.applyScale) {
                window.MapleWasmUI.applyScale();
            }
        });
#endif
        return Error::NONE;
    }

    bool Window::not_closed() const
    {
        return glfwWindowShouldClose(glwnd) == 0;
    }

    void Window::update()
    {
        updateopc();
    }

    void Window::updateopc()
    {
        if (opcstep != 0.0f)
        {
            opacity += opcstep;

            if (opacity >= 1.0f)
            {
                opacity = 1.0f;
                opcstep = 0.0f;
            }
            else if (opacity <= 0.0f)
            {
                opacity = 0.0f;
                opcstep = -opcstep;

                fadeprocedure();
            }
        }
    }

    void Window::check_events()
    {
#ifdef MS_PLATFORM_WASM
        EM_ASM({
            window.MapleWasmUI?.flushResize();
            window.MapleWasmUI?.input?.flush();
        });
        int32_t f11state = glfwGetKey(glwnd, GLFW_KEY_F11);
        if (f11state == GLFW_PRESS && !f11_down && UI::get().allows_shortcut(GLFW_KEY_F11))
        {
            fullscreen = !fullscreen;
            EM_ASM({
                const canvas = Module && Module.canvas ? Module.canvas : null;
                if (!canvas) {
                    return;
                }

                const container = canvas.parentElement;
                const isCanvasFullscreen = document.fullscreenElement === container;
                const next = !isCanvasFullscreen;

                if (next) {
                    container.requestFullscreen({ navigationUI: "hide" }).catch(() => {});
                } else if (document.fullscreenElement) {
                    document.exitFullscreen().catch(() => {});
                }

                if (window.MapleWasmUI && window.MapleWasmUI.applyScale) {
                    setTimeout(window.MapleWasmUI.applyScale, 0);
                }
            });
        }
        f11_down = (f11state == GLFW_PRESS);
#else
        int32_t f11state = glfwGetKey(glwnd, GLFW_KEY_F11);
        if (f11state == GLFW_PRESS && !f11_down && UI::get().allows_shortcut(GLFW_KEY_F11))
        {
            fullscreen = !fullscreen;
            initwindow();
        }
        f11_down = (f11state == GLFW_PRESS);
#endif
        glfwPollEvents();
#ifdef MS_PLATFORM_WASM
        input_queue.drain();
#endif
    }

    void Window::begin() const
    {
        GraphicsGL::get().clearscene();
    }

    void Window::end() const
    {
        GraphicsGL::get().flush(opacity);
        glfwSwapBuffers(glwnd);
    }

    void Window::fadeout(float step, std::function<void()> fadeproc)
    {
        opcstep = -step;
        fadeprocedure = std::move(fadeproc);
    }

    void Window::setclipboard(const std::string& text) const
    {
        glfwSetClipboardString(glwnd, text.c_str());
    }

    std::string Window::getclipboard() const
    {
        const char* text = glfwGetClipboardString(glwnd);
        return text ? text : "";
    }
}

#ifdef MS_PLATFORM_WASM
extern "C" EMSCRIPTEN_KEEPALIVE void setViewportMetrics(int width, int height, double density,
    double left, double top, double right, double bottom, int touch, int portrait, int editor_open)
{
    if (width <= 0 || height <= 0) return;
    jrc::Constants::set_viewport_metrics(width, height, density);
    jrc::Constants::set_usable_ui(left, top, right, bottom, touch != 0, portrait != 0, editor_open != 0);
    jrc::dispatch_input([] { jrc::UI::get().cancel_touch(); });
    glViewport(0, 0, static_cast<GLsizei>(jrc::Constants::framebufferwidth()),
        static_cast<GLsizei>(jrc::Constants::framebufferheight()));
    jrc::GraphicsGL::get().set_screensize(jrc::Constants::viewwidth(), jrc::Constants::viewheight());
}

extern "C" EMSCRIPTEN_KEEPALIVE void browserTouch(int id, int phase, double x, double y)
{
    if (phase < 0 || phase > static_cast<int>(jrc::TouchPhase::Cancel)) return;
    const auto [lx, ly] = jrc::Constants::ui_pointer(x, y, false);
    const jrc::Point<int16_t> point{lx, ly};
    jrc::dispatch_input([=] { jrc::UI::get().send_touch(id, static_cast<jrc::TouchPhase>(phase), point); });
}

extern "C" EMSCRIPTEN_KEEPALIVE void browserText(uint32_t id, int phase, const char* value, uint32_t caret)
{
    if (phase < 0 || phase > 3) return;
    jrc::dispatch_input([id, phase, text = std::string(value), caret] {
        jrc::UI::get().apply_browser_text(id, phase, text, caret);
    });
}
#endif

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
#include "Configuration.h"
#ifdef MS_PLATFORM_WASM
#include <emscripten.h>
#endif
#include "Constants.h"
#include "Error.h"
#include "Timer.h"

#include "Audio/Audio.h"
#include "Gameplay/Stage.h"
#include "Gameplay/CashShop.h"
#include "Graphics/GraphicsGL.h"
#include "IO/UI.h"
#include "IO/Window.h"
#include "Net/Session.h"
#include "Runtime/ClientRuntime.h"
#include "Util/NxFiles.h"

#include <iostream>
#include <utility>


namespace jrc
{
    // Calls window.MapleWasmUI[name]() so the boot scene in index.html can follow start-up.
    static void boot_event([[maybe_unused]] const char* name)
    {
#ifdef MS_PLATFORM_WASM
        EM_ASM({
            var ui = window.MapleWasmUI;
            var event = UTF8ToString($0);
            if (ui && ui[event]) ui[event]();
        }, name);
#endif
    }

    Error init()
    {
#ifdef MS_PLATFORM_WASM
        auto loadConfigString = [](const char* key, auto& setting) {
            char* val = (char*)EM_ASM_INT({
                var k = UTF8ToString($0);
                if (typeof Module !== 'undefined' && Module.LazyFS && Module.LazyFS[k] !== undefined && Module.LazyFS[k] !== null) {
                    var str = Module.LazyFS[k].toString();
                    var lengthBytes = lengthBytesUTF8(str) + 1;
                    var stringOnWasmHeap = _malloc(lengthBytes);
                    stringToUTF8(str, stringOnWasmHeap, lengthBytes);
                    return stringOnWasmHeap;
                }
                return 0;
            }, key);
            
            if (val) {
                setting.save(std::string(val));
                free(val);
            }
        };

        loadConfigString("MapleStoryServerIp", Setting<MapleStoryServerIp>::get());
        loadConfigString("MapleStoryServerPort", Setting<MapleStoryServerPort>::get());
        loadConfigString("ProxyIP", Setting<ProxyIP>::get());
        loadConfigString("ProxyPort", Setting<ProxyPort>::get());
        loadConfigString("AssetsServerProtocol", Setting<AssetsServerProtocol>::get());
#endif

#ifndef KITTY_TYPED_GAME
        if (Error error = Session::get().init())
        {
            return error;
        }

#endif
        if (Error error = NxFiles::init())
        {
            return error;
        }

        boot_event("bootLogin");
        return init_game();
    }

    void draw(float alpha)
    {
        Window::get().begin();
        if (CashShop::get().state != CashShop::State::OPEN && CashShop::get().state != CashShop::State::EXITING)
        {
            GraphicsGL::get().set_ui_projection(false);
            Stage::get().draw(alpha);
            GraphicsGL::get().set_ui_projection(true);
            Stage::get().draw_overlay();
        }
        else
            GraphicsGL::get().set_ui_projection(true);
        UI::get().draw(alpha);
        Window::get().end();
    }

    bool running()
    {
        return
#ifndef KITTY_TYPED_GAME
            Session::get().is_connected() &&
#endif
            UI::get().not_quitted()
            && Window::get().not_closed();
    }

#ifdef MS_PLATFORM_WASM
    static int64_t timestep = Constants::TIMESTEP * 1000;
    static int64_t accumulator = timestep;
    static int64_t period = 0;
    static int32_t samples = 0;

    void main_tick()
    {
        if (!UI::get().not_quitted() || !Window::get().not_closed())
        {
            emscripten_cancel_main_loop();
            Sound::close();
            return;
        }

#ifndef KITTY_TYPED_GAME
        if (!Session::get().is_connected())
        {
            emscripten_cancel_main_loop();
            Sound::close();
            EM_ASM({
                if (window.MapleWasmUI && window.MapleWasmUI.showDisconnectRecovery)
                    window.MapleWasmUI.showDisconnectRecovery();
            });
            return;
        }

#endif
        Stage::get().set_foreground(!EM_ASM_INT({ return document.hidden || !document.hasFocus(); }));
        // Hidden tabs must not replay a backlog of automated gameplay on return.
        int64_t elapsed = std::min<int64_t>(Timer::get().stop(), 100000);

        for (accumulator += elapsed; accumulator >= timestep; accumulator -= timestep)
            update_game();

        float alpha = static_cast<float>(accumulator) / timestep;
        draw(alpha);

        static bool first_frame = true;
        if (std::exchange(first_frame, false))
            boot_event("bootDone");

        bool show_fps = true; // Hardcoded or from config
        if (show_fps)
        {
            if (samples < 100)
            {
                period += elapsed;
                samples++;
            }
            else if (period)
            {
                period = 0;
                samples = 0;
            }
        }
    }
#endif

    void loop()
    {
        Timer::get().start();

#ifdef MS_PLATFORM_WASM
        accumulator = timestep;
        emscripten_set_main_loop(main_tick, 0, 1);
#else
        int64_t timestep    = Constants::TIMESTEP * 1000;
        int64_t accumulator = timestep;

        int64_t period  = 0;
        int32_t samples = 0;

        while (running())
        {
            int64_t elapsed = Timer::get().stop();

            // Update game with constant timestep as many times as possible.
            for (accumulator += elapsed; accumulator >= timestep; accumulator -= timestep)
            {
                update_game();
            }

            // Draw the game. Interpolate to account for remaining time.
            float alpha = static_cast<float>(accumulator) / timestep;
            draw(alpha);

            if (samples < 100)
            {
                period += elapsed;
                samples++;
            }
            else if (period)
            {
                //int64_t fps = (samples * 1000000) / period;
                //std::cout << "FPS: " << fps << std::endl;

                period  = 0;
                samples = 0;
            }
        }

        Sound::close();
#endif
    }

    void start()
    {
        // Initialize and check for errors.
        if (Error error = init())
        {
            const char* message   = error.get_message();
            const char* args      = error.get_args();
            const bool  can_retry = error.can_retry();

            std::cout << "Error: " << message << args << std::endl;
            boot_event("bootFailed");

            std::string command;
            std::cin >> command;

            if (can_retry && command == "retry")
            {
                start();
            }
        }
        else
        {
            loop();
        }
    }
}

int main()
{
    jrc::start();
    return 0;
}

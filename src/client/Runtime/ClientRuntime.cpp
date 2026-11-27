//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                            //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <https://www.gnu.org/licenses/>.     //
//////////////////////////////////////////////////////////////////////////////
#include "ClientRuntime.h"

#include "../Audio/Audio.h"
#include "../Character/Char.h"
#include "../Gameplay/CashShop.h"
#include "../Gameplay/Combat/DamageNumber.h"
#include "../Gameplay/MapleMap/MapPortals.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/Window.h"
#include "../Net/Session.h"
#include "../Net/TypedLogin.h"

namespace jrc
{
    Error init_game()
    {
        if (Error error = Window::get().init())
            return error;
        if (Error error = Sound::init())
            return error;
        if (Error error = Music::init())
            return error;

        Char::init();
        DamageNumber::init();
        MapPortals::init();
        Stage::get().init();
        UI::get().init();

        return Error::NONE;
    }

    void update_game()
    {
        Window::get().check_events();
        Window::get().update();
        CashShop::get().update();
        if (!CashShop::get().active())
            Stage::get().update();
        UI::get().update();
#ifdef KITTY_TYPED_GAME
        game::TypedLogin::get().update();
#else
        Session::get().read();
#endif
    }
}

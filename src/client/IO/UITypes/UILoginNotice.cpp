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
#include "UILoginNotice.h"
#ifdef MS_PLATFORM_WASM
#include <emscripten.h>
#endif

#include "../Components/MapleButton.h"

#include "../../Constants.h"
#include "../../Graphics/Sprite.h"

#include "nlnx/nx.hpp"

namespace jrc
{
    UILoginNotice::UILoginNotice(int8_t id)
    {
        nl::node notice = nl::nx::ui["Login.img"]["Notice"];

        int8_t back = (id == 16) ? 1 : 0;
        background = notice["backgrnd"][back];
        text = { notice["text"][id], { 17, 13 } };

        buttons[BT_OK] = std::make_unique<MapleButton>(notice["BtYes"], Point<int16_t>(100, 100));

        dimension = { 362, 219 };
        update_screen(Constants::viewwidth(), Constants::viewheight());
        active = true;
    }

    UILoginNotice::UILoginNotice(const std::string& message) : UILoginNotice(UNKNOWN_ERROR)
    {
        message_text = {Text::A13M, Text::LEFT, Text::BLACK, message, 215, false};
#ifdef MS_PLATFORM_WASM
        // Screen readers announce the canvas notice through a visually hidden alert.
        EM_ASM({
            const notice = document.createElement('span');
            notice.id = 'game-login-notice';
            notice.setAttribute('role', 'alert');
            notice.style.cssText = 'position:absolute;clip-path:inset(50%);height:1px;width:1px;overflow:hidden';
            document.body.appendChild(notice);
            notice.textContent = UTF8ToString($0);
        }, message.c_str());
#endif
    }

    UILoginNotice::~UILoginNotice()
    {
        remove_alert();
    }

    void UILoginNotice::remove_alert()
    {
#ifdef MS_PLATFORM_WASM
        EM_ASM({ document.getElementById('game-login-notice')?.remove(); });
#endif
    }

    void UILoginNotice::draw(float alpha) const
    {
        background.draw(position);
        if (message_text.empty()) text.draw(position, alpha);
        else message_text.draw(position + Point<int16_t>(17, 18));

        UIElement::draw(alpha);
    }

    void UILoginNotice::update_screen(int16_t width, int16_t height)
    {
        if (width >= 800 && height >= 600 && !Constants::touch_first())
        {
            center_on_screen();
            return;
        }
        const auto& area = Constants::usable_ui();
        set_default_position({
            static_cast<int16_t>(area.l() + std::max(0, (area.width() - dimension.x()) / 2)),
            static_cast<int16_t>(area.t() + std::max(0, (area.height() - dimension.y()) / 2))
        });
    }

    Button::State UILoginNotice::button_pressed(uint16_t)
    {
        remove_alert();
        active = false;
        return Button::PRESSED;
    }
}

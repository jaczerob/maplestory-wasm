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

#include <fstream>
#include <sstream>

namespace jrc
{
    Configuration::Configuration()
    {
        settings.emplace<MapleStoryServerIp>();
        settings.emplace<AssetsServerProtocol>();
        settings.emplace<Fullscreen>();
        settings.emplace<VSync>();
        settings.emplace<FontPathNormal>();
        settings.emplace<FontPathBold>();
        settings.emplace<BGMVolume>();
        settings.emplace<SFXVolume>();
        settings.emplace<PetHPThreshold>();
        settings.emplace<MPThreshold>();
        settings.emplace<BGMMuted>();
        settings.emplace<SFXMuted>();
        settings.emplace<SaveLogin>();
        settings.emplace<DefaultAccount>();
        settings.emplace<DefaultChannel>();
        settings.emplace<DefaultCharacter>();
        settings.emplace<LastTown>();
        settings.emplace<PosSTATS>();
        settings.emplace<PosEQINV>();
        settings.emplace<PosINV>();
        settings.emplace<PosSKILL>();
        settings.emplace<PosKEYCONFIG>();
        settings.emplace<PosQUEST>();
        settings.emplace<PosQUESTHELPER>();
        settings.emplace<PosPARTY>();
        settings.emplace<PosMAP>();
        settings.emplace<PosMINIMAP>();
        settings.emplace<MiniMapType>();
        settings.emplace<MiniMapDefaultHelpers>();

        load();
    }

    Configuration::~Configuration()
    {
        save();
    }

    bool GameSettings::ready = false;
    bool GameSettings::loading = false;

    GameSettings GameSettings::load()
    {
        return {{Setting<BGMVolume>::get().load(), Setting<SFXVolume>::get().load(),
            Setting<PetHPThreshold>::get().load(), Setting<MPThreshold>::get().load()},
            Setting<BGMMuted>::get().load(), Setting<SFXMuted>::get().load()};
    }

    void GameSettings::store() const
    {
        Setting<BGMVolume>::get().save(percent[BGM]);
        Setting<SFXVolume>::get().save(percent[SFX]);
        Setting<PetHPThreshold>::get().save(percent[HP]);
        Setting<MPThreshold>::get().save(percent[MP]);
        Setting<BGMMuted>::get().save(bgm_muted);
        Setting<SFXMuted>::get().save(sfx_muted);
    }

    void Configuration::load()
    {
#ifdef MS_PLATFORM_WASM
        // The browser keeps the Settings file in localStorage; it holds no passwords.
        char* stored = (char*)EM_ASM_INT({
            try {
                var text = window.localStorage.getItem('kitty.settings');
                if (text === null) return 0;
                var length = lengthBytesUTF8(text) + 1;
                var heap = _malloc(length);
                stringToUTF8(text, heap, length);
                return heap;
            } catch (e) {
                return 0;
            }
        });
        if (stored)
        {
            parse(stored);
            free(stored);
        }
#else
        std::ifstream file(FILENAME);
        parse(std::string(std::istreambuf_iterator<char>(file), {}));
#endif
    }

    void Configuration::save() const
    {
        const std::string text = serialize();
#ifdef MS_PLATFORM_WASM
        EM_ASM({
            try { window.localStorage.setItem('kitty.settings', UTF8ToString($0)); } catch (e) {}
        }, text.c_str());
#else
        std::ofstream(FILENAME) << text;
#endif
    }

    std::string Configuration::serialize() const
    {
        // Looking up an unregistered setting leaves an empty slot in the map; it has nothing to save.
        std::string text;
        for (auto& setting : settings)
            if (setting.second)
                text += setting.second->to_string() + '\n';
        return text;
    }

    void Configuration::parse(const std::string& text)
    {
        std::istringstream lines(text);
        std::string line;
        while (getline(lines, line))
        {
            // Lines read "name = value"; an empty value keeps the default.
            size_t split = line.find('=');
            if (split == std::string::npos || split == 0 || split + 2 >= line.size())
                continue;
            const std::string name = line.substr(0, split - 1);
            for (auto& setting : settings)
                if (setting.second && setting.second->name == name)
                    setting.second->value = line.substr(split + 2);
        }
    }

    void Configuration::Entry::changed()
    {
#ifdef MS_PLATFORM_WASM
        Configuration::get().save();
#endif
    }

    void Configuration::BoolEntry::save(bool b)
    {
        value = b ? "true" : "false";
        changed();
    }

    bool Configuration::BoolEntry::load() const
    {
        return value == "true";
    }

    void Configuration::StringEntry::save(std::string str)
    {
        value = std::move(str);
        changed();
    }

    std::string Configuration::StringEntry::load() const
    {
        return value;
    }

    void Configuration::PointEntry::save(Point<int16_t> vec)
    {
        value = vec.to_string();
        changed();
    }

    Point<int16_t> Configuration::PointEntry::load() const
    {
        std::string xstr = value.substr(1, value.find(",") - 1);
        std::string ystr = value.substr(
            value.find(",") + 1,
            value.find(")") - value.find(",") - 1
        );

        auto x = string_conversion::or_zero<int16_t>(xstr);
        auto y = string_conversion::or_zero<int16_t>(ystr);
        return{ x, y };
    }
}

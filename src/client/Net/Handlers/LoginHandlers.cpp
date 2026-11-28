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
#include "LoginHandlers.h"

#include "Helpers/LoginParser.h"


#include "../LoginChannels.h"
#include "../Session.h"
#include "../Packets/LoginPackets.h"

#include "../../Configuration.h"
#include "../../IO/UI.h"
#include "../../IO/UITypes/UILogin.h"
#include "../../IO/UITypes/UILoginNotice.h"
#include "../../IO/UITypes/UICharSelect.h"
#include "../../IO/UITypes/UICharCreation.h"

namespace jrc
{
    void return_to_login()
    {
        LoginChannels::get().clear();
        const std::string host = Setting<MapleStoryServerIp>::get().load();
        const std::string port = Setting<MapleStoryServerPort>::get().load();
        Session::get().reconnect(host.c_str(), port.c_str());
        UI::get().emplace<UILogin>();
    }

    void LoginResultHandler::handle(InPacket& recv) const
    {
        // Remove previous UIs.
        UI::get().remove(UIElement::LOGINNOTICE);
        UI::get().remove(UIElement::LOGINWAIT);

        // The packet should contain a 'reason' integer which can signify various things.
        if (int32_t reason = recv.read_int())
        {
            printf("Login failed. reason=%d\n", reason);
            int8_t reasonbyte = static_cast<int8_t>(reason - 1);

            if (reason > 0)
            {
                if (auto charselect = UI::get().get_element<UICharSelect>())
                {
                    if (charselect->handle_pic_failure(reasonbyte))
                    {
                        UI::get().enable();
                        return;
                    }

                    charselect->clear_pending_pic_request();
                }
            }

            // Failures the login screen explains under its fields instead of a notice.
            const auto login = UI::get().get_element<UILogin>();
            const std::string inline_error = UILogin::failure_text(reason);
            if (login && login->is_active() && !inline_error.empty())
            {
                login->show_error(inline_error);
                UI::get().enable();
                return;
            }

            // Login unsuccessful. The LoginNotice displayed will contain the specific information.
            switch (reason)
            {
            case 2:
                UI::get().emplace<UILoginNotice>(16);
                break;
            case 7:
                UI::get().emplace<UILoginNotice>(17);
                break;
            case 23:
                // The server sends a request to accept the terms of service. For convenience, just auto-accept.
                TOSPacket().dispatch();
                break;
            default:
                // Other reasons.
                if (reason > 0)
                {
                    UI::get().emplace<UILoginNotice>(reasonbyte);
                }
            }

            UI::get().enable();
        }
        else
        {
            printf("Login successful.\n");
            // Login successful. The packet contains information on the account, so we initialise the account with it.
            Account account = LoginParser::parse_account(recv);

            // Save the Login ID if the box for it on the login panel is checked.
            if (Setting<SaveLogin>::get().load())
            {
                //printf("Setting<SaveLogin>::get().load()\n");
                Setting<DefaultAccount>::get().save(account.name);
            }

            // Request the server list with the channels online.
            ServerRequestPacket().dispatch();
        }
    }


    void ServerStatusHandler::handle(InPacket& recv) const
    {
        // The v83 status short (2: full); only a pending character list request is answered.
        recv.read_short();
        if (!LoginChannels::get().rejected()) return;

        auto charselect = UI::get().get_element<UICharSelect>();
        if (charselect && charselect->is_active())
            return charselect->channel_rejected();
        if (auto login = UI::get().get_element<UILogin>())
            login->show_error(UILogin::SERVER_UNAVAILABLE);
        UI::get().enable();
    }


    void ServerlistHandler::handle(InPacket& recv) const
    {
        // The entry requests the character list, and the end of the list reports
        // a server without channels on the login screen.
        while (recv.available())
        {
            const ServerListEntry entry = LoginParser::parse_server_entry(recv);
            if (LoginChannels::get().list(entry))
                continue;

            if (auto login = UI::get().get_element<UILogin>())
                login->show_error(UILogin::SERVER_UNAVAILABLE);
            UI::get().enable();
        }
    }


    void CharlistHandler::handle(InPacket& recv) const
    {
        // The v83 status byte; the channel is the one requested.
        recv.skip(1);

        // Parse all characters.
        std::vector<CharEntry> characters;
        uint8_t charcount = recv.read_byte();
        for (uint8_t i = 0; i < charcount; ++i)
        {
            characters.emplace_back(
                LoginParser::parse_charentry(recv)
            );
        }
        int8_t pic = recv.read_byte();
        uint8_t slots = (uint8_t)recv.read_int();

        auto& channels = LoginChannels::get();
        channels.received();

        // A channel switch updates the open screen in place, keeping its town and looks animating.
        auto charselect = UI::get().get_element<UICharSelect>();
        if (charselect && charselect->is_active())
        {
            charselect->replace_list(std::move(characters), slots, pic, channels.get_loads(), channels.get_selected());
            UI::get().enable();
            return;
        }

        // A new character select replaces the login screen and enables input once its first update has built it.
        UI::get().emplace<UICharSelect>(characters, charcount, slots, pic, channels.get_loads(), channels.get_selected());
    }


    void CharnameResponseHandler::handle(InPacket& recv) const
    {
        // Read the name and if it is already in use.
        std::string name = recv.read_string();
        bool used = recv.read_bool();

        // Character creation shows a used name inline or goes on to create, disabling the UI again.
        UI::get().enable();
        if (auto charcreation = UI::get().get_element<UICharcreation>())
            charcreation->send_naming_result(used);
    }


    void AddNewCharEntryHandler::handle(InPacket& recv) const
    {
        recv.skip(1);

        // Parse info on the new character.
        CharEntry character = LoginParser::parse_charentry(recv);

        // Character select replaces character creation and enables input once the new look is built.
        if (auto charselect = UI::get().get_element<UICharSelect>())
        {
            charselect->add_character(std::move(character));
            charselect->makeactive();
            return;
        }

        UI::get().remove(UIElement::CHARCREATION);
        UI::get().enable();
    }


    void DeleteCharResponseHandler::handle(InPacket& recv) const
    {
        // Read the character id and if deletion was successfull (pic was correct).
        int32_t cid = recv.read_int();
        uint8_t state = recv.read_byte();

        // The server answers a refused creation request here, shown inline by character creation.
        if (auto charcreation = UI::get().get_element<UICharcreation>(); state && charcreation &&
            charcreation->creation_refused())
        {
            UI::get().enable();
            return;
        }

        // Extract information from the state byte.
        if (state)
        {
            UILoginNotice::Message message;
            switch (state)
            {
            case 10:
                message = UILoginNotice::BIRTHDAY_INCORRECT;
                break;
            case 20:
                message = UILoginNotice::SECOND_PASSWORD_INCORRECT;
                break;
            default:
                message = UILoginNotice::UNKNOWN_ERROR;
            }

            if (auto charselect = UI::get().get_element<UICharSelect>())
            {
                if (charselect->handle_pic_failure(message, cid))
                {
                    UI::get().enable();
                    return;
                }

                charselect->clear_pending_pic_request();
            }

            UI::get().emplace<UILoginNotice>(message);
        }
        else
        {
            if (auto charselect = UI::get().get_element<UICharSelect>())
            {
                charselect->clear_pending_pic_request();
                charselect->remove_char(cid);
            }
        }

        UI::get().enable();
    }


    void ServerIPHandler::handle(InPacket& recv) const
    {
        recv.skip(2);

        if (auto charselect = UI::get().get_element<UICharSelect>())
            charselect->clear_pending_pic_request();

        // Read the ipv4 adress in a string.
        std::string addrstr;
        for (int i = 0; i < 4; ++i)
        {
            auto num = static_cast<uint8_t>(recv.read_byte());
            addrstr.append(std::to_string(num));
            if (i < 3)
            {
                addrstr.push_back('.');
            }
        }

        // Read the port adress in a string.
        std::string portstr = std::to_string(recv.read_short());

        int32_t cid = recv.read_int();

        // Attempt to reconnect to the server and if successfull, login to the game.
        Session::get().reconnect(addrstr.c_str(), portstr.c_str());
        PlayerLoginPacket(cid).dispatch();
    }
}

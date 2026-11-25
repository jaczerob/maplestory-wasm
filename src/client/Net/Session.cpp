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
#include "Session.h"
#include "OutPacket.h"

#include <cstring>

#include "../Configuration.h"
#include "../Console.h"
#ifdef MS_PLATFORM_WASM
#include "../Util/Misc.h"
#endif

namespace jrc
{
    namespace
    {
        bool is_local_channel_address(const std::string& address)
        {
            return address == "127.0.0.1" || address == "0.0.0.0" || address == "localhost";
        }

        std::string resolve_channel_address(const char* address)
        {
            std::string target_address = (address != nullptr) ? address : "";
            if (!is_local_channel_address(target_address))
            {
                return target_address;
            }

            std::string configured_server_ip = Setting<MapleStoryServerIp>::get().load();
            if (configured_server_ip.empty())
            {
                return target_address;
            }

            Console::get().print(
                "Intercepted local channel IP " + target_address +
                ", substituting with " + configured_server_ip
            );
            return configured_server_ip;
        }
    }

    void OutPacket::dispatch()
    {
        Session::get().write(bytes.data(), bytes.size());
    }

    Session::Session()
    {
        connected = false;
    }

    Session::~Session()
    {
        if (connected)
        {
            socket.close();
        }
    }

    bool Session::init(const char* host, const char* port)
    {
#ifdef MS_PLATFORM_WASM
        std::string final_host = host;
        if (final_host == "0.0.0.0")
        {
            final_host = getBrowserHostname();
            Console::get().print("Host is 0.0.0.0, resolving to: " + final_host);
        }
        Console::get().print("Connecting to " + final_host + ":" + port);
        connected = socket.open(final_host.c_str(), port);
#else
        // Connect to the server.
        connected = socket.open(host, port);
#endif

        if (connected)
        {
            // Read keys neccessary for communicating with the server.
            cryptography = { socket.get_buffer() };
        }
#ifdef MS_PLATFORM_WASM
        else
        {
            Console::get().print("Failed to connect");
        }
#endif

        return connected;
    }

    Error Session::init()
    {
        std::string HOST = Setting<MapleStoryServerIp>::get().load();
        std::string PORT = Setting<MapleStoryServerPort>::get().load();

        if (!init(HOST.c_str(), PORT.c_str()))
        {
            return Error::CONNECTION;
        }

        return Error::NONE;
    }

    void Session::reconnect(const char* address, const char* port)
    {
        ++connection_generation;
        incoming.clear();
        // Close the current connection and open a new one.
        bool success = socket.close();

        if (success)
        {
            std::string target_address = resolve_channel_address(address);
            const char* target_port = (port != nullptr) ? port : "";
            init(target_address.c_str(), target_port);
        }
        else
        {
            connected = false;
        }
    }

    void Session::write(int8_t* packet_bytes, size_t packet_length)
    {
        if (!connected)
        {
            return;
        }

        int8_t header[HEADER_LENGTH];
        cryptography.create_header(header, packet_length);
        cryptography.encrypt(packet_bytes, packet_length);

#ifdef JOURNEY_USE_ASIO
        connected = socket.dispatch(header, HEADER_LENGTH) && socket.dispatch(packet_bytes, packet_length);
#else
        socket.dispatch(header, HEADER_LENGTH);
        socket.dispatch(packet_bytes, packet_length);
#endif
    }

    void Session::read()
    {
        if (!connected)
            return;
        const size_t result = socket.receive(&connected);
        if (!connected || result == 0)
            return;

        // Both transports can split an encrypted game packet across reads.
        const int8_t* bytes = socket.get_buffer();
        incoming.insert(incoming.end(), bytes, bytes + result);
        size_t consumed = 0;
        while (connected && incoming.size() - consumed >= HEADER_LENGTH)
        {
            const int8_t* frame = incoming.data() + consumed;
            const size_t payload_size = cryptography.check_length(frame);
            if (payload_size < OPCODE_LENGTH || payload_size > sizeof(buffer))
            {
                socket.close();
                connected = false;
                incoming.clear();
                return;
            }

            const size_t frame_size = HEADER_LENGTH + payload_size;
            if (incoming.size() - consumed < frame_size)
                break;

            const auto generation = connection_generation;
            std::memcpy(buffer, frame + HEADER_LENGTH, payload_size);
            cryptography.decrypt(buffer, payload_size);
            try
            {
                packetswitch.forward(buffer, payload_size);
            }
            catch (const PacketError& err)
            {
                Console::get().print(err.what());
            }

            // The channel handoff can replace the socket during dispatch.
            if (generation != connection_generation)
                return;
            consumed += frame_size;
        }
        incoming.erase(incoming.begin(), incoming.begin() + consumed);
    }

    bool Session::is_connected() const
    {
        return connected;
    }
}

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
#include "SocketAsio.h"
#ifdef JOURNEY_USE_ASIO

#include <chrono>

namespace jrc
{
    SocketAsio::SocketAsio() : resolver(ioservice), socket(ioservice) {}

    SocketAsio::~SocketAsio()
    {
        if (socket.is_open())
        {
            error_code error;
            socket.close(error);
        }
    }

    bool SocketAsio::open(const char* address, const char* port)
    {
        ioservice.restart();
        asio::steady_timer deadline(ioservice, std::chrono::seconds(5));
        bool ready = false;
        bool timed_out = false;
        auto finish = [&](const error_code& error)
        {
            ready = !error && !timed_out;
            deadline.cancel();
        };

        deadline.async_wait([&](const error_code& error) {
            if (error || ready)
                return;
            timed_out = true;
            resolver.cancel();
            error_code ignored;
            socket.close(ignored);
        });
        resolver.async_resolve(address, port, [&](const error_code& error, const tcp::resolver::results_type& endpoints) {
            if (error || timed_out)
                return finish(error);
            asio::async_connect(socket, endpoints, [&](const error_code& connect_error, const tcp::endpoint&) {
                if (connect_error || timed_out)
                    return finish(connect_error);
                asio::async_read(socket, asio::buffer(buffer, HANDSHAKE_LEN),
                    [&](const error_code& read_error, size_t) { finish(read_error); });
            });
        });
        ioservice.run();

        error_code error;
        if (ready)
        {
            socket.non_blocking(true, error);
            if (!error)
                return true;
        }
        socket.close(error);
        return false;
    }

    bool SocketAsio::close()
    {
        error_code error;
        socket.shutdown(tcp::socket::shutdown_both, error);
        socket.close(error);
        return !error;
    }

    size_t SocketAsio::receive(bool* recvok)
    {
        error_code error;
        const size_t result = socket.read_some(asio::buffer(buffer), error);
        *recvok = !error || error == asio::error::would_block || error == asio::error::try_again;
        return result;
    }

    const int8_t* SocketAsio::get_buffer() const
    {
        return buffer;
    }

    bool SocketAsio::dispatch(const int8_t* bytes, size_t length)
    {
        error_code error;
        size_t result = asio::write(socket, asio::buffer(bytes, length), error);
        return !error && (result == length);
    }
}
#endif

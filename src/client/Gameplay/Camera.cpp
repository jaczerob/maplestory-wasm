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
#include "Camera.h"

#include "../Constants.h"


namespace jrc
{
    Camera::Camera()
    {
        x.set(0.0);
        y.set(0.0);
        last_width = Constants::worldwidth();
        last_height = Constants::worldheight();
    }

    void Camera::update(Point<int16_t> position)
    {
        int16_t view_width = Constants::worldwidth();
        int16_t view_height = Constants::worldheight();
        bool resized = view_width != last_width || view_height != last_height;
        last_width = view_width;
        last_height = view_height;

        double old_x = x.get();
        double old_y = y.get();

        double next_x = x.get();
        double hdelta = view_width / 2 - position.x() - next_x;
        if (std::abs(hdelta) >= 5.0)
        {
            next_x += hdelta * (12.0 / Constants::VIEWWIDTH);
        }

        double next_y = y.get();
        double vdelta = view_height / 2 - position.y() - next_y;
        if (std::abs(vdelta) >= 5.0)
        {
            next_y += vdelta * (12.0 / Constants::VIEWHEIGHT);
        }

        Point<double> previous(old_x, old_y);
        Point<double> next = bounded({next_x, next_y});
        if (resized || bounded(previous) != previous)
        {
            x.set(next.x());
            y.set(next.y());
        }
        else
        {
            x = next.x();
            y = next.y();
        }
    }

    void Camera::set_position(Point<int16_t> position)
    {
        x.set(Constants::worldwidth() / 2 - position.x());
        y.set(Constants::worldheight() / 2 - position.y());
        clamp();
    }

    void Camera::set_view(Range<int16_t> mapwalls, Range<int16_t> mapborders)
    {
        hbounds = -mapwalls;
        vbounds = -mapborders;
        clamp();
    }

    Point<double> Camera::bounded(Point<double> position) const
    {
        auto bound = [](double value, const Range<int16_t>& bounds, int16_t extent) {
            double low = bounds.second() + extent;
            double high = bounds.first();
            if (high < low) return (low + high) / 2;
            return std::clamp(value, low, high);
        };
        return {
            bound(position.x(), hbounds, Constants::worldwidth()),
            bound(position.y(), vbounds, Constants::worldheight())
        };
    }

    void Camera::clamp()
    {
        Point<double> next = bounded({x.get(), y.get()});
        x.set(next.x());
        y.set(next.y());
    }

    Point<int16_t> Camera::position() const
    {
        auto shortx = static_cast<int16_t>(std::round(x.get()));
        auto shorty = static_cast<int16_t>(std::round(y.get()));
        return { shortx, shorty };
    }

    Point<int16_t> Camera::position(float alpha) const
    {
        auto interx = static_cast<int16_t>(std::round(x.get(alpha)));
        auto intery = static_cast<int16_t>(std::round(y.get(alpha)));
        return { interx, intery };
    }

    Point<double> Camera::realposition(float alpha) const
    {
        return { x.get(alpha), y.get(alpha) };
    }
}

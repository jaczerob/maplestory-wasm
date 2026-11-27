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
#include "TextLayout.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace jrc
{
    namespace
    {
        int16_t whole(float pixels)
        {
            return static_cast<int16_t>(std::lround(pixels));
        }

        class Builder
        {
        public:
            Builder(const TextLayout::Advances& advances, int16_t linespace, Text::Alignment alignment,
                int16_t maxwidth, bool formatted)
                : advances(advances), linespace(linespace), alignment(alignment),
                maxwidth(maxwidth == 0 ? 800 : maxwidth), formatted(formatted), ay(linespace) {}

            size_t add(const char* text, size_t prev, size_t first, size_t last);
            Text::Layout finish(size_t first, size_t last);

        private:
            void add_word(size_t first, size_t last, Text::Font font, Text::Color color);
            void add_line();

            const TextLayout::Advances& advances;
            int16_t linespace;
            Text::Alignment alignment;
            int16_t maxwidth;
            bool formatted;

            Text::Font fontid = Text::NUM_FONTS;
            Text::Color color = Text::NUM_COLORS;
            float ax = 0;
            int16_t ay;
            float width = 0;
            int16_t endy = 0;

            std::vector<Text::Layout::Line> lines;
            std::vector<Text::Layout::Word> words;
            std::vector<float> positions;
        };

        size_t Builder::add(const char* text, size_t prev, size_t first, size_t last)
        {
            if (first == last)
            {
                return prev;
            }

            Text::Font  last_font  = fontid;
            Text::Color last_color = color;
            // Plain dialog text uses real newlines; Maple's escaped formatting remains optional.
            bool linebreak = text[first] == '\n' || text[first] == '\r';
            size_t skip = linebreak ? 1 : 0;
            if (formatted)
            {
                switch (text[first])
                {
                case '\\':
                    if (first + 1 < last)
                    {
                        switch (text[first + 1])
                        {
                        case 'n':
                            linebreak = true;
                            break;
                        case 'r':
                            linebreak = ax > 0;
                            break;
                        }
                        skip++;
                    }
                    skip++;
                    break;
                case '#':
                    if (first + 1 < last)
                    {
                        switch (text[first + 1])
                        {
                        case 'k':
                            color = Text::DARKGREY;
                            break;
                        case 'b':
                            color = Text::BLUE;
                            break;
                        case 'r':
                            color = Text::RED;
                            break;
                        case 'c':
                            color = Text::ORANGE;
                            break;
                        }
                        skip++;
                    }
                    skip++;
                    break;
                }
            }

            float wordwidth = 0;
            if (!linebreak)
            {
                for (size_t i = first; i < last; ++i)
                {
                    wordwidth += TextLayout::advance(advances, text[i]);

                    if (wordwidth > maxwidth)
                    {
                        if (last - first == 1)
                        {
                            return last;
                        }
                        else
                        {
                            // Split after at least one glyph so a glyph wider than maxwidth cannot recurse forever.
                            const size_t split = std::max(i, first + 1);
                            prev = add(text, prev, first, split);
                            return add(text, prev, split, last);
                        }
                    }
                }
            }

            bool newword = skip > 0;
            bool newline = linebreak || ax + wordwidth > maxwidth;
            if (newword || newline)
            {
                add_word(prev, first, last_font, last_color);
            }
            if (newline)
            {
                add_line();

                endy = ay;
                ax = 0;
                ay += linespace;
            }

            for (size_t pos = first; pos < last; ++pos)
            {
                char c = text[pos];

                positions.push_back(ax);

                if (pos < first + skip || (newline && c == ' '))
                    continue;

                ax += TextLayout::advance(advances, c);
                width = std::max(width, ax);
            }

            if (newword || newline)
            {
                return first + skip;
            }
            else
            {
                return prev;
            }
        }

        Text::Layout Builder::finish(size_t first, size_t last)
        {
            add_word(first, last, fontid, color);
            add_line();

            positions.push_back(ax);
            return { lines, positions, whole(width), ay, whole(ax), endy };
        }

        void Builder::add_word(size_t word_first, size_t word_last, Text::Font word_font, Text::Color word_color)
        {
            words.push_back({ word_first, word_last, word_font, word_color });
        }

        void Builder::add_line()
        {
            int16_t line_x = 0;
            switch (alignment)
            {
            case Text::CENTER:
                line_x -= whole(ax) / 2;
                break;
            case Text::RIGHT:
                line_x -= whole(ax);
                break;
            default:
                break;
            }

            lines.push_back({ words, { line_x, ay } });
            words.clear();
        }
    }

    Text::Layout TextLayout::build(const std::string& text, const Advances& advances, int16_t linespace,
        Text::Alignment alignment, int16_t maxwidth, bool formatted)
    {
        size_t length = text.length();
        if (length == 0)
        {
            return {};
        }

        Builder builder(advances, linespace, alignment, maxwidth, formatted);

        const char* p_text = text.c_str();

        size_t first = 0;
        size_t offset = 0;
        while (offset < length)
        {
            size_t last = text.find_first_of(" \\#\n\r", offset + 1);
            if (last == std::string::npos)
                last = length;

            first = builder.add(p_text, first, offset, last);
            offset = last;
        }

        return builder.finish(first, offset);
    }
}

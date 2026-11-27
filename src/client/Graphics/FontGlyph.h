#pragma once

#include "TextDensity.h"

#include "ft2build.h"
#include FT_FREETYPE_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace jrc
{
    namespace FontGlyph
    {
        struct Glyph
        {
            // Horizontal advance in logical pixels, keeping the raster's fraction.
            float advance_x;
            int16_t advance_y;
            float left;
            float top;
            int width;
            int height;
            int padded_width;
            int padded_height;
            std::vector<uint8_t> coverage;
        };

        struct Font
        {
            int line_height = 0;
            int raster_height = 0;
            // FreeType ascender and descender (as a positive depth) at the logical size, in pixels.
            int ascent = 0;
            int descent = 0;
            std::vector<Glyph> glyphs;
        };

        // Packs font strips into atlas rows from the top; bitmaps use the space below bottom().
        struct AtlasRows
        {
            int x = 0;
            int y = 1;
            int row_height = 0;

            // Top-left corner for a strip, or nullopt when it does not fit (the rows stay unchanged).
            std::optional<std::pair<int, int>> place(int width, int height, int atlas_width, int atlas_height)
            {
                if (width > atlas_width || height > atlas_height) return std::nullopt;
                const bool wrap = x + width > atlas_width;
                const int top = wrap ? y + row_height : y;
                const int row = std::max(wrap ? 0 : row_height, height);
                if (top + row > atlas_height) return std::nullopt;
                const std::pair<int, int> corner{wrap ? 0 : x, top};
                x = corner.first + width;
                y = top;
                row_height = row;
                return corner;
            }

            int bottom() const { return y + row_height; }
        };

        // Distance between baselines; the first baseline also sits this far below the draw position.
        inline int16_t linespace(int line_height)
        {
            return static_cast<int16_t>(line_height * 1.35 + 1);
        }

        inline std::optional<Font> load(FT_Face face, FT_UInt pixel_width, FT_UInt logical_height, FT_UInt scale =
            static_cast<FT_UInt>(TextDensity::RASTER_SCALE))
        {
            if (!face || logical_height == 0 || scale == 0 ||
                pixel_width > std::numeric_limits<FT_UInt>::max() / scale ||
                logical_height > std::numeric_limits<FT_UInt>::max() / scale)
                return std::nullopt;

            Font font;
            font.glyphs.reserve(96);
            if (FT_Set_Pixel_Sizes(face, pixel_width, logical_height)) return std::nullopt;
            font.ascent = static_cast<int>((face->size->metrics.ascender + 63) >> 6);
            font.descent = static_cast<int>((63 - face->size->metrics.descender) >> 6);
            for (unsigned char code = 32; code < 128; ++code)
            {
                if (FT_Load_Char(face, code, FT_LOAD_RENDER)) return std::nullopt;
                const FT_GlyphSlot slot = face->glyph;
                font.line_height = std::max(font.line_height, static_cast<int>(slot->bitmap.rows));
                font.glyphs.push_back({
                    0,
                    static_cast<int16_t>(slot->advance.y >> 6),
                    0, 0, 0, 0, 0, 0, {}
                });
            }

            if (FT_Set_Pixel_Sizes(face, pixel_width * scale, logical_height * scale))
                return std::nullopt;

            for (size_t i = 0; i < font.glyphs.size(); ++i)
            {
                if (FT_Load_Char(face, static_cast<FT_ULong>(i + 32), FT_LOAD_RENDER)) return std::nullopt;
                const FT_Bitmap& bitmap = face->glyph->bitmap;
                Glyph& glyph = font.glyphs[i];
                glyph.advance_x = static_cast<float>(face->glyph->advance.x) / 64 / scale;
                glyph.width = static_cast<int>(bitmap.width);
                glyph.height = static_cast<int>(bitmap.rows);
                glyph.padded_width = glyph.width + 2;
                glyph.padded_height = glyph.height + 2;
                glyph.left = static_cast<float>(face->glyph->bitmap_left) / scale;
                glyph.top = static_cast<float>(face->glyph->bitmap_top) / scale;
                font.raster_height = std::max(font.raster_height, glyph.height);
                glyph.coverage.resize(static_cast<size_t>(glyph.padded_width) * glyph.padded_height, 0);

                if (glyph.width == 0 || glyph.height == 0) continue;
                if (bitmap.pixel_mode != FT_PIXEL_MODE_GRAY || bitmap.num_grays <= 1 || !bitmap.buffer)
                    return std::nullopt;

                const int pitch = std::abs(bitmap.pitch);
                if (pitch < glyph.width) return std::nullopt;
                for (int y = 0; y < glyph.height; ++y)
                {
                    int source_y = bitmap.pitch < 0 ? glyph.height - 1 - y : y;
                    const uint8_t* row = bitmap.buffer + source_y * pitch;
                    for (int x = 0; x < glyph.width; ++x)
                    {
                        uint8_t value = row[x];
                        glyph.coverage[static_cast<size_t>(y + 1) * glyph.padded_width + x + 1] =
                            static_cast<uint8_t>(static_cast<unsigned>(value) * 255 / (bitmap.num_grays - 1));
                    }
                }
            }

            return font;
        }
    }
}

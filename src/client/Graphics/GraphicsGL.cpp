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
#include "GraphicsGL.h"
#include "RgbaTexture.h"
#include "DrawBounds.h"
#include "FontGlyph.h"
#include "RenderBatch.h"

#include "../Configuration.h"
#include "../Console.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace jrc
{
    GraphicsGL::GraphicsGL()
    {
        locked = false;
    }

    Error GraphicsGL::init()
    {
        if (glewInit())
        {
            return Error::GLEW;
        }

        if (FT_Init_FreeType(&ftlibrary))
        {
            return Error::FREETYPE;
        }

        GLint result = GL_FALSE;

        GLuint vs = glCreateShader(GL_VERTEX_SHADER);
        const char *vs_source =
            "precision highp float;\n"
            "attribute vec4 coord;"
            "attribute vec4 color;"
            "attribute vec4 bounds;"
            "attribute vec2 texels_per_unit;"
            "attribute float bilinear;"
            "varying vec2 texpos;"
            "varying vec4 colormod;"
            "varying vec4 texbounds;"
            "varying vec2 footprint;"
            "uniform vec2 screensize;"
            "uniform vec2 pixels_per_unit;"
            "uniform int yoffset;"

            "void main(void) {"
            "    float x = -1.0 + coord.x * 2.0 / screensize.x;"
            "    float y = 1.0 - (coord.y + float(yoffset)) * 2.0 / screensize.y;"
            "    gl_Position = vec4(x, y, 0.0, 1.0);"
            "    texpos = coord.zw;"
            "    colormod = color;"
            "    texbounds = bounds + vec4(0.5, 0.5, -0.5, -0.5);"
            // A bilinear quad covers at least one texel per pixel, so bitmap_color filters it smoothly.
            "    footprint = max(texels_per_unit / pixels_per_unit, vec2(bilinear));"
            "}";
        glShaderSource(vs, 1, &vs_source, NULL);
        glCompileShader(vs);
        glGetShaderiv(vs, GL_COMPILE_STATUS, &result);
        if (!result)
        {
            char infoLog[512];
            glGetShaderInfoLog(vs, 512, NULL, infoLog);
            Console::get().print("Vertex shader compilation failed: " + std::string(infoLog));
            return Error::VERTEX_SHADER;
        }

        GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
        const char *fs_source =
            "precision highp float;\n"
            "varying vec2 texpos;"
            "varying vec4 colormod;"
            "varying vec4 texbounds;"
            "varying vec2 footprint;"
            "uniform sampler2D texture;"
            "uniform vec2 atlassize;"
            "uniform int fontregion;"
            "float font_alpha(vec2 p) {"
            "    vec2 pixel = p - vec2(0.5);"
            "    vec2 base = floor(pixel);"
            "    vec2 f = fract(pixel);"
            "    vec2 a = (base + vec2(0.5)) / atlassize;"
            "    vec2 b = (base + vec2(1.5)) / atlassize;"
            "    float tl = texture2D(texture, a).r;"
            "    float tr = texture2D(texture, vec2(b.x, a.y)).r;"
            "    float bl = texture2D(texture, vec2(a.x, b.y)).r;"
            "    float br = texture2D(texture, b).r;"
            "    return mix(mix(tl, tr, f.x), mix(bl, br, f.x), f.y);"
            "}"
            // Averages four taps over the pixel's footprint so a shrunk glyph raster does not alias;
            // the spread stays inside each glyph's one-texel padding.
            "float font_coverage(vec2 p) {"
            "    vec2 d = clamp((footprint - vec2(1.0)) * 0.5, 0.0, 0.75);"
            "    return 0.25 * (font_alpha(p - d) + font_alpha(p + d) +"
            "        font_alpha(p + vec2(d.x, -d.y)) + font_alpha(p + vec2(-d.x, d.y)));"
            "}"
            // Keep transparent texels from darkening filtered edges under straight-alpha blending.
            "vec4 bitmap_sample(vec2 p) {"
            "    vec4 c = texture2D(texture, clamp(p, texbounds.xy, texbounds.zw) / atlassize);"
            "    return vec4(c.rgb * c.a, c.a);"
            "}"
            "vec4 bitmap_color(vec2 p) {"
            "    vec2 pixel = p - vec2(0.5);"
            "    vec2 coverage = max(min(footprint, vec2(1.0)), vec2(0.00001));"
            "    vec2 f = clamp((fract(pixel) - vec2(0.5)) / coverage + vec2(0.5), 0.0, 1.0);"
            "    vec2 a = floor(pixel) + vec2(0.5);"
            "    vec4 c = mix(mix(bitmap_sample(a), bitmap_sample(a + vec2(1.0, 0.0)), f.x),"
            "                 mix(bitmap_sample(a + vec2(0.0, 1.0)), bitmap_sample(a + vec2(1.0)), f.x), f.y);"
            "    return vec4(c.a > 0.0 ? c.rgb / c.a : vec3(0.0), c.a);"
            "}"

            "void main(void) {"
            "    if (texpos.y == 0.0) {"
            "        gl_FragColor = colormod;"
            "    } else if (texpos.y <= float(fontregion)) {"
            "        gl_FragColor = vec4(1.0, 1.0, 1.0, font_coverage(texpos)) * colormod;"
            "    } else {"
            "        gl_FragColor = bitmap_color(texpos) * colormod;"
            "    }"
            "}";
        glShaderSource(fs, 1, &fs_source, NULL);
        glCompileShader(fs);
        glGetShaderiv(fs, GL_COMPILE_STATUS, &result);
        if (!result)
        {
            char infoLog[512];
            glGetShaderInfoLog(fs, 512, NULL, infoLog);
            Console::get().print("Fragment shader compilation failed: " + std::string(infoLog));
            return Error::FRAGMENT_SHADER;
        }

        program = glCreateProgram();
        glAttachShader(program, vs);
        glAttachShader(program, fs);
        glLinkProgram(program);
        glGetProgramiv(program, GL_LINK_STATUS, &result);
        if (!result)
        {
            return Error::SHADER_PROGRAM;
        }

        attribute_coord    = glGetAttribLocation(program, "coord");
        attribute_color    = glGetAttribLocation(program, "color");
        attribute_bounds   = glGetAttribLocation(program, "bounds");
        attribute_texels_per_unit = glGetAttribLocation(program, "texels_per_unit");
        attribute_bilinear = glGetAttribLocation(program, "bilinear");
        uniform_texture    = glGetUniformLocation(program, "texture");
        uniform_atlassize  = glGetUniformLocation(program, "atlassize");
        uniform_screensize = glGetUniformLocation(program, "screensize");
        uniform_pixels_per_unit = glGetUniformLocation(program, "pixels_per_unit");
        uniform_yoffset    = glGetUniformLocation(program, "yoffset");
        uniform_fontregion = glGetUniformLocation(program, "fontregion");
        if (
            attribute_coord    == -1 ||
            attribute_color    == -1 ||
            attribute_bounds   == -1 ||
            attribute_texels_per_unit == -1 ||
            attribute_bilinear == -1 ||
            uniform_texture    == -1 ||
            uniform_atlassize  == -1 ||
            uniform_yoffset    == -1 ||
            uniform_screensize == -1 ||
            uniform_pixels_per_unit == -1
        ) {
            return Error::SHADER_VARS;
        }

        glGenBuffers(1, &vbo);
        glGenBuffers(1, &ibo);

        glGenTextures(1, &atlas);
        glBindTexture(GL_TEXTURE_2D, atlas);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(
            GL_TEXTURE_2D, 0, GL_RGBA, ATLASW, ATLASH, 0,
            GL_RGBA, GL_UNSIGNED_BYTE, nullptr
        );

        constexpr const char* FALLBACK_FONT_NORMAL = "/fonts/Arial/Arial.ttf";
        constexpr const char* FALLBACK_FONT_BOLD = "/fonts/Arial/Arial-Bold.ttf";
        std::string font_normal = Setting<FontPathNormal>().get().load();
        std::string font_bold = Setting<FontPathBold>().get().load();
        if (font_normal.empty() || font_bold.empty())
        {
            Console::get().print(
                "Warning: A font path is empty, check your settings file."
            );
        }

        if (font_normal.empty())
        {
            font_normal = FALLBACK_FONT_NORMAL;
        }
        if (font_bold.empty())
        {
            font_bold = FALLBACK_FONT_BOLD;
        }

        auto load_font = [&](const std::string& configured_path,
                             const char* fallback_path,
                             Text::Font id,
                             FT_UInt pixelw,
                             FT_UInt pixelh) {
            if (addfont(configured_path.c_str(), id, pixelw, pixelh))
            {
                return;
            }

            if (configured_path != fallback_path &&
                addfont(fallback_path, id, pixelw, pixelh))
            {
                Console::get().print(
                    "Failed to load font '" + configured_path +
                    "', using fallback '" + std::string(fallback_path) + "'."
                );
                return;
            }

            Console::get().print(
                "Failed to load font '" + configured_path +
                "' and fallback '" + std::string(fallback_path) + "'."
            );
        };

        load_font(font_normal, FALLBACK_FONT_NORMAL, Text::A11L, 0, 11);
        load_font(font_normal, FALLBACK_FONT_NORMAL, Text::A11M, 0, 11);
        load_font(font_bold,   FALLBACK_FONT_BOLD,   Text::A11B, 0, 11);
        load_font(font_normal, FALLBACK_FONT_NORMAL, Text::A12M, 0, 12);
        load_font(font_bold,   FALLBACK_FONT_BOLD,   Text::A12B, 0, 12);
        load_font(font_normal, FALLBACK_FONT_NORMAL, Text::A13M, 0, 13);
        load_font(font_bold,   FALLBACK_FONT_BOLD,   Text::A13B, 0, 13);
        load_font(font_normal, FALLBACK_FONT_NORMAL, Text::A18M, 0, 18);

        fontymax = static_cast<GLshort>(fontrows.bottom());

        leftovers = QuadTree<size_t, Leftover>([](const Leftover& first, const Leftover& second) {
            bool wcomp = first.width() >= second.width();
            bool hcomp = first.height() >= second.height();
            if (wcomp && hcomp)
            {
                return QuadTree<size_t, Leftover>::RIGHT;
            }
            else if (wcomp)
            {
                return QuadTree<size_t, Leftover>::DOWN;
            }
            else if (hcomp)
            {
                return QuadTree<size_t, Leftover>::UP;
            }
            else
            {
                return QuadTree<size_t, Leftover>::LEFT;
            }
        });

        return Error::NONE;
    }

    bool GraphicsGL::addfont(const char* name, Text::Font id, FT_UInt pixelw, FT_UInt pixelh)
    {
        FT_Face face = nullptr;
        if (FT_New_Face(ftlibrary, name, 0, &face))
        {
            return false;
        }
        struct FaceGuard
        {
            FT_Face face;
            ~FaceGuard() { FT_Done_Face(face); }
        } guard{face};

        auto loaded = FontGlyph::load(face, pixelw, pixelh);
        if (!loaded) return false;
        const FontGlyph::Font& raster = *loaded;

        int width = 0;
        for (const FontGlyph::Glyph& glyph : raster.glyphs)
            width += glyph.padded_width;
        const auto corner = fontrows.place(width, raster.raster_height + 2, ATLASW, ATLASH);
        if (!corner) return false;
        const auto [x, y] = *corner;

        fonts[id] = Font(static_cast<GLshort>(width), static_cast<GLshort>(raster.line_height),
            static_cast<int16_t>(raster.ascent), static_cast<int16_t>(raster.descent));

        GLshort ox = static_cast<GLshort>(x);
        GLshort oy = static_cast<GLshort>(y);
        for (size_t i = 0; i < raster.glyphs.size(); ++i)
        {
            const FontGlyph::Glyph& glyph = raster.glyphs[i];
#ifdef MS_PLATFORM_WASM
            std::vector<uint8_t> rgba_buffer(glyph.coverage.size() * 4);
            for (size_t p = 0; p < glyph.coverage.size(); ++p)
                rgba_buffer[p * 4] = rgba_buffer[p * 4 + 1] =
                    rgba_buffer[p * 4 + 2] = rgba_buffer[p * 4 + 3] = glyph.coverage[p];
            glTexSubImage2D(GL_TEXTURE_2D, 0, ox, oy, glyph.padded_width, glyph.padded_height,
                GL_RGBA, GL_UNSIGNED_BYTE, rgba_buffer.data());
#else
            glTexSubImage2D(GL_TEXTURE_2D, 0, ox, oy, glyph.padded_width, glyph.padded_height,
                GL_RED, GL_UNSIGNED_BYTE, glyph.coverage.data());
#endif

            Offset offset = Offset(ox + 1, oy + 1, glyph.width, glyph.height);
            fonts[id].advances[i + 32] = glyph.advance_x;
            fonts[id].chars[i + 32] = {
                static_cast<GLfloat>(glyph.width) / TextDensity::RASTER_SCALE,
                static_cast<GLfloat>(glyph.height) / TextDensity::RASTER_SCALE,
                glyph.left, glyph.top, offset };

            ox += static_cast<GLshort>(glyph.padded_width);
        }

        return true;
    }

    void GraphicsGL::reinit()
    {
        glUseProgram(program);

        glUniform1i(uniform_yoffset, Constants::VIEWYOFFSET);
        glUniform1i(uniform_fontregion, fontymax);
        glUniform2f(uniform_atlassize, ATLASW, ATLASH);
        set_screensize(Constants::viewwidth(), Constants::viewheight());

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glBindTexture(GL_TEXTURE_2D, atlas);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

        clearinternal();
    }

    void GraphicsGL::set_screensize(int16_t width, int16_t height)
    {
        glUseProgram(program);
        glUniform2f(uniform_screensize, width, height);
        glUniform2f(uniform_pixels_per_unit,
            static_cast<GLfloat>(Constants::framebufferwidth()) / width,
            static_cast<GLfloat>(Constants::framebufferheight()) / height);
    }

    Rectangle<int16_t> GraphicsGL::screen() const
    {
        return transform.inverse({
            0,
            ui_projection ? Constants::viewwidth() : Constants::worldwidth(),
            -Constants::VIEWYOFFSET,
            static_cast<int16_t>(-Constants::VIEWYOFFSET +
                (ui_projection ? Constants::viewheight() : Constants::worldheight()))
        });
    }

    void GraphicsGL::add_quad(GLfloat l, GLfloat r, GLfloat t, GLfloat b, const Offset& offset,
        const Color& color, GLfloat angle)
    {
        quads.emplace_back(transform.apply_x(l), transform.apply_x(r), transform.apply_y(t), transform.apply_y(b),
            offset, color, angle, smooth);
    }

    void GraphicsGL::set_ui_projection(bool enabled)
    {
        if (enabled && !ui_projection && !locked)
            ui_start = quads.size();
        ui_projection = enabled;
    }

    void GraphicsGL::clearinternal()
    {
        border = Point<GLshort>(0, fontymax);
        yrange = Range<GLshort>();

        offsets.clear();
        rgba_offsets.clear();
        leftovers.clear();
        rlid   = 1;
        wasted = 0;
    }

    void GraphicsGL::clear()
    {
        size_t used = ATLASW * border.y() + border.x() * yrange.second();
        double usedpercent = static_cast<double>(used) / (ATLASW * ATLASH);
        if (usedpercent > 80.0)
        {
            clearinternal();
        }
    }

    void GraphicsGL::addbitmap(const nl::bitmap& bmp)
    {
        getoffset(bmp);
    }

    std::pair<GLshort, GLshort> GraphicsGL::allocate(GLshort w, GLshort h)
    {
        GLshort x = 0;
        GLshort y = 0;
        auto value = Leftover(x, y, w, h);
        size_t lid = leftovers.findnode(value, [](const Leftover& val, const Leftover& leaf){
            return val.width() <= leaf.width() && val.height() <= leaf.height();
        });

        if (lid > 0)
        {
            const Leftover& leftover = leftovers[lid];

            x = leftover.l;
            y = leftover.t;

            GLshort wdelta = leftover.width() - w;
            GLshort hdelta = leftover.height() - h;

            leftovers.erase(lid);

            wasted -= w * h;

            if (wdelta >= MINLOSIZE && hdelta >= MINLOSIZE)
            {
                leftovers.add(rlid, Leftover(x + w, y + h, wdelta, hdelta));
                rlid++;

                if (w >= MINLOSIZE)
                {
                    leftovers.add(rlid, Leftover(x, y + h, w, hdelta));
                    rlid++;
                }

                if (h >= MINLOSIZE)
                {
                    leftovers.add(rlid, Leftover(x + w, y, wdelta, h));
                    rlid++;
                }
            }
            else if (wdelta >= MINLOSIZE)
            {
                leftovers.add(rlid, Leftover(x + w, y, wdelta, h + hdelta));
                rlid++;
            }
            else if (hdelta >= MINLOSIZE)
            {
                leftovers.add(rlid, Leftover(x, y + h, w + wdelta, hdelta));
                rlid++;
            }
        }
        else
        {
            if (border.x() + w > ATLASW)
            {
                border.set_x(0);
                border.shift_y(yrange.second());
                if (border.y() + h > ATLASH)
                {
                    clearinternal();
                }
                else
                {
                    yrange = Range<GLshort>();
                }
            }
            x = border.x();
            y = border.y();

            border.shift_x(w);

            if (h > yrange.second())
            {
                if (x >= MINLOSIZE && h - yrange.second() >= MINLOSIZE)
                {
                    leftovers.add(rlid, Leftover(0, yrange.first(), x, h - yrange.second()));
                    rlid++;
                }

                wasted += x * (h - yrange.second());

                yrange = { y + h, h };
            }
            else if (h < yrange.first() - y)
            {
                if (w >= MINLOSIZE && yrange.first() - y - h >= MINLOSIZE)
                {
                    leftovers.add(rlid, Leftover(x, y + h, w, yrange.first() - y - h));
                    rlid++;
                }

                wasted += w * (yrange.first() - y - h);
            }
        }

        /*
        size_t used = ATLASW * border.y() + border.x() * yrange.second();
        double usedpercent = static_cast<double>(used) / (ATLASW * ATLASH);
        double wastedpercent = static_cast<double>(wasted) / used;
        Console::get().print("Used: " + std::to_string(usedpercent) + ", wasted: " + std::to_string(wastedpercent));
        */

        return {x, y};
    }

    const GraphicsGL::Offset& GraphicsGL::getoffset(const nl::bitmap& bmp)
    {
        size_t id = bmp.id();
        auto offiter = offsets.find(id);
        if (offiter != offsets.end())
        {
            return offiter->second;
        }

        GLshort w = bmp.width();
        GLshort h = bmp.height();

        if (w <= 0 || h <= 0)
        {
            return nulloffset;
        }

        if (!bmp.data())
        {
            return nulloffset;
        }

        const auto [x, y] = allocate(w, h);
#ifdef MS_PLATFORM_WASM
        // WebGL 2 does not support GL_BGRA, so we need to manually swap the channels
        // from BGRA (what the game uses) to RGBA (what WebGL expects).
        int32_t len = w * h * 4;
        std::vector<uint8_t> rgba_buffer(len);
        const uint8_t* src = (const uint8_t*)bmp.data();
        for (int i = 0; i < len; i += 4)
        {
            rgba_buffer[i] = src[i + 2];     // R = B
            rgba_buffer[i + 1] = src[i + 1]; // G = G
            rgba_buffer[i + 2] = src[i];     // B = R
            rgba_buffer[i + 3] = src[i + 3]; // A = A
        }
        glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba_buffer.data());
#else
        glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_BGRA, GL_UNSIGNED_BYTE, bmp.data());
#endif
        return offsets.emplace(
            std::piecewise_construct,
            std::forward_as_tuple(id),
            std::forward_as_tuple(x, y, w, h)
        ).first->second;
    }

    void GraphicsGL::draw(const nl::bitmap& bmp, const Rectangle<int16_t>& rect,
        const Color& color, float angle)
    {
        if (locked)
        {
            return;
        }

        if (color.invisible())
        {
            return;
        }

        if (!rect.overlaps(screen()))
        {
            return;
        }

        add_quad(rect.l(), rect.r(), rect.t(), rect.b(), getoffset(bmp), color, angle);
    }

    void GraphicsGL::draw_clipped(const nl::bitmap& bmp, const Rectangle<int16_t>& rect,
        const Color& color, Range<int16_t> vertical)
    {
        if (locked || color.invisible() || !rect.overlaps(screen()) || rect.b() <= rect.t()) return;
        const int16_t top = std::max(rect.t(), vertical.first());
        const int16_t bottom = std::min(rect.b(), vertical.second());
        if (top >= bottom) return;
        Offset offset = getoffset(bmp);
        const int32_t texture_height = offset.b - offset.t;
        offset.b = offset.t + static_cast<int16_t>(texture_height * (bottom - rect.t()) / (rect.b() - rect.t()));
        offset.t += static_cast<int16_t>(texture_height * (top - rect.t()) / (rect.b() - rect.t()));
        add_quad(rect.l(), rect.r(), top, bottom, offset, color, 0.0f);
    }

    void GraphicsGL::draw_region(const nl::bitmap& bmp, const Rectangle<int16_t>& rect,
        const Color& color, Rectangle<int16_t> source)
    {
        if (locked || color.invisible() || !rect.overlaps(screen()) ||
            source.l() < 0 || source.t() < 0 || source.r() <= source.l() || source.b() <= source.t() ||
            source.r() > bmp.width() || source.b() > bmp.height()) return;
        Offset offset = getoffset(bmp);
        if (offset.r - offset.l < source.r() || offset.b - offset.t < source.b()) return;
        offset.l += source.l();
        offset.r = offset.l + source.width();
        offset.t += source.t();
        offset.b = offset.t + source.height();
        add_quad(rect.l(), rect.r(), rect.t(), rect.b(), offset, color, 0.0f);
    }

    void GraphicsGL::draw_rgba(size_t id, int16_t width, int16_t height, const uint8_t* pixels,
        const Rectangle<int16_t>& rect, const Color& color)
    {
        if (locked || color.invisible() || !pixels || width <= 0 || height <= 0 || !rect.overlaps(screen())) return;
        auto offset = rgba_offsets.find(id);
        if (offset == rgba_offsets.end())
        {
            const auto [x, y] = allocate(width, height);
            glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
            offset = rgba_offsets.emplace(id, Offset(x, y, width, height)).first;
        }
        add_quad(rect.l(), rect.r(), rect.t(), rect.b(), offset->second, color, 0.0f);
    }

    Text::Layout GraphicsGL::createlayout(const std::string& text, Text::Font id,
        Text::Alignment alignment, int16_t maxwidth, bool formatted)
    {
        const Font& font = fonts[id];
        return TextLayout::build(text, font.advances, font.linespace(), alignment, maxwidth, formatted);
    }

    void GraphicsGL::drawtext(const DrawArgument& args, const std::string& text,
        const Text::Layout& layout, Text::Font id, Text::Color colorid, Text::Background background,
        const Range<int16_t>* vertical) {

        if (locked)
        {
            return;
        }

        const Color& color = args.get_color();

        if (text.empty() || color.invisible())
        {
            return;
        }

        const Font& font = fonts[id];

        GLshort x = args.getpos().x();
        GLshort y = args.getpos().y();
        // Glyphs scale about the draw point; mirrored arguments still draw readable text.
        const GLfloat sx = std::abs(args.get_xscale()), sy = std::abs(args.get_yscale());
        GLshort w = layout.width();
        GLshort h = layout.height();

        switch (background)
        {
        case Text::NONE:
            break;
        case Text::NAMETAG:
            for (const Text::Layout::Line& line : layout)
            {
                GLshort left = x + line.position.x() - 2;
                GLshort right = left + w + 3;
                GLshort top = y + line.position.y() - font.linespace() + 5;
                GLshort bottom = top + h - 2;
                Color ntcolor{ 0.0f, 0.0f, 0.0f, 0.6f };

                if (vertical)
                {
                    top = std::max<GLshort>(top, vertical->first());
                    bottom = std::min<GLshort>(bottom, vertical->second());
                    if (top >= bottom)
                        continue;
                }
                add_quad(left, right, top, bottom, nulloffset, ntcolor, 0.0f);
                add_quad(left - 1, left, top + 1, bottom - 1, nulloffset, ntcolor, 0.0f);
                add_quad(right, right + 1, top + 1, bottom - 1, nulloffset, ntcolor, 0.0f);
            }
            break;
        default:
            break;
        }

        constexpr GLfloat colors[Text::NUM_COLORS][3] =
        {
            { 0.0f,  0.0f,  0.0f  }, // Black
            { 1.0f,  1.0f,  1.0f  }, // White
            { 1.0f,  1.0f,  0.0f  }, // Yellow
            { 0.0f,  0.0f,  1.0f  }, // Blue
            { 1.0f,  0.0f,  0.0f  }, // Red
            { 0.8f,  0.3f,  0.3f  }, // DarkRed
            { 0.5f,  0.25f, 0.0f  }, // Brown
            { 0.5f,  0.5f,  0.5f  }, // Lightgrey
            { 0.25f, 0.25f, 0.25f }, // Darkgrey
            { 1.0f,  0.5f,  0.0f  }, // Orange
            { 0.0f,  0.75f, 1.0f  }, // Mediumblue
            { 0.5f,  0.0f,  0.5f  }, // Violet
            { 0x3A / 255.0f, 0x42 / 255.0f, 0x52 / 255.0f }, // Slate #3A4252
            { 0x7A / 255.0f, 0x81 / 255.0f, 0x8B / 255.0f }, // Muted #7A818B
            { 0xEE / 255.0f, 0x75 / 255.0f, 0x46 / 255.0f }, // Accent #EE7546
            { 0xC6 / 255.0f, 0xF0 / 255.0f, 0x7A / 255.0f }  // ExpGreen #C6F07A
        };

        for (const Text::Layout::Line& line : layout)
        {
            Point<int16_t> position = line.position;

            for (const Text::Layout::Word& word : line.words)
            {
                GLfloat ax = position.x() + layout.exact_advance(word.first);
                GLshort ay = position.y();

                const GLfloat* wordcolor;
                if (word.color < Text::NUM_COLORS)
                {
                    wordcolor = colors[word.color];
                }
                else
                {
                    wordcolor = colors[colorid];
                }
                Color abscolor = color * Color{ wordcolor[0], wordcolor[1], wordcolor[2], 1.0f };

                for (size_t pos = word.first; pos < word.last; ++pos)
                {
                    const char c = text[pos];
                    const Font::Char& ch = font.glyph(c);

                    GLfloat chx = x + (ax + ch.bl) * sx;
                    GLfloat chy = y + (ay - ch.bt) * sy;
                    GLfloat chw = ch.bw * sx;
                    GLfloat chh = ch.bh * sy;

                    if (ax == 0 && c == ' ')
                    {
                        continue;
                    }

                    ax += TextLayout::advance(font.advances, c);

                    if (chw <= 0 || chh <= 0)
                    {
                        continue;
                    }

                    GLfloat bottom = chy + chh;
                    Offset glyph = ch.offset;
                    if (vertical)
                    {
                        GLfloat top = std::max(chy, static_cast<GLfloat>(vertical->first()));
                        bottom = std::min(bottom, static_cast<GLfloat>(vertical->second()));
                        if (top >= bottom)
                            continue;
                        auto uv = TextDensity::clipped_uv(0.0f, chh, top - chy, bottom - chy);
                        glyph.t += static_cast<GLshort>(uv.first);
                        glyph.b = glyph.t + static_cast<GLshort>(uv.second - uv.first);
                        chy = top;
                    }
                    DrawBounds::check({static_cast<int16_t>(chx), static_cast<int16_t>(chx + chw),
                        static_cast<int16_t>(chy), static_cast<int16_t>(bottom)}, DrawBounds::Kind::TEXT);
                    add_quad(chx, chx + chw, chy, bottom, glyph, abscolor, 0.0f);
                }
            }
        }
    }

    void GraphicsGL::drawrectangle(int16_t x, int16_t y, int16_t w, int16_t h, float r, float g, float b, float a)
    {
        if (locked)
        {
            return;
        }

        Rectangle<int16_t> rect{x, static_cast<int16_t>(x + w), y, static_cast<int16_t>(y + h)};
        if (!rect.overlaps(screen())) return;
        if (a > 0.0f)
            DrawBounds::check(rect, DrawBounds::Kind::RECTANGLE);
        add_quad(x, x + w, y, y + h, nulloffset, Color{ r, g, b, a }, 0.0f);
    }

    void GraphicsGL::drawscreenfill(float r, float g, float b, float a)
    {
        Rectangle<int16_t> bounds = screen();
        drawrectangle(bounds.l(), bounds.t(), bounds.width(), bounds.height(), r, g, b, a);
    }

    void GraphicsGL::lock()
    {
        locked = true;
    }

    void GraphicsGL::unlock()
    {
        locked = false;
    }

    void GraphicsGL::flush(float opacity)
    {
        bool coverscene = opacity != 1.0f;
        if (coverscene)
        {
            float complement = 1.0f - opacity;
            Color color{ 0.0f, 0.0f, 0.0f, complement };
            Rectangle<int16_t> screen_rect{0, Constants::worldwidth(), -Constants::VIEWYOFFSET,
                static_cast<int16_t>(-Constants::VIEWYOFFSET + Constants::worldheight())};
            quads.emplace_back(screen_rect.l(), screen_rect.r(), screen_rect.t(), screen_rect.b(), nulloffset, color, 0.0f);
        }

        glClearColor(1.0, 1.0, 1.0, 1.0);
        glClear(GL_COLOR_BUFFER_BIT);

        glEnableVertexAttribArray(attribute_coord);
        glEnableVertexAttribArray(attribute_color);
        glEnableVertexAttribArray(attribute_bounds);
        glEnableVertexAttribArray(attribute_texels_per_unit);
        glEnableVertexAttribArray(attribute_bilinear);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        RenderBatch::each(ui_start, quads.size(), coverscene, [this](RenderBatch::Batch batch) {
            bool ui = batch.space == RenderBatch::Space::UI;
            drawrange(batch.first, batch.count,
                ui ? Constants::viewwidth() : Constants::worldwidth(),
                ui ? Constants::viewheight() : Constants::worldheight());
        });

        glDisableVertexAttribArray(attribute_coord);
        glDisableVertexAttribArray(attribute_color);
        glDisableVertexAttribArray(attribute_bounds);
        glDisableVertexAttribArray(attribute_texels_per_unit);
        glDisableVertexAttribArray(attribute_bilinear);
        glBindBuffer(GL_ARRAY_BUFFER, 0);

        if (coverscene)
        {
            quads.pop_back();
        }

    }

    void GraphicsGL::drawrange(size_t first, size_t count, int16_t width, int16_t height)
    {
        set_screensize(width, height);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(count * sizeof(Quad)), quads.data() + first, GL_STREAM_DRAW);
        glVertexAttribPointer(attribute_coord, 4, GL_FLOAT, GL_FALSE, sizeof(Quad::Vertex), 0);
        glVertexAttribPointer(attribute_color, 4, GL_FLOAT, GL_FALSE, sizeof(Quad::Vertex),
            (const void*)offsetof(Quad::Vertex, c));
        glVertexAttribPointer(attribute_bounds, 4, GL_SHORT, GL_FALSE, sizeof(Quad::Vertex),
            (const void*)offsetof(Quad::Vertex, bounds));
        glVertexAttribPointer(attribute_texels_per_unit, 2, GL_FLOAT, GL_FALSE, sizeof(Quad::Vertex),
            (const void*)offsetof(Quad::Vertex, texels_per_unit));
        glVertexAttribPointer(attribute_bilinear, 1, GL_FLOAT, GL_FALSE, sizeof(Quad::Vertex),
            (const void*)offsetof(Quad::Vertex, bilinear));
#ifdef MS_PLATFORM_WASM
        std::vector<GLushort> indices;
        indices.reserve(count * 6);
        for (size_t i = 0; i < count; ++i)
        {
            GLushort base = static_cast<GLushort>(i * 4);
            indices.insert(indices.end(), {base, static_cast<GLushort>(base + 1), static_cast<GLushort>(base + 2),
                base, static_cast<GLushort>(base + 2), static_cast<GLushort>(base + 3)});
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLushort), indices.data(), GL_STREAM_DRAW);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indices.size()), GL_UNSIGNED_SHORT, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
#else
        glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(count * Quad::LENGTH));
#endif
    }

    void GraphicsGL::clearscene()
    {
        if (!locked)
        {
            quads.clear();
            ui_start = 0;
            ui_projection = false;
            transform = {};
            smooth = false;
        }
    }

    void draw_rgba(size_t id, int16_t width, int16_t height, const uint8_t* pixels,
        const Rectangle<int16_t>& rect, const Color& color)
    {
        GraphicsGL::get().draw_rgba(id, width, height, pixels, rect, color);
    }

    void draw_solid(const Rectangle<int16_t>& rect, const Color& color)
    {
        GraphicsGL::get().drawrectangle(rect.l(), rect.t(), rect.width(), rect.height(),
            color.r(), color.g(), color.b(), color.a());
    }

    void set_draw_transform(const ScreenTransform& transform)
    {
        GraphicsGL::get().set_transform(transform);
    }
}

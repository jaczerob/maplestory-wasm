#include "support/assets.h"
#include <doctest/doctest.h>
#include "client/IO/Components/NpcText.h"
#include "client/IO/Components/NpcDialogLayout.h"
#include "client/Data/ItemData.h"
#include "nlnx/nx.hpp"

#include <fstream>
#include <iostream>

namespace
{
    struct Label { std::string text; jrc::Point<int16_t> position; jrc::Text::Color color; jrc::Text::Font font; };
    struct Image { nl::bitmap bitmap; jrc::Rectangle<int16_t> bounds; jrc::Range<int16_t> clip; };
    std::vector<Label> labels;
    std::vector<Image> images;

    void draw(const jrc::NpcText& text, int32_t y = 0, jrc::Range<int16_t> clip = {0, 1000})
    {
        labels.clear();
        images.clear();
        text.draw_clipped({0, y}, clip);
    }
    std::string drawn_text()
    {
        std::string result;
        for (const auto& label : labels) result += label.text;
        return result;
    }
}

namespace jrc
{
    // Capture the actual rich-text layout with deterministic font metrics;
    // all images and origins come from the bundled, read-only NX data.
    Text::Layout::Layout() {}
    Text::Text() : font(A12M), color(DARKGREY) {}
    Text::Text(Font f, Alignment a, Color c, const std::string& t, uint16_t mw, bool fm)
        : font(f), alignment(a), color(c), background(NONE), maxwidth(mw), formatted(fm), text(t) {}
    int16_t Text::width() const { return static_cast<int16_t>(text.size() * 6); }
    int16_t Text::height() const { return text.empty() ? 0 : 16; }
    void Text::change_color(Color value) { color = value; }
    void Text::draw_clipped(const DrawArgument& args, Range<int16_t>) const
    {
        if (!text.empty()) labels.push_back({text, args.getpos(), color, font});
    }
    Texture::Texture() {}
    Texture::Texture(nl::node source)
    {
        bitmap = source.get_bitmap();
        origin = source["origin"];
        dimensions = {static_cast<int16_t>(bitmap.width()), static_cast<int16_t>(bitmap.height())};
    }
    Texture::~Texture() {}
    bool Texture::is_valid() const { return bitmap.id() != 0; }
    int16_t Texture::width() const { return dimensions.x(); }
    int16_t Texture::height() const { return dimensions.y(); }
    Point<int16_t> Texture::get_origin() const { return origin; }
    void Texture::draw_clipped(const DrawArgument& args, Range<int16_t> clip) const
    {
        images.push_back({bitmap, args.get_rectangle(origin, dimensions), clip});
    }
}

TEST_CASE("NPC rich text preserves content and dialog navigation")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile items("Item.nx", nl::nx::item);
    test_support::NxFile strings("String.nx", nl::nx::string);
    using jrc::NpcText;
    using Layout = jrc::NpcDialogLayout;
    const std::string heading = "#fUI/UIWindow.img/QuestIcon/4/0#";
    const std::string exp = "#fUI/UIWindow.img/QuestIcon/8/0#";
    // Same reward page as Cosmic's Roger script, after name expansion.
    const std::string reward = "Okay, this is all I can teach you. I know it's sad but it is time to say good bye. "
        "Well take care if yourself and Good luck my friend!\r\n\r\n" + heading +
        "\r\n#v2010000# 3 " + jrc::ItemData::get(2010000).get_name() +
        "\r\n#v2010009# 3 " + jrc::ItemData::get(2010009).get_name() + "\r\n\r\n" + exp + " 10 exp";
    NpcText roger(reward, 320);
    draw(roger);
    REQUIRE_MESSAGE((images.size() == 4), "Roger must render a reward heading, two apples and EXP artwork");
    REQUIRE_MESSAGE((drawn_text().find("UI/") == std::string::npos), "Resource paths must never appear as visible text");
    REQUIRE_MESSAGE((drawn_text().find("Apple") != std::string::npos && drawn_text().find("10 exp") != std::string::npos),
        "Item names, quantities and experience must survive image parsing");
    REQUIRE_MESSAGE((images[0].bounds.t() > labels.front().position.y()), "Rewards must follow the prose on separate lines");
    REQUIRE_MESSAGE((images[1].bounds.b() <= images[2].bounds.t()), "Item rows must reserve their full icon height");
    REQUIRE_MESSAGE((images[2].bounds.b() < images[3].bounds.t()), "Blank lines before EXP must be preserved");
    REQUIRE_MESSAGE((images[1].bounds.l() == 0 && images[2].bounds.l() == 0), "Sprite origins must not offset inline icons");
    REQUIRE_MESSAGE((roger.width() <= 320), "Rich text must fit the dialog column");

    {
        // Export the exact source bitmaps for visual inspection, without
        // editing or generating anything inside assets/.
        for (size_t i = 0; i < images.size(); ++i)
        {
            const auto& bitmap = images[i].bitmap;
            std::ofstream file(test_support::artifact("reward-" + std::to_string(i) + ".bgra"), std::ios::binary);
            file.write(static_cast<const char*>(bitmap.data()), bitmap.width() * bitmap.height() * 4);
            std::cout << "Reward image " << i << ": " << bitmap.width() << 'x' << bitmap.height() << '\n';
        }
    }

    REQUIRE_MESSAGE((NpcText::image_tag_end(heading, 0) == heading.size()), "Macro expansion must preserve the entire image tag");
    REQUIRE_MESSAGE((NpcText::image_tag_end("#bblue#k", 0) == std::string::npos), "Color markup must not be classified as an image");
    REQUIRE_MESSAGE((NpcText::image_tag_end("#fUI/missing\r\nnext", 0) == std::string::npos), "Unterminated image tags must stop at the line boundary");
    NpcText equivalent_icons("#i2010000# #v2010000:#", 320);
    draw(equivalent_icons);
    REQUIRE_MESSAGE((images.size() == 2 && images[0].bitmap == images[1].bitmap), "Both item icon syntaxes must resolve the same image");
    NpcText missing("Before #fUI/missing# after\r\n#v999999999999999999999# safe", 320);
    draw(missing);
    REQUIRE_MESSAGE((images.empty() && drawn_text().find("after") != std::string::npos),
        "Missing artwork and overflowing item IDs must leave surrounding text readable");
    REQUIRE_MESSAGE((drawn_text().find("missing") == std::string::npos), "Missing resource paths must remain hidden");
    NpcText malformed("Before #fUI/missing\r\nAfter #", 320);
    draw(malformed);
    REQUIRE_MESSAGE((drawn_text().find("After #") != std::string::npos), "Malformed tags and trailing hashes must terminate safely");

    NpcText newlines("A\r\nB\nC\rD", 320);
    draw(newlines);
    REQUIRE_MESSAGE((labels.size() == 4 && labels[0].position.y() < labels[1].position.y()), "Actual network newlines must create lines");
    REQUIRE_MESSAGE((newlines.height() == NpcText("A\\r\\nB\\nC\\rD", 320).height()), "Escaped local newlines must match network newlines");
    REQUIRE_MESSAGE((NpcText("A\r\n\r\nB", 320).height() == 48), "Paragraph spacing must preserve blank lines");
    NpcText colors("#rRed #bBlue #kNormal #e1000#n", 320);
    draw(colors);
    REQUIRE_MESSAGE((labels.front().color == jrc::Text::RED), "NPC color controls must be rendered");
    REQUIRE_MESSAGE((labels.back().font == jrc::Text::A12B && labels.back().text == "1000"), "Bold controls must not eat following digits");
    REQUIRE_MESSAGE((NpcText("", 320).height() == 0), "Empty prompts must not retain previous layout height");
    NpcText narrow(heading + "\r\n#v2010000# Apple Apple Apple", 80);
    draw(narrow);
    REQUIRE_MESSAGE((narrow.width() <= 80 && images.front().bounds.width() <= 80), "Large artwork and text must wrap within a narrow column");
    NpcText long_word(std::string(20000, 'x'), 40);
    REQUIRE_MESSAGE((long_word.width() <= 40 && long_word.height() > 32767), "Long unbroken text must wrap without overflowing its height");
    draw(long_word, -long_word.height() + 32, {0, 32});
    REQUIRE_MESSAGE((!labels.empty() && labels.back().position.y() < 32), "The end of a long page must remain drawable after scrolling");
    NpcText unsupported("Caf\xc3\xa9", 320);
    draw(unsupported);
    REQUIRE_MESSAGE((drawn_text() == "Caf?"), "Unsupported UTF-8 must not index outside the ASCII font atlas");

    const jrc::Rectangle<int16_t> area(8, 1272, 8, 712);
    const auto short_page = Layout::compute(area, 1.0, true, roger.height());
    REQUIRE_MESSAGE((short_page.text.t() > short_page.dialog.t()), "First line must start below the dialog edge");
    const auto long_page = Layout::compute(area, 1.0, true, long_word.height());
    REQUIRE_MESSAGE((long_page.text.t() - long_page.dialog.t() == short_page.text.t() - short_page.dialog.t()),
        "Long pages must keep their first line reachable at scroll zero");
    REQUIRE_MESSAGE((long_page.dialog.height() <= area.height() * 6 / 10), "Dialog growth must leave the playfield visible");
    REQUIRE_MESSAGE((long_page.max_scroll + long_page.text.height() == long_word.height()), "Scrolling must reach the final line exactly");
    draw(roger, short_page.text.t(), {short_page.text.t(), short_page.text.b()});
    REQUIRE_MESSAGE((!labels.empty() && labels.front().position.y() == short_page.text.t()), "Initial text must not be positioned above its viewport");
    draw(equivalent_icons, -8, {0, 16});
    REQUIRE_MESSAGE((!images.empty() && images.front().clip.first() == 0 && images.front().clip.second() == 16),
        "Inline images must receive the same clipping viewport as the text");
    draw(equivalent_icons, -100, {0, 16});
    REQUIRE_MESSAGE((images.empty()), "Fully scrolled-out icons must not be drawn over the frame");

    const auto first = Layout::navigation(0x0100, true);
    REQUIRE_MESSAGE((!first.prev && first.next && !first.ok), "First pages must offer Next");
    const auto middle = Layout::navigation(0x0101, true);
    REQUIRE_MESSAGE((middle.prev && middle.next && !middle.ok), "Middle pages must offer Prev and Next");
    const auto last = Layout::navigation(0x0001, true);
    REQUIRE_MESSAGE((last.prev && !last.next && last.ok), "Roger's sendPrev reward page must offer Prev and OK");
    const auto only = Layout::navigation(0, true);
    REQUIRE_MESSAGE((!only.prev && !only.next && only.ok), "Single pages must offer OK");
    const auto legacy = Layout::navigation(0x0101, false);
    REQUIRE_MESSAGE((legacy.ok && !legacy.prev && !legacy.next), "Absent navigation flags must not expose stale buttons");
}

TEST_CASE("Bottom NPC dialog layout fits 568x320 and 1280x720 and drops the portrait when short")
{
    using Layout = jrc::NpcDialogLayout;
    using Rect = jrc::Rectangle<int16_t>;
    // UI-pixel panel areas and scales for a 568x320 phone (0.8 UI scale) and a 1280x720 desktop (1.2).
    const struct { Rect area; double scale; } sizes[] = {{{8, 702, 8, 392}, 1.25}, {{8, 1059, 8, 592}, 1.0 / 1.2}};
    for (const auto& size : sizes)
    {
        CAPTURE(size.scale);
        const auto px = [&](double css) { return static_cast<int>(std::ceil(css * size.scale)); };
        for (const int32_t content : {0, 40, 5000})
        {
            CAPTURE(content);
            const auto layout = Layout::compute(size.area, size.scale, true, content);
            CHECK(layout.dialog.b() == size.area.b());
            CHECK(layout.dialog.t() > size.area.t());
            CHECK(layout.dialog.height() <= size.area.height() * 6 / 10);
            CHECK(layout.dialog.width() <= px(760));
            CHECK(layout.footer.height() >= px(44));
            CHECK(layout.text.width() >= px(40));
            CHECK(layout.portrait.width() >= px(40));
            CHECK(layout.portrait.width() == layout.portrait.height());
            CHECK(layout.name.t() > layout.portrait.b());
            CHECK(layout.text.l() > layout.portrait.r());
            CHECK(layout.bar.l() > layout.text.r());
            CHECK(layout.footer.t() > layout.text.b());
            CHECK(layout.footer.t() > layout.name.b());
            for (const auto& part : {layout.portrait, layout.name, layout.text, layout.bar, layout.footer})
            {
                CHECK(layout.dialog.contains(part.getlt()));
                CHECK(layout.dialog.contains(part.getrb()));
            }
            CHECK(layout.max_scroll == std::max<int32_t>(0, content - layout.text.height()));
        }
    }

    // Short or narrow areas keep the footer and text but hide the portrait.
    const auto short_area = Layout::compute({8, 702, 8, 100}, 1.25, true, 200);
    CHECK(short_area.portrait.width() == 0);
    CHECK(short_area.footer.height() >= 55);
    CHECK(short_area.text.l() == short_area.dialog.l() + 15);
    const auto narrow = Layout::compute({8, 400, 8, 392}, 1.25, true, 20);
    CHECK(narrow.portrait.width() == 0);
    const auto no_speaker = Layout::compute({8, 702, 8, 392}, 1.25, false, 20);
    CHECK(no_speaker.portrait.width() == 0);
    CHECK(no_speaker.text.width() > Layout::compute({8, 702, 8, 392}, 1.25, true, 20).text.width());
}

#include "UIHudMenus.h"

#include "UINotice.h"
#include "UIGameOptions.h"
#include "UIQuickSlot.h"
#include "../UI.h"

#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"
#include "../../Constants.h"
#include "../../Net/Buddy.h"
#include "../../Net/Channel.h"
#include "../../Net/Family.h"
#include "../../Net/GmTools.h"
#include "../../Net/Guild.h"
#include "../../Net/Messenger.h"
#include "../../Net/Mailbox.h"
#include "../../Net/MonsterBook.h"
#ifdef KITTY_TYPED_GAME
#include "UIChannel.h"
#include "UIGmTools.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/LoginChannels.h"
#endif

#include <algorithm>
#include <array>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics.
        constexpr double DRAWER_MIN = 300;
        constexpr double DRAWER_MAX = 520;
        constexpr double PAD = 12;
        constexpr double GAP = 6;
        constexpr double TARGET = 44;
        constexpr double TILE_MIN = 48;
        constexpr double TILE_GLYPH = 28;
        constexpr double LABEL = 16;

        enum Place { TOP, GRID, SYSTEM };

        struct MenuEntry
        {
            const char* label;
            // NOACTION entries open their window directly.
            KeyAction::Id action;
            UIIcons::Glyph glyph;
            Place place;
        };

        constexpr std::array<MenuEntry, UIMainMenu::ENTRY_COUNT> ENTRIES{{
            {"Character", KeyAction::CHARSTATS, UIIcons::Glyph::CHARACTER, GRID},
            {"Inventory", KeyAction::INVENTORY, UIIcons::Glyph::INVENTORY, GRID},
            {"Equipment", KeyAction::EQUIPS, UIIcons::Glyph::EQUIPMENT, GRID},
            {"Skills", KeyAction::SKILLBOOK, UIIcons::Glyph::SKILLS, GRID},
            {"Quests", KeyAction::QUESTLOG, UIIcons::Glyph::QUESTS, GRID},
            {"World Map", KeyAction::WORLDMAP, UIIcons::Glyph::WORLD_MAP, GRID},
            {"Party", KeyAction::PARTY, UIIcons::Glyph::PARTY, GRID},
            {"Keys", KeyAction::KEYCONFIG, UIIcons::Glyph::KEY_CONFIG, SYSTEM},
            {"Quick Slots", KeyAction::NOACTION, UIIcons::Glyph::QUICK_SLOTS, GRID},
            {"Options", KeyAction::NOACTION, UIIcons::Glyph::OPTIONS, SYSTEM},
            {"Cash Shop", KeyAction::CASHSHOP, UIIcons::Glyph::CASH_SHOP, TOP},
            {"Trade", KeyAction::MTS, UIIcons::Glyph::TRADE, TOP},
            {"Quit", KeyAction::NOACTION, UIIcons::Glyph::QUIT, SYSTEM},
            {"Channel", KeyAction::NOACTION, UIIcons::Glyph::CHANNEL, GRID},
            {"Buddies", KeyAction::BUDDYLIST, UIIcons::Glyph::BUDDY, GRID},
            {"Guild", KeyAction::GUILD, UIIcons::Glyph::GUILD, GRID},
            {"Messenger", KeyAction::MESSAGE, UIIcons::Glyph::TALK, GRID},
            {"Monster Book", KeyAction::MONSTERBOOK, UIIcons::Glyph::BOOK, GRID},
            {"Mailbox", KeyAction::NOACTION, UIIcons::Glyph::MAIL, GRID},
            {"Family", KeyAction::FAMILY, UIIcons::Glyph::FAMILY, GRID},
            {"GM Tools", KeyAction::NOACTION, UIIcons::Glyph::SHIELD, GRID}
        }};

        // Grid tiles offered now; Channel, Buddies, Guild, Messenger, Monster Book, Mailbox and Family need the typed
        // wire, GM Tools also the owner's GM level.
        bool offered(uint16_t id)
        {
            if (ENTRIES[id].place != GRID) return false;
            switch (id)
            {
            case UIMainMenu::CHANNEL: return channel::SUPPORTED;
            case UIMainMenu::BUDDIES: return buddy::SUPPORTED;
            case UIMainMenu::GUILD: return guild::SUPPORTED;
            case UIMainMenu::MESSENGER: return messenger::SUPPORTED;
            case UIMainMenu::MONSTER_BOOK: return monster_book::SUPPORTED;
            case UIMainMenu::MAILBOX: return mailbox::SUPPORTED;
            case UIMainMenu::FAMILY: return family::SUPPORTED;
            case UIMainMenu::GM_TOOLS: return gm_tools::shown();
            default: return true;
            }
        }

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // HUD_TILE with a glyph over its label and an optional key chip at the top left.
        class MenuTile : public Button
        {
        public:
            MenuTile(UIIcons::Glyph tile_glyph, const std::string& text)
                : glyph(tile_glyph), full(text), label(Text::A11M, Text::LEFT, Text::WHITE, text),
                  key(Text::A11B, Text::LEFT, Text::WHITE)
            {
                state = NORMAL;
                active = true;
            }

            void draw(Point<int16_t> parentpos) const override
            {
                if (!active || area.empty()) return;
                const auto box = bounds(parentpos);
                const bool disabled = state == DISABLED;
                const Color fill = state == MOUSEOVER ? UIStyle::shade(UIStyle::HUD_TILE, 0.06f) :
                    state == PRESSED ? UIStyle::shade(UIStyle::HUD_TILE, -0.10f) : UIStyle::HUD_TILE;
                UIStyle::draw_rounded(box, UIStyle::CARD_RADIUS, fill);
                const auto text = make_rect(box.l(), box.r(), box.b() - px(LABEL) - px(GAP), box.b() - px(GAP));
                const auto face = make_rect(box.l(), box.r(), box.t(), text.t());
                const Color tint = disabled ? UIStyle::TEXT_MUTED : Color(Color::WHITE);
                UIIcons::draw_glyph_in(glyph, UIIcons::centered_square(face, px(TILE_GLYPH)), tint);
                draw_text_in(label, text, Text::CENTER, tint);
                if (!key.empty()) draw_key_chip(box, key, true);
            }

            Rect bounds(Point<int16_t> parentpos) const override
            {
                return {area.getlt() + parentpos, area.getrb() + parentpos};
            }

            void set_area(const Rect& value)
            {
                area = value;
                label.change_text(full);
                fit_text(label, static_cast<int16_t>(area.width() - px(GAP)));
            }

            void set_key(const std::string& name) { key.change_text(name); }

        private:
            UIIcons::Glyph glyph;
            std::string full;
            Text label;
            Text key;
            Rect area;
        };
    }

    UIMainMenu::UIMainMenu() : UIPanel("Menu")
    {
        for (uint16_t id = 0; id < ENTRY_COUNT; ++id)
        {
            if (ENTRIES[id].place == GRID) buttons[id] = std::make_unique<MenuTile>(ENTRIES[id].glyph, ENTRIES[id].label);
            else buttons[id] = std::make_unique<GlyphButton>(ENTRIES[id].glyph);
        }
        refresh_keys();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIMainMenu::toggle_active()
    {
        UIPanel::toggle_active();
        if (!active) return;
        refresh_keys();
        layout_content(); // The GM level arrives with the field.
    }

    std::string UIMainMenu::key_name(uint16_t id) const
    {
        if (Constants::touch_first() || id >= ENTRY_COUNT || ENTRIES[id].place != GRID) return {};
        for (const auto& [key, mapping] : UI::get().get_keyboard().get_maplekeys())
            if (mapping == Keyboard::Mapping(KeyType::MENU, ENTRIES[id].action))
                if (auto name = Keyboard::display_name(static_cast<uint8_t>(key)); !name.empty()) return name;
        return {};
    }

    void UIMainMenu::refresh_keys()
    {
        for (uint16_t id = 0; id < ENTRY_COUNT; ++id)
            if (ENTRIES[id].place == GRID) static_cast<MenuTile&>(*buttons.at(id)).set_key(key_name(id));
    }

    void UIMainMenu::layout_content()
    {
        const auto usable = Constants::usable_ui();
        const auto top_row = header_actions();
        const int width = std::min<int>(usable.width(), std::clamp<int>(usable.width() * 40 / 100, px(DRAWER_MIN),
            px(DRAWER_MAX)));
        drawer_area = make_rect(usable.r() - width, usable.r(), usable.t(), usable.b());
        const int pad = px(PAD), gap = px(GAP), target = px(TARGET);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };

        // Top glyphs from the left, before Close; Options, Keys, and Quit right-aligned along the bottom.
        int top_left = drawer_area.l() + pad, system_right = drawer_area.r() - pad;
        const int system_top = drawer_area.b() - pad - target;
        for (const uint16_t id : {QUIT, KEY_CONFIG, OPTIONS})
        {
            static_cast<GlyphButton&>(*buttons.at(id)).place(rel(make_rect(system_right - target, system_right,
                system_top, system_top + target)));
            system_right -= target + gap;
        }
        for (uint16_t id = 0; id < ENTRY_COUNT; ++id)
            if (ENTRIES[id].place == TOP)
            {
                static_cast<GlyphButton&>(*buttons.at(id)).place(rel(make_rect(top_left, top_left + target,
                    top_row.t(), top_row.t() + target)));
                top_left += target + gap;
            }

        // A four-column tile grid between the rows; rows that do not fit at the minimum tile height hide.
        constexpr int COLUMNS = 4;
        const int grid_top = top_row.b() + pad, grid_bottom = system_top - pad;
        const int tile_width = std::max(0, (drawer_area.width() - 2 * pad - (COLUMNS - 1) * gap) / COLUMNS);
        int tiles = 0;
        for (uint16_t id = 0; id < ENTRY_COUNT; ++id) tiles += offered(id);
        const int rows = (tiles + COLUMNS - 1) / COLUMNS;
        const int fitting = (grid_bottom - grid_top + gap) / rows - gap;
        const int tile_height = std::max<int>(px(TILE_MIN), std::min(fitting, tile_width * 4 / 5));
        const int visible_rows = (grid_bottom - grid_top + gap) / (tile_height + gap);
        int index = 0;
        for (uint16_t id = 0; id < ENTRY_COUNT; ++id)
        {
            if (!offered(id))
            {
                if (ENTRIES[id].place == GRID) buttons.at(id)->set_active(false);
                continue;
            }
            const int row = index / COLUMNS, column = index++ % COLUMNS;
            const int left = drawer_area.l() + pad + column * (tile_width + gap), top = grid_top + row * (tile_height + gap);
            auto& tile = static_cast<MenuTile&>(*buttons.at(id));
            tile.set_active(row < visible_rows);
            tile.set_area(rel(make_rect(left, left + tile_width, top, top + tile_height)));
        }
    }

    void UIMainMenu::draw_frame() const
    {
        // The drawer bleeds to the canvas edges at the top, right, and bottom.
        const auto screen = Constants::screen_ui();
        UIStyle::draw_rounded(make_rect(drawer_area.l(), screen.r(), screen.t(), screen.b()), 0, UIStyle::HUD_STRONG);
    }

    UIElement::CursorResult UIMainMenu::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (drawer_area.contains(cursorpos)) return UIPanel::send_window_cursor(down, cursorpos);
        if (down) close();
        return {Cursor::IDLE, true};
    }

    Button::State UIMainMenu::button_pressed(uint16_t id)
    {
        if (id >= ENTRY_COUNT) return Button::NORMAL;
        close();
        switch (id)
        {
        case QUICK_SLOTS:
            UI::get().emplace<UIQuickSlot>(UI::get().get_keyboard());
            break;
        case OPTIONS:
            UI::get().emplace<UIGameOptions>();
            break;
#ifdef KITTY_TYPED_GAME
        case CHANNEL:
            UI::get().emplace<UIChannel>(LoginChannels::get().get_loads().size(),
                Stage::get().get_player().get_stats().get_channel());
            break;
        case MAILBOX:
            mailbox::show(Stage::get().get_player().get_inventory());
            break;
        case GM_TOOLS:
            UI::get().emplace<UIGmTools>();
            break;
#endif
        case QUIT:
            UI::get().emplace<UIYesNo>("Quit game?", [](bool yes)
            {
                if (yes)
                    UI::get().quit();
            });
            break;
        default:
            UI::get().send_menu(ENTRIES[id].action);
            break;
        }
        return Button::NORMAL;
    }
}

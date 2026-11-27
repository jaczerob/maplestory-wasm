#include "UIGameOptions.h"
#include "UIKeyConfig.h"

#include "../UI.h"
#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"
#include "../Components/UIStyle.h"
#include "../../Constants.h"
#include "../../Net/Packets/GameSettingsPackets.h"

#include <algorithm>
#include <string>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // Controls are the four sliders (GameSettings::Percent order), then the BGM and SFX mute toggles.
        constexpr int TOGGLE0 = 4;
        constexpr std::array<const char*, 4> LABELS{"Volume", "Volume", "Auto HP %", "Auto MP %"};
        constexpr std::array<int, 5> TICKS{0, 25, 50, 75, 100};
        constexpr Color TRACK_OFF{0xA0A4AAFFu};

        // CSS metrics: 34 px bands and 45 px rows at the 450-tall UI; rows grow to the 44 CSS px touch target.
        constexpr double BAND = 27;
        constexpr double ROW = 36;
        constexpr double TARGET = 44;
        constexpr double FOOTER = 26;
        constexpr double GAP = 6;
        constexpr double INSET = 12;
        constexpr double VALUE = 44;
        constexpr double TOGGLE = 52;
        constexpr double GROOVE = 6;
        constexpr double KNOB = 16;
        constexpr double DOT = 4;

        // A section band and its slider rows; a row's toggle (0 BGM, 1 SFX) mutes it, -1 for none.
        struct Line { int slider; int toggle; };
        struct Group { const char* title; std::vector<Line> lines; };

        const std::vector<Group>& groups(size_t section)
        {
            static const std::vector<Group> game{{"Auto Potion", {{GameSettings::HP, -1}, {GameSettings::MP, -1}}}};
            static const std::vector<Group> sound{{"Music", {{GameSettings::BGM, 0}}},
                {"Effects", {{GameSettings::SFX, 1}}}};
            return section == static_cast<size_t>(OptionsSection::SOUND) ? sound : game;
        }

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }
    }

    const std::vector<std::string>& options_sections()
    {
        static const std::vector<std::string> sections{"Game", "Keys", "Quick Slots", "Hotkeys", "Chat Keys", "Sound"};
        return sections;
    }

    UIGameOptions::UIGameOptions(OptionsSection section)
        : UIPanel("Options", options_sections(), NAVIGATION), draft(GameSettings::load()), baseline(draft),
          mute_label(Text::A12M, Text::LEFT, Text::WHITE, "Mute"), loaded(GameSettings::ready)
    {
        for (int row = 0; row < SLIDERS; ++row)
            labels[row] = Text(Text::A12M, Text::LEFT, Text::WHITE, LABELS[row]);
        for (size_t tick = 0; tick < TICKS.size(); ++tick)
            ticks[tick] = Text(Text::A11M, Text::LEFT, Text::WHITE, std::to_string(TICKS[tick]));
        buttons[OK] = std::make_unique<PanelButton>(PanelButton::BUTTON, "OK");
        buttons[CANCEL] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Cancel", PanelButton::SECONDARY);
        buttons[MUTE_BGM] = std::make_unique<PanelButton>(PanelButton::TOGGLE);
        buttons[MUTE_SFX] = std::make_unique<PanelButton>(PanelButton::TOGGLE);
        sync_toggles();
        if (!is_key_section(static_cast<size_t>(section))) select_tab(static_cast<size_t>(section));
        selected = controls().front();
        update_screen(Constants::viewwidth(), Constants::viewheight());
        if (!loaded && !GameSettings::loading)
        {
            GameSettings::loading = true;
            GameSettingsPacket().dispatch();
        }
    }

    UIGameOptions::~UIGameOptions()
    {
        if (!committed)
            cancel();
    }

    std::vector<int> UIGameOptions::controls() const
    {
        std::vector<int> result;
        for (const auto& group : groups(selected_tab()))
            for (const auto& line : group.lines)
                result.push_back(line.slider);
        for (const auto& group : groups(selected_tab()))
            for (const auto& line : group.lines)
                if (line.toggle >= 0) result.push_back(TOGGLE0 + line.toggle);
        return result;
    }

    void UIGameOptions::tab_changed(size_t tab)
    {
        if (is_key_section(tab))
        {
            // The key groups are the key config panel; leaving keeps the applied edits.
            commit();
            UI::get().send_menu(KeyAction::KEYCONFIG);
            if (auto keys = UI::get().get_element<UIKeyConfig>())
                keys->show_section(static_cast<OptionsSection>(tab));
            return;
        }
        dragging_slider = -1;
        selected = controls().front();
        layout_content();
    }

    void UIGameOptions::layout_content()
    {
        const auto area = content();
        const bool touch = Constants::touch_first();
        const int gap = px(GAP), inset = px(INSET), band = px(BAND), value = px(VALUE), toggle = px(TOGGLE);
        const int footer = px(touch ? TARGET : FOOTER);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        rows.fill({});
        tracks.fill({});
        values.fill({});
        mute_labels.fill({});
        band_rects.clear();
        band_labels.clear();
        buttons.at(MUTE_BGM)->set_active(false);
        buttons.at(MUTE_SFX)->set_active(false);

        const auto& section = groups(selected_tab());
        int lines = 0, label_width = 0;
        for (const auto& group : section)
            for (const auto& line : group.lines)
            {
                ++lines;
                label_width = std::max<int>(label_width, labels[line.slider].width());
            }
        // Rows shrink only when the panel is too short for them above the footer.
        const int spare = area.b() - footer - gap - area.t() - static_cast<int>(section.size()) * (band + 2 * gap);
        const int row_height = std::clamp(lines > 0 ? spare / lines : 0, 0, +px(touch ? TARGET : ROW));

        // Bands span the content; rows put the label at the inset, then the slider across the width, its value,
        // and, right-aligned, the Mute label and toggle.
        int top = area.t();
        const int left = area.l() + inset, right = area.r() - inset, controls = left + label_width + 2 * gap;
        for (const auto& group : section)
        {
            band_rects.push_back(make_rect(area.l(), area.r(), top, top + band));
            band_labels.emplace_back(Text::A12B, Text::LEFT, Text::WHITE, group.title);
            top += band + gap;
            for (const auto& line : group.lines)
            {
                int end = right;
                if (line.toggle >= 0)
                {
                    auto& button = static_cast<PanelButton&>(*buttons.at(MUTE_BGM + line.toggle));
                    button.set_active(true);
                    button.set_area(rel(make_rect(end - toggle, end, top, top + row_height)));
                    end -= toggle + gap;
                    mute_labels[line.toggle] = make_rect(end - mute_label.width(), end, top, top + row_height);
                    end -= mute_label.width() + 2 * gap;
                }
                rows[line.slider] = make_rect(left, end, top, top + row_height);
                values[line.slider] = make_rect(end - value, end, top, top + row_height);
                tracks[line.slider] = make_rect(controls, end - value - gap, top, top + row_height);
                top += row_height;
            }
            top += gap;
        }
        PanelButton::place_row({static_cast<PanelButton*>(buttons.at(OK).get()),
            static_cast<PanelButton*>(buttons.at(CANCEL).get())},
            rel(make_rect(area.l(), area.r(), area.b() - footer, area.b())));
    }

    Rectangle<int16_t> UIGameOptions::track(int row) const
    {
        return tracks[row];
    }

    void UIGameOptions::draw_content(float) const
    {
        for (size_t i = 0; i < band_rects.size(); ++i)
            draw_section(band_rects[i], band_labels[i]);
        const int16_t bar = px(GROOVE), knob = px(KNOB), dot = px(DOT), ring = px(2);
        for (int row = 0; row < SLIDERS; ++row)
        {
            const auto& area = tracks[row];
            if (area.empty()) continue;
            draw_text_in(labels[row], rows[row], Text::LEFT, UIStyle::TEXT);
            // The groove sits above the row's middle with the tick labels below it.
            const Color fill = row == GameSettings::HP ? UIStyle::ORANGE : UIStyle::STEEL;
            const int middle = area.t() + area.height() * 2 / 5;
            const auto groove = make_rect(area.l(), area.r(), middle - bar / 2, middle - bar / 2 + bar);
            const int x = area.l() + area.width() * draft.percent[row] / 100;
            UIStyle::draw_rounded(groove, bar / 2, TRACK_OFF);
            UIStyle::draw_rounded(make_rect(area.l(), x, groove.t(), groove.b()), bar / 2, fill);
            for (size_t tick = 0; tick < TICKS.size(); ++tick)
            {
                const int at = area.l() + area.width() * TICKS[tick] / 100, half = ticks[tick].width() / 2 + 1;
                UIStyle::draw_circle(make_rect(at - dot / 2, at - dot / 2 + dot, middle - dot / 2, middle - dot / 2 + dot),
                    Color::WHITE);
                draw_text_in(ticks[tick], make_rect(at - half, at + half, groove.b() + ring, area.b()), Text::CENTER,
                    UIStyle::TEXT_MUTED);
            }
            const auto thumb = make_rect(x - knob / 2, x - knob / 2 + knob, middle - knob / 2, middle - knob / 2 + knob);
            UIStyle::draw_circle(thumb, Color::WHITE);
            UIStyle::draw_ring(thumb, ring, row == selected ? UIStyle::ORANGE : fill);
            UIStyle::draw_circle(UIIcons::centered_square(thumb, dot + ring), fill);
            Text percent(Text::A12M, Text::LEFT, Text::WHITE, std::to_string(draft.percent[row]) + "%");
            draw_text_in(percent, values[row], Text::RIGHT, UIStyle::TEXT);
        }
        for (size_t box = 0; box < mute_labels.size(); ++box)
            if (!mute_labels[box].empty()) draw_text_in(mute_label, mute_labels[box], Text::LEFT, UIStyle::TEXT);
        if (selected >= SLIDERS)
        {
            const auto focus = buttons.at(MUTE_BGM + selected - SLIDERS)->bounds(position);
            UIStyle::draw_outline(make_rect(focus.l() - 2, focus.r() + 2, focus.t() - 2, focus.b() + 2),
                UIStyle::CARD_RADIUS, 2, UIStyle::ORANGE);
        }
    }

    void UIGameOptions::change_percent(int row, int value)
    {
        selected = row;
        const auto percent = static_cast<uint8_t>(std::clamp(value, 0, 100));
        if (draft.percent[row] != percent)
        {
            draft.percent[row] = percent;
            apply_draft();
        }
    }

    void UIGameOptions::drag_to(int row, int16_t x)
    {
        const auto& area = tracks[row];
        change_percent(row, area.width() > 0 ? (x - area.l()) * 100 / area.width() : 0);
    }

    void UIGameOptions::toggle_mute(int box)
    {
        selected = SLIDERS + box;
        if (box == 0) draft.bgm_muted = !draft.bgm_muted;
        else draft.sfx_muted = !draft.sfx_muted;
        apply_draft();
    }

    void UIGameOptions::apply_draft()
    {
        draft.store();
        UI::get().apply_audio_settings();
        sync_toggles();
    }

    void UIGameOptions::sync_toggles()
    {
        static_cast<PanelButton&>(*buttons.at(MUTE_BGM)).set_selected(draft.bgm_muted);
        static_cast<PanelButton&>(*buttons.at(MUTE_SFX)).set_selected(draft.sfx_muted);
    }

    void UIGameOptions::cancel()
    {
        if (draft.percent != baseline.percent || draft.bgm_muted != baseline.bgm_muted ||
            draft.sfx_muted != baseline.sfx_muted)
        {
            baseline.store();
            UI::get().apply_audio_settings();
        }
        draft = baseline;
    }

    void UIGameOptions::commit()
    {
        committed = true;
        deactivate();
        if (loaded) GameSettingsPacket(draft).dispatch();
    }

    void UIGameOptions::close()
    {
        cancel();
        UIPanel::close();
    }

    UIElement::CursorResult UIGameOptions::send_window_cursor(bool down, Point<int16_t> cursor)
    {
        if (dragging_slider >= 0)
        {
            drag_to(dragging_slider, cursor.x());
            if (!down) dragging_slider = -1;
            return {down ? Cursor::CLICKING : Cursor::IDLE, true};
        }
        if (loaded)
        {
            const int16_t reach = px(10);
            for (int row = 0; row < SLIDERS; ++row)
            {
                const auto& area = tracks[row];
                if (area.empty() || !make_rect(area.l() - reach, area.r() + reach, area.t(), area.b()).contains(cursor))
                    continue;
                if (down)
                {
                    dragging_slider = row;
                    drag_to(row, cursor.x());
                }
                return {down ? Cursor::CLICKING : Constants::touch_first() ? Cursor::CANGRAB : Cursor::CANCLICK, true};
            }
        }
        return UIPanel::send_window_cursor(down, cursor);
    }

    bool UIGameOptions::remove_window_cursor(bool down, Point<int16_t> cursor)
    {
        if (dragging_slider >= 0)
        {
            send_window_cursor(down, cursor);
            return down;
        }
        return UIPanel::remove_window_cursor(down, cursor);
    }

    void UIGameOptions::send_key(int32_t key, bool pressed, bool escape)
    {
        if (!pressed || !active) return;
        if (escape) close();
        else if (key == KeyAction::RETURN) button_pressed(OK);
        else if (key == KeyAction::TAB)
        {
            if (!loaded) return;
            const auto order = controls();
            const auto at = std::find(order.begin(), order.end(), selected);
            selected = at == order.end() || at + 1 == order.end() ? order.front() : *(at + 1);
        }
        else if (loaded)
        {
            if (selected < SLIDERS && (key == KeyAction::LEFT || key == KeyAction::RIGHT))
                change_percent(selected, draft.percent[selected] + (key == KeyAction::LEFT ? -1 : 1));
            else if (key == KeyAction::SPACE && selected >= SLIDERS)
                toggle_mute(selected - SLIDERS);
        }
    }

    Button::State UIGameOptions::button_pressed(uint16_t id)
    {
        if (!active) return Button::NORMAL;
        switch (id)
        {
        case OK:
            commit();
            break;
        case CANCEL:
            close();
            break;
        case MUTE_BGM:
        case MUTE_SFX:
            if (loaded) toggle_mute(id - MUTE_BGM);
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIGameOptions::received()
    {
        loaded = true;
        draft = GameSettings::load();
        baseline = draft;
        sync_toggles();
    }
}

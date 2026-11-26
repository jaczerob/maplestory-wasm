#pragma once
#include "UIChatBar.h"

#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"
#include "../Components/Textfield.h"

#include <string>
#include <vector>

namespace jrc
{
    // Party panel: selectable member cards with HP, Kick and Make Leader on the leader's selected member, and a
    // footer with the invite field, Invite, and Create or Leave.
    class UIParty : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::PARTY;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIParty();

        void update() override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        void send_scroll(double yoffset) override;
        void toggle_active() override;

        // A received invite: a dialog with Accept and Decline.
        static void show_invite(int32_t party_id, const std::string& inviter);

        // Packet entry points: they only update cached data and text.
        void set_party_state(int32_t party_id, int32_t leader_id, const std::vector<UIChatbar::PartyMember>& members);
        void clear_party_state();
        void set_party_leader(int32_t leader_id);
        void update_party_member_hp(int32_t cid, int32_t hp, int32_t max_hp);

    protected:
        enum Buttons : uint16_t { BT_CREATE, BT_LEAVE, BT_INVITE, BT_KICK, BT_LEAD };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        // Whether the local player leads the current party.
        bool is_leader() const;
        size_t member_count() const { return party_members.size(); }
        int selected_member() const { return selected; }
        void select_member(int index);
        size_t first_row() const { return scroll.first(); }
        size_t visible_rows() const { return visible; }
        // Screen rectangle of a visible member card.
        Rectangle<int16_t> row_rect(size_t slot) const;
        Rectangle<int16_t> list_rect() const { return list; }
        Rectangle<int16_t> invite_rect() const { return invite_box; }
        void type_invite(const std::string& name) { invite_field.change_text(name); }

    private:
        struct MemberView
        {
            Text name;
            Text level;
            Text job;
            Text map;
            Text hp;
            float hp_fraction;
            bool leader;
        };

        void sync();
        void build_views();
        void arrange();
        void send_invite();
        void release_focus();
        // Card part rectangles: the text column, the HP column, and the leader actions (selected card only).
        Rectangle<int16_t> text_rect(const Rectangle<int16_t>& card) const;
        Rectangle<int16_t> hp_rect(const Rectangle<int16_t>& card, bool actions) const;
        bool shows_actions() const;

        Text empty_text;
        std::vector<MemberView> views;
        std::vector<std::string> map_names;
        PanelScroll scroll;
        Textfield invite_field;
        Text invite_hint;

        Rectangle<int16_t> list;
        Rectangle<int16_t> invite_box;
        size_t visible = 1;
        int selected = -1;
        uint64_t row_press = 0;
        bool maps_stale = true;

        int32_t party_id = -1;
        int32_t party_leader_id = -1;
        std::vector<UIChatbar::PartyMember> party_members;
    };
}

#pragma once
#include "UIChatBar.h"

#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"
#include "../Components/Textfield.h"

#include <string>
#include <vector>

namespace jrc
{
    // Party panel: member rows with HP, leader actions, and create, leave, accept, deny, and invite controls.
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

        // Packet entry points: they only update cached data and text.
        void set_pending_party_invite(int32_t party_id, const std::string& inviter);
        void clear_pending_party_invite();
        void set_party_state(int32_t party_id, int32_t leader_id, const std::vector<UIChatbar::PartyMember>& members);
        void clear_party_state();
        void set_party_leader(int32_t leader_id);
        void update_party_member_hp(int32_t cid, int32_t hp, int32_t max_hp);

    protected:
        static constexpr size_t PARTY_SIZE = 6;
        enum Buttons : uint16_t
        {
            BT_CREATE, BT_LEAVE, BT_ACCEPT, BT_DENY, BT_INVITE,
            BT_KICK0, BT_LEAD0 = BT_KICK0 + PARTY_SIZE
        };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        // Whether the local player leads the current party.
        bool is_leader() const;
        size_t member_count() const { return party_members.size(); }
        size_t first_row() const { return scroll.first(); }
        size_t visible_rows() const { return visible; }
        // Screen rectangle of a visible member slot.
        Rectangle<int16_t> row_rect(size_t slot) const;
        Rectangle<int16_t> list_rect() const { return list; }
        Rectangle<int16_t> controls_rect() const { return controls; }
        Rectangle<int16_t> invite_rect() const { return invite_box; }
        bool stacked() const { return controls.t() >= list.b(); }
        void type_invite(const std::string& name) { invite_field.change_text(name); }

    private:
        struct MemberView
        {
            Text name;
            Text detail;
            Text hp;
            float hp_fraction;
            bool leader;
        };

        void sync();
        void build_views();
        void arrange();
        void send_invite();
        void release_focus();
        int16_t text_width() const;

        Text party_info;
        Text invite_info;
        Text invite_hint;
        Text badge;
        std::vector<MemberView> views;
        PanelScroll scroll;
        Textfield invite_field;

        Rectangle<int16_t> list;
        Rectangle<int16_t> controls;
        Rectangle<int16_t> invite_box;
        size_t visible = 1;

        int32_t party_id = -1;
        int32_t party_leader_id = -1;
        int32_t pending_party_invite_id = -1;
        std::string pending_party_inviter;
        std::vector<UIChatbar::PartyMember> party_members;
    };
}

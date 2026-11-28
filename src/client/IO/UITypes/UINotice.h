#pragma once
#include "../UIWindow.h"
#include "../Components/PanelControls.h"
#include "../Components/PanelField.h"
#include "../Components/PanelShell.h"
#include "../Components/Textfield.h"

#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace jrc
{
    // Modal dialog (DialogFrame): a title, a message, optional content below it, and one primary button with
    // an optional secondary on its left. Reads no NX data outside update().
    class UINotice : public UIWindow
    {
    public:
        static constexpr Type TYPE = NOTICE;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        void draw(float alpha) const override;
        void update_screen(int16_t width, int16_t height) override;

    protected:
        // Header Close; dismiss() answers it.
        static constexpr uint16_t CLOSE = 100;

        UINotice(std::string title, std::string message, bool closable = true);

        Button::State button_pressed(uint16_t buttonid) override;
        // The Close or Escape answer.
        virtual void dismiss() {}
        void set_buttons(uint16_t primary_id, const std::string& primary_label, int secondary_id = -1,
            const std::string& secondary_label = {});
        // Reserves content below the message; content() is its screen rectangle after update_screen.
        void set_content_height(int16_t css_height) { content_height = css_height; }
        Rectangle<int16_t> content() const { return content_area; }
        const DialogFrame& frame() const { return layout; }

    private:
        Text title;
        std::string message_text;
        Text message;
        DialogFrame layout;
        Rectangle<int16_t> content_area;
        int16_t content_height = 0;
        int primary = -1;
        int secondary = -1;
    };


    class UIRotationNotice : public UINotice
    {
    public:
        UIRotationNotice();
    };

    // Confirmation; yes is the primary button. Party invites use Accept and Decline.
    class UIYesNo : public UINotice
    {
    public:
        UIYesNo(std::string question, std::function<void(bool yes)> yesnohandler, const std::string& yes = "Yes",
            const std::string& no = "No", std::string title = "Confirm");

        void send_key(int32_t keycode, bool pressed, bool escape) override;

    protected:
        Button::State button_pressed(uint16_t buttonid) override;
        void dismiss() override;

    private:
        enum Buttons : uint16_t
        {
            YES, NO
        };

        void answer(bool yes);

        std::function<void(bool yes)> yesnohandler;
    };


    class UIOk : public UINotice
    {
    public:
        UIOk(std::string question, std::function<void()> okhandler, std::string title = "Notice");

        void send_key(int32_t keycode, bool pressed, bool escape) override;

    protected:
        Button::State button_pressed(uint16_t buttonid) override;
        void dismiss() override;

    private:
        enum Buttons : uint16_t
        {
            OK
        };

        std::function<void()> okhandler;
    };


    // Quantity dialog: the item (when given), a Stepper whose value can also be typed, Cancel, and action.
    class UIEnterNumber : public UINotice
    {
    public:
        UIEnterNumber(std::string question, std::function<void(int32_t number)> numhandler,
            int32_t min, int32_t max, int32_t def, int32_t item = 0, const std::string& action = "OK");

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;

        CursorResult send_window_cursor(bool pressed, Point<int16_t> cursorpos) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;

    protected:
        enum Buttons : uint16_t
        {
            OK, CANCEL
        };

        Button::State button_pressed(uint16_t buttonid) override;
        void dismiss() override;
        const Stepper& stepper() const { return quantity; }
        Rectangle<int16_t> item_row() const { return item_area; }

    private:
        void handlestring(std::string numstr);
        // Takes a typed value into the stepper; true when it parsed.
        bool sync_typed();
        void cancel();

        std::function<void(int32_t number)> numhandler;
        Stepper quantity;
        Textfield numfield;
        int32_t min;
        int32_t max;
        int32_t item_id;
        bool item_loaded = false;
        Texture item_icon;
        Text item_name;
        Text item_count;
        Rectangle<int16_t> item_area;
        uint64_t stepper_press = 0;
    };


    // Text dialog: one field of at most limit bytes, Cancel, and action, which answers nonempty text; a PASSWORD
    // field is masked. The second form adds a masked field below it that may stay empty, such as a room password;
    // the third adds a choice row below that, answered by the chosen index (the first by default).
    class UIEnterText : public UINotice
    {
    public:
        enum class Entry { TEXT, PASSWORD };
        // The optional masked field's hint and byte limit; a zero limit adds no field.
        struct Secret { std::string hint; size_t limit = 0; };

        UIEnterText(std::string title, std::string question, std::function<void(const std::string& text)> texthandler,
            size_t limit, const std::string& action = "OK", Entry kind = Entry::TEXT);
        UIEnterText(std::string title, std::string question,
            std::function<void(const std::string& text, const std::string& secret)> texthandler, size_t limit,
            Secret secret, const std::string& action = "OK");
        UIEnterText(std::string title, std::string question,
            std::function<void(const std::string& text, const std::string& secret, size_t choice)> texthandler,
            size_t limit, Secret secret, const std::vector<std::string>& choices, const std::string& action = "OK");

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;

        CursorResult send_window_cursor(bool pressed, Point<int16_t> cursorpos) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;

    protected:
        enum Buttons : uint16_t
        {
            OK, CANCEL
        };

        Button::State button_pressed(uint16_t buttonid) override;
        void dismiss() override;

    private:
        void submit();
        void cancel();

        std::function<void(const std::string& text, const std::string& secret, size_t choice)> texthandler;
        Textfield entry;
        Rectangle<int16_t> box;
        std::optional<PanelField> secret;
        std::optional<SegmentedControl> choice;
    };
}

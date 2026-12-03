#include "FieldPresenters.h"
#include "Messaging.h"

#include "../Data/QuestData.h"
#include "../Gameplay/CashShop.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UINpcTalk.h"
#include "../IO/UITypes/UIQuestLog.h"
#include "../IO/UITypes/UIQuestTracker.h"

namespace jrc
{
    namespace
    {
        void refresh_quest_windows()
        {
            if (auto questlog = UI::get().get_element<UIQuestLog>())
            {
                questlog->refresh();
            }
            if (auto tracker = UI::get().get_element<UIQuestTracker>())
            {
                tracker->refresh();
            }
        }

        std::string quest_name(int16_t qid)
        {
            const QuestData& data = QuestData::get(qid);
            return data.is_valid() ? data.get_name() : ("Quest " + std::to_string(qid));
        }
    }

    void inventory_changed()
    {
        ++CashShop::get().revision;
        Stage::get().get_player().recalc_stats(true);
        UI::get().enable();

        // Gathering quests track inventory counts; keep their displays fresh.
        refresh_quest_windows();
    }

    void quest_record_changed(int16_t qid, int8_t status, const std::string& progress, int64_t completed)
    {
        Questlog& quests = Stage::get().get_player().get_quests();
        if (status == 1)
        {
            if (quests.update_progress(qid, progress))
                messaging::show_status(Text::YELLOW, "Quest accepted: " + quest_name(qid));
        }
        else if (status == 2)
        {
            quests.complete(qid, completed);
        }
        else
        {
            quests.remove_active(qid);
        }

        if (status == 1 || status == 2)
        {
            if (auto talk = UI::get().get_element<UINpcTalk>())
                talk->quest_action_result(qid, status == 1);
        }
        refresh_quest_windows();
    }

    void show_storage_error(int8_t mode)
    {
        const char* message = nullptr;
        switch (mode)
        {
        case 0x0A:
            message = "Your inventory is full.";
            break;
        case 0x0B:
            message = "You do not have enough mesos.";
            break;
        case 0x0C:
            message = "This item cannot be moved from storage.";
            break;
        case 0x11:
            message = "Storage is full.";
            break;
        default:
            break;
        }

        if (message)
        {
            UI::get().emplace<UIOk>(message, []() {});
        }
    }

    std::string cash_shop_error(uint8_t code)
    {
        switch (code)
        {
        case 0xA3: return "The request timed out. Check your Cash Inventory before trying again.";
        case 0xA5: return "You do not have enough cash.";
        case 0xA8: return "You cannot send a gift to your own account.";
        case 0xA9: case 0xBD: case 0xBE: return "Please check the recipient's character name.";
        case 0xAA: case 0xB8: return "This item is restricted to a different gender.";
        case 0xAB: case 0xAC: case 0xBB: return "There is not enough inventory space.";
        case 0xB0: return "That coupon code is invalid.";
        case 0xB1: return "Too many invalid coupon attempts. Please try again later.";
        case 0xB2: return "That coupon has expired.";
        case 0xB3: return "That coupon has already been redeemed.";
        case 0xBF: case 0xC0: return "This item is currently unavailable.";
        case 0xC2: return "You do not have enough mesos.";
        case 0xC4: return "The birthday does not match the account. Use YYYYMMDD.";
        case 0xCD: return "You have reached the daily purchase limit.";
        case 0xD0: return "This account has reached its coupon limit.";
        case 0xD2: return "Coupon redemption is currently unavailable.";
        case 0xE6: return "This item cannot be purchased with Maple Points.";
        default: return "Cash Shop could not complete the request (code " + std::to_string(code) + ").";
        }
    }
}

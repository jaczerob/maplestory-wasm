#include "Party.h"

#include "TypedField.h"

namespace jrc::party
{
    using game::TypedField;

    void create() { TypedField::get().create_party(); }
    void leave() { TypedField::get().leave_party(); }
    void invite(const std::string& name) { TypedField::get().invite_party(name); }
    void answer(int32_t party_id, const std::string&, bool accept) { TypedField::get().answer_party(party_id, accept); }
    void expel(int32_t cid) { TypedField::get().expel_party(cid); }
    void make_leader(int32_t cid) { TypedField::get().make_party_leader(cid); }
}

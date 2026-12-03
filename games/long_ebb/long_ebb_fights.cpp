#include "games/long_ebb/long_ebb_fights.h"

#include <memory>

namespace starspeed::games::long_ebb {

namespace {

/// The rules of the species that no script answers for: none fights under them.
class ebb_fight_rules final : public hooks::fight_rules {
public:
    std::shared_ptr<const combat::enemy_species> species(hooks::species_number,
                                                         const hooks::fight_data&) const override {
        return nullptr;
    }
};

} // namespace

std::unique_ptr<hooks::fight_rules> make_fight_rules() {
    return std::make_unique<ebb_fight_rules>();
}

} // namespace starspeed::games::long_ebb

#include "games/common/combat/species_makers.h"

#include "games/common/combat/acari.h"
#include "games/common/combat/athdal.h"
#include "games/common/combat/balath.h"
#include "games/common/combat/blephar.h"
#include "games/common/combat/collector.h"
#include "games/common/combat/archzeveult.h"
#include "games/common/combat/dacian.h"
#include "games/common/combat/didin.h"
#include "games/common/combat/dignee.h"
#include "games/common/combat/fel.h"
#include "games/common/combat/halicot.h"
#include "games/common/combat/human.h"
#include "games/common/combat/jot.h"
#include "games/common/combat/lutin.h"
#include "games/common/combat/monad.h"
#include "games/common/combat/rill.h"
#include "games/common/combat/second_species.h"
#include "games/common/combat/stentor.h"
#include "games/common/combat/thoth.h"
#include "games/common/combat/venge.h"
#include "games/common/combat/vort.h"
#include "games/common/combat/vorc.h"
#include "games/common/combat/zeveult.h"
#include "games/common/combat/zor.h"

#include <array>

namespace starspeed::games::combat {

namespace {
template <class species>
void made(species_makers& makers, const char* name) {
    makers.add(name, [](const stats_book& book) {
        return std::make_shared<const species>(species::standard_stats(book));
    });
}
} // namespace

const species_makers& species_makers::shipped() {
    static const species_makers all = [] {
        species_makers r;
        made<second_species>(r, "second_species");
        made<didin>(r, "didin");
        made<fel>(r, "fel");
        made<lutin>(r, "lutin");
        made<stentor>(r, "stentor");
        made<acari>(r, "acari");
        made<athdal>(r, "athdal");
        made<balath>(r, "balath");
        made<dacian>(r, "dacian");
        made<dignee>(r, "dignee");
        made<halicot>(r, "halicot");
        made<jot>(r, "jot");
        made<monad>(r, "monad");
        made<venge>(r, "venge");
        made<vort>(r, "vort");
        made<blephar>(r, "blephar");
        made<human>(r, "human");
        made<thoth>(r, "thoth");
        made<vorc>(r, "vorc");
        made<zor>(r, "zor");
        made<collector>(r, "collector");
        made<rill>(r, "rill");
        made<zeveult>(r, "zeveult");
        made<archzeveult>(r, "archzeveult");
        return r;
    }();
    return all;
}

std::string_view original_fight(int number) {
    // By number, from the second (the first alien species) on.
    static constexpr std::array<std::string_view, 29> names{
        "brood", "second_species", "didin", "fel", "lutin", "stentor", "acari", "athdal", "automata",
        "balath", "dacian", "dignee", "halicot", "jot", "monad", "venge", "vort", "blephar", "human",
        "vitagen", "thoth", "trajan", "vorc", "zor", "collector", "moonchi", "rill", "zeveult",
        "archzeveult"};
    const int at = number - 2;
    return at < 0 || at >= static_cast<int>(names.size()) ? std::string_view{} : names[static_cast<std::size_t>(at)];
}

} // namespace starspeed::games::combat

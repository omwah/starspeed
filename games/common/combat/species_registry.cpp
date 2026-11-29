#include "games/common/combat/species_registry.h"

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

namespace starspeed::games::combat {

namespace {
template <class species>
species_registry::maker made(const stats_book& book) {
    return [stats = species::standard_stats(book)] { return std::make_shared<const species>(stats); };
}
} // namespace

species_registry species_registry::standard(const stats_book& book) {
    species_registry r;
    r.add(3, made<second_species>(book));
    r.add(4, made<didin>(book));
    r.add(5, made<fel>(book));
    r.add(6, made<lutin>(book));
    r.add(7, made<stentor>(book));
    r.add(8, made<acari>(book));
    r.add(9, made<athdal>(book));
    r.add(11, made<balath>(book));
    r.add(12, made<dacian>(book));
    r.add(13, made<dignee>(book));
    r.add(14, made<halicot>(book));
    r.add(15, made<jot>(book));
    r.add(16, made<monad>(book));
    r.add(17, made<venge>(book));
    r.add(18, made<vort>(book));
    r.add(19, made<blephar>(book));
    r.add(20, made<human>(book));
    r.add(22, made<thoth>(book));
    r.add(24, made<vorc>(book));
    r.add(25, made<zor>(book));
    r.add(26, made<collector>(book));
    r.add(28, made<rill>(book));
    r.add(29, made<zeveult>(book));
    r.add(30, made<archzeveult>(book));
    return r;
}

} // namespace starspeed::games::combat

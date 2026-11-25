#include "games/common/combat/race_registry.h"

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
#include "games/common/combat/second_race.h"
#include "games/common/combat/stentor.h"
#include "games/common/combat/thoth.h"
#include "games/common/combat/venge.h"
#include "games/common/combat/vort.h"
#include "games/common/combat/vorc.h"
#include "games/common/combat/zeveult.h"
#include "games/common/combat/zor.h"

namespace starspeed::games::combat {

namespace {
template <class race>
race_registry::maker made() {
    return [] { return std::make_shared<const race>(); };
}
} // namespace

race_registry race_registry::standard() {
    race_registry r;
    r.add(3, made<second_race>());
    r.add(4, made<didin>());
    r.add(5, made<fel>());
    r.add(6, made<lutin>());
    r.add(7, made<stentor>());
    r.add(8, made<acari>());
    r.add(9, made<athdal>());
    r.add(11, made<balath>());
    r.add(12, made<dacian>());
    r.add(13, made<dignee>());
    r.add(14, made<halicot>());
    r.add(15, made<jot>());
    r.add(16, made<monad>());
    r.add(17, made<venge>());
    r.add(18, made<vort>());
    r.add(19, made<blephar>());
    r.add(20, made<human>());
    r.add(22, made<thoth>());
    r.add(24, made<vorc>());
    r.add(25, made<zor>());
    r.add(26, made<collector>());
    r.add(28, made<rill>());
    r.add(29, made<zeveult>());
    r.add(30, made<archzeveult>());
    return r;
}

} // namespace starspeed::games::combat

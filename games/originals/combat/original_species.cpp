#include "games/originals/combat/original_species.h"

#include <utility>

#include "games/common/supply/embedded_ship_stats.h"
#include "games/originals/combat/acari.h"
#include "games/originals/combat/archzeveult.h"
#include "games/originals/combat/athdal.h"
#include "games/originals/combat/automata.h"
#include "games/originals/combat/balath.h"
#include "games/originals/combat/blephar.h"
#include "games/originals/combat/brood.h"
#include "games/originals/combat/collector.h"
#include "games/originals/combat/dacian.h"
#include "games/originals/combat/didin.h"
#include "games/originals/combat/dignee.h"
#include "games/originals/combat/fel.h"
#include "games/originals/combat/halicot.h"
#include "games/originals/combat/human.h"
#include "games/originals/combat/jot.h"
#include "games/originals/combat/lutin.h"
#include "games/originals/combat/monad.h"
#include "games/originals/combat/moonchi.h"
#include "games/originals/combat/rill.h"
#include "games/originals/combat/second_species.h"
#include "games/originals/combat/stentor.h"
#include "games/originals/combat/thoth.h"
#include "games/originals/combat/trajan.h"
#include "games/originals/combat/venge.h"
#include "games/originals/combat/vitagen.h"
#include "games/originals/combat/vorc.h"
#include "games/originals/combat/vort.h"
#include "games/originals/combat/zeveult.h"
#include "games/originals/combat/zor.h"

#include <memory>
#include <stdexcept>

namespace starspeed::games::combat {

namespace {
/// Registers a species that needs nothing but its code: it takes its ships' numbers from the book
/// it is given.
template <class species> void made(species_makers& makers, const char* name) {
    makers.add(name, [](const stats_book& book) {
        return std::make_shared<const species>(species::standard_stats(book));
    });
}
} // namespace

/// The book, read once from the embedded text.
const stats_book& original_stats_book() {
    static const stats_book book = [] {
        auto read = stats_book::from_text(supply::embedded_ship_stats("ship_stats"));
        if (!read)
            throw std::logic_error(read.error().message);
        return std::move(*read);
    }();
    return book;
}

/// The makers, built once.
const species_makers& original_species_makers() {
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
        // The five built from the player's data files, which the game that has read them gives
        // their numbers.
        r.add_from_files("brood", [](const core::byte_vector& bytes, const stats_book&) {
            return std::make_shared<const brood>(bytes);
        });
        r.add_from_files("automata", [](const core::byte_vector& bytes, const stats_book&) {
            return std::make_shared<const automata>(bytes);
        });
        r.add_from_files("trajan", [](const core::byte_vector& bytes, const stats_book&) {
            return std::make_shared<const trajan>(bytes);
        });
        r.add_from_files("vitagen", [](const core::byte_vector& bytes, const stats_book& book) {
            return std::make_shared<const vitagen>(bytes, vitagen::standard_stats(book));
        });
        r.add_from_files("moonchi", [](const core::byte_vector& bytes, const stats_book& book) {
            return std::make_shared<const moonchi>(bytes, moonchi::standard_stats(book));
        });
        r.set_stats(original_stats_book());
        return r;
    }();
    return all;
}

} // namespace starspeed::games::combat

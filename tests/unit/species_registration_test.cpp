// What the shared code registers, and what the original games' module registers: a game made of
// only the common module starts with no rule, maker, ship book, colour or field of any species.
#include "ext/context.h"
#include "ext/event_bus.h"
#include "ext/registry.h"
#include "games/builtin_modules.h"
#include "games/common/combat/species_makers.h"
#include "games/common/hooks/mod_host.h"
#include "games/common/module/builtin_module.h"
#include "games/common/world/world_fields.h"
#include "games/originals/originals.h"

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;

/// A module's host that keeps what is registered with it, so that a test can ask what a module
/// brought.
class recording_host final : public hooks::mod_host {
public:
    explicit recording_host(ext::context& context) : context_(context) {}

    std::string_view id() const override { return context_.current_mod(); }
    hooks::game_kind kind() const override { return hooks::game_kind::original; }
    ext::context& context() override { return context_; }
    void register_flight_layer(controls::flight_layer_spec) override {}
    core::result<void> register_action(ui::binding_entry) override { return {}; }
    void register_species_maker(std::string name, combat::species_makers::maker make) override {
        makers_->add(std::move(name), std::move(make));
    }
    void register_species_from_files(std::string name,
                                     combat::species_makers::file_maker make) override {
        makers_->add_from_files(std::move(name), std::move(make));
    }
    core::result<void> register_ship_stats(std::string_view json_text) override {
        auto book = combat::stats_book::from_text(json_text);
        if (!book)
            return std::unexpected(book.error());
        makers_->set_stats(std::move(*book));
        return {};
    }
    std::shared_ptr<const combat::species_makers> species_maker_catalog() const override {
        return makers_;
    }
    void register_aftermath(std::string name, hooks::species_handlers::aftermath handler) override {
        handlers_->add_aftermath(std::move(name), std::move(handler));
    }
    void register_spared_base(std::string name,
                              hooks::species_handlers::spared_base handler) override {
        handlers_->add_spared_base(std::move(name), std::move(handler));
    }
    void register_story_event(std::string name,
                              hooks::species_handlers::story_event handler) override {
        handlers_->add_story_event(std::move(name), std::move(handler));
    }
    void register_stock_rule(std::string name, hooks::species_handlers::stock_rule rule) override {
        handlers_->add_stock_rule(std::move(name), std::move(rule));
    }
    void register_fight_sheet(hooks::species_handlers::fight_sheet sheet) override {
        handlers_->set_fight_sheet(std::move(sheet));
    }
    void register_talk_extras(hooks::species_handlers::talk_extras extras) override {
        handlers_->add_talk_extras(std::move(extras));
    }
    std::shared_ptr<const hooks::species_handlers> species_handler_catalog() const override {
        return handlers_;
    }
    core::result<void> add_data(std::string_view, std::string_view) override { return {}; }

    std::shared_ptr<combat::species_makers> makers_ = std::make_shared<combat::species_makers>();
    std::shared_ptr<hooks::species_handlers> handlers_ =
        std::make_shared<hooks::species_handlers>();

private:
    ext::context& context_;
};

/// Loads the modules of the table, in order, into one recording host.
struct loaded {
    ext::registry services;
    ext::event_bus events;
    std::unique_ptr<recording_host> host;
    explicit loaded(bool with_originals) {
        ext::context context(services, events);
        host = std::make_unique<recording_host>(context);
        context.as_mod("starspeed.common", [&](ext::context&) { load_common_module(*host); });
        if (with_originals)
            context.as_mod("starspeed.first_game", [&](ext::context&) {
                originals::register_species(*host);
                originals::register_first_game_rules(*host);
            });
    }
};

} // namespace

TEST(species_registration, a_game_of_the_common_module_alone_starts_with_no_species_rule) {
    const loaded game(false);
    EXPECT_TRUE(game.host->makers_->names().empty());
    EXPECT_TRUE(game.host->makers_->names_from_files().empty());
    EXPECT_FALSE(game.host->makers_->stats().has("fel"));
    EXPECT_FALSE(game.host->makers_->built_from_files("brood"));
    EXPECT_TRUE(game.host->handlers_->stock_rule_names().empty());
    EXPECT_TRUE(game.host->handlers_->aftermath_names().empty());
    EXPECT_TRUE(game.host->handlers_->spared_base_names().empty());
    EXPECT_EQ(game.host->handlers_->find_fight_sheet(), nullptr);
    EXPECT_TRUE(game.host->handlers_->story_event_names().empty());
    EXPECT_TRUE(game.host->handlers_->talk().actions.empty());
    EXPECT_TRUE(game.host->handlers_->talk().inserts.empty());
    EXPECT_TRUE(game.host->handlers_->talk().inputs.empty());
    EXPECT_FALSE(game.host->handlers_->talk().recolouring);
}

TEST(species_registration, the_common_module_alone_names_no_place_for_a_species) {
    games::common::forget_registered_world_fields();
    EXPECT_EQ(games::common::species_field(17, 0x0F), "species.17.f0f");
    EXPECT_EQ(games::common::species_field(5, 9), "species.5.f09");
    EXPECT_EQ(games::common::tally_field(11, 8), "tally.11.8");
    EXPECT_EQ(games::common::state_field(0xF6), "species.10.f0e");
    originals::install_world_fields(); // (the tests that follow expect the originals' names)
    EXPECT_EQ(games::common::species_field(17, 0x0F), "species.17.vow_vorticella");
}

TEST(species_registration,
     the_originals_module_brings_the_species_makers_the_ships_book_and_the_sheet) {
    const loaded game(true);
    EXPECT_EQ(game.host->makers_->names().size(), 24u);
    EXPECT_EQ(game.host->makers_->names_from_files().size(), 5u);
    EXPECT_TRUE(game.host->makers_->built_from_files("brood"));
    EXPECT_TRUE(game.host->makers_->stats().has("fel"));
    EXPECT_EQ(game.host->makers_->make("fel")->number(), 5);
    EXPECT_EQ(game.host->handlers_->stock_rule_names(),
              (std::vector<std::string>{"brood", "cicisbeo", "fel"}));
    EXPECT_NE(game.host->handlers_->find_fight_sheet(), nullptr);
    EXPECT_EQ(game.host->handlers_->story_event_names(),
              (std::vector<std::string>{"first_cluster", "second_cluster"}));
    EXPECT_TRUE(game.host->handlers_->talk().actions.contains("pick_scout_target"));
    EXPECT_TRUE(game.host->handlers_->talk().inserts.contains("sought"));
    EXPECT_TRUE(game.host->handlers_->talk().inputs.contains("system.home"));
    EXPECT_TRUE(game.host->handlers_->talk().recolouring);
}

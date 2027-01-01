#include "games/common/host/game_host.h"

#include "core/words.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/hooks/mod_host.h"
#include "games/common/trade/trade.h"
#ifdef STARSPEED_HAVE_LUA
#include "games/common/script/lua_mod_loader.h"
#endif

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <set>
#include <system_error>

namespace starspeed::games::host {

namespace {

/// What a built-in module is given: the context the loader runs it in.
class module_host final : public hooks::mod_host {
public:
    module_host(hooks::game_kind kind, ext::context& context,
                controls::flight_layer_catalog& flight_layers,
                std::shared_ptr<combat::species_makers> species_makers,
                std::shared_ptr<hooks::species_handlers> handlers, ui::action_registry& actions,
                hooks::game_data& data, core::result<void>& data_read,
                std::vector<std::string>& notices)
        : kind_(kind), context_(context), flight_layers_(flight_layers),
          species_makers_(std::move(species_makers)), handlers_(std::move(handlers)),
          actions_(actions), data_(data), data_read_(data_read), notices_(notices) {}
    std::string_view id() const override { return context_.current_mod(); }
    hooks::game_kind kind() const override { return kind_; }
    ext::context& context() override { return context_; }
    void register_flight_layer(controls::flight_layer_spec layer) override {
        flight_layers_.add(std::move(layer));
    }
    core::result<void> register_action(ui::binding_entry action) override {
        return actions_.add(id(), std::move(action));
    }
    core::result<void> set_action_defaults(const std::string& action,
                                           std::vector<input::input_code> codes) override {
        return actions_.set_defaults(id(), action, std::move(codes));
    }
    void register_species_maker(std::string name, combat::species_makers::maker make) override {
        species_makers_->add(std::move(name), std::move(make));
    }
    void register_species_from_files(std::string name,
                                     combat::species_makers::file_maker make) override {
        species_makers_->add_from_files(std::move(name), std::move(make));
    }
    core::result<void> register_ship_stats(std::string_view json_text) override {
        auto book = combat::stats_book::from_text(json_text);
        if (!book) {
            if (data_read_)
                data_read_ = std::unexpected(book.error());
            return std::unexpected(book.error());
        }
        species_makers_->set_stats(std::move(*book));
        return {};
    }
    std::shared_ptr<const combat::species_makers> species_maker_catalog() const override {
        return species_makers_;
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
    bool own_rules() const override { return data_.program.own_rules; }
    core::result<void> add_data(std::string_view file, std::string_view json_text) override {
        auto added = common::add_game_data(data_, file, json_text);
        if (!added && data_read_) // (the first failure is the one reported)
            data_read_ = added;
        return added;
    }
    core::result<void> add_data_the_pack_lacks(std::string_view file,
                                               std::string_view json_text) override {
        if (data_.pack_files.contains(file))
            return {};
        notices_.push_back(core::tr("game_host.pack_has_no_programs_own", {std::string(file)}));
        data_.program_files.emplace(file);
        return add_data(file, json_text);
    }

private:
    hooks::game_kind kind_;
    ext::context& context_;
    controls::flight_layer_catalog& flight_layers_;
    std::shared_ptr<combat::species_makers> species_makers_;
    std::shared_ptr<hooks::species_handlers> handlers_;
    ui::action_registry& actions_;
    hooks::game_data& data_;
    core::result<void>& data_read_;
    std::vector<std::string>& notices_;
};

} // namespace

std::unique_ptr<game_host> game_host::open_pack(const vfs::vfs& files, std::string game_module) {
    return std::unique_ptr<game_host>(
        new game_host(files, std::move(game_module), hooks::game_kind::pack));
}

core::result<void> game_host::add_data_of(const ext::found_mod& mod) {
    std::vector<std::string_view> files(common::shipped_game_data_files.begin(),
                                        common::shipped_game_data_files.end());
    files.push_back(common::prices_file);
    files.push_back(common::talk_prices_file);
    for (const std::string_view file : files) {
        const auto path = mod.dir / std::string(file);
        std::error_code error;
        if (!std::filesystem::exists(path, error) && !error)
            continue;
        std::ifstream in(path, std::ios::binary);
        if (!in || !std::filesystem::is_regular_file(path, error))
            return core::fail(core::errc::invalid, core::tr("game_host.mod_cannot_read",
                                                            {mod.manifest.id, std::string(file)}));
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        std::vector<std::string> warnings;
        if (auto added = common::add_mod_data(data_, file, text, &warnings); !added)
            return core::fail(added.error().code,
                              "mod " + mod.manifest.id + ": " + added.error().message);
        for (const auto& line : warnings)
            notices_.push_back("mod " + mod.manifest.id + ": " + line);
        if (!mod.manifest.experimental)
            for (const auto& part : common::experimental_parts(file, text))
                notices_.push_back(core::tr("game_host.mod_gives_which_experimental_mod",
                                            {mod.manifest.id, part}));
    }
    return {};
}

core::result<void> game_host::check_talk_tables() const {
    constexpr std::string_view opens = "trade_special:";
    for (const auto& path : files_.list()) {
        if (!path.starts_with("dialog/") || !path.ends_with(".json"))
            continue;
        const auto file = files_.read(path);
        if (!file)
            continue;
        const std::string text(file->begin(), file->end());
        for (auto at = text.find(opens); at != std::string::npos; at = text.find(opens, at + 1)) {
            std::size_t end = at + opens.size();
            while (end < text.size() &&
                   ((text[end] >= 'a' && text[end] <= 'z') ||
                    (text[end] >= '0' && text[end] <= '9') || text[end] == '_'))
                ++end;
            const auto name = text.substr(at + opens.size(), end - at - opens.size());
            if (!data_.talk_prices.contains(name))
                return core::fail(core::errc::invalid,
                                  core::tr("game_host.conversation_opens_trade_table_which",
                                           {path, name, std::string(common::talk_prices_file)}));
        }
    }
    return {};
}

core::result<void> game_host::check_price_systems() const {
    if (data_.system_prices.empty())
        return {};
    const std::string file(common::prices_file);
    if (kind_ != hooks::game_kind::pack)
        return core::fail(core::errc::invalid,
                          core::tr("game_host.systems_prices_single_system_only", {file}));
    const auto systems = systems_in_files();
    if (!systems)
        return {}; // (what is wrong with the cluster is told as it is read)
    std::set<std::string> known;
    std::string named;
    for (const auto& system : *systems)
        if (known.insert(system.key).second)
            named += (named.empty() ? "" : ", ") + system.called;
    for (const auto& [system, prices] : data_.system_prices)
        if (!known.contains(system))
            return core::fail(
                core::errc::invalid,
                core::tr("game_host.systems_gives_prices_no_cluster", {file, system, named}));
    return {};
}

std::optional<std::vector<game_host::numbered_system>> game_host::systems_in_files() const {
    std::vector<numbered_system> out;
    for (const auto& path : files_.list()) {
        constexpr std::string_view folder = "clusters/", ending = ".json";
        if (!path.starts_with(folder) || !path.ends_with(ending))
            continue;
        const auto text = files_.read(path);
        const auto in = text ? nlohmann::json::parse(text->begin(), text->end(), nullptr, false)
                             : nlohmann::json();
        if (!in.is_object() || !in.contains("systems") || !in.at("systems").is_array())
            return std::nullopt;
        const int cluster = std::atoi(path.c_str() + folder.size());
        int number = 0;
        for (const auto& system : in.at("systems")) {
            const auto text_at = [&](const char* key) {
                return system.is_object() && system.contains(key) && system.at(key).is_string()
                           ? system.at(key).get<std::string>()
                           : std::string();
            };
            const auto id = text_at("id"), called = id.empty() ? text_at("name") : id;
            if (!called.empty())
                out.push_back({cluster, number, trade::system_key(called), called});
            ++number;
        }
    }
    std::ranges::stable_sort(out, {}, &numbered_system::cluster);
    return out;
}

core::result<std::optional<int>> game_host::system_called(std::string_view name) {
    if (!systems_read_)
        systems_read_ = systems_in_files().value_or(std::vector<numbered_system>{});
    const auto key = trade::system_key(name);
    const bool playing = campaign_ && campaign_->mod_variables();
    bool elsewhere = false;
    std::string named;
    for (const auto& system : *systems_read_) {
        if (system.key == key) {
            if (!playing || system.cluster == campaign_->current_cluster())
                return system.number;
            elsewhere = true;
        }
        named += (named.empty() ? "" : ", ") + system.called;
    }
    // (One that only the game being played has: an original game's, or one gone from the file.)
    if (playing)
        if (const auto number = campaign_->system_number_called(name))
            return number;
    if (elsewhere)
        return std::nullopt;
    return core::fail(
        core::errc::not_found,
        core::tr("game_host.game_has_no_system_called",
                 {std::string(name),
                  (named.empty() ? core::tr("game_host.has_no_clusters_n_json")
                                 : core::tr("game_host.give_name_system_clusters_n", {named}))}));
}

core::result<void> game_host::load_modules(std::span<const builtin_module> table,
                                           const ext::player_mods& mods) {
    for (const auto& module : table)
        loader_.register_builtin(
            std::string(module.id), [this, load = module.load](ext::context& context) {
                module_host host(kind_, context, flight_layers_, species_makers_, handlers_,
                                 *actions_, data_, data_read_, notices_);
                try {
                    load(host);
                } catch (const ext::registry_error&
                             e) { // (named while the loader still knows which module it is)
                    throw ext::registry_error(std::string(context.current_mod()) + ": " + e.what());
                }
            });
#ifdef STARSPEED_HAVE_LUA
    script::lua_sources sources;
    sources.stream = random_;
    sources.make_host = [this](ext::context& context) -> std::unique_ptr<hooks::mod_host> {
        return std::make_unique<module_host>(kind_, context, flight_layers_, species_makers_,
                                             handlers_, *actions_, data_, data_read_, notices_);
    };
    sources.variables = [this] { return campaign_ ? campaign_->mod_variables() : nullptr; };
    sources.texts = [this] { return campaign_ ? campaign_->mod_texts() : nullptr; };
    sources.ship_socket = [this](std::string_view bay,
                                 int index) -> std::optional<script::lua_sources::socket_view> {
        if (!campaign_)
            return std::nullopt;
        const auto look = campaign_->look_at_socket(bay, index);
        if (!look)
            return std::nullopt;
        return script::lua_sources::socket_view{look->part, look->working, look->hit};
    };
    sources.hold_count = [this](std::string_view item,
                                std::string& why) -> std::optional<long long> {
        if (campaign_)
            return campaign_->hold_count_of(item, &why);
        why = core::tr("hold_count.no_game");
        return std::nullopt;
    };
    sources.system_name = [this](int index) -> std::optional<std::string> {
        return campaign_ ? campaign_->system_name_of(index) : std::nullopt;
    };
    sources.system_called = [this](std::string_view name) { return system_called(name); };
    sources.system_visited = [this](int index) -> std::optional<bool> {
        return campaign_ ? campaign_->system_visited_of(index) : std::nullopt;
    };
    sources.ship_system = [this]() -> std::optional<int> {
        return campaign_ ? campaign_->ship_system_index() : std::nullopt;
    };
    sources.dock_ship = [this](std::string_view port, std::string& why) {
        return campaign_ && campaign_->mod_variables() && campaign_->dock_ship(port, why);
    };
    sources.order_model = [this](const screens::model_order& order) -> screens::model_answer {
        if (campaign_ && campaign_->mod_variables())
            return campaign_->order_model(order);
        return {screens::model_answer::result::not_now, core::tr("flight_moves.no_moving_models")};
    };
    sources.offer_call = [this](int species, bool story, int system, int ring_ticks,
                                int again_ticks, std::string& why) {
        if (!campaign_) {
            why = core::tr("game_host.no_call_can_offered_no");
            return false;
        }
        return campaign_->offer_call(species, {story, system, ring_ticks, again_ticks}, why);
    };
    sources.offered_call = [this]() -> std::optional<int> {
        return campaign_ ? campaign_->offered_call() : std::nullopt;
    };
    sources.cancel_call = [this] {
        if (campaign_)
            campaign_->cancel_call();
    };
    sources.chart_mark = [this](std::string_view mod, int system,
                                const std::optional<screens::chart_mark>& mark) {
        return campaign_ && campaign_->mark_on_chart(mod, system, mark);
    };
    sources.colour_names = [this]() -> const ui::colour_names* {
        return campaign_ ? campaign_->content_of_game().colour_names() : nullptr;
    };
    sources.notice = [this](std::string_view line, bool now) {
        return campaign_ && (now ? campaign_->say_notice_now(line) : campaign_->leave_notice(line));
    };
    sources.docked_port = [this]() -> std::string {
        return campaign_ && campaign_->mod_variables() ? campaign_->docked_port_name()
                                                       : std::string();
    };
    sources.has_model = [this](std::string_view model) {
        return campaign_ && campaign_->has_scene_model(model);
    };
    sources.read_file = [this](const std::string& path) -> core::result<std::string> {
        const auto text = files_.read(path);
        if (!text)
            return std::unexpected(text.error());
        return std::string(text->begin(), text->end());
    };
    sources.data = &data_;
    sources.game_module = game_module_;
    sources.script_instructions = data_.program.script_instructions;
    sources.requests = requests_;
    for (const auto& module : table)
        if (module.scripts)
            for (const auto make : module.scripts(kind_).parts)
                sources.parts.push_back(make);
    for (const auto& module : table)
        if (module.scripts)
            for (const auto* const world : module.scripts(kind_).worlds)
                sources.worlds.push_back(world);
    const auto lua = std::make_shared<script::lua_mod_loader>(std::move(sources), mods.mods);
    loader_.register_kind(lua);
    mod_states_ = lua;
    run_script_ = [lua](std::string_view text, const std::string& named) {
        return lua->run_in_own_script(text, named);
    };
#endif
    ext::context context(services_, events_);
    std::vector<ext::mod_manifest> manifests;
    for (const auto& mod : mods.mods)
        manifests.push_back(mod.manifest);
    std::vector<std::string> running{std::string(common_module_id)};
    if (game_module_ != common_module_id)
        running.push_back(game_module_);
    try {
        if (auto loaded = loader_.load(running, std::move(manifests), context); !loaded)
            return loaded;
    } catch (const ext::registry_error& e) {
        return core::fail(core::errc::invalid, e.what());
    }
    // Every module has loaded. The data files of the player's mods go over the modules', in load
    // order.
    if (!data_read_)
        return data_read_;
    for (const auto& id : loader_.player_loaded())
        for (const auto& mod : mods.mods)
            if (mod.manifest.id == id && !mod.dir.empty() && !mod.own_script)
                if (auto added = add_data_of(mod); !added)
                    return added;
    // The data's names must all be known by now.
    if (auto checked =
            common::check_game_data(data_, *species_makers_, species_makers_->stats(), *handlers_);
        !checked)
        return checked;
    // A game with its own rules, or a pack on the common module, names, in its conversations, only
    // the trade tables it gives.
    if (data_.program.own_rules || game_module_ == pack_module_id)
        if (auto named = check_talk_tables(); !named)
            return named;
    if (auto named = check_price_systems(); !named)
        return named;
#ifdef STARSPEED_HAVE_LUA
    lua->finish(); // (`ss.game` now shows the data as the data mods leave it)
    // (The 3D scenes the scripts registered, which the game plays by name.)
    if (auto scenes = lua->scenes3d())
        services_.provide<hooks::scene3d_scripts>("starspeed.scripts", std::move(scenes));
    if (auto rooms = lua->rooms())
        services_.provide<hooks::room_scripts>("starspeed.scripts", std::move(rooms));
#endif
    for (const auto& id : loader_.player_loaded())
        for (const auto& mod : mods.mods)
            if (mod.manifest.id == id && !mod.own_script)
                records_.push_back({id, ext::to_string(mod.manifest.ver)});
    return {};
}

} // namespace starspeed::games::host

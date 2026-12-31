#include "games/common/campaign/game_data_files.h"

#include "core/words.h"
#include "games/common/campaign/built_behaviours_json.h"
#include "games/common/combat/placed_ship.h"
#include "games/common/json_whole.h"
#include "games/common/sequence/front_json.h"
#include "games/common/world/world_fields.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <exception>
#include <iterator>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

namespace starspeed::games::common {

namespace {

using json = nlohmann::json;

std::string name_of(const json& value, const std::string& field) {
    const auto name = value.get<std::string>();
    if (name.empty() || name.front() < 'a' || name.front() > 'z' ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos)
        throw std::runtime_error(
            core::tr("game_data_files.must_name_small_letters_digits", {field}));
    return name;
}

// A name that may be left empty, which takes the species' behaviour of that kind away.
std::string name_or_none(const json& value, const std::string& key) {
    if (value.is_string() && value.get<std::string>().empty())
        return {};
    return name_of(value, key);
}

// The name of a strip of a picture's cuts: small letters, digits, underscores and dots; may be
// empty.
std::string strip_name(const json& value, const std::string& field) {
    const auto name = value.get<std::string>();
    if (!name.empty() &&
        (name.front() < 'a' || name.front() > 'z' ||
         name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.") != std::string::npos))
        throw std::runtime_error(
            core::tr("game_data_files.must_name_small_letters_digits_underscores", {field}));
    return name;
}

int whole(const json& value, const std::string& field, int least, int most);
void fields_of(const json& object, const char* what, std::initializer_list<const char*> required,
               std::initializer_list<const char*> optional = {});
int cluster_key(const std::string& key);

/// The names a field may take, each with what it stands for.
template <class T, std::size_t N>
T one_of(const json& value, const std::string& field, const std::pair<const char*, T> (&names)[N]) {
    std::string all;
    for (const auto& [name, meant] : names) {
        if (value.is_string() && value.get<std::string>() == name)
            return meant;
        all += (all.empty() ? "" : ", ") + std::string(name);
    }
    throw std::runtime_error(core::tr("game_data_files.must_one", {field, all}));
}

attack_rule read_attack_rule(const json& entry, const hooks::species_layout& layout) {
    using kind = attack_rule::kind;
    using compare = attack_rule::compare;
    if (!entry.is_object() || !entry.contains("what"))
        throw std::runtime_error(core::tr("game_data_files.attack_rule_needs_what"));
    static constexpr std::pair<const char*, kind> kinds[] = {{"always", kind::always},
                                                             {"never", kind::never},
                                                             {"chance", kind::chance},
                                                             {"standing", kind::standing}};
    static constexpr std::pair<const char*, compare> tests[] = {
        {"at_least", compare::at_least},
        {"above", compare::above},
        {"equals", compare::equals},
        {"not_equals", compare::not_equals}};
    attack_rule rule;
    rule.what = one_of(entry.at("what"), "what", kinds);
    if (rule.what == kind::standing)
        fields_of(entry, core::tr("game_data_files.rule_standing").c_str(), {"what", "value"},
                  {"offset", "field", "test", "chance"});
    else if (rule.what == kind::chance)
        fields_of(entry, core::tr("game_data_files.rule_chance").c_str(), {"what", "chance"});
    else
        fields_of(entry, core::tr("game_data_files.rule_always_never").c_str(), {"what"});
    int least = -128, most = 127; // (what the byte of a record holds, read as a signed one)
    if (entry.contains("offset") && entry.contains("field"))
        throw std::runtime_error(core::tr("game_data_files.rule_standing_gives_offset_field"));
    if (entry.contains("offset")) {
        if (!layout.positional)
            throw std::runtime_error(core::tr("game_data_files.games_species_have_no_positions"));
        rule.offset = static_cast<unsigned>(
            whole(entry.at("offset"), "offset", 0, static_cast<int>(layout.record_size) - 1));
    }
    if (entry.contains("field")) {
        const auto* f = entry.at("field").is_string()
                            ? layout.field(entry.at("field").get<std::string>())
                            : nullptr;
        if (!f)
            throw std::runtime_error(core::tr("game_data_files.field_must_name_field_games"));
        rule.offset = f->offset;
        least = f->least, most = f->most;
        // (A positional record's byte is compared as a signed one, so a value of 128 or more could
        // never match: a field that starts from 0 takes what a signed byte takes.)
        if (layout.positional)
            least = f->least == 0 ? -128 : f->least, most = std::min(f->most, 127);
    }
    if (!layout.positional) {
        if (rule.what == kind::standing && !entry.contains("field"))
            throw std::runtime_error(core::tr("game_data_files.rule_standing_needs_field"));
        rule.whole_values = true; // (a declared field is a whole number, not a byte)
        if (rule.what == kind::standing)
            least = layout.field_at(rule.offset)->least, most = layout.field_at(rule.offset)->most;
        else
            least = -32768, most = 32767;
    }
    if (entry.contains("test"))
        rule.test = one_of(entry.at("test"), "test", tests);
    if (entry.contains("value"))
        rule.value = whole(entry.at("value"), "value", least, most);
    if (entry.contains("chance")) {
        const auto& chance = entry.at("chance");
        if (chance.is_object() && chance.contains("percent")) {
            // (A chance in a hundred, in place of a mask and what it accepts.)
            fields_of(chance, "\"chance\"", {"percent"});
            rule.chance.percent = whole(chance.at("percent"), "percent", 1, 100);
            return rule;
        }
        fields_of(chance, "\"chance\"", {"mask", "accept"});
        rule.chance.mask = whole(chance.at("mask"), "mask", 0, 0x7fff);
        if (!chance.at("accept").is_array())
            throw std::runtime_error(core::tr("game_data_files.accept_must_list"));
        for (const auto& left : chance.at("accept")) {
            const int accepted = whole(left, "accept", 0, rule.chance.mask);
            if ((accepted & rule.chance.mask) != accepted)
                throw std::runtime_error(
                    core::tr("game_data_files.accept_has_which_no_number",
                             {std::to_string(accepted), std::to_string(rule.chance.mask)}));
            rule.chance.accept.push_back(accepted);
        }
    }
    return rule;
}

bool true_or_false(const json& value, const std::string& field) {
    if (!value.is_boolean())
        throw std::runtime_error(core::tr("game_data_files.must_true_false", {field}));
    return value.get<bool>();
}

void read_presentation(const json& value, hooks::presentation_traits& shown) {
    if (!value.is_object())
        throw std::runtime_error(core::tr("game_data_files.presentation_must_object"));
    for (const auto& [key, field] : value.items()) {
        if (key == "fleet_files") {
            if (!field.is_array())
                throw std::runtime_error(core::tr("game_data_files.must_list_file_names", {key}));
            shown.fleet_files.clear();
            for (const auto& file : field)
                shown.fleet_files.push_back(name_of(file, key));
        } else if (key == "models_file")
            shown.models_file = name_of(field, key);
        else if (key == "cloak_palette")
            shown.cloak_palette = name_of(field, key);
        else if (key == "centred_translator")
            shown.centred_translator = true_or_false(field, key);
        else if (key == "translator_shows_standing")
            shown.translator_shows_standing = true_or_false(field, key);
        else if (key == "talk_tune")
            shown.talk_tune = whole(field, key, 0, 255);
        else if (key == "viewer_pitch")
            shown.viewer_pitch = whole(field, key, 0, 0xFFFF);
        else if (key == "viewer_lights")
            shown.viewer_lights = whole(field, key, 0, 0xFF);
        else if (key == "viewer_model_lights") {
            if (!field.is_object())
                throw std::runtime_error(core::tr("game_data_files.must_object", {key}));
            shown.viewer_model_lights.clear();
            for (const auto& [model, lights] : field.items()) {
                int at = -1;
                const auto end = model.data() + model.size();
                const auto read = std::from_chars(model.data(), end, at);
                if (read.ec != std::errc() || read.ptr != end || at < 0 || at > 0xFF)
                    throw std::runtime_error(
                        core::tr("game_data_files.has_no_model", {key, model}));
                shown.viewer_model_lights[at] = whole(lights, key, 0, 0xFF);
            }
        } else if (key == "viewer_models") {
            if (!field.is_array())
                throw std::runtime_error(
                    core::tr("game_data_files.must_list_model_numbers", {key}));
            shown.viewer_models.clear();
            for (const auto& model : field)
                shown.viewer_models.push_back(whole(model, key, 0, 255));
        } else
            throw std::runtime_error(
                core::tr("game_data_files.field_species_presentation_not_read", {key}));
    }
}

/// One way a fight ends and what it does: `standing`, and variables to `add` to or `set`.
combat::outcome_effect read_outcome_effect(const json& entry, const std::string& end) {
    fields_of(entry, ("\"" + end + "\"").c_str(), {}, {"standing", "add", "set"});
    combat::outcome_effect effect;
    if (entry.contains("standing"))
        effect.standing = whole(entry.at("standing"), "standing", -24, 24);
    for (const auto& [field, into] :
         {std::pair{"add", &effect.add}, std::pair{"set", &effect.set}}) {
        if (!entry.contains(field))
            continue;
        const auto& list = entry.at(field);
        if (!list.is_object() || list.size() > 16)
            throw std::runtime_error(core::tr("game_data_files.must_object_most_16_variables",
                                              {std::string(field), end}));
        for (const auto& [name, value] : list.items()) {
            if (name.empty() || name.size() > 64 ||
                name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.") !=
                    std::string::npos)
                throw std::runtime_error(core::tr("game_data_files.not_name_variable", {name}));
            (*into)[name] = whole(value, name, -32768, 32767);
        }
    }
    return effect;
}

/// Reads the fields an entry gives into `s`; the others stay as they are.
void read_species(const json& entry, hooks::species_traits& s,
                  const hooks::species_layout& layout) {
    for (const auto& [key, value] : entry.items()) {
        if (key == "number")
            s.number = whole(value, key, 0, 1000000);
        else if (key == "name")
            s.name = name_of(value, key);
        else if (key == "clusters")
            s.clusters = value.get<std::vector<int>>();
        else if (key == "fight")
            s.fight = name_of(value, key);
        else if (key == "stats")
            s.stats = name_of(value, key);
        else if (key == "presentation")
            read_presentation(value, s.presentation);
        else if (key == "revised_ai")
            s.revised_ai = true_or_false(value, key);
        else if (key == "never_met_on_journeys")
            s.never_met_on_journeys = true_or_false(value, key);
        else if (key == "hailable")
            s.hailable = true_or_false(value, key);
        else if (key == "warrior")
            s.warrior = true_or_false(value, key);
        else if (key == "refuses_combat") {
            static constexpr std::pair<const char*, combat::refusal> ways[] = {
                {"no", combat::refusal::no},
                {"forbids", combat::refusal::forbids},
                {"forbids_second", combat::refusal::forbids_second}};
            s.refuses_combat = one_of(value, key, ways);
        } else if (key == "holds_target")
            s.holds_target = true_or_false(value, key);
        else if (key == "fought_unseen")
            s.fought_unseen = true_or_false(value, key);
        else if (key == "view_tipped")
            s.view_tipped = static_cast<std::uint16_t>(whole(value, key, 0, 0xFFFF));
        else if (key == "fading_ships_hold_target")
            s.fading_ships_hold_target = true_or_false(value, key);
        else if (key == "hits") {
            static constexpr std::pair<const char*, combat::hit_effect> effects[] = {
                {"breaks", combat::hit_effect::breaks}, {"upsets", combat::hit_effect::upsets}};
            s.hits = one_of(value, key, effects);
        } else if (key == "attacks") {
            if (!value.is_object())
                throw std::runtime_error(core::tr("game_data_files.attacks_must_object"));
            s.attacks.clear();
            for (const auto& [cluster, rule] : value.items())
                s.attacks[cluster_key(cluster)] = read_attack_rule(rule, layout);
        } else if (key == "spared_base")
            s.spared_base = name_or_none(value, key);
        else if (key == "aftermath")
            s.aftermath = name_or_none(value, key);
        else if (key == "talk_insert")
            s.talk_insert = name_of(value, key);
        else if (key == "contact_count")
            s.contact_count = name_of(value, key);
        else if (key == "starting_record") {
            if (!value.is_object())
                throw std::runtime_error(core::tr("game_data_files.starting_record_must_object"));
            s.starting_record.clear();
            for (const auto& [offset, byte] : value.items()) {
                int at = -1;
                int least = 0, most = 255;
                if (!layout.positional ||
                    (!offset.empty() && (offset.front() < '0' || offset.front() > '9'))) {
                    // (A field by its name; a game with no positions has no other way.)
                    const auto* f = layout.field(offset);
                    if (!f)
                        throw std::runtime_error(
                            core::tr("game_data_files.starting_record_has_no_field", {offset}));
                    at = static_cast<int>(f->offset), least = f->least, most = f->most;
                } else {
                    const auto end = offset.data() + offset.size();
                    const auto read = std::from_chars(offset.data(), end, at);
                    if (read.ec != std::errc() || read.ptr != end || at < 0 ||
                        at >= static_cast<int>(layout.record_size))
                        throw std::runtime_error(
                            core::tr("game_data_files.starting_record_has_no_byte", {offset}));
                }
                s.starting_record[at] = whole(byte, offset, least, most);
            }
        } else if (key == "rating") {
            if (!value.is_object())
                throw std::runtime_error(core::tr("game_data_files.rating_must_object"));
            s.rating.clear();
            for (const auto& [cluster, weights] : value.items()) {
                fields_of(weights, core::tr("game_data_files.species_rating").c_str(), {},
                          {"destroyed", "treaty"});
                auto& read = s.rating[cluster_key(cluster)];
                if (weights.contains("destroyed"))
                    read.destroyed = whole(weights.at("destroyed"), "destroyed", -200, 200);
                if (weights.contains("treaty"))
                    read.treaty = whole(weights.at("treaty"), "treaty", -200, 200);
            }
        } else if (key == "flagless_in_clusters")
            s.flagless_in_clusters = value.get<std::set<int>>();
        else if (key == "takes_no_system")
            s.takes_no_system = true_or_false(value, key);
        else if (key == "stock")
            s.stock = name_or_none(value, key);
        else if (key == "outcomes") {
            fields_of(value, "\"outcomes\"", {}, {"won", "lost", "paid"});
            s.outcomes = {};
            if (value.contains("won"))
                s.outcomes.won = read_outcome_effect(value.at("won"), "won");
            if (value.contains("lost"))
                s.outcomes.lost = read_outcome_effect(value.at("lost"), "lost");
            if (value.contains("paid"))
                s.outcomes.paid = read_outcome_effect(value.at("paid"), "paid");
        } else
            throw std::runtime_error(core::tr("game_data_files.field_species_not_read", {key}));
    }
    if (!hooks::is_alien(s.number) || s.name.empty())
        throw std::runtime_error(core::tr("game_data_files.species_needs_number_from_2"));
    if (s.number > layout.last_species()) // (the world's variables hold no record for it)
        throw std::runtime_error(core::tr("game_data_files.no_species_can_have_number",
                                          {std::to_string(layout.last_species())}));
}

void read_cluster(const json& entry, hooks::cluster_data& c, const hooks::species_layout& layout) {
    for (const auto& [key, value] : entry.items()) {
        if (key == "number")
            c.number = whole(value, key, 0, 1000000);
        else if (key == "events") {
            if (!value.is_array())
                throw std::runtime_error(core::tr("game_data_files.events_must_list_names"));
            c.events.clear();
            for (const auto& event : value)
                c.events.push_back(name_of(event, key));
        } else if (key == "unlisted_attacks")
            c.unlisted_attacks = read_attack_rule(value, layout);
        else
            throw std::runtime_error(core::tr("game_data_files.field_cluster_not_read", {key}));
    }
    if (c.number < 1)
        throw std::runtime_error(core::tr("game_data_files.cluster_needs_number_from_1"));
}

int whole(const json& value, const std::string& field, int least, int most) {
    if (!is_whole_in(value, least, most))
        throw std::runtime_error(core::tr("game_data_files.must_whole_number_from",
                                          {field, std::to_string(least), std::to_string(most)}));
    return value.get<int>();
}

/// The object's fields, each of which must be one of `required` or `optional`, with every
/// `required` one there.
void fields_of(const json& object, const char* what, std::initializer_list<const char*> required,
               std::initializer_list<const char*> optional) {
    if (!object.is_object())
        throw std::runtime_error(core::tr("game_data_files.must_object_2", {std::string(what)}));
    for (const char* name : required)
        if (!object.contains(name))
            throw std::runtime_error(core::tr("game_data_files.needs", {std::string(what), name}));
    for (const auto& [key, value] : object.items())
        if (std::find(required.begin(), required.end(), key) == required.end() &&
            std::find(optional.begin(), optional.end(), key) == optional.end())
            throw std::runtime_error(core::tr("game_data_files.field_not_read", {key, what}));
}

/// A species' prices: for each of the game's items a price, as a list of the list's length or an
/// object keyed by the items' ids (an item left out is not traded).
trade::price_row read_price_row(const json& entry, const trade::item_table& items,
                                const std::string& whose = core::tr("json.species_prices")) {
    fields_of(entry, whose.c_str(), {"sells", "buys"});
    trade::price_row row(items.size());
    for (const auto& [field, into] :
         {std::pair{"sells", &row.sells}, std::pair{"buys", &row.buys}}) {
        const auto& list = entry.at(field);
        // (A deal adds prices as signed bytes, as the original does: past 127 a price would count
        // against itself.)
        if (list.is_object()) {
            for (const auto& [id, price] : list.items()) {
                const int item = items.find(id);
                if (item < 0)
                    throw std::runtime_error(core::tr("game_data_files.has_no_item", {field, id}));
                (*into)[static_cast<std::size_t>(item)] =
                    static_cast<std::uint8_t>(whole(price, id, 0, 127));
            }
            continue;
        }
        if (!list.is_array() || list.size() != into->size())
            throw std::runtime_error(core::tr("game_data_files.must_list_prices_give_price",
                                              {field, std::to_string(into->size())}));
        for (std::size_t i = 0; i < into->size(); ++i)
            (*into)[i] = static_cast<std::uint8_t>(whole(list[i], field, 0, 127));
    }
    return row;
}

/// What a system changes in the prices of whoever trades there: `change` and `price`, each with
/// `sells` and `buys` by an item's id.
trade::system_prices read_system_prices(const json& entry, const std::string& system,
                                        const trade::item_table& items) {
    const std::string where = core::tr("game_data_files.prices_system", {system});
    fields_of(entry, where.c_str(), {}, {"change", "price"});
    if (entry.empty())
        throw std::runtime_error(
            core::tr("game_data_files.give_nothing_give_change_added", {where}));
    trade::system_prices out;
    for (const auto& [kind, sides] : entry.items()) {
        const bool change = kind == "change";
        const std::string at = where + ", \"" + kind + "\"";
        fields_of(sides, at.c_str(), {}, {"sells", "buys"});
        for (const auto& [side, list] : sides.items()) {
            auto& into = side == "sells" ? out.sells : out.buys;
            const std::string of = at + ", \"" + side + "\"";
            if (!list.is_object())
                throw std::runtime_error(
                    core::tr("game_data_files.must_give_number_each_item", {of}));
            for (const auto& [id, number] : list.items()) {
                const int item = items.find(id);
                if (item < 0)
                    throw std::runtime_error(core::tr("game_data_files.has_no_item_2", {of, id}));
                (change ? into.change : into.price)[item] =
                    whole(number, id, change ? -trade::largest_price : 0, trade::largest_price);
            }
        }
    }
    for (const auto* const side : {&out.sells, &out.buys})
        for (const auto& [item, by] : side->change)
            if (side->price.contains(item))
                throw std::runtime_error(core::tr("game_data_files.give_both_change_price_on",
                                                  {where, items.at(item).id}));
    return out;
}

/// The list of items the object gives (`rules/items.json`).
std::shared_ptr<const trade::item_table> read_items(const json& entry) {
    fields_of(entry, core::tr("game_data_files.file").c_str(), {"items"});
    const auto& list = entry.at("items");
    if (!list.is_array() || list.empty() || list.size() > trade::item_table::largest)
        throw std::runtime_error(core::tr("game_data_files.items_must_list_1_items",
                                          {std::to_string(trade::item_table::largest)}));
    std::vector<trade::item> items;
    for (const auto& one : list) {
        fields_of(one, core::tr("game_data_files.item").c_str(), {"id", "family", "kind"},
                  {"name", "currency", "formerly", "added_later", "outline"});
        trade::item it;
        const auto text = [&](const char* key, std::size_t longest) {
            const auto& v = one.at(key);
            if (!v.is_string() || v.get<std::string>().size() > longest)
                throw std::runtime_error(
                    core::tr("game_data_files.item_must_string_most_characters",
                             {key, std::to_string(longest)}));
            return v.get<std::string>();
        };
        it.id = text("id", trade::item_table::longest_id);
        it.family = text("family", trade::item_table::longest_id);
        if (one.contains("name")) {
            it.name = text("name", trade::item_table::longest_name);
            if (std::any_of(it.name.begin(), it.name.end(),
                            [](unsigned char c) { return c < 0x20 || c == 0x7F; }))
                throw std::runtime_error(
                    core::tr("game_data_files.name_item_has_control_character"));
        }
        static constexpr std::pair<const char*, trade::item_kind> kinds[] = {
            {"fitted", trade::item_kind::fitted},
            {"carried", trade::item_kind::carried},
            {"tank", trade::item_kind::tank}};
        it.kind = one_of(one.at("kind"), "kind", kinds);
        if (one.contains("currency"))
            it.currency = true_or_false(one.at("currency"), "currency");
        if (one.contains("added_later"))
            it.added_later = true_or_false(one.at("added_later"), "added_later");
        if (one.contains("outline")) {
            it.outline = text("outline", trade::item_table::longest_id);
            if (it.outline.empty() || !std::ranges::all_of(it.outline, [](char c) {
                    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
                }))
                throw std::runtime_error(core::tr("game_data_files.outline_item_must_plain_name"));
        }
        if (one.contains("formerly")) {
            const auto& former = one.at("formerly");
            if (!former.is_array() || former.size() > 4 ||
                !std::all_of(former.begin(), former.end(), [](const json& v) {
                    return v.is_string() && !v.get<std::string>().empty() &&
                           v.get<std::string>().size() <= trade::item_table::longest_id;
                }))
                throw std::runtime_error(core::tr("game_data_files.formerly_item_must_list_most"));
            it.formerly = former.get<std::vector<std::string>>();
        }
        items.push_back(std::move(it));
    }
    // (A former id names one item, and no item that is in the list now.)
    std::vector<std::string> taken;
    for (const auto& one : items)
        taken.push_back(one.id);
    for (const auto& one : items)
        for (const auto& former : one.formerly) {
            if (std::find(taken.begin(), taken.end(), former) != taken.end())
                throw std::runtime_error(
                    core::tr("game_data_files.former_id_another_items", {former}));
            taken.push_back(former);
        }
    auto made = trade::item_table::make(std::move(items));
    if (!made)
        throw std::runtime_error(made.error().message);
    return std::make_shared<const trade::item_table>(std::move(*made));
}

/// Sets the rules the object names; the others stay as they are.
void read_rules(const json& entry, hooks::rule_options& rules) {
    if (!entry.is_object())
        throw std::runtime_error(core::tr("game_data_files.rules_must_object"));
    const std::pair<const char*, bool*> named[] = {
        {"parts_score_nothing", &rules.fight.parts_score_nothing},
        {"one_probe_at_a_time", &rules.fight.one_probe_at_a_time},
        {"turned_cannon_bolts", &rules.fight.turned_cannon_bolts},
        {"heavy_cannon_from_fitting", &rules.fight.heavy_cannon_from_fitting},
        {"later_rounding", &rules.fight.later_rounding},
        {"contact_makes_colony", &rules.contact_makes_colony},
        {"warning_first_refusals", &rules.warning_first_refusals},
        {"taken_worlds_keep_their_mark", &rules.taken_worlds_keep_their_mark},
        {"refusal_halts_throttle", &rules.refusal_halts_throttle},
        {"new_name_for_taken_worlds", &rules.new_name_for_taken_worlds},
        {"status_words_rotated", &rules.status_words_rotated},
        {"resource_goals_by_cluster", &rules.resource_goals_by_cluster},
        {"signed_ending_colours", &rules.signed_ending_colours},
        {"fleets_stay_gone", &rules.fleets_stay_gone},
        {"journeys_must_be_paid", &rules.journeys_must_be_paid},
        {"meetings_warn_first", &rules.meetings_warn_first},
        {"warning_probe_spends", &rules.warning_probe_spends},
        {"probes_always_spend", &rules.probes_always_spend},
        {"arrivals_wait_for_the_drive", &rules.arrivals_wait_for_the_drive},
        {"notices_follow_each_other", &rules.notices_follow_each_other},
        {"meetings_show_the_fleet", &rules.meetings_show_the_fleet},
        {"meetings_never_block", &rules.meetings_never_block},
        {"meeting_scanner_off", &rules.meeting_scanner_off},
        {"journey_meetings", &rules.journey_meetings},
        {"view_label", &rules.view_label}};
    for (const auto& [key, value] : entry.items()) {
        const auto at = std::find_if(std::begin(named), std::end(named),
                                     [&key = key](const auto& n) { return key == n.first; });
        if (at == std::end(named))
            throw std::runtime_error(core::tr("game_data_files.there_no_rule", {key}));
        if (!value.is_boolean())
            throw std::runtime_error(core::tr("game_data_files.must_true_false", {key}));
        *at->second = value.get<bool>();
    }
}

/// Sets the fights the object names; the others stay as they are.
void read_fights(const json& entry, hooks::fixed_fights& fights) {
    fields_of(entry, "\"fights\"", {}, {"cockpit", "opening", "development"});
    if (entry.contains("cockpit"))
        fights.cockpit = name_of(entry.at("cockpit"), "cockpit");
    if (entry.contains("opening")) {
        const auto& opening = entry.at("opening");
        fields_of(opening, "\"opening\"", {"species", "level"});
        fights.opening.species = name_of(opening.at("species"), "species");
        fights.opening.level = whole(opening.at("level"), "level", 0, 3);
    }
    if (entry.contains("development")) {
        if (!entry.at("development").is_array())
            throw std::runtime_error(
                core::tr("game_data_files.development_must_list_species_names"));
        fights.development.clear();
        for (const auto& name : entry.at("development"))
            fights.development.push_back(name_of(name, "development"));
    }
}

/// Sets the screens' options the object names; the others stay as they are.
void read_front(const json& entry, hooks::front_options& front) {
    fields_of(entry, "\"front\"", {}, {"own_door_colours", "silent_viewer_end", "menu_star_rush"});
    for (const auto& [key, into] : {std::pair{"own_door_colours", &front.own_door_colours},
                                    std::pair{"silent_viewer_end", &front.silent_viewer_end},
                                    std::pair{"menu_star_rush", &front.menu_star_rush}})
        if (entry.contains(key))
            *into = true_or_false(entry.at(key), key);
}

/// Names the variables the species' conversations keep that a saved game of the originals holds in
/// a field of its own.
void read_saved_variables(const json& names, std::map<std::string, std::string>& into) {
    if (!names.is_object())
        throw std::runtime_error(core::tr("game_data_files.saved_variables_must_object_variable"));
    for (const auto& [field, name] : names.items()) {
        if (field != "byte_b" && field != "byte_e" && field != "byte_f" && field != "long_h" &&
            field != "long_a")
            throw std::runtime_error(
                core::tr("game_data_files.saved_variables_has_no_field", {field}));
        if (!name.is_string() || name.get<std::string>().empty())
            throw std::runtime_error(core::tr("game_data_files.saved_variables_must_name_each"));
        into[field] = name.get<std::string>();
    }
}

/// Sets what the object names of the program's own files.
void read_program(const json& entry, hooks::program_data& program, hooks::species_layout& layout) {
    fields_of(entry, "\"program\"", {},
              {"conversations", "hit_box_table", "save_layout", "talks_carry_ship_stores",
               "stock_taken_everywhere", "fight_counts_in_rows", "saved_variables"});
    for (const auto& [key, into] :
         {std::pair{"talks_carry_ship_stores", &program.talks_carry_ship_stores},
          std::pair{"stock_taken_everywhere", &program.stock_taken_everywhere},
          std::pair{"fight_counts_in_rows", &program.fight_counts_in_rows}})
        if (entry.contains(key))
            *into = true_or_false(entry.at(key), key);
    if (entry.contains("saved_variables"))
        read_saved_variables(entry.at("saved_variables"), layout.saved_variables);
    if (entry.contains("conversations"))
        program.conversations = name_of(entry.at("conversations"), "conversations");
    if (entry.contains("hit_box_table"))
        program.hit_box_table = static_cast<std::uint16_t>(
            whole(entry.at("hit_box_table"), "hit_box_table", 0, 0xFFFF));
    if (entry.contains("save_layout")) {
        program.save_layout = whole(entry.at("save_layout"), "save_layout", 0, 3);
        if (program.save_layout == 2)
            throw std::runtime_error(core::tr("game_data_files.save_layout_must_0_1"));
    }
}

/// Sets the rule numbers the object gives (`rules/numbers.json`), and notes which they are.
void read_numbers(const json& entry, trade::rule_numbers& numbers) {
    fields_of(entry, core::tr("game_data_files.file").c_str(), {},
              {"tank", "craft_store", "component_places", "resource_places", "starting_pods"});
    if (entry.empty())
        throw std::runtime_error(core::tr("game_data_files.file_gives_no_number"));
    using trade::rule_numbers;
    const struct {
        const char* key;
        int rule_numbers::* into;
        int least, most;
    } fields[] = {
        {"tank", &rule_numbers::tank, 1, rule_numbers::largest},
        {"craft_store", &rule_numbers::craft_store, 0, rule_numbers::largest},
        {"component_places", &rule_numbers::component_places, 1,
         rule_numbers::original_component_places},
        {"resource_places", &rule_numbers::resource_places, 1,
         rule_numbers::original_resource_places},
        {"starting_pods", &rule_numbers::starting_pods, 0, rule_numbers::largest},
    };
    std::uint32_t bit = 1;
    for (const auto& f : fields) {
        if (entry.contains(f.key)) {
            numbers.*f.into = whole(entry.at(f.key), f.key, f.least, f.most);
            numbers.given |= bit;
        }
        bit <<= 1;
    }
}

/// Reads a game's own species and their fields (`rules/species_fields.json`) in place of the
/// original games' layout: the aliens it has room for, and each field's name with its range. A
/// game that gives this has no records, rows or positions.
void read_species_fields(const json& entry, hooks::species_layout& layout) {
    fields_of(entry, core::tr("game_data_files.file").c_str(), {"aliens", "fields"},
              {"saved_variables"});
    hooks::species_layout out;
    out.positional = false;
    out.record_size = out.row_size = 0;
    out.saved_variables = layout.saved_variables;
    out.aliens =
        whole(entry.at("aliens"), "aliens", 1, hooks::species_layout::most_declared_aliens);
    const auto& fields = entry.at("fields");
    if (!fields.is_object() || fields.empty() ||
        fields.size() > hooks::species_layout::most_declared_fields)
        throw std::runtime_error(
            core::tr("game_data_files.fields_must_object_1_fields",
                     {std::to_string(hooks::species_layout::most_declared_fields)}));
    for (const auto& [name, range] : fields.items()) {
        (void)name_of(name, "fields");
        fields_of(range, (core::tr("game_data_files.field", {name})).c_str(), {"min", "max"});
        hooks::species_field f;
        f.name = name;
        f.least = whole(range.at("min"), name + ".min", -32768, 32767);
        f.most = whole(range.at("max"), name + ".max", -32768, 32767);
        if (f.least > f.most)
            throw std::runtime_error(core::tr("game_data_files.field_has_min_above_max", {name}));
        f.offset = static_cast<unsigned>(out.fields.size());
        out.fields.push_back(std::move(f));
    }
    if (entry.contains("saved_variables"))
        read_saved_variables(entry.at("saved_variables"), out.saved_variables);
    layout = std::move(out);
}

/// Sets the fight's numbers the object gives (`rules/fight.json`), and notes which they are.
void read_fight_numbers(const json& entry, combat::fight_numbers& numbers) {
    if (!entry.is_object())
        throw std::runtime_error(core::tr("game_data_files.file_must_object"));
    if (entry.empty())
        throw std::runtime_error(core::tr("game_data_files.file_gives_no_number"));
    const auto fields = combat::fight_number_fields();
    for (const auto& [key, value] : entry.items())
        if (std::none_of(fields.begin(), fields.end(),
                         [&](const combat::fight_number_field& f) { return f.key == key; }))
            throw std::runtime_error(core::tr("game_data_files.not_number_fight", {key}));
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const auto& f = fields[i];
        const std::string key(f.key);
        if (!entry.contains(key))
            continue;
        numbers.*f.member = whole(entry.at(key), key, f.least, f.most);
        numbers.given.set(i);
    }
    // (A random number of components is the least plus a mask's worth: the mask is one less than a
    // power of two.)
    if ((numbers.demand_spread_mask & (numbers.demand_spread_mask + 1)) != 0)
        throw std::runtime_error(core::tr("game_data_files.demand_spread_mask_must_one"));
}

std::string item_id_of(const json& value, const std::string& field);

/// Sets which world the fights are flown in and the numbers of the wide one
/// (`rules/fight_world.json`), and notes which numbers the object gives (one bit each, in the
/// order of the struct).
void read_fight_world(const json& entry, combat::fight_world& world) {
    using combat::fight_world;
    if (!entry.is_object())
        throw std::runtime_error(core::tr("game_data_files.file_must_object"));
    if (!entry.contains("world"))
        throw std::runtime_error(core::tr("game_data_files.file_needs_world_wide_narrow"));
    static constexpr std::pair<const char*, fight_world::kind> kinds[] = {
        {"narrow", fight_world::kind::narrow}, {"wide", fight_world::kind::wide}};
    const auto fields = combat::fight_world_fields();
    for (const auto& [key, value] : entry.items())
        if (key != "world" &&
            std::none_of(fields.begin(), fields.end(), [&](const auto& f) { return key == f.key; }))
            throw std::runtime_error(core::tr("game_data_files.field_file_not_read", {key}));
    fight_world made;
    made.world = one_of(entry.at("world"), "world", kinds);
    std::size_t place = 0;
    for (const auto& f : fields) {
        if (entry.contains(f.key)) {
            made.*f.member = whole(entry.at(f.key), f.key, f.least, f.most);
            (place < 64 ? made.given : made.given_more) |= std::uint64_t{1} << (place % 64);
        }
        ++place;
    }
    if ((made.given != 0 || made.given_more != 0) && made.world == fight_world::kind::narrow)
        throw std::runtime_error(core::tr("game_data_files.numbers_wide_world_need_world"));
    if (made.recall_close_speed > made.recall_speed)
        throw std::runtime_error(core::tr("game_data_files.recall_close_speed_must_not"));
    if (made.shake_least > made.shake_most)
        throw std::runtime_error(core::tr("game_data_files.shake_least_must_not_above"));
    if ((made.hit_shake > 0 || made.hit_nudge > 0) && made.hit_effects == 0)
        throw std::runtime_error(core::tr("game_data_files.hit_shake_hit_nudge_need"));
    if (made.hit_shake > 0 && made.shake_frames == 0)
        throw std::runtime_error(core::tr("game_data_files.hit_shake_needs_shake_frames"));
    if (made.blast_impulse > 0 && made.blast_radius <= 0)
        throw std::runtime_error(core::tr("game_data_files.blast_impulse_needs_blast_radius"));
    if (made.recoil_fraction > 0 && made.bolt_mass <= 0 && made.missile_mass <= 0)
        throw std::runtime_error(core::tr("game_data_files.recoil_fraction_needs_bolt_mass"));
    world = made;
}

/// A name a script knows a ship or a weapon by: a small letter, then small letters, digits and `_`.
void plain_name(const std::string& name, const std::string& what) {
    const auto letter = [](char c) { return c >= 'a' && c <= 'z'; };
    if (name.empty() || name.size() > 32 || !letter(name.front()) ||
        !std::ranges::all_of(
            name, [&](char c) { return letter(c) || (c >= '0' && c <= '9') || c == '_'; }))
        throw std::runtime_error(
            core::tr("game_data_files.named_name_1_32_characters", {what, name}));
}

/// A whole number, told of as the `field` of something deep in the file ("the ship \"spark\" of
/// ...").
int whole_of(const json& value, const char* field, const std::string& of, int least, int greatest) {
    if (!is_whole_in(value, least, greatest))
        throw std::runtime_error(
            core::tr("game_data_files.must_whole_number_from_2",
                     {std::string(field), of, std::to_string(least), std::to_string(greatest)}));
    return value.get<int>();
}

/// Reads how a kind of ship behaves (`behaviour` in `rules/fleet_ships.json`).
combat::fleet_behaviour read_fleet_behaviour(const json& entry, const std::string& ship) {
    constexpr std::size_t most_values = 64;
    constexpr int most = 1000000000;
    const std::string of = core::tr("game_data_files.behaviour", {ship});
    fields_of(entry, of.c_str(), {"name"}, {"version", "values"});
    combat::fleet_behaviour out;
    const auto& name = entry.at("name");
    if (name.is_string())
        out.name = name.get<std::string>();
    if (out.name.empty() || out.name.size() > 64)
        throw std::runtime_error(core::tr("game_data_files.name_must_name_script_registers", {of}));
    if (entry.contains("version"))
        out.version = whole_of(entry.at("version"), "version", of, 1, 1000);
    if (!entry.contains("values"))
        return out;
    const auto& values = entry.at("values");
    if (!values.is_object() || values.size() > most_values)
        throw std::runtime_error(core::tr("game_data_files.values_must_object_most_values",
                                          {of, std::to_string(most_values)}));
    for (const auto& [called, value] : values.items()) {
        plain_name(called, core::tr("game_data_files.value", {of}));
        if (value.is_boolean())
            out.values[called] = value.get<bool>();
        else if (value.is_string() && value.get_ref<const std::string&>().size() <= 64)
            out.values[called] = value.get<std::string>();
        else if (is_whole_in(value, -most, most))
            out.values[called] = value.get<std::int32_t>();
        else
            throw std::runtime_error(
                core::tr("game_data_files.value_must_whole_number_true", {called, of}));
    }
    return out;
}

/// Reads the ships of the peoples the game fights (`rules/fleet_ships.json`): the file gives them
/// all.
void read_fleet_ships(const json& entry, combat::fleet_ships& into) {
    constexpr std::size_t most_ships = 16, most_weapons = 8, most_fleets = 4;
    constexpr int most = 32767, farthest = 1000000;
    fields_of(entry, core::tr("game_data_files.file").c_str(), {"peoples"}, {"behaviours"});
    const auto& peoples = entry.at("peoples");
    if (!peoples.is_object() || peoples.empty())
        throw std::runtime_error(core::tr("game_data_files.peoples_must_object_least_one"));
    combat::fleet_ships made;
    if (entry.contains("behaviours"))
        made.behaviours = read_built_behaviours(entry.at("behaviours"));
    for (const auto& [name, given] : peoples.items()) {
        const std::string who = "\"" + name + "\"";
        fields_of(given, who.c_str(), {"ships", "fleets"}, {"paced"});
        combat::fleet_people people;
        if (given.contains("paced")) {
            if (!given.at("paced").is_boolean())
                throw std::runtime_error(core::tr("game_data_files.paced_must_true_false", {who}));
            people.paced = given.at("paced").get<bool>();
        }
        const auto& ships = given.at("ships");
        if (!ships.is_object() || ships.empty() || ships.size() > most_ships)
            throw std::runtime_error(core::tr("game_data_files.ships_must_object_1_kinds",
                                              {who, std::to_string(most_ships)}));
        for (const auto& [kind, numbers] : ships.items()) {
            plain_name(kind, core::tr("game_data_files.ship", {who}));
            const std::string ship_words = core::tr("game_data_files.ship_2", {kind, who});
            fields_of(numbers, ship_words.c_str(),
                      {"hull", "radius", "top_speed", "turn_rate", "model"},
                      {"accel", "mass", "hold_mass", "weapons", "behaviour"});
            combat::fleet_ship_kind ship;
            const auto number = [&](const char* field, int least, int greatest, std::int32_t& to) {
                if (numbers.contains(field))
                    to = whole_of(numbers.at(field), field, ship_words, least, greatest);
            };
            number("hull", 1, most, ship.hull);
            number("radius", 1, most, ship.radius);
            number("top_speed", 0, most, ship.top_speed);
            number("accel", 0, 2000, ship.accel);
            number("turn_rate", 0, most, ship.turn_rate);
            number("model", 256, 511, ship.model);
            number("mass", 0, 65535, ship.mass);
            number("hold_mass", 0, 65535, ship.hold_mass);
            if (numbers.contains("weapons")) {
                const auto& weapons = numbers.at("weapons");
                if (!weapons.is_object() || weapons.size() > most_weapons)
                    throw std::runtime_error(
                        core::tr("game_data_files.weapons_must_object_most_weapons",
                                 {ship_words, std::to_string(most_weapons)}));
                for (const auto& [called, does] : weapons.items()) {
                    plain_name(called, core::tr("game_data_files.weapon", {ship_words}));
                    const std::string weapon_words =
                        core::tr("game_data_files.weapon_2", {called, ship_words});
                    fields_of(does, weapon_words.c_str(),
                              {"damage", "reach", "cooldown", "life", "model"}, {"speed"});
                    const auto part = [&](const char* field, int least, int greatest) {
                        return whole_of(does.at(field), field, weapon_words, least, greatest);
                    };
                    ship.weapons[called] = {part("damage", 0, most),
                                            part("reach", 0, most),
                                            part("cooldown", 0, most),
                                            does.contains("speed") ? part("speed", 0, most) : 0,
                                            part("life", 1, most),
                                            part("model", 0, 255)};
                }
            }
            if (numbers.contains("behaviour"))
                ship.behaviour = read_fleet_behaviour(numbers.at("behaviour"), ship_words);
            people.ships[kind] = std::move(ship);
        }
        const auto& fleets = given.at("fleets");
        if (!fleets.is_array() || fleets.empty() || fleets.size() > most_fleets)
            throw std::runtime_error(core::tr("game_data_files.fleets_must_list_1_fleets",
                                              {who, std::to_string(most_fleets)}));
        for (std::size_t f = 0; f < fleets.size(); ++f) {
            const std::string fleet_words =
                core::tr("game_data_files.fleet", {std::to_string(f + 1), who});
            const auto& fleet = fleets.at(f);
            if (!fleet.is_array() || fleet.empty() ||
                fleet.size() > static_cast<std::size_t>(combat::most_placed_ships))
                throw std::runtime_error(
                    core::tr("game_data_files.must_list_1_ships",
                             {fleet_words, std::to_string(combat::most_placed_ships)}));
            auto& starts = people.fleets.emplace_back();
            for (std::size_t s = 0; s < fleet.size(); ++s) {
                const auto& one = fleet.at(s);
                const std::string start_words =
                    core::tr("game_data_files.ship_3", {std::to_string(s + 1), fleet_words});
                fields_of(one, start_words.c_str(), {"kind", "place"}, {"heading", "pitch"});
                combat::fleet_start start;
                if (!one.at("kind").is_string() ||
                    !people.ships.contains(one.at("kind").get<std::string>())) {
                    std::string kinds;
                    for (const auto& [kind, ship] : people.ships)
                        kinds += (kinds.empty() ? "" : ", ") + kind;
                    throw std::runtime_error(core::tr("game_data_files.kind_must_one_peoples_ships",
                                                      {start_words, kinds}));
                }
                start.kind = one.at("kind").get<std::string>();
                const auto& place = one.at("place");
                if (!place.is_array() || place.size() != 3)
                    throw std::runtime_error(
                        core::tr("game_data_files.place_must_three_whole_numbers", {start_words}));
                for (std::size_t axis = 0; axis < 3; ++axis)
                    start.place[axis] =
                        whole_of(place.at(axis), "place", start_words, -farthest, farthest);
                if (one.contains("heading"))
                    start.heading =
                        whole_of(one.at("heading"), "heading", start_words, -32768, 65535);
                if (one.contains("pitch"))
                    start.pitch = whole_of(one.at("pitch"), "pitch", start_words, -16384, 16384);
                starts.push_back(std::move(start));
            }
        }
        made.peoples[name] = std::move(people);
    }
    into = std::move(made);
}

/// Reads the kinds of particles an entry of `rules/fight_effects.json` lets off. (Whether the pack
/// has them is for the pack's checker: a kind it has not gives nothing off.)
std::vector<std::string> read_particle_names(const json& entry, const std::string& where) {
    std::vector<std::string> out;
    if (!entry.contains("particles"))
        return out;
    const auto& list = entry.at("particles");
    const auto refuse = [&where] {
        throw std::runtime_error(core::tr("game_data_files.particles_must_list_one_four", {where}));
    };
    if (!list.is_array() || list.empty() || list.size() > 4)
        refuse();
    for (const auto& name : list) {
        if (!name.is_string() || name.get<std::string>().empty())
            refuse();
        out.push_back(name.get<std::string>());
    }
    return out;
}

/// A colour of `rules/fight_effects.json` at `key`, as a layout holds one (ui/colour_places.h).
int effect_colour(const json& value, const char* key, const ui::colour_names* names) {
    std::string why;
    const auto read = sequence::colour_of(value, key, 0, names, why);
    if (!read)
        throw std::runtime_error(why);
    return *read;
}

/// Reads one effect (`rules/fight_effects.json`): a flash and the sparks it throws.
combat::hit_look read_hit_look(const json& entry, const std::string& where,
                               const ui::colour_names* names) {
    fields_of(entry, where.c_str(), {"colours", "life"},
              {"size", "sparks", "reach", "picture", "disc", "particles"});
    combat::hit_look look;
    const auto& list = entry.at("colours");
    if (!list.is_array() || list.empty() || list.size() > 8)
        throw std::runtime_error(core::tr("game_data_files.colours_must_list_one_eight", {where}));
    for (const auto& c : list)
        look.colours.push_back(effect_colour(c, "colours", names));
    look.life = whole(entry.at("life"), "life", 1, 600);
    if (entry.contains("size"))
        look.size = whole(entry.at("size"), "size", 0, 4000);
    if (entry.contains("sparks"))
        look.sparks = whole(entry.at("sparks"), "sparks", 0, 32);
    if (entry.contains("reach"))
        look.reach = whole(entry.at("reach"), "reach", 0, 8000);
    if (entry.contains("picture"))
        look.picture = strip_name(entry.at("picture"), "picture");
    if (entry.contains("disc")) {
        if (!entry.at("disc").is_boolean())
            throw std::runtime_error(core::tr("game_data_files.disc_must_true_false", {where}));
        look.disc = entry.at("disc").get<bool>();
        if (!look.disc && look.picture.empty())
            throw std::runtime_error(core::tr("game_data_files.disc_false_needs_picture", {where}));
    }
    look.particles = read_particle_names(entry, where);
    return look;
}

/// Reads what a destroyed body of one size shows (an entry of `destroyed` in
/// `rules/fight_effects.json`).
combat::burst_look read_burst_look(const json& entry, const std::string& where,
                                   const ui::colour_names* names) {
    fields_of(entry, where.c_str(), {"life"},
              {"radius_to", "before", "flash", "shell", "pieces", "embers", "sparks", "pops",
               "particles"});
    combat::burst_look look;
    look.life = whole(entry.at("life"), "life", 1, 600);
    if (entry.contains("radius_to"))
        look.radius_to = whole(entry.at("radius_to"), "radius_to", 1, 1 << 30);
    if (entry.contains("before"))
        look.before = whole(entry.at("before"), "before", 0, 60);
    if (look.before >= look.life)
        throw std::runtime_error(core::tr("game_data_files.before_must_under_life", {where}));
    const auto colours_of = [&](const json& part, const std::string& of) {
        const auto& list = part.at("colours");
        if (!list.is_array() || list.empty() || list.size() > 8)
            throw std::runtime_error(core::tr("game_data_files.colours_must_list_one_eight", {of}));
        std::vector<int> out;
        for (const auto& c : list)
            out.push_back(effect_colour(c, "colours", names));
        return out;
    };
    const auto part_of = [&](const char* name,
                             std::initializer_list<const char*> fields) -> const json* {
        if (!entry.contains(name))
            return nullptr;
        fields_of(entry.at(name), (where + "." + name).c_str(), fields);
        return &entry.at(name);
    };
    if (const auto* p = part_of("flash", {"colours", "size", "frames", "least"})) {
        look.flash_colours = colours_of(*p, where + ".flash");
        look.flash_size = whole(p->at("size"), "size", 0, 20000);
        look.flash_frames = whole(p->at("frames"), "frames", 0, 60);
        look.flash_least = whole(p->at("least"), "least", 0, 32);
    }
    if (const auto* p = part_of("shell", {"colours", "start", "speed", "frames", "dots"})) {
        look.shell_colours = colours_of(*p, where + ".shell");
        look.shell_start = whole(p->at("start"), "start", 0, 20000);
        look.shell_speed = whole(p->at("speed"), "speed", 0, 5000);
        look.shell_frames = whole(p->at("frames"), "frames", 0, 600);
        look.shell_dots = whole(p->at("dots"), "dots", 0, 512);
    }
    if (const auto* p = part_of("pieces", {"pictures", "count", "speed", "size", "colour"})) {
        const auto& listed = p->at("pictures");
        if (!listed.is_array() || listed.empty() || listed.size() > 8)
            throw std::runtime_error(
                core::tr("game_data_files.pieces_pictures_must_list_one", {where}));
        for (const auto& name : listed) {
            look.pieces.push_back(strip_name(name, "pictures"));
            if (look.pieces.back().empty())
                throw std::runtime_error(
                    core::tr("game_data_files.pieces_strip_pictures_has_no", {where}));
        }
        look.piece_count = whole(p->at("count"), "count", 0, 64);
        look.piece_speed = whole(p->at("speed"), "speed", 0, 5000);
        look.piece_size = whole(p->at("size"), "size", 1, 20000);
        look.piece_colour = effect_colour(p->at("colour"), "colour", names);
    }
    if (const auto* p =
            part_of("embers", {"picture", "colours", "count", "speed", "size", "frames"})) {
        look.embers = strip_name(p->at("picture"), "picture");
        look.ember_colours = colours_of(*p, where + ".embers");
        look.ember_count = whole(p->at("count"), "count", 0, 64);
        look.ember_speed = whole(p->at("speed"), "speed", 0, 5000);
        look.ember_size = whole(p->at("size"), "size", 1, 20000);
        look.ember_frames = whole(p->at("frames"), "frames", 1, 600);
    }
    if (const auto* p = part_of("sparks", {"colours", "count", "speed", "frames"})) {
        look.spark_colours = colours_of(*p, where + ".sparks");
        look.spark_count = whole(p->at("count"), "count", 0, 64);
        look.spark_speed = whole(p->at("speed"), "speed", 0, 5000);
        look.spark_frames = whole(p->at("frames"), "frames", 0, 600);
    }
    if (const auto* p = part_of("pops", {"count", "early", "size", "frames"})) {
        look.pop_count = whole(p->at("count"), "count", 0, 16);
        look.pops_before = whole(p->at("early"), "early", 0, 16);
        look.pop_size = whole(p->at("size"), "size", 0, 20000);
        look.pop_frames = whole(p->at("frames"), "frames", 0, 600);
        if (look.flash_colours.empty())
            throw std::runtime_error(core::tr("game_data_files.pops_drawn_colours_flash", {where}));
    }
    look.particles = read_particle_names(entry, where);
    return look;
}

/// Sets what the wide fights show where a blow strikes and on the window
/// (`rules/fight_effects.json`).
void read_fight_effects(const json& entry, combat::fight_effects& effects,
                        const ui::colour_names* names) {
    fields_of(entry, core::tr("game_data_files.file").c_str(), {},
              {"dealt", "taken", "viewport", "destroyed", "sheet"});
    static constexpr const char* weapons[] = {"bolt", "missile", "ram", "beam", "ray"};
    static constexpr const char* results[] = {"hull", "shield", "turned"};
    combat::fight_effects made;
    for (const char* side : {"dealt", "taken"}) {
        if (!entry.contains(side))
            continue;
        const auto& by_weapon = entry.at(side);
        fields_of(by_weapon, side, {}, {"bolt", "missile", "ram", "beam", "ray"});
        auto& table = std::string_view(side) == "dealt" ? made.dealt : made.taken;
        for (std::size_t w = 0; w < 5; ++w) {
            if (!by_weapon.contains(weapons[w]))
                continue;
            const auto& by_result = by_weapon.at(weapons[w]);
            const std::string where = std::string(side) + "." + weapons[w];
            fields_of(by_result, where.c_str(), {}, {"hull", "shield", "turned"});
            for (std::size_t r = 0; r < 3; ++r)
                if (by_result.contains(results[r]))
                    table[w][r] =
                        read_hit_look(by_result.at(results[r]), where + "." + results[r], names);
        }
    }
    if (entry.contains("viewport")) {
        const auto& v = entry.at("viewport");
        fields_of(v, "viewport", {"damage_per_mark"},
                  {"most_marks", "life_frames", "cabin_box", "other_per_mille", "flash_colour",
                   "flash_frames", "scorch_colour", "crack_colour", "fade_frames", "picture"});
        auto& out = made.viewport;
        out.damage_per_mark = whole(v.at("damage_per_mark"), "damage_per_mark", 1, 32767);
        // (A window that only flashes gives neither of the two.)
        if (v.contains("most_marks") != v.contains("life_frames"))
            throw std::runtime_error(core::tr("game_data_files.most_marks_life_frames_need"));
        const auto opt = [&](const char* key, int& into, int least, int most) {
            if (v.contains(key))
                into = whole(v.at(key), key, least, most);
        };
        opt("most_marks", out.most_marks, 1, 64);
        opt("life_frames", out.life_frames, 1, 100000);
        opt("cabin_box", out.cabin_box, -1, 63);
        opt("other_per_mille", out.other_per_mille, 0, 1000);
        if (v.contains("flash_colour"))
            out.flash_colour = effect_colour(v.at("flash_colour"), "flash_colour", names);
        opt("flash_frames", out.flash_frames, 0, 600);
        if (v.contains("scorch_colour"))
            out.scorch_colour = effect_colour(v.at("scorch_colour"), "scorch_colour", names);
        if (v.contains("crack_colour"))
            out.crack_colour = effect_colour(v.at("crack_colour"), "crack_colour", names);
        opt("fade_frames", out.fade_frames, 0, 100000);
        if (v.contains("picture"))
            out.picture = name_or_none(v.at("picture"), "picture");
    }
    if (entry.contains("destroyed")) {
        const auto& list = entry.at("destroyed");
        if (!list.is_array() || list.size() > 8)
            throw std::runtime_error(core::tr("game_data_files.destroyed_must_list_most_eight"));
        for (std::size_t k = 0; k < list.size(); ++k) {
            made.destroyed.push_back(
                read_burst_look(list[k], "destroyed " + std::to_string(k), names));
            // (A body takes the first that holds it: the list runs from the smallest.)
            if (k > 0 && (made.destroyed[k - 1].radius_to == 0 ||
                          (made.destroyed[k].radius_to != 0 &&
                           made.destroyed[k].radius_to <= made.destroyed[k - 1].radius_to)))
                throw std::runtime_error(
                    core::tr("game_data_files.destroyed_must_run_from_smallest"));
        }
    }
    if (entry.contains("sheet"))
        made.sheet = name_or_none(entry.at("sheet"), "sheet");
    if (made.sheet.empty()) {
        bool named = !made.viewport.picture.empty();
        for (const auto& burst : made.destroyed)
            named = named || !burst.pieces.empty() || !burst.embers.empty();
        for (const auto* table : {&made.dealt, &made.taken})
            for (const auto& by_weapon : *table)
                for (const auto& look : by_weapon)
                    named = named || !look.picture.empty();
        if (named)
            throw std::runtime_error(core::tr("game_data_files.picture_needs_files_sheet"));
    }
    made.given = true;
    effects = made;
}

/// Sets the fight's shape the object gives (`rules/fight_shape.json`), and notes which parts it is.
void read_fight_shape(const json& entry, combat::fight_shape& shape) {
    fields_of(entry, core::tr("game_data_files.file").c_str(), {},
              {"objects", "launch_types", "probe_item", "without"});
    if (entry.empty())
        throw std::runtime_error(core::tr("game_data_files.file_gives_nothing"));
    if (entry.contains("objects")) {
        shape.objects = whole(entry.at("objects"), "objects", combat::fight_shape::least_objects,
                              combat::fight_shape::most_objects);
        shape.given |= 1;
    }
    if (entry.contains("launch_types")) {
        const auto& list = entry.at("launch_types");
        if (!list.is_array() || list.empty() ||
            list.size() > static_cast<std::size_t>(combat::fight_shape::most_launch_types))
            throw std::runtime_error(
                core::tr("game_data_files.launch_types_must_list_one",
                         {std::to_string(combat::fight_shape::most_launch_types)}));
        std::vector<combat::launch_type> kinds;
        for (const auto& kind : list) {
            fields_of(kind, core::tr("game_data_files.kind_launched_craft").c_str(),
                      {"damage", "parts", "guidance", "speed"},
                      {"item", "launch_at", "eject_speed", "eject_frames", "eject_release_frames",
                       "model", "top_speed", "accel", "turn_rate", "turn_gain", "steer_after",
                       "missile_mass"});
            combat::launch_type made{whole(kind.at("damage"), "damage", 0, 32767),
                                     whole(kind.at("parts"), "parts", 0, 255),
                                     whole(kind.at("guidance"), "guidance", 0, 255),
                                     whole(kind.at("speed"), "speed", 0, 255),
                                     kind.contains("item") ? item_id_of(kind.at("item"), "item")
                                                           : std::string(),
                                     {}};
            if (kind.contains("launch_at")) {
                const auto& at = kind.at("launch_at");
                if (!at.is_array() || at.size() != 3)
                    throw std::runtime_error(
                        core::tr("game_data_files.launch_must_list_three_whole"));
                const int reach = combat::fight_shape::most_launch_reach;
                made.launch_at = std::array<int, 3>{whole(at[0], "launch_at", -reach, reach),
                                                    whole(at[1], "launch_at", -reach, reach),
                                                    whole(at[2], "launch_at", -reach, reach)};
            }
            if (kind.contains("eject_speed"))
                made.eject_speed = whole(kind.at("eject_speed"), "eject_speed", 0, 255);
            if (kind.contains("eject_frames"))
                made.eject_frames = whole(kind.at("eject_frames"), "eject_frames", 0, 1000);
            if (kind.contains("eject_release_frames"))
                made.eject_release_frames =
                    whole(kind.at("eject_release_frames"), "eject_release_frames", 0, 1000);
            if (kind.contains("model"))
                made.model = whole(kind.at("model"), "model", 0, 127);
            if (kind.contains("top_speed"))
                made.top_speed = whole(kind.at("top_speed"), "top_speed", 1, 2000);
            if (kind.contains("accel"))
                made.accel = whole(kind.at("accel"), "accel", 1, 2000);
            if (kind.contains("top_speed") != kind.contains("accel"))
                throw std::runtime_error(
                    core::tr("game_data_files.top_speed_accel_given_together"));
            if (made.top_speed > 0 && made.top_speed < made.speed)
                throw std::runtime_error(core::tr("game_data_files.top_speed_must_not_below"));
            if (made.top_speed > 0 && made.eject_frames > 0)
                throw std::runtime_error(core::tr("game_data_files.top_speed_not_craft_eject"));
            if (kind.contains("turn_rate"))
                made.turn_rate = whole(kind.at("turn_rate"), "turn_rate", 1, 65535);
            if (kind.contains("turn_gain"))
                made.turn_gain = whole(kind.at("turn_gain"), "turn_gain", 1, 64);
            if (kind.contains("steer_after"))
                made.steer_after = whole(kind.at("steer_after"), "steer_after", 0, 1000);
            if (kind.contains("missile_mass"))
                made.missile_mass = whole(kind.at("missile_mass"), "missile_mass", 1, 1000000);
            kinds.push_back(std::move(made));
        }
        shape.launch_types = std::move(kinds);
        shape.given |= 2;
    }
    if (entry.contains("probe_item"))
        shape.probe_item = item_id_of(entry.at("probe_item"), "probe_item");
    if (entry.contains("without")) {
        combat::weapons_left_out out;
        const std::map<std::string, bool*, std::less<>> named{
            {"gun", &out.gun},
            {"turret", &out.turret},
            {"kamikaze", &out.kamikaze},
            {"guided_missile", &out.guided_missile},
            {"fighter", &out.fighter}};
        const auto& list = entry.at("without");
        if (!list.is_array())
            throw std::runtime_error(core::tr("game_data_files.without_must_list_weapons"));
        for (const auto& one : list) {
            const auto at = one.is_string() ? named.find(one.get<std::string>()) : named.end();
            if (at == named.end())
                throw std::runtime_error(core::tr("game_data_files.without_must_list_weapons"));
            *at->second = true;
        }
        shape.without = out;
    }
    // (A ship that launches nothing need not say what it would launch: the fight has a table with
    // one kind in it, which no key launches.)
    if (shape.without.every_craft() && shape.launch_types.empty()) {
        shape.launch_types.emplace_back();
        shape.given |= 2;
    }
}

/// The id of an item as a ship's file names it: a plain name of at most the longest an id may be.
std::string item_id_of(const json& value, const std::string& field) {
    if (!value.is_string())
        throw std::runtime_error(core::tr("game_data_files.must_items_id", {field}));
    if (value.get<std::string>().size() > trade::item_table::longest_id)
        throw std::runtime_error(core::tr("game_data_files.longer_than_id_may", {field}));
    return name_of(value, field);
}

/// Sets the ship the object gives (`rules/ship.json`): its bays and sockets, what a new ship is
/// fitted with and carries, and the table of hits; checks it against the game's items.
void read_ship_shape(const json& entry, const trade::item_table& items, combat::ship_shape& shape,
                     std::shared_ptr<const combat::ship_layout>& layout) {
    using combat::ship_shape;
    fields_of(entry, core::tr("game_data_files.file").c_str(), {"bays"},
              {"new_ship", "hit_table", "roles", "practice", "above_count", "refit_saved_ships",
               "numbers", "hull"});
    const auto& bays = entry.at("bays");
    if (!bays.is_array() || bays.empty() ||
        bays.size() > static_cast<std::size_t>(ship_shape::most_bays))
        throw std::runtime_error(core::tr("game_data_files.bays_must_list_1_bays",
                                          {std::to_string(ship_shape::most_bays)}));
    ship_shape made;
    int total = 0;
    for (const auto& one : bays) {
        fields_of(one, "a bay", {"name", "sockets"});
        ship_shape::bay bay;
        bay.name = name_of(one.at("name"), "name");
        if (bay.name.size() > trade::item_table::longest_id)
            throw std::runtime_error(core::tr("game_data_files.name_bay_longer_than_name"));
        for (const auto& other : made.bays)
            if (other.name == bay.name)
                throw std::runtime_error(core::tr("game_data_files.bay_given_twice", {bay.name}));
        const auto& sockets = one.at("sockets");
        if (!sockets.is_array() || sockets.empty() ||
            sockets.size() > static_cast<std::size_t>(ship_shape::most_sockets_in_bay))
            throw std::runtime_error(core::tr("game_data_files.sockets_bay_must_list_1",
                                              {std::to_string(ship_shape::most_sockets_in_bay)}));
        for (const auto& socket : sockets) {
            fields_of(socket, "a socket", {"takes"}, {"repeat"});
            const auto& takes = socket.at("takes");
            if (!takes.is_array() || takes.empty() ||
                takes.size() > static_cast<std::size_t>(ship_shape::most_takes))
                throw std::runtime_error(core::tr("game_data_files.takes_socket_must_list_1",
                                                  {std::to_string(ship_shape::most_takes)}));
            ship_shape::socket sock;
            for (const auto& id : takes) {
                sock.takes.push_back(item_id_of(id, "takes"));
                if (std::count(sock.takes.begin(), sock.takes.end(), sock.takes.back()) > 1)
                    throw std::runtime_error(
                        core::tr("game_data_files.socket_takes_twice", {sock.takes.back()}));
            }
            const int repeat = socket.contains("repeat") ? whole(socket.at("repeat"), "repeat", 1,
                                                                 ship_shape::most_sockets_in_bay)
                                                         : 1;
            for (int i = 0; i < repeat; ++i) {
                bay.sockets.push_back(sock);
                if (bay.sockets.size() > static_cast<std::size_t>(ship_shape::most_sockets_in_bay))
                    throw std::runtime_error(
                        core::tr("game_data_files.bay_has_more_than_sockets",
                                 {std::to_string(ship_shape::most_sockets_in_bay)}));
            }
        }
        total += static_cast<int>(bay.sockets.size());
        if (total > ship_shape::most_sockets)
            throw std::runtime_error(core::tr("game_data_files.ship_has_more_than_sockets",
                                              {std::to_string(ship_shape::most_sockets)}));
        made.bays.push_back(std::move(bay));
    }
    const auto bay_number = [&](const std::string& name) {
        for (std::size_t i = 0; i < made.bays.size(); ++i)
            if (made.bays[i].name == name)
                return static_cast<int>(i);
        throw std::runtime_error(core::tr("game_data_files.not_bay", {name}));
    };
    made.fitted.resize(made.bays.size());
    if (entry.contains("new_ship")) {
        const auto& fresh = entry.at("new_ship");
        fields_of(fresh, "\"new_ship\"", {}, {"fitted", "spares", "plating"});
        if (fresh.contains("fitted")) {
            if (!fresh.at("fitted").is_object())
                throw std::runtime_error(core::tr("game_data_files.fitted_must_object_bays"));
            for (const auto& [name, list] : fresh.at("fitted").items()) {
                const auto at = static_cast<std::size_t>(bay_number(name));
                if (!list.is_array() || list.size() > made.bays[at].sockets.size())
                    throw std::runtime_error(
                        core::tr("game_data_files.fitting_bay_must_list_most", {name}));
                for (const auto& id : list)
                    made.fitted[at].push_back(id.is_null() ? std::string()
                                                           : item_id_of(id, "fitted"));
            }
        }
        if (fresh.contains("spares")) {
            if (!fresh.at("spares").is_object())
                throw std::runtime_error(
                    core::tr("game_data_files.spares_must_object_counts_item"));
            for (const auto& [id, count] : fresh.at("spares").items()) {
                if (id.size() > trade::item_table::longest_id)
                    throw std::runtime_error(core::tr("game_data_files.spares_names_id_too_long"));
                made.spares[id] = whole(count, id, 0, ship_shape::most_count);
            }
        }
        if (fresh.contains("plating"))
            made.plating = whole(fresh.at("plating"), "plating", 0, ship_shape::most_count);
    }
    if (entry.contains("numbers")) {
        const auto& in = entry.at("numbers");
        if (!in.is_object() || in.size() > static_cast<std::size_t>(ship_shape::most_numbers))
            throw std::runtime_error(core::tr("game_data_files.numbers_must_object_most_numbers",
                                              {std::to_string(ship_shape::most_numbers)}));
        for (const auto& [name, value] : in.items()) {
            if (name.empty() || name.size() > trade::item_table::longest_id)
                throw std::runtime_error(core::tr("game_data_files.numbers_names_number_no_name"));
            made.numbers[name] = whole(value, name, 0, ship_shape::most_count);
        }
    }
    if (entry.contains("refit_saved_ships"))
        made.refit_saved = true_or_false(entry.at("refit_saved_ships"), "refit_saved_ships");
    if (entry.contains("practice")) {
        const auto& in = entry.at("practice");
        fields_of(in, "\"practice\"", {}, {"craft", "stores", "without"});
        ship_shape::practice_stock stock;
        if (in.contains("craft"))
            stock.craft = whole(in.at("craft"), "craft", 0, ship_shape::most_count);
        if (in.contains("stores")) {
            if (!in.at("stores").is_object())
                throw std::runtime_error(
                    core::tr("game_data_files.stores_must_object_counts_item"));
            for (const auto& [id, count] : in.at("stores").items()) {
                if (id.size() > trade::item_table::longest_id)
                    throw std::runtime_error(core::tr("game_data_files.stores_names_id_too_long"));
                stock.stores[id] = whole(count, id, 0, ship_shape::most_count);
            }
        }
        if (in.contains("without")) {
            const auto& list = in.at("without");
            if (!list.is_array() || list.size() > static_cast<std::size_t>(ship_shape::most_takes))
                throw std::runtime_error(core::tr("game_data_files.without_must_list_most_items",
                                                  {std::to_string(ship_shape::most_takes)}));
            for (const auto& id : list)
                stock.without.push_back(item_id_of(id, "without"));
        }
        made.practice = std::move(stock);
    }
    if (entry.contains("above_count")) {
        const auto& in = entry.at("above_count");
        fields_of(in, "\"above_count\"", {},
                  {"gun_rate", "drive", "turn", "shield_front", "shield_back"});
        const std::pair<const char*, ship_shape::surplus*> bonuses[] = {
            {"gun_rate", &made.above.gun_rate},
            {"drive", &made.above.drive},
            {"turn", &made.above.turn},
            {"shield_front", &made.above.shield_front},
            {"shield_back", &made.above.shield_back}};
        for (const auto& [name, into] : bonuses) {
            if (!in.contains(name))
                continue;
            const auto& one = in.at(name);
            fields_of(one, name, {"part", "above", "percent"});
            into->part = item_id_of(one.at("part"), "part");
            into->above = whole(one.at("above"), "above", 0, ship_shape::most_sockets);
            into->percent =
                whole(one.at("percent"), "percent", 0, ship_shape::most_surplus_percent);
        }
    }
    if (entry.contains("hull")) {
        const auto& in = entry.at("hull");
        fields_of(in, "\"hull\"", {"points_per_percent", "plating", "plating_percent"}, {"low"});
        ship_shape::hull_rules hull;
        hull.points_per_percent =
            whole(in.at("points_per_percent"), "points_per_percent", 1, ship_shape::most_count);
        if (in.contains("low"))
            hull.low = whole(in.at("low"), "low", 0, ship_shape::full_hull - 1);
        hull.plating = item_id_of(in.at("plating"), "plating");
        hull.plating_percent =
            whole(in.at("plating_percent"), "plating_percent", 1, ship_shape::full_hull);
        for (const auto& bay : made.bays)
            if (bay.name == "hull")
                throw std::runtime_error(core::tr("game_data_files.ship_hull_may_have_no"));
        made.hull = std::move(hull);
    }
    if (entry.contains("hit_table")) {
        const auto& table = entry.at("hit_table");
        if (!table.is_array() || table.empty() ||
            table.size() > static_cast<std::size_t>(ship_shape::most_hit_table))
            throw std::runtime_error(core::tr("game_data_files.hit_table_must_list_1",
                                              {std::to_string(ship_shape::most_hit_table)}));
        for (const auto& name : table) {
            if (!name.is_string())
                throw std::runtime_error(core::tr("game_data_files.hit_table_must_list_names"));
            made.hit_table.push_back(made.hull && name.get<std::string>() == "hull"
                                         ? ship_shape::bare_hull
                                         : bay_number(name.get<std::string>()));
        }
    }
    if (entry.contains("roles")) {
        const auto& in = entry.at("roles");
        fields_of(in, "\"roles\"", {},
                  {"navigator", "gauges", "lights", "turret", "fighter", "weapon_jam", "refit"});
        // A socket: its bay's name and its place in the bay.
        const auto place_of = [&](const json& at, const char* what) {
            fields_of(at, what, {"bay", "socket"});
            ship_shape::place made_place;
            made_place.bay = bay_number(name_of(at.at("bay"), "bay"));
            made_place.socket =
                whole(at.at("socket"), "socket", 0,
                      static_cast<int>(
                          made.bays[static_cast<std::size_t>(made_place.bay)].sockets.size()) -
                          1);
            return made_place;
        };
        auto& roles = made.role;
        if (in.contains("navigator"))
            roles.navigator = place_of(in.at("navigator"), "\"navigator\"");
        if (in.contains("gauges")) {
            const auto& list = in.at("gauges");
            if (!list.is_array() || list.size() > static_cast<std::size_t>(ship_shape::most_gauges))
                throw std::runtime_error(core::tr("game_data_files.gauges_must_list_most_bays",
                                                  {std::to_string(ship_shape::most_gauges)}));
            for (const auto& name : list)
                roles.gauges.push_back(name.is_null() ? -1
                                       : name.is_string()
                                           ? bay_number(name.get<std::string>())
                                           : throw std::runtime_error(core::tr(
                                                 "game_data_files.gauges_must_list_names_bays")));
        }
        if (in.contains("lights")) {
            const auto& list = in.at("lights");
            if (!list.is_array() || list.size() > static_cast<std::size_t>(ship_shape::most_lights))
                throw std::runtime_error(core::tr("game_data_files.lights_must_list_most_sockets",
                                                  {std::to_string(ship_shape::most_lights)}));
            for (const auto& at : list) {
                const auto place = place_of(at, "a light");
                if (std::find(roles.lights.begin(), roles.lights.end(), place) !=
                    roles.lights.end())
                    throw std::runtime_error(
                        core::tr("game_data_files.light_socket_bay_given_twice",
                                 {std::to_string(place.socket),
                                  made.bays[static_cast<std::size_t>(place.bay)].name}));
                roles.lights.push_back(place);
            }
        }
        if (in.contains("turret")) {
            const auto& t = in.at("turret");
            fields_of(t, "\"turret\"", {"bay"}, {"volley", "cooled", "heavy", "sockets", "mind"});
            ship_shape::roles::turret_roles turret;
            turret.bay = bay_number(name_of(t.at("bay"), "bay"));
            if (t.contains("volley"))
                turret.volley = whole(t.at("volley"), "volley", 1, 3);
            if (t.contains("cooled")) {
                if (!t.at("cooled").is_boolean())
                    throw std::runtime_error(core::tr("game_data_files.cooled_must_true_false"));
                turret.cooled = t.at("cooled").get<bool>();
            }
            if (t.contains("heavy")) {
                const auto& list = t.at("heavy");
                if (!list.is_array() ||
                    list.size() > static_cast<std::size_t>(ship_shape::most_heavy))
                    throw std::runtime_error(core::tr("game_data_files.heavy_must_list_most_items",
                                                      {std::to_string(ship_shape::most_heavy)}));
                for (const auto& id : list) {
                    turret.heavy.push_back(item_id_of(id, "heavy"));
                    if (std::count(turret.heavy.begin(), turret.heavy.end(), turret.heavy.back()) >
                        1)
                        throw std::runtime_error(core::tr("game_data_files.heavy_part_given_twice",
                                                          {turret.heavy.back()}));
                }
            }
            if (t.contains("sockets")) {
                const auto& list = t.at("sockets");
                if (!list.is_array() || list.empty() || list.size() > 4)
                    throw std::runtime_error(
                        core::tr("game_data_files.sockets_turret_must_list_1"));
                for (const auto& socket : list) {
                    turret.sockets.push_back(
                        whole(socket, "sockets", 0, ship_shape::most_sockets_in_bay - 1));
                    if (std::count(turret.sockets.begin(), turret.sockets.end(),
                                   turret.sockets.back()) > 1)
                        throw std::runtime_error(
                            core::tr("game_data_files.turret_names_socket_twice"));
                }
            }
            if (t.contains("mind"))
                turret.mind = item_id_of(t.at("mind"), "mind");
            roles.turret = std::move(turret);
        }
        if (in.contains("fighter")) {
            const auto& f = in.at("fighter");
            fields_of(f, "\"fighter\"", {"mind"});
            roles.fighter_mind = item_id_of(f.at("mind"), "mind");
        }
        if (in.contains("weapon_jam")) {
            const auto& j = in.at("weapon_jam");
            fields_of(j, "\"weapon_jam\"", {"bay", "socket", "part"});
            ship_shape::roles::jam jam;
            jam.at =
                place_of(json{{"bay", j.at("bay")}, {"socket", j.at("socket")}}, "\"weapon_jam\"");
            jam.part = item_id_of(j.at("part"), "part");
            roles.weapon_jam = std::move(jam);
        }
        if (in.contains("refit")) {
            const auto& r = in.at("refit");
            fields_of(r, "\"refit\"", {}, {"bays", "spares"});
            if (r.contains("bays")) {
                const auto& list = r.at("bays");
                if (!list.is_array() ||
                    list.size() > static_cast<std::size_t>(ship_shape::most_bays))
                    throw std::runtime_error(core::tr("game_data_files.bays_refit_must_list_most",
                                                      {std::to_string(ship_shape::most_bays)}));
                for (const auto& name : list) {
                    const int bay = bay_number(name_of(name, "bays"));
                    if (std::find(roles.refit.bays.begin(), roles.refit.bays.end(), bay) !=
                        roles.refit.bays.end())
                        throw std::runtime_error(core::tr("game_data_files.bay_refit_given_twice",
                                                          {name.get<std::string>()}));
                    roles.refit.bays.push_back(bay);
                }
            }
            if (r.contains("spares")) {
                const auto& list = r.at("spares");
                if (!list.is_array() ||
                    list.size() > static_cast<std::size_t>(ship_shape::most_refit_spares))
                    throw std::runtime_error(
                        core::tr("game_data_files.spares_refit_must_list_most",
                                 {std::to_string(ship_shape::most_refit_spares)}));
                for (const auto& id : list) {
                    roles.refit.spares.push_back(item_id_of(id, "spares"));
                    if (std::count(roles.refit.spares.begin(), roles.refit.spares.end(),
                                   roles.refit.spares.back()) > 1)
                        throw std::runtime_error(core::tr("game_data_files.spare_refit_given_twice",
                                                          {roles.refit.spares.back()}));
                }
            }
        }
    }
    made.declared = true;
    auto resolved = combat::ship_layout::make(made, items);
    if (!resolved)
        throw std::runtime_error(resolved.error().message);
    shape = std::move(made);
    layout = std::make_shared<const combat::ship_layout>(std::move(*resolved));
}

/// A cluster's number as a key of an object.
int cluster_key(const std::string& key) {
    if (key.empty() || key.size() > 4 || key.front() == '0' ||
        key.find_first_not_of("0123456789") != std::string::npos)
        throw std::runtime_error(core::tr("game_data_files.not_clusters_number", {key}));
    return std::stoi(key);
}

/// A cluster's table: `entry`'s fields over those of `beneath`. A cluster with no table must be
/// given every one.
encounter_table read_encounters(const json& entry, const encounter_table* beneath,
                                const hooks::species_layout& layout) {
    constexpr int most = 0x7fff; // (the numbers drawn are of 15 bits)
    if (beneath)
        fields_of(entry, core::tr("game_data_files.clusters_encounters").c_str(), {},
                  {"meet_one_in", "pick_modulus", "ranges", "near_from", "near_radius",
                   "default_species", "systems_looked_at", "leg_length", "meeting_seconds",
                   "meet_percent"});
    else
        fields_of(entry, core::tr("game_data_files.clusters_encounters").c_str(),
                  {"pick_modulus", "ranges", "near_from", "near_radius"},
                  {"meet_one_in", "meet_percent", "default_species", "systems_looked_at",
                   "leg_length", "meeting_seconds"});
    if (entry.empty())
        throw std::runtime_error(core::tr("game_data_files.clusters_encounters_give_nothing"));
    encounter_table t = beneath ? *beneath : encounter_table{};
    const auto number = [&](const char* key, int low, int& into, int high = 0x7fff) {
        if (entry.contains(key))
            into = whole(entry.at(key), key, low, high);
    };
    if (entry.contains("meet_one_in") && entry.contains("meet_percent"))
        throw std::runtime_error(core::tr("game_data_files.give_meet_one_meet_percent"));
    if (!beneath && !entry.contains("meet_one_in") && !entry.contains("meet_percent"))
        throw std::runtime_error(core::tr("game_data_files.clusters_encounters_need_meet_one"));
    number("meet_one_in", 1, t.meet_one_in);
    if (entry.contains("meet_percent")) {
        number("meet_percent", 1, t.meet_percent);
        if (t.meet_percent > 100)
            throw std::runtime_error(core::tr("game_data_files.meet_percent_must_whole_number"));
    }
    if (entry.contains("meet_one_in"))
        t.meet_percent = 0;
    number("pick_modulus", 1, t.pick_modulus);
    number("near_from", 0, t.near_from);
    number("near_radius", 0, t.near_radius);
    number("systems_looked_at", 1, t.systems_looked_at);
    number("leg_length", 1, t.leg_length);
    number("meeting_seconds", 1, t.meeting_seconds,
           600);                   // (the rule's answer is held to the same range)
    if (t.systems_looked_at > 256) // (a cluster has at most 256 systems)
        throw std::runtime_error(core::tr("game_data_files.systems_looked_must_whole_number"));
    const json none = json::array();
    const json& ranges = entry.contains("ranges") ? entry.at("ranges") : none;
    if (!ranges.is_array())
        throw std::runtime_error(core::tr("game_data_files.ranges_must_list"));
    if (entry.contains("ranges"))
        t.ranges.clear();
    for (const auto& r : ranges) {
        fields_of(r, "a range", {"low", "high", "species"}, {"when"});
        t.ranges.push_back(
            {whole(r.at("low"), "low", 0, most), whole(r.at("high"), "high", 1, most),
             whole(r.at("species"), "species", hooks::player_species + 1, layout.last_species()),
             r.contains("when") ? std::optional<attack_rule>(read_attack_rule(r.at("when"), layout))
                                : std::nullopt});
        if (t.ranges.back().low >= t.ranges.back().high)
            throw std::runtime_error(core::tr("game_data_files.ranges_high_must_more_than"));
    }
    if (entry.contains("default_species")) {
        const auto& d = entry.at("default_species");
        fields_of(d, "\"default_species\"", {"from", "species"});
        t.default_species = {
            whole(d.at("from"), "from", 0, most),
            whole(d.at("species"), "species", hooks::player_species + 1, layout.last_species())};
    }
    return t;
}

/// The number an entry of a list goes by (0 if it gives none; reading the entry then refuses it).
int number_of(const json& entry) {
    if (!entry.is_object())
        throw std::runtime_error(core::tr("game_data_files.entry_list_must_object"));
    return entry.contains("number") ? whole(entry.at("number"), "number", 0, 1000000) : 0;
}

/// Reads each entry of the file's list over the one in `into` with its number, if there is one, and
/// keeps them in order.
template <class T, class Read>
void merge(std::vector<T>& into, const json& file, const char* list, Read read) {
    if (!file.is_object() || file.size() != 1 || !file.contains(list) || !file.at(list).is_array())
        throw std::runtime_error(core::tr("game_data_files.file_must_hold_one_list", {list}));
    for (const auto& entry : file.at(list)) {
        const int number = number_of(entry);
        const auto at = std::lower_bound(into.begin(), into.end(), number,
                                         [](const T& t, int n) { return t.number < n; });
        const bool there = at != into.end() && at->number == number;
        T item{};
        if (there)
            item = *at;
        else
            item.number = 0;
        read(entry, item);
        if (there)
            *at = std::move(item);
        else
            into.insert(at, std::move(item));
    }
}

/// Keeps what the file gives of each species beside what was kept before.
void keep_entries(hooks::game_data& data, const json& entries) {
    for (const auto& entry : entries) {
        auto& kept = data.species_entries[number_of(entry)];
        json merged = kept.empty() ? json::object() : json::parse(kept);
        for (const auto& [key, value] : entry.items()) {
            // (How a species is shown is changed field by field; any other field is replaced
            // whole.)
            if (key == "presentation" && merged.contains(key) && merged.at(key).is_object() &&
                value.is_object())
                merged.at(key).update(value);
            else
                merged[key] = value;
        }
        kept = merged.dump();
    }
}

/// A mod's entry may give only what the game reads from it so far, and only for what the game has.
void check_mod_entries(const hooks::game_data& data, std::string_view file, const json& parsed) {
    const auto only = [](const json& entry, std::initializer_list<const char*> fields) {
        for (const auto& [key, value] : entry.items())
            if (key != "number" && std::find(fields.begin(), fields.end(), key) == fields.end())
                throw std::runtime_error(
                    core::tr("game_data_files.mod_cannot_change_field_yet", {key}));
    };
    const auto has_cluster = [&](int number) {
        return std::any_of(data.clusters.begin(), data.clusters.end(),
                           [&](const hooks::cluster_data& c) { return c.number == number; });
    };
    if (file == "game.json" && parsed.is_object() && parsed.contains("program"))
        throw std::runtime_error(core::tr("game_data_files.mod_cannot_change_field_program"));
    if (file == "cues.json" && !data.cues.takes_layers())
        throw std::runtime_error(core::tr("game_data_files.mod_cannot_replace_games_sounds"));
    if (file == numbers_file || file == fight_file || file == fight_shape_file ||
        file == fight_world_file || file == fight_effects_file || file == ship_file ||
        file == fleet_ships_file)
        throw std::runtime_error(core::tr("game_data_files.mod_cannot_change_games_numbers"));
    if (file == items_file)
        throw std::runtime_error(core::tr("game_data_files.mod_cannot_change_games_items"));
    if (file == species_fields_file)
        throw std::runtime_error(core::tr("game_data_files.mod_cannot_change_games_species"));
    if (file == systems_file)
        throw std::runtime_error(core::tr("game_data_files.mod_cannot_change_games_systems"));
    if (file == new_game_file)
        throw std::runtime_error(core::tr("game_data_files.mod_cannot_change_where_new"));
    if (file == saving_file)
        throw std::runtime_error(core::tr("game_data_files.mod_cannot_change_where_game"));
    if (!parsed.is_object() || file == "game.json")
        return; // (reading it says what is wrong; every rule it can name is read)
    if (file == talk_prices_file)
        return;
    if (file == prices_file) {
        if (parsed.contains("species") && parsed.at("species").is_object())
            for (const auto& [name, row] : parsed.at("species").items())
                if (std::none_of(data.species_list.begin(), data.species_list.end(),
                                 [&](const hooks::species_traits& s) { return s.name == name; }))
                    throw std::runtime_error(
                        core::tr("game_data_files.game_has_no_species", {name}));
        return;
    }
    const char* list = file == "species.json" ? "species" : "clusters";
    if (!parsed.contains(list))
        return;
    const auto must_have_cluster = [&](const std::string& key) {
        if (!has_cluster(cluster_key(key)))
            throw std::runtime_error(core::tr("game_data_files.game_has_no_cluster", {key}));
    };
    if (file == "encounters.json") {
        if (!parsed.at(list).is_object())
            return;
        for (const auto& [key, value] : parsed.at(list).items()) {
            must_have_cluster(key);
            const auto table =
                read_encounters(value, data.encounters_of(cluster_key(key)), data.layout);
            std::vector<int> met;
            for (const auto& r : table.ranges)
                met.push_back(r.species);
            if (table.default_species)
                met.push_back(table.default_species->species);
            for (const int species : met)
                if (!data.traits(species))
                    throw std::runtime_error(core::tr("game_data_files.game_has_no_species_2",
                                                      {std::to_string(species)}));
        }
        return;
    }
    if (!parsed.at(list).is_array())
        return;
    for (const auto& entry : parsed.at(list)) {
        const int number = number_of(entry);
        if (file == "species.json") {
            if (!data.traits(number))
                throw std::runtime_error(
                    core::tr("game_data_files.game_has_no_species_mod", {std::to_string(number)}));
            only(entry, {"never_met_on_journeys",
                         "hailable",
                         "warrior",
                         "attacks",
                         "refuses_combat",
                         "holds_target",
                         "fought_unseen",
                         "view_tipped",
                         "fading_ships_hold_target",
                         "hits",
                         "presentation",
                         "revised_ai",
                         "starting_record",
                         "flagless_in_clusters",
                         "contact_count",
                         "talk_insert",
                         "aftermath",
                         "spared_base",
                         "stock",
                         "rating",
                         "takes_no_system"});
            if (entry.contains("attacks") && entry.at("attacks").is_object())
                for (const auto& [key, rule] : entry.at("attacks").items())
                    must_have_cluster(key);
            if (entry.contains("rating") && entry.at("rating").is_object())
                for (const auto& [key, weights] : entry.at("rating").items())
                    must_have_cluster(key);
        } else {
            if (!has_cluster(number))
                throw std::runtime_error(
                    core::tr("game_data_files.game_has_no_cluster_mod", {std::to_string(number)}));
            only(entry, {"unlisted_attacks", "events"});
        }
    }
}

} // namespace

std::vector<std::string> experimental_parts(std::string_view file, std::string_view json_text) {
    if (file == "species.json" || file == "clusters.json" || file == "cues.json")
        return {std::string(file)};
    std::vector<std::string> parts;
    if (file != "game.json")
        return parts;
    const json parsed = json::parse(json_text, nullptr, false);
    if (parsed.is_object())
        for (const auto& [key, value] : parsed.items())
            if (key != "rules")
                parts.push_back(core::tr("game_data_files.game_json", {key}));
    return parts;
}

core::result<void> add_mod_data(hooks::game_data& data, std::string_view file,
                                std::string_view json_text, std::vector<std::string>* warnings) {
    try {
        check_mod_entries(data, file, json::parse(json_text));
    } catch (const std::exception& e) {
        return core::fail(core::errc::invalid, std::string(file) + ": " + e.what());
    }
    if (file == "cues.json") { // (a layer over the game's cues: see check_mod_entries for who may)
        std::vector<std::string> told;
        auto added = data.cues.add_layer("", json_text, told);
        if (warnings)
            warnings->insert(warnings->end(), told.begin(), told.end());
        return added;
    }
    return add_game_data(data, file, json_text);
}

core::result<void> add_game_data(hooks::game_data& data, std::string_view file,
                                 std::string_view json_text, const ui::colour_names* names) {
    try {
        hooks::game_data changed = data;
        // (The files with a size of their own are measured before they are parsed.)
        if (file == items_file && json_text.size() > 65536)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_list_items"));
        if (file == numbers_file && json_text.size() > 4096)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_list_numbers"));
        if (file == species_fields_file && json_text.size() > 65536)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_describe_species"));
        if (file == fight_shape_file && json_text.size() > 4096)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_shape"));
        if (file == fight_effects_file && json_text.size() > 32768)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_list_effects"));
        if (file == fleet_ships_file && json_text.size() > 262144)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_list_ships"));
        if (file == fight_world_file && json_text.size() > 4096)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_list_numbers"));
        if (file == ship_file && json_text.size() > 65536)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_ship"));
        if (file == saving_file && json_text.size() > 8192)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_say_where"));
        if (file == new_game_file && json_text.size() > 131072)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_say_where_new"));
        if (file == fight_file && json_text.size() > 8192)
            throw std::runtime_error(core::tr("game_data_files.file_too_long_list_numbers"));
        const json parsed = json::parse(json_text);
        if (file == "species.json") {
            merge(changed.species_list, parsed, "species",
                  [&](const json& e, hooks::species_traits& t) {
                      read_species(e, t, changed.layout);
                  });
            keep_entries(changed, parsed.at("species"));
        } else if (file == "clusters.json")
            merge(changed.clusters, parsed, "clusters", [&](const json& e, hooks::cluster_data& c) {
                read_cluster(e, c, changed.layout);
            });
        else if (file == "encounters.json") {
            fields_of(parsed, core::tr("game_data_files.file").c_str(), {"clusters"});
            if (!parsed.at("clusters").is_object())
                throw std::runtime_error(core::tr("game_data_files.clusters_must_object"));
            for (const auto& [key, value] : parsed.at("clusters").items()) {
                const int cluster = cluster_key(key);
                auto table = read_encounters(value, changed.encounters_of(cluster), changed.layout);
                changed.encounters[cluster] = std::move(table);
            }
        } else if (file == "prices.json") {
            fields_of(parsed, core::tr("game_data_files.file").c_str(), {"species"}, {"systems"});
            if (!parsed.at("species").is_object())
                throw std::runtime_error(core::tr("game_data_files.species_must_object"));
            for (const auto& [name, row] : parsed.at("species").items())
                changed.prices[name] = read_price_row(row, *changed.items);
            if (parsed.contains("systems")) {
                if (!parsed.at("systems").is_object())
                    throw std::runtime_error(
                        core::tr("game_data_files.systems_must_object_systems_name"));
                std::set<std::string> given;
                for (const auto& [name, prices] : parsed.at("systems").items()) {
                    const auto key = trade::system_key(name);
                    if (!given.insert(key).second)
                        throw std::runtime_error(
                            core::tr("game_data_files.system_given_twice_large_small", {name}));
                    changed.system_prices[key] = read_system_prices(prices, name, *changed.items);
                }
            }
        } else if (file == talk_prices_file) {
            fields_of(parsed, core::tr("game_data_files.file").c_str(), {"tables"});
            if (!parsed.at("tables").is_object())
                throw std::runtime_error(core::tr("game_data_files.tables_must_object"));
            for (const auto& [name, row] : parsed.at("tables").items()) {
                // (A table's name is a plain word the dialogs name: lower case, digits, `_`.)
                const bool plain_name =
                    !name.empty() && name.size() <= 32 &&
                    std::all_of(name.begin(), name.end(), [](unsigned char c) {
                        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
                    });
                if (!plain_name)
                    throw std::runtime_error(
                        core::tr("game_data_files.table_name_must_1_32", {name}));
                // (An offer may ask that both tables of the page be one deal.)
                json plain = row;
                bool one = false;
                if (plain.is_object() && plain.contains("one_table")) {
                    if (!plain.at("one_table").is_boolean())
                        throw std::runtime_error(
                            core::tr("game_data_files.one_table_must_true_false"));
                    one = plain.at("one_table").get<bool>();
                    plain.erase("one_table");
                }
                changed.talk_prices[name] = read_price_row(
                    plain, *changed.items, core::tr("game_data_files.talk_tables_prices").c_str());
                if (one)
                    changed.one_table_offers.insert(name);
                else
                    changed.one_table_offers.erase(name);
            }
        } else if (file == items_file) {
            if (!changed.prices.empty() || !changed.talk_prices.empty())
                throw std::runtime_error(core::tr("game_data_files.items_must_given_before_any"));
            changed.items = read_items(parsed);
            changed.gave_items = true;
        } else if (file == numbers_file) {
            read_numbers(parsed, changed.numbers);
        } else if (file == systems_file) {
            std::string why;
            if (!read_system_layout(json_text, changed.systems, why))
                throw std::runtime_error(why);
        } else if (file == saving_file) {
            hooks::read_save_points(parsed, changed.saving);
        } else if (file == new_game_file) {
            hooks::read_new_game(parsed, changed.new_game);
        } else if (file == species_fields_file) {
            if (!changed.species_list.empty())
                throw std::runtime_error(core::tr("game_data_files.must_read_before_species"));
            read_species_fields(parsed, changed.layout);
        } else if (file == fight_shape_file) {
            read_fight_shape(parsed, changed.fight_shape);
        } else if (file == fight_world_file) {
            read_fight_world(parsed, changed.fight_world);
        } else if (file == fight_effects_file) {
            read_fight_effects(parsed, changed.fight_effects, names);
        } else if (file == fleet_ships_file) {
            read_fleet_ships(parsed, changed.fleet_ships);
        } else if (file == ship_file) {
            read_ship_shape(parsed, *changed.items, changed.ship, changed.ship_layout);
        } else if (file == fight_file) {
            read_fight_numbers(parsed, changed.fight_numbers);
        } else if (file == "cues.json") {
            auto cues = audio::cue_map::parse(json_text);
            if (!cues)
                throw std::runtime_error(cues.error().message);
            changed.cues = std::move(*cues);
        } else if (file == "game.json") {
            fields_of(parsed, core::tr("game_data_files.file").c_str(), {},
                      {"rules", "talk", "fights", "front", "program"});
            if (parsed.empty())
                throw std::runtime_error(core::tr("game_data_files.file_needs_rules_talk_fights"));
            if (parsed.contains("rules"))
                read_rules(parsed.at("rules"), changed.rules);
            if (parsed.contains("fights"))
                read_fights(parsed.at("fights"), changed.fights);
            if (parsed.contains("front"))
                read_front(parsed.at("front"), changed.front);
            if (parsed.contains("program"))
                read_program(parsed.at("program"), changed.program, changed.layout);
            if (parsed.contains("talk")) {
                fields_of(parsed.at("talk"), "\"talk\"", {}, {"panels_mended_var"});
                if (parsed.at("talk").contains("panels_mended_var")) {
                    const auto name = parsed.at("talk").at("panels_mended_var").get<std::string>();
                    if (name.empty()) // (a variable's name: it may have dots)
                        throw std::runtime_error(
                            core::tr("game_data_files.panels_mended_var_must_name"));
                    changed.talk.panels_mended_var = name;
                }
            }
        } else
            return core::fail(core::errc::invalid,
                              core::tr("game_data_files.not_data_file", {std::string(file)}));
        data = std::move(changed);
    } catch (const std::exception& e) {
        return core::fail(core::errc::invalid, std::string(file) + ": " + e.what());
    }
    return {};
}

std::string_view shipped_game_data_file(std::string_view module_id, std::string_view file) {
    return embedded_game_data(std::string(module_id) + "/" + std::string(file));
}

core::result<hooks::game_data> shipped_game_data(std::string_view module_id) {
    hooks::game_data data;
    for (const std::string_view file : shipped_game_data_files)
        if (auto added = add_game_data(data, file, shipped_game_data_file(module_id, file)); !added)
            return std::unexpected(added.error());
    return data;
}

core::result<void> check_game_data(const hooks::game_data& data,
                                   const combat::species_makers& makers,
                                   const combat::stats_book& stats,
                                   const hooks::species_handlers& handlers) {
    for (const auto& s : data.species_list) {
        const auto unknown = [&](const char* what, const std::string& name) {
            return core::fail(core::errc::invalid,
                              core::tr("game_data_files.species_there_no", {s.name, what, name}));
        };
        if (!s.fight.empty() && !makers.has(s.fight) && !makers.built_from_files(s.fight))
            return unknown(core::tr("game_data_files.species_maker").c_str(), s.fight);
        if (!s.stats.empty() && !stats.has(s.stats))
            return unknown(core::tr("game_data_files.entry_ships_stats").c_str(), s.stats);
        if (!s.stats.empty() && !s.fight.empty() && !stats.can_serve(s.stats, s.fight))
            return core::fail(core::errc::invalid,
                              core::tr("game_data_files.species_ships_stats_lack_roles",
                                       {s.name, s.stats, s.fight}));
        if (!s.spared_base.empty() && !handlers.find_spared_base(s.spared_base))
            return unknown("handler", s.spared_base);
        if (!s.aftermath.empty() && !handlers.find_aftermath(s.aftermath))
            return unknown("handler", s.aftermath);
        if (!s.stock.empty() && !handlers.find_stock_rule(s.stock))
            return unknown("handler", s.stock);
        // (What the conversations' default rules can be asked for.)
        static constexpr std::string_view inserts[] = {"named_species",   "alliance_end",
                                                       "touched_species", "worlds_ahead",
                                                       "title_and_world", "sought"};
        if (!s.talk_insert.empty() &&
            std::ranges::find(inserts, s.talk_insert) == std::end(inserts))
            return unknown("handler", s.talk_insert);
        if (!s.contact_count.empty() && s.contact_count != "by_score")
            return unknown("handler", s.contact_count);
    }
    // A wide fight is flown only by species that have rules for it.
    if (data.fight_world.world == combat::fight_world::kind::wide)
        for (const auto& s : data.species_list) {
            if (s.fight.empty())
                continue;
            std::shared_ptr<const combat::enemy_species> made;
            if (makers.has(s.fight)) {
                try {
                    made = makers.make(s.fight, stats);
                } catch (const std::exception&) {
                    // (A maker that cannot be run here is judged when it is run.)
                    continue;
                }
            }
            // (A maker that makes nothing is the stand-in a mod's Lua species_maker leaves: its
            // species is made when the mod's functions run, and the fight's last guard judges it
            // then. A species built from the player's data files is one of the program's own,
            // which has no rules for the wide world.)
            if (makers.has(s.fight) && !made)
                continue;
            if (!made)
                return core::fail(core::errc::invalid,
                                  core::tr("game_data_files.species_fight_built_from_players",
                                           {std::string(fight_world_file), s.name, s.fight}));
            if (!made->flies_wide())
                return core::fail(core::errc::invalid,
                                  core::tr("game_data_files.species_fight_has_no_rules",
                                           {std::string(fight_world_file), s.name, s.fight}));
        }
    for (const auto& [name, people] : data.fleet_ships.peoples)
        if (data.species_of(name) == hooks::no_species)
            return core::fail(core::errc::invalid,
                              core::tr("game_data_files.peoples_names_which_no_species",
                                       {std::string(fleet_ships_file), name}));
    std::vector<std::string> fought = data.fights.development;
    fought.push_back(data.fights.cockpit);
    fought.push_back(data.fights.opening.species);
    for (const auto& name : fought)
        if (!name.empty() && data.species_of(name) == hooks::no_species)
            return core::fail(core::errc::invalid,
                              core::tr("game_data_files.fights_name_which_no_species", {name}));
    std::set<std::string> taking;
    for (const auto& s : data.species_list)
        if (!s.stock.empty() && !taking.insert(s.stock).second)
            return core::fail(core::errc::invalid,
                              core::tr("game_data_files.species_another_species_already_takes",
                                       {s.name, s.stock}));
    for (const auto& cluster : data.clusters)
        for (const auto& name : cluster.events)
            if (!handlers.find_story_event(name))
                return core::fail(core::errc::invalid,
                                  core::tr("game_data_files.cluster_there_no_story_event",
                                           {std::to_string(cluster.number), name}));
    for (const auto& [name, row] : data.prices)
        if (std::none_of(data.species_list.begin(), data.species_list.end(),
                         [&](const hooks::species_traits& s) { return s.name == name; }))
            return core::fail(core::errc::invalid,
                              core::tr("game_data_files.there_prices_which_no_species", {name}));
    for (const auto& [cluster, table] : data.encounters) {
        std::vector<int> met;
        for (const auto& r : table.ranges)
            met.push_back(r.species);
        if (table.default_species)
            met.push_back(table.default_species->species);
        for (const int species : met)
            if (!data.traits(species))
                return core::fail(core::errc::invalid,
                                  core::tr("game_data_files.encounters_cluster_name_species_which",
                                           {std::to_string(cluster), std::to_string(species)}));
    }
    return {};
}

} // namespace starspeed::games::common

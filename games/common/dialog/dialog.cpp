#include "games/common/dialog/dialog.h"

#include "core/utf8.h"
#include "core/words.h"
#include "games/common/old_names.h"

#include <algorithm>
#include <cstdio>
#include <limits>
#include <set>

namespace starspeed::games::dialog {

using core::errc;
using core::fail;
using nlohmann::json;

namespace {

core::result<condition::op> parse_op(const std::string& s) {
    if (s == "==")
        return condition::op::eq;
    if (s == "!=")
        return condition::op::ne;
    if (s == "<")
        return condition::op::lt;
    if (s == "<=")
        return condition::op::le;
    if (s == ">")
        return condition::op::gt;
    if (s == ">=")
        return condition::op::ge;
    return fail(errc::bad_format, core::tr("dialog.dialog_unknown_comparison", {s}));
}

core::result<std::vector<effect>> parse_effects(const json& j, const std::string& where) {
    std::vector<effect> out;
    if (!j.is_array())
        return fail(errc::bad_format, core::tr("dialog.dialog_effects_must_array", {where}));
    for (const auto& e : j) {
        effect fx;
        if (!e.is_object() || !e.contains("var") || !e["var"].is_string())
            return fail(errc::bad_format, core::tr("dialog.dialog_effect_needs_var", {where}));
        fx.variable = e["var"].get<std::string>();
        if (e.contains("set") && e["set"].is_string()) {
            fx.what = effect::kind::set_text, fx.text = e["set"].get<std::string>();
            if (program_number(fx.variable))
                return fail(errc::bad_format, core::tr("dialog.dialog_variable_program_keeps_whole",
                                                       {where, fx.variable}));
            if (const auto why = text_fault(fx.text); !why.empty())
                return fail(errc::bad_format,
                            core::tr("dialog.dialog_text_set", {where, fx.variable, why}));
        } else if (e.contains("set") && e["set"].is_number_integer())
            fx.what = effect::kind::set, fx.value = e["set"].get<std::int64_t>();
        else if (e.contains("add") && e["add"].is_number_integer())
            fx.what = effect::kind::add, fx.value = e["add"].get<std::int64_t>();
        else if (e.contains("copy") && e["copy"].is_string())
            fx.what = effect::kind::copy, fx.source = e["copy"].get<std::string>();
        else if (e.contains("clamp") && e["clamp"].is_array() && e["clamp"].size() == 2)
            fx.what = effect::kind::clamp, fx.value = e["clamp"][0].get<std::int64_t>(),
            fx.high = e["clamp"][1].get<std::int64_t>();
        else
            return fail(errc::bad_format,
                        core::tr("dialog.dialog_effect_needs_integer_set", {where}));
        out.push_back(std::move(fx));
    }
    return out;
}

} // namespace

core::result<graph> parse_graph(const json& doc) {
    graph g;
    if (!doc.is_object() || !doc.contains("nodes") || !doc["nodes"].is_object())
        return fail(errc::bad_format, core::tr("dialog.dialog_graph_needs_nodes_object"));
    if (!doc.contains("start") || !doc["start"].is_string())
        return fail(errc::bad_format, core::tr("dialog.dialog_graph_needs_start_node"));
    g.start = doc["start"].get<std::string>();

    for (const auto& [id, nj] : doc["nodes"].items()) {
        node n;
        n.id = id;
        if (!nj.is_object() || !nj.contains("text") || !nj["text"].is_string())
            return fail(errc::bad_format, core::tr("dialog.dialog_node_needs_text_string", {id}));
        n.text = nj["text"].get<std::string>();
        n.next = nj.value("next", "");
        if (nj.contains("on_enter")) {
            auto fx = parse_effects(nj["on_enter"], "node '" + id + "'");
            if (!fx)
                return std::unexpected(fx.error());
            n.on_enter = std::move(*fx);
        }
        if (nj.contains("choices")) {
            if (!nj["choices"].is_array())
                return fail(errc::bad_format,
                            core::tr("dialog.dialog_node_choices_must_array", {id}));
            for (const auto& cj : nj["choices"]) {
                choice c;
                if (!cj.is_object() || !cj.contains("text") || !cj["text"].is_string())
                    return fail(errc::bad_format,
                                core::tr("dialog.dialog_choice_needs_text_string", {id}));
                c.text = cj["text"].get<std::string>();
                c.target = cj.value("target", "");
                if (cj.contains("when")) {
                    if (!cj["when"].is_array())
                        return fail(errc::bad_format,
                                    core::tr("dialog.dialog_when_must_array", {id}));
                    for (const auto& wj : cj["when"]) {
                        condition cond;
                        if (!wj.is_object() || !wj.contains("var") || !wj.contains("op") ||
                            !wj.contains("value")) {
                            return fail(errc::bad_format,
                                        core::tr("dialog.dialog_condition_needs_var_op", {id}));
                        }
                        cond.variable = wj["var"].get<std::string>();
                        auto op = parse_op(wj["op"].get<std::string>());
                        if (!op)
                            return std::unexpected(op.error());
                        cond.comparison = *op;
                        cond.value = wj["value"].get<std::int64_t>();
                        c.when.push_back(std::move(cond));
                    }
                }
                if (cj.contains("effects")) {
                    auto fx = parse_effects(cj["effects"], core::tr("dialog.choice", {id}));
                    if (!fx)
                        return std::unexpected(fx.error());
                    c.effects = std::move(*fx);
                }
                n.choices.push_back(std::move(c));
            }
        }
        g.nodes[id] = std::move(n);
    }

    // Every reference must lead somewhere.
    if (!g.find(g.start))
        return fail(errc::bad_format, core::tr("dialog.dialog_start_node_does_not", {g.start}));
    for (const auto& [id, n] : g.nodes) {
        if (!n.next.empty() && !g.find(n.next))
            return fail(errc::bad_format,
                        core::tr("dialog.dialog_node_continues_missing_node", {id, n.next}));
        for (const auto& c : n.choices) {
            if (!c.target.empty() && !g.find(c.target))
                return fail(errc::bad_format,
                            core::tr("dialog.dialog_node_has_choice_leading", {id, c.target}));
        }
    }
    return g;
}

bool holds(const condition& c, const std::map<std::string, std::int64_t>& vars,
           const text_map* texts) {
    if (c.of_text) {
        const auto* const held = texts ? text_of(vars, *texts, c.variable) : nullptr;
        const bool same = (held ? *held : std::string()) == c.text;
        return c.comparison == condition::op::eq   ? same
               : c.comparison == condition::op::ne ? !same
                                                   : false;
    }
    auto it = vars.find(c.variable);
    std::int64_t v = it == vars.end() ? 0 : it->second;
    v &= c.mask;
    std::int64_t rhs = c.value;
    if (!c.other.empty()) {
        auto o = vars.find(c.other);
        rhs = o == vars.end() ? 0 : o->second;
    }
    switch (c.comparison) {
    case condition::op::eq:
        return v == rhs;
    case condition::op::ne:
        return v != rhs;
    case condition::op::lt:
        return v < rhs;
    case condition::op::le:
        return v <= rhs;
    case condition::op::gt:
        return v > rhs;
    case condition::op::ge:
        return v >= rhs;
    }
    return false;
}

void apply(const effect& e, std::map<std::string, std::int64_t>& vars, text_map* texts) {
    const auto set_words = [&](const std::string& text) {
        if (!texts)
            return;
        if (const auto why = set_text(vars, *texts, e.variable, text); !why.empty())
            std::fputs(core::tr("dialog.warning_talk_does_not_set", {e.variable, why}).c_str(),
                       stderr);
    };
    if (e.what == effect::kind::set_text) {
        set_words(e.text);
        return;
    }
    if (e.what == effect::kind::copy && texts)
        if (const auto* const held = text_of(vars, *texts, e.source)) {
            set_words(std::string(*held));
            return;
        }
    // (Every other effect leaves the variable a number.)
    if (texts)
        texts->erase(e.variable);
    if (e.what == effect::kind::set)
        vars[e.variable] = e.value;
    else if (e.what == effect::kind::add)
        vars[e.variable] += e.value;
    else if (e.what == effect::kind::clamp)
        vars[e.variable] = std::clamp(vars[e.variable], e.value, e.high);
    else {
        auto it = vars.find(e.source);
        vars[e.variable] = it == vars.end() ? 0 : it->second;
    }
}

runner::runner(const graph& g, std::map<std::string, std::int64_t>& variables)
    : graph_(&g), variables_(&variables) {
    enter(g.start);
}

void runner::enter(const std::string& id) {
    current_ = id.empty() ? nullptr : graph_->find(id);
    if (current_) {
        for (const auto& e : current_->on_enter)
            apply(e, *variables_);
    }
}

std::vector<std::size_t> runner::offered() const {
    std::vector<std::size_t> out;
    if (!current_)
        return out;
    for (std::size_t i = 0; i < current_->choices.size(); ++i) {
        const auto& c = current_->choices[i];
        bool ok = true;
        for (const auto& w : c.when)
            ok = ok && holds(w, *variables_);
        if (ok)
            out.push_back(i);
    }
    return out;
}

bool runner::choose(std::size_t n) {
    const auto list = offered();
    if (n >= list.size())
        return false;
    const choice& c = current_->choices[list[n]];
    for (const auto& e : c.effects)
        apply(e, *variables_);
    enter(c.target);
    return true;
}

void runner::advance() {
    if (!current_ || !current_->choices.empty())
        return;
    enter(current_->next);
}

std::vector<std::string> runner::string_ids(const graph& g) {
    std::set<std::string> ids;
    for (const auto& [id, n] : g.nodes) {
        ids.insert(n.text);
        for (const auto& c : n.choices)
            ids.insert(c.text);
    }
    return {ids.begin(), ids.end()};
}

// ----------------------------------------------------------------------------------- conversations

namespace {

core::result<std::vector<condition>> parse_conditions(const json& j, const std::string& where) {
    std::vector<condition> out;
    if (!j.is_array())
        return fail(errc::bad_format, core::tr("dialog.dialog_when_must_array_2", {where}));
    for (const auto& wj : j) {
        condition c;
        if (!wj.is_object() || !wj.contains("var") || !wj.contains("op") ||
            !(wj.contains("value") || wj.contains("other")))
            return fail(errc::bad_format,
                        core::tr("dialog.dialog_condition_needs_var_op_value", {where}));
        c.variable = wj["var"].get<std::string>();
        auto op = parse_op(wj["op"].get<std::string>());
        if (!op)
            return std::unexpected(op.error());
        c.comparison = *op;
        if (wj.contains("mask"))
            c.mask = wj["mask"].get<std::int64_t>();
        if (wj.contains("other")) {
            if (wj.contains("value") && wj["value"].is_string())
                return fail(errc::bad_format, core::tr("dialog.dialog_compared_other_text_value",
                                                       {where, c.variable}));
            c.other = wj["other"].get<std::string>();
        } else if (wj["value"].is_string()) {
            // A test of text: equal or not, of the whole text (no mask, no order).
            c.of_text = true;
            c.text = wj["value"].get<std::string>();
            if (c.comparison != condition::op::eq && c.comparison != condition::op::ne)
                return fail(errc::bad_format, core::tr("dialog.dialog_compared_text_text_compared",
                                                       {where, c.variable}));
            if (wj.contains("mask"))
                return fail(errc::bad_format, core::tr("dialog.dialog_compared_text_mask_number",
                                                       {where, c.variable}));
            if (const auto why = text_fault(c.text); !why.empty())
                return fail(errc::bad_format,
                            core::tr("dialog.dialog_text_compared", {where, c.variable, why}));
        } else {
            c.value = wj["value"].get<std::int64_t>();
        }
        out.push_back(std::move(c));
    }
    return out;
}

core::result<std::vector<std::string>> parse_strings(const json& j, const std::string& where) {
    std::vector<std::string> out;
    if (!j.is_array())
        return fail(errc::bad_format, core::tr("dialog.dialog_must_array_strings", {where}));
    for (const auto& s : j) {
        if (!s.is_string())
            return fail(errc::bad_format, core::tr("dialog.dialog_must_array_strings", {where}));
        out.push_back(s.get<std::string>());
    }
    return out;
}

/// What taking a choice of the state `id` does.
core::result<conv_choice> parse_choice(const json& cj, const std::string& id) {
    conv_choice ch;
    ch.target = cj.value("target", "");
    if (cj.contains("effects")) {
        auto fx = parse_effects(cj["effects"], core::tr("dialog.choice", {id}));
        if (!fx)
            return std::unexpected(fx.error());
        ch.effects = std::move(*fx);
    }
    if (cj.contains("actions")) {
        auto a = parse_strings(cj["actions"], core::tr("dialog.actions_choice", {id}));
        if (!a)
            return std::unexpected(a.error());
        ch.actions = std::move(*a);
    }
    return ch;
}

/// Whether "{name}" can stand in a conversation's words: small letters, digits and underscores, and
/// not "pilot", which is the pilot's name everywhere.
bool insert_name(const std::string& name) {
    return !name.empty() && name != "pilot" && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    });
}

core::result<std::map<std::string, insert>> parse_inserts(const json& in) {
    std::map<std::string, insert> out;
    if (!in.is_object())
        return fail(errc::bad_format, core::tr("dialog.inserts_must_object"));
    for (const auto& [name, given] : in.items()) {
        if (!insert_name(name))
            return fail(errc::bad_format, core::tr("dialog.insert_name", {name}));
        insert made;
        const auto wrong = [&] {
            return fail(errc::bad_format, core::tr("dialog.insert_must_name_variable", {name}));
        };
        if (given.is_string()) {
            made.variable = given.get<std::string>();
        } else {
            if (!given.is_object() || !given.contains("var") || !given["var"].is_string())
                return wrong();
            made.variable = given["var"].get<std::string>();
            if (const auto by = given.find("thousands"); by != given.end()) {
                if (by->is_boolean())
                    made.thousands = by->get<bool>() ? "," : "";
                else if (by->is_string())
                    made.thousands = by->get<std::string>();
                else
                    return fail(errc::bad_format, core::tr("dialog.insert_thousands", {name}));
            }
        }
        if (made.variable.empty())
            return wrong();
        out.emplace(name, std::move(made));
    }
    return out;
}

core::result<std::map<std::string, std::string>> parse_speakers(const json& in) {
    std::map<std::string, std::string> out;
    const auto wrong = [] {
        return fail(errc::bad_format, core::tr("dialog.speakers_must_object"));
    };
    if (!in.is_object())
        return wrong();
    for (const auto& [id, name] : in.items()) {
        if (!name.is_string())
            return wrong();
        out.emplace(id, name.get<std::string>());
    }
    return out;
}

/// The keys of a state that say who speaks and whether it goes on by itself.
core::result<void> parse_saying(const json& sj, conv_state& st) {
    if (const auto by = sj.find("speaker"); by != sj.end()) {
        if (!by->is_string() || by->get<std::string>().empty())
            return fail(errc::bad_format, core::tr("dialog.speaker_must_object_id", {st.id}));
        st.speaker = by->get<std::string>();
    }
    if (const auto look = sj.find("expression"); look != sj.end()) {
        if (!look->is_string() || look->get<std::string>().empty())
            return fail(errc::bad_format, core::tr("dialog.expression_must_be_name", {st.id}));
        st.expression = look->get<std::string>();
    }
    const auto on = sj.find("goes_on");
    if (on == sj.end() || (on->is_boolean() && !on->get<bool>()))
        return {};
    if (on->is_boolean())
        st.goes_on = 0;
    else if (on->is_number_integer() && on->get<std::int64_t>() >= 1 &&
             on->get<std::int64_t>() <= std::numeric_limits<int>::max())
        st.goes_on = on->get<int>();
    else
        return fail(errc::bad_format, core::tr("dialog.goes_on_must_true_ticks", {st.id}));
    if (st.continue_to.empty())
        return fail(errc::bad_format, core::tr("dialog.goes_on_needs_continue", {st.id}));
    return {};
}

bool valid_target(const conversation& c, const std::string& t) {
    return t.empty() || t == "$previous" || t == "$end" || c.find(t);
}

} // namespace

core::result<conversation> parse_conversation(const json& doc) {
    conversation c;
    if (!doc.is_object() || !doc.contains("states") || !doc["states"].is_object())
        return fail(errc::bad_format, core::tr("dialog.dialog_conversation_needs_states_object"));
    if (const auto old = old_names::used_in(doc); !old.empty())
        return fail(errc::bad_format,
                    core::tr("dialog.dialog_now", {old, old_names::renamed(old)}));
    if (!doc.contains("bin") || !doc["bin"].is_string())
        return fail(errc::bad_format, core::tr("dialog.dialog_conversation_needs_bin_file"));
    c.bin = doc["bin"].get<std::string>();
    if (doc.contains("on_end")) {
        if (!doc["on_end"].is_array())
            return fail(errc::bad_format, core::tr("dialog.dialog_on_end_must_array"));
        for (const auto& ej : doc["on_end"]) {
            end_rule r;
            if (ej.contains("when")) {
                auto w = parse_conditions(ej["when"], core::tr("dialog.on_end_rule"));
                if (!w)
                    return std::unexpected(w.error());
                r.when = std::move(*w);
            }
            auto fx =
                parse_effects(ej.value("effects", json::array()), core::tr("dialog.on_end_rule"));
            if (!fx)
                return std::unexpected(fx.error());
            r.effects = std::move(*fx);
            if (ej.contains("actions")) {
                auto a = parse_strings(ej["actions"], core::tr("dialog.on_end_rule"));
                if (!a)
                    return std::unexpected(a.error());
                r.actions = std::move(*a);
            }
            c.on_end.push_back(std::move(r));
        }
    }
    if (doc.contains("init")) {
        if (!doc["init"].is_array())
            return fail(errc::bad_format, core::tr("dialog.dialog_init_must_array"));
        for (const auto& ij : doc["init"]) {
            init_rule r;
            if (ij.contains("when")) {
                auto w = parse_conditions(ij["when"], core::tr("dialog.init_rule"));
                if (!w)
                    return std::unexpected(w.error());
                r.when = std::move(*w);
            }
            auto fx =
                parse_effects(ij.value("effects", json::array()), core::tr("dialog.init_rule"));
            if (!fx)
                return std::unexpected(fx.error());
            r.effects = std::move(*fx);
            if (ij.contains("actions")) {
                auto a = parse_strings(ij["actions"], core::tr("dialog.init_rules_actions"));
                if (!a)
                    return std::unexpected(a.error());
                r.actions = std::move(*a);
            }
            c.init.push_back(std::move(r));
        }
    }
    if (doc.contains("insert_species")) {
        if (!doc["insert_species"].is_object())
            return fail(errc::bad_format, core::tr("dialog.dialog_insert_species_must_object"));
        for (const auto& [node, var] : doc["insert_species"].items()) {
            if (!var.is_string())
                return fail(errc::bad_format,
                            core::tr("dialog.dialog_insert_species_variables_must"));
            c.insert_species[std::atoi(node.c_str())] = var.get<std::string>();
        }
    }
    if (doc.contains("inserts")) {
        auto read = parse_inserts(doc["inserts"]);
        if (!read)
            return std::unexpected(read.error());
        c.inserts = std::move(*read);
    }
    if (doc.contains("speakers")) {
        auto read = parse_speakers(doc["speakers"]);
        if (!read)
            return std::unexpected(read.error());
        c.speakers = std::move(*read);
    }
    if (doc.contains("world_inputs")) {
        auto w = parse_strings(doc["world_inputs"], "'world_inputs'");
        if (!w)
            return std::unexpected(w.error());
        c.world_inputs = std::move(*w);
    }
    if (doc.contains("derived")) {
        if (!doc["derived"].is_object())
            return fail(errc::bad_format, core::tr("dialog.dialog_derived_must_object"));
        for (const auto& [name, dj] : doc["derived"].items()) {
            if (!dj.is_object() || !dj.contains("of"))
                return fail(errc::bad_format, core::tr("dialog.dialog_derived_needs", {name}));
            derived_var d;
            d.of = dj["of"].get<std::string>();
            d.add = dj.value("add", std::int64_t{0});
            d.div = dj.value("div", std::int64_t{1});
            if (dj.contains("plus"))
                d.plus = dj["plus"].get<std::vector<std::string>>();
            if (dj.contains("table"))
                d.table = dj["table"].get<std::vector<std::int64_t>>();
            d.tail = dj.value("tail", std::int64_t{0});
            c.derived[name] = d;
        }
    }
    if (doc.contains("on_start")) {
        auto a = parse_strings(doc["on_start"], "'on_start'");
        if (!a)
            return std::unexpected(a.error());
        c.on_start_actions = std::move(*a);
    }
    if (!doc.contains("start") || !doc["start"].is_array() || doc["start"].empty())
        return fail(errc::bad_format, core::tr("dialog.dialog_conversation_needs_non_empty"));
    for (const auto& rj : doc["start"]) {
        start_rule r;
        if (!rj.is_object() || !rj.contains("state") || !rj["state"].is_string())
            return fail(errc::bad_format, core::tr("dialog.dialog_start_rule_needs_state"));
        r.state = rj["state"].get<std::string>();
        if (rj.contains("when")) {
            auto w = parse_conditions(rj["when"], core::tr("dialog.start_rule"));
            if (!w)
                return std::unexpected(w.error());
            r.when = std::move(*w);
        }
        c.start.push_back(std::move(r));
    }

    for (const auto& [id, sj] : doc["states"].items()) {
        conv_state st;
        st.id = id;
        if (!sj.is_object())
            return fail(errc::bad_format, core::tr("dialog.dialog_state_must_object", {id}));
        st.ends = sj.value("end", false);
        if (sj.contains("switch")) {
            if (!sj["switch"].is_array())
                return fail(errc::bad_format, core::tr("dialog.dialog_switch_must_array", {id}));
            for (const auto& bj : sj["switch"]) {
                conv_state::branch b;
                b.target = bj.value("target", "");
                if (bj.contains("when")) {
                    auto w = parse_conditions(bj["when"], "state '" + id + "'");
                    if (!w)
                        return std::unexpected(w.error());
                    b.when = std::move(*w);
                }
                st.branches.push_back(std::move(b));
            }
        }
        st.node = sj.value("node", -1);
        st.node_var = sj.value("node_var", "");
        st.music_var = sj.value("music_var", "");
        st.entry = sj.value("entry", 0);
        st.music = sj.value("music", 0);
        st.remember = sj.value("remember", false);
        st.continue_to = sj.value("continue", "");
        if (auto ok = parse_saying(sj, st); !ok)
            return std::unexpected(ok.error());
        if (sj.contains("on_enter")) {
            auto fx = parse_effects(sj["on_enter"], "state '" + id + "'");
            if (!fx)
                return std::unexpected(fx.error());
            st.on_enter = std::move(*fx);
        }
        if (sj.contains("actions")) {
            auto a = parse_strings(sj["actions"], core::tr("dialog.actions", {id}));
            if (!a)
                return std::unexpected(a.error());
            st.enter_actions = std::move(*a);
        }
        if (sj.contains("choices")) {
            if (!sj["choices"].is_array())
                return fail(errc::bad_format, core::tr("dialog.dialog_choices_must_array", {id}));
            for (const auto& cj : sj["choices"]) {
                auto ch = parse_choice(cj, id);
                if (!ch)
                    return std::unexpected(ch.error());
                st.choices.push_back(std::move(*ch));
            }
        }
        if (sj.contains("list")) {
            if (!sj["list"].is_array())
                return fail(errc::bad_format, core::tr("dialog.dialog_list_must_array", {id}));
            for (const auto& lj : sj["list"]) {
                conv_state::line line;
                if (lj.is_object() && lj.contains("from")) {
                    if (!lj["from"].is_string() || lj["from"].get<std::string>().empty() ||
                        lj.contains("text"))
                        return fail(errc::bad_format, core::tr("dialog.line_from", {id}));
                    line.from = lj["from"].get<std::string>();
                } else if (!lj.is_object() || !lj.contains("text") ||
                           !lj["text"].is_number_integer())
                    return fail(errc::bad_format,
                                core::tr("dialog.dialog_line_needs_text_number", {id}));
                else
                    line.text = lj["text"].get<int>();
                if (lj.contains("when")) {
                    auto w = parse_conditions(lj["when"], "state '" + id + "'");
                    if (!w)
                        return std::unexpected(w.error());
                    line.when = std::move(*w);
                }
                auto ch = parse_choice(lj, id);
                if (!ch)
                    return std::unexpected(ch.error());
                line.choice = std::move(*ch);
                st.list.push_back(std::move(line));
            }
        }
        if (sj.contains("figures")) {
            auto f = parse_strings(sj["figures"], core::tr("dialog.figures", {id}));
            if (!f)
                return std::unexpected(f.error());
            st.figures = std::move(*f);
        }
        st.entry_var = sj.value("entry_var", "");
        const bool has_node = st.node >= 0;
        if (!st.ends && st.branches.empty() && !has_node)
            return fail(errc::bad_format, core::tr("dialog.dialog_state_has_no_node", {id}));
        if (!st.branches.empty() && (has_node || !st.choices.empty()))
            return fail(errc::bad_format, core::tr("dialog.dialog_state_mixes_switch_node", {id}));
        c.states[id] = std::move(st);
    }

    for (const auto& r : c.start) {
        if (!c.find(r.state))
            return fail(errc::bad_format,
                        core::tr("dialog.dialog_start_rule_names_missing", {r.state}));
    }
    for (const auto& [id, st] : c.states) {
        for (const auto& b : st.branches) {
            if (b.target.empty() || !valid_target(c, b.target))
                return fail(errc::bad_format,
                            core::tr("dialog.dialog_state_switches_missing_state", {id, b.target}));
        }
        for (const auto& line : st.list)
            if (!valid_target(c, line.choice.target))
                return fail(errc::bad_format, core::tr("dialog.dialog_state_has_line_leading",
                                                       {id, line.choice.target}));
        for (const auto& ch : st.choices) {
            if (!valid_target(c, ch.target))
                return fail(errc::bad_format,
                            core::tr("dialog.dialog_state_has_choice_leading", {id, ch.target}));
        }
        if (!st.continue_to.empty() && !valid_target(c, st.continue_to))
            return fail(errc::bad_format, core::tr("dialog.dialog_state_continues_missing_state",
                                                   {id, st.continue_to}));
    }
    return c;
}

conversation_runner::conversation_runner(const conversation& c,
                                         std::map<std::string, std::int64_t>& variables,
                                         action_fn actions, text_map* texts, answers_fn answers)
    : conv_(&c), variables_(&variables), texts_(texts ? texts : &own_texts_),
      actions_(std::move(actions)), answers_(std::move(answers)) {
    settle_texts(*variables_, *texts_);
    run_actions(c.on_start_actions);
    refresh_derived();
    // Both the first state and the start-up assignments are decided from the values as they stand
    // now (the original's start-up code reads its inputs before changing them), and only then
    // applied.
    auto matches = [&](const std::vector<condition>& when) {
        bool ok = true;
        for (const auto& w : when)
            ok = ok && holds(w, *variables_, texts_);
        return ok;
    };
    const std::string* first = nullptr;
    for (const auto& r : c.start) {
        if (matches(r.when)) {
            first = &r.state;
            break;
        }
    }
    std::vector<const init_rule*> due;
    for (const auto& r : c.init) {
        if (matches(r.when))
            due.push_back(&r);
    }
    for (const auto* r : due) {
        for (const auto& e : r->effects)
            apply(e, *variables_, texts_);
        run_actions(r->actions);
    }
    refresh_derived();
    if (first)
        enter(*first);
    else
        finish();
}

void conversation_runner::run_actions(const std::vector<std::string>& actions) {
    if (!actions_)
        return;
    for (const auto& a : actions)
        actions_(a, *variables_);
}

void conversation_runner::finish() {
    if (ended_)
        return;
    ended_ = true;
    for (const auto& r : conv_->on_end) {
        bool ok = true;
        for (const auto& w : r.when)
            ok = ok && holds(w, *variables_, texts_);
        if (!ok)
            continue;
        for (const auto& e : r.effects)
            apply(e, *variables_, texts_);
        run_actions(r.actions);
    }
}

void conversation_runner::refresh_derived() {
    for (const auto& [name, d] : conv_->derived) {
        auto it = variables_->find(d.of);
        std::int64_t base = it == variables_->end() ? 0 : it->second;
        for (const auto& more : d.plus) {
            const auto m = variables_->find(more);
            base += m == variables_->end() ? 0 : m->second;
        }
        texts_->erase(name); // (a computed variable is a number)
        if (!d.table.empty()) {
            (*variables_)[name] = base >= 0 && base < static_cast<std::int64_t>(d.table.size())
                                      ? d.table[static_cast<std::size_t>(base)]
                                      : base - d.tail;
            continue;
        }
        (*variables_)[name] = d.div == 0 ? 0 : (base + d.add) / d.div;
    }
}

void conversation_runner::enter(const std::string& id) {
    // States that only branch are passed through; bound the walk so a bad graph cannot loop
    // forever.
    std::string target = id;
    for (int hops = 0; hops < 64; ++hops) {
        if (target == "$end" || target.empty()) {
            current_ = nullptr;
            finish();
            return;
        }
        std::string resolved = target == "$previous" ? previous_ : target;
        const conv_state* st = conv_->find(resolved);
        if (!st) {
            current_ = nullptr;
            finish();
            return;
        }
        if (st->remember)
            previous_ = st->id;
        for (const auto& e : st->on_enter)
            apply(e, *variables_, texts_);
        run_actions(st->enter_actions);
        if (st->ends) {
            // (The end rules then see the computed variables after what the state has done. One
            // that does nothing leaves them as they are, as `$end` does.)
            if (!st->on_enter.empty() || !st->enter_actions.empty())
                refresh_derived();
            current_ = nullptr;
            finish();
            return;
        }
        if (!st->branches.empty()) {
            refresh_derived();
            std::string next;
            for (const auto& b : st->branches) {
                bool ok = true;
                for (const auto& w : b.when)
                    ok = ok && holds(w, *variables_, texts_);
                if (ok) {
                    next = b.target;
                    break;
                }
            }
            if (next.empty()) {
                current_ = nullptr;
                finish();
                return;
            }
            target = next;
            continue;
        }
        current_ = st;
        refresh_derived();
        make_lines();
        return;
    }
    current_ = nullptr;
    finish();
}

bool conversation_runner::resume(const std::string& id, std::string previous) {
    const conv_state* st = conv_->find(id);
    if (!st || st->ends || !st->branches.empty())
        return false;
    current_ = st;
    previous_ = std::move(previous);
    ended_ = false; // (the opening may have ended it: its end is still to come)
    refresh_derived();
    make_lines();
    return true;
}

void conversation_runner::jump(const std::string& id) {
    ended_ = false;
    enter(id);
}

void conversation_runner::make_lines() {
    lines_.clear();
    given_.clear();
    if (!current_)
        return;
    for (std::size_t i = 0; i < current_->list.size(); ++i) {
        const auto& line = current_->list[i];
        const bool ok = std::all_of(line.when.begin(), line.when.end(), [&](const condition& w) {
            return holds(w, *variables_, texts_);
        });
        if (!ok || hides(line.choice))
            continue;
        if (line.from.empty()) {
            lines_.push_back(i);
            given_.emplace_back();
            continue;
        }
        if (!answers_)
            continue;
        for (auto& answer : answers_(line.from, current_->id)) {
            auto& does = answer.choice;
            if (!valid_target(*conv_, does.target)) {
                std::fputs(core::tr("dialog.given_answer_leads",
                                    {line.from, answer.text, does.target, current_->id})
                               .c_str(),
                           stderr);
                continue;
            }
            if (does.target.empty())
                does.target = line.choice.target;
            does.effects.insert(does.effects.begin(), line.choice.effects.begin(),
                                line.choice.effects.end());
            does.actions.insert(does.actions.begin(), line.choice.actions.begin(),
                                line.choice.actions.end());
            if (hides(does))
                continue;
            lines_.push_back(i);
            given_.emplace_back(std::move(answer));
        }
    }
}

bool conversation_runner::asks_answers() const {
    return current_ && std::ranges::any_of(current_->list, [](const conv_state::line& line) {
               return !line.from.empty();
           });
}

void conversation_runner::remake_lines() {
    settle_texts(*variables_, *texts_);
    refresh_derived();
    make_lines();
}

void conversation_runner::hide_actions(std::vector<std::string> prefixes) {
    hidden_ = std::move(prefixes);
    make_lines();
}

bool conversation_runner::hides(const conv_choice& choice) const {
    return std::any_of(hidden_.begin(), hidden_.end(),
                       [&](const std::string& prefix) { return asks_for(choice, prefix); });
}

bool conversation_runner::asks_for(const conv_choice& choice, std::string_view prefix) const {
    const auto among = [prefix](const std::vector<std::string>& actions) {
        return std::any_of(actions.begin(), actions.end(),
                           [prefix](const std::string& a) { return a.starts_with(prefix); });
    };
    const conv_state* const to = conv_->find(choice.target);
    return among(choice.actions) || (to && to->ends && among(to->enter_actions));
}

const conv_choice* conversation_runner::choice_at(std::size_t n) const {
    if (!current_ || !current_->continue_to.empty())
        return nullptr;
    const std::size_t shown = current_->list.empty() ? 0 : lines_.size();
    if (n >= shown + current_->choices.size())
        return nullptr;
    if (n >= shown)
        return &current_->choices[n - shown];
    return given_[n] ? &given_[n]->choice : &current_->list[lines_[n]].choice;
}

bool conversation_runner::still_holds(std::size_t n) {
    if (!current_ || !current_->continue_to.empty() || current_->list.empty() || n >= lines_.size())
        return true;
    // A line is taken only if its conditions still hold: a script may have changed what they read
    // since the line was shown. If not, the lines shown are made again.
    refresh_derived();
    const auto holding = [&](const std::vector<condition>& when) {
        return std::all_of(when.begin(), when.end(),
                           [&](const condition& w) { return holds(w, *variables_, texts_); });
    };
    if (holding(current_->list[lines_[n]].when))
        return true;
    make_lines();
    return false;
}

bool conversation_runner::choose(std::size_t n) {
    if (!current_)
        return false;
    if (!current_->continue_to.empty()) {
        enter(current_->continue_to);
        return true;
    }
    // (A state with a list of its own: the lines shown, then the buttons.)
    const std::size_t shown = current_->list.empty() ? 0 : lines_.size();
    if (n >= shown + current_->choices.size())
        return false;
    settle_texts(*variables_, *texts_);
    if (!still_holds(n))
        return false;
    // (A copy: a script's answer goes as the next state's lines are made.)
    const conv_choice ch = *choice_at(n);
    for (const auto& e : ch.effects)
        apply(e, *variables_, texts_);
    run_actions(ch.actions);
    enter(ch.target);
    return true;
}

int conversation_runner::node() const {
    if (!current_ || current_->node < 0)
        return -1;
    if (current_->node_var.empty())
        return current_->node;
    auto it = variables_->find(current_->node_var);
    return current_->node + (it == variables_->end() ? 0 : static_cast<int>(it->second));
}

int conversation_runner::entry() const {
    if (!current_)
        return 0;
    if (current_->entry_var.empty())
        return current_->entry;
    const auto it = variables_->find(current_->entry_var);
    return it == variables_->end() ? 0 : static_cast<int>(it->second);
}

std::vector<std::string> conversation_runner::figures_in(const std::string& prose,
                                                         bool drop_marks) const {
    std::vector<std::string> out;
    if (!current_)
        return out;
    std::size_t at = 0;
    for (const auto& name : current_->figures) {
        at = prose.find('[', at);
        if (at == std::string::npos || at + 1 >= prose.size())
            break;
        const auto found = variables_->find(name);
        const auto value = found == variables_->end() ? 0 : found->second;
        out.push_back(drop_marks ? std::to_string(value)
                                 : std::string(1, static_cast<char>('0' + value)));
        at += 2;
    }
    return out;
}

std::string conversation_runner::filled(std::string prose, bool drop_marks) const {
    std::size_t at = 0;
    for (const auto& figure : figures_in(prose, drop_marks)) {
        at = prose.find('[', at);
        prose.replace(drop_marks ? at : at + 1, drop_marks ? 2 : 1, figure);
        at += drop_marks ? figure.size() : 2;
    }
    return prose;
}

std::map<std::string, std::string> names_of(const conversation& c,
                                            const std::map<std::string, std::int64_t>& variables,
                                            const text_map& texts) {
    std::map<std::string, std::string> out;
    for (const auto& [name, from] : c.inserts) {
        if (const auto* const text = text_of(variables, texts, from.variable)) {
            out.emplace(name, *text);
            continue;
        }
        const auto number = variables.find(from.variable);
        out.emplace(name,
                    number_words(number == variables.end() ? 0 : number->second, from.thousands));
    }
    return out;
}

std::map<std::string, std::string> conversation_runner::names_now() const {
    return names_of(*conv_, *variables_, *texts_);
}

std::string conversation_runner::speaker() const {
    if (!current_ || current_->speaker.find('{') == std::string::npos)
        return current_ ? current_->speaker : std::string();
    return fill_names(current_->speaker, names_now());
}

std::string conversation_runner::expression() const {
    if (!current_ || current_->expression.find('{') == std::string::npos)
        return current_ ? current_->expression : std::string();
    return fill_names(current_->expression, names_now());
}

std::string conversation_runner::speaker_name() const {
    const auto who = speaker();
    if (who.empty())
        return {};
    auto named = conv_->speakers.find(who);
    // (Those of a speaker that is written with a "{name}" may all be named by one line.)
    if (named == conv_->speakers.end())
        named = conv_->speakers.find(current_->speaker);
    return named == conv_->speakers.end() ? std::string() : named->second;
}

std::string number_words(std::int64_t number, const std::string& thousands) {
    const auto digits = std::to_string(number);
    const std::size_t sign = number < 0 ? 1 : 0;
    std::string out = digits.substr(0, sign);
    for (std::size_t i = sign; i < digits.size(); ++i) {
        if (i > sign && (digits.size() - i) % 3 == 0)
            out += thousands;
        out += digits[i];
    }
    return out;
}

std::string fill_names(const std::string& text, const std::map<std::string, std::string>& words) {
    if (words.empty())
        return text;
    std::string out;
    std::size_t from = 0;
    for (auto open = text.find('{'); open != std::string::npos; open = text.find('{', open + 1)) {
        const auto close = text.find('}', open);
        if (close == std::string::npos)
            break;
        const auto found = words.find(text.substr(open + 1, close - open - 1));
        if (found == words.end())
            continue;
        out.append(text, from, open - from);
        out += found->second;
        from = close + 1;
        open = close;
    }
    return out.append(text, from);
}

core::result<std::vector<given_answer>> read_answers(const json& list, const std::string& where) {
    std::vector<given_answer> out;
    // (An empty table of a script's is no list and no object.)
    if (list.is_null() || ((list.is_object() || list.is_array()) && list.empty()))
        return out;
    if (!list.is_array())
        return fail(errc::bad_format, core::tr("dialog.answers_must_list", {where}));
    for (std::size_t i = 0; i < list.size(); ++i) {
        auto one = list[i];
        const std::string number = std::to_string(i + 1);
        if (!one.is_object() || !one.contains("text") || !one["text"].is_string() ||
            one["text"].get<std::string>().empty() ||
            (one.contains("target") && !one["target"].is_string()))
            return fail(errc::bad_format, core::tr("dialog.answer_needs_text", {where, number}));
        for (const auto& [key, value] : one.items())
            if (key != "text" && key != "target" && key != "effects" && key != "actions")
                return fail(errc::bad_format,
                            core::tr("dialog.answer_has_no_key", {where, number, key}));
        given_answer made;
        made.text = one["text"].get<std::string>();
        if (!core::utf8_text(made.text))
            return fail(errc::bad_format, core::tr("dialog.answer_not_utf_8", {where, number}));
        // (Nor is an empty one of its effects or actions a list.)
        for (const char* const key : {"effects", "actions"})
            if (const auto given = one.find(key);
                given != one.end() && given->is_object() && given->empty())
                one.erase(given);
        // (A kind of value a reader does not look for is a fault of the script's, not of ours.)
        try {
            auto does = parse_choice(one, where);
            if (!does)
                return std::unexpected(does.error());
            made.choice = std::move(*does);
        } catch (const json::exception&) {
            return fail(errc::bad_format, core::tr("dialog.answer_needs_text", {where, number}));
        }
        out.push_back(std::move(made));
    }
    return out;
}

int conversation_runner::music() const {
    if (!current_)
        return 0;
    if (current_->music_var.empty())
        return current_->music;
    auto it = variables_->find(current_->music_var);
    return current_->music + (it == variables_->end() ? 0 : static_cast<int>(it->second));
}

std::vector<int> conversation_runner::nodes_used(const conversation& c) {
    std::set<int> nodes;
    for (const auto& [id, st] : c.states) {
        if (st.node >= 0)
            nodes.insert(st.node);
    }
    return {nodes.begin(), nodes.end()};
}

std::vector<variable_use> variable_uses(const conversation& c) {
    using as = variable_use::as;
    std::vector<variable_use> out;
    const auto use = [&](const std::string& name, as kind, std::string where, std::string how,
                         std::string other = {}) {
        if (!name.empty())
            out.push_back({name, kind, std::move(other), std::move(where), std::move(how)});
    };
    const auto conditions = [&](const std::vector<condition>& when, const std::string& where) {
        for (const auto& w : when) {
            if (w.of_text) {
                use(w.variable, as::text, where, core::tr("dialog.condition_compares_text"));
                continue;
            }
            if (!w.other.empty()) {
                use(w.variable, as::number, where,
                    core::tr("dialog.condition_compares_another_variable"));
                use(w.other, as::number, where,
                    core::tr("dialog.condition_compares_another_variable_other"));
                continue;
            }
            use(w.variable, as::number, where, core::tr("dialog.condition_compares_number"));
        }
    };
    const auto effects = [&](const std::vector<effect>& fx, const std::string& where) {
        for (const auto& e : fx)
            switch (e.what) {
            case effect::kind::set_text:
                use(e.variable, as::text, where, core::tr("dialog.effect_sets_text"));
                break;
            case effect::kind::set:
                use(e.variable, as::number, where, core::tr("dialog.effect_sets_number"));
                break;
            case effect::kind::add:
                use(e.variable, as::number, where, core::tr("dialog.effect_adds"));
                break;
            case effect::kind::clamp:
                use(e.variable, as::number, where, core::tr("dialog.effect_clamps"));
                break;
            case effect::kind::copy:
                use(e.variable, as::same_as, where, core::tr("dialog.effect_copies", {e.source}),
                    e.source);
                break;
            }
    };
    for (const auto& r : c.start)
        conditions(r.when, core::tr("dialog.start_rule"));
    for (const auto& r : c.init) {
        conditions(r.when, core::tr("dialog.init_rule"));
        effects(r.effects, core::tr("dialog.init_rule"));
    }
    for (const auto& r : c.on_end) {
        conditions(r.when, core::tr("dialog.on_end_rule"));
        effects(r.effects, core::tr("dialog.on_end_rule"));
    }
    for (const auto& name : c.world_inputs)
        use(name, as::number, "world_inputs", core::tr("dialog.game_fills_number"));
    for (const auto& [node, name] : c.insert_species)
        use(name, as::number, "insert_species", core::tr("dialog.holds_place_species"));
    for (const auto& [name, d] : c.derived) {
        const std::string where = "derived '" + name + "'";
        use(name, as::number, where, core::tr("dialog.computed_number"));
        use(d.of, as::number, where, core::tr("dialog.added_up"));
        for (const auto& more : d.plus)
            use(more, as::number, where, core::tr("dialog.added_up_plus"));
    }
    for (const auto& [id, st] : c.states) {
        const std::string where = "state '" + id + "'";
        for (const auto& b : st.branches)
            conditions(b.when, where);
        effects(st.on_enter, where);
        for (const auto& ch : st.choices)
            effects(ch.effects, where);
        for (const auto& line : st.list) {
            conditions(line.when, where);
            effects(line.choice.effects, where);
        }
        use(st.node_var, as::number, where, core::tr("dialog.node_var_adds_node"));
        use(st.music_var, as::number, where, core::tr("dialog.music_var_adds_tune"));
        use(st.entry_var, as::number, where, core::tr("dialog.entry_var_names_option_highlighted"));
        for (const auto& name : st.figures)
            use(name, as::number, where, core::tr("dialog.figures_sets_into_words_digit"));
    }
    // (An insert shows a text or a number alike; thousands are a number's.)
    for (const auto& [name, from] : c.inserts)
        if (!from.thousands.empty())
            use(from.variable, as::number, "inserts '" + name + "'",
                core::tr("dialog.insert_thousands_number"));
    return out;
}

core::result<std::vector<condition>> read_conditions(const nlohmann::json& list,
                                                     const std::string& where) {
    return parse_conditions(list, where);
}

} // namespace starspeed::games::dialog

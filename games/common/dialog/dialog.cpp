#include "games/common/dialog/dialog.h"

#include "games/common/old_names.h"

#include <algorithm>
#include <cstdio>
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
    return fail(errc::bad_format, "dialog: unknown comparison '" + s + "'");
}

core::result<std::vector<effect>> parse_effects(const json& j, const std::string& where) {
    std::vector<effect> out;
    if (!j.is_array())
        return fail(errc::bad_format, "dialog: " + where + ": 'effects' must be an array");
    for (const auto& e : j) {
        effect fx;
        if (!e.is_object() || !e.contains("var") || !e["var"].is_string())
            return fail(errc::bad_format, "dialog: " + where + ": an effect needs a 'var'");
        fx.variable = e["var"].get<std::string>();
        if (e.contains("set") && e["set"].is_string()) {
            fx.what = effect::kind::set_text, fx.text = e["set"].get<std::string>();
            if (program_number(fx.variable))
                return fail(errc::bad_format, "dialog: " + where + ": '" + fx.variable +
                                                  "' is a variable the program keeps as a whole "
                                                  "number: it cannot be set to a text");
            if (const auto why = text_fault(fx.text); !why.empty())
                return fail(errc::bad_format,
                            "dialog: " + where + ": the text set to '" + fx.variable + "': " + why);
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
            return fail(
                errc::bad_format,
                "dialog: " + where +
                    ": an effect needs an integer 'set' or 'add', a text 'set', or a 'copy' "
                    "variable");
        out.push_back(std::move(fx));
    }
    return out;
}

} // namespace

core::result<graph> parse_graph(const json& doc) {
    graph g;
    if (!doc.is_object() || !doc.contains("nodes") || !doc["nodes"].is_object())
        return fail(errc::bad_format, "dialog: a graph needs a 'nodes' object");
    if (!doc.contains("start") || !doc["start"].is_string())
        return fail(errc::bad_format, "dialog: a graph needs a 'start' node");
    g.start = doc["start"].get<std::string>();

    for (const auto& [id, nj] : doc["nodes"].items()) {
        node n;
        n.id = id;
        if (!nj.is_object() || !nj.contains("text") || !nj["text"].is_string())
            return fail(errc::bad_format, "dialog: node '" + id + "' needs a 'text' string id");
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
                            "dialog: node '" + id + "': 'choices' must be an array");
            for (const auto& cj : nj["choices"]) {
                choice c;
                if (!cj.is_object() || !cj.contains("text") || !cj["text"].is_string())
                    return fail(errc::bad_format,
                                "dialog: a choice in '" + id + "' needs a 'text' string id");
                c.text = cj["text"].get<std::string>();
                c.target = cj.value("target", "");
                if (cj.contains("when")) {
                    if (!cj["when"].is_array())
                        return fail(errc::bad_format,
                                    "dialog: 'when' in '" + id + "' must be an array");
                    for (const auto& wj : cj["when"]) {
                        condition cond;
                        if (!wj.is_object() || !wj.contains("var") || !wj.contains("op") ||
                            !wj.contains("value")) {
                            return fail(errc::bad_format, "dialog: a condition in '" + id +
                                                              "' needs var, op and value");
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
                    auto fx = parse_effects(cj["effects"], "a choice in '" + id + "'");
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
        return fail(errc::bad_format, "dialog: start node '" + g.start + "' does not exist");
    for (const auto& [id, n] : g.nodes) {
        if (!n.next.empty() && !g.find(n.next))
            return fail(errc::bad_format,
                        "dialog: node '" + id + "' continues to missing node '" + n.next + "'");
        for (const auto& c : n.choices) {
            if (!c.target.empty() && !g.find(c.target))
                return fail(errc::bad_format, "dialog: node '" + id +
                                                  "' has a choice leading to missing node '" +
                                                  c.target + "'");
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
            std::fprintf(stderr, "warning: a talk does not set '%s' to its text: %s\n",
                         e.variable.c_str(), why.c_str());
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
        return fail(errc::bad_format, "dialog: " + where + ": 'when' must be an array");
    for (const auto& wj : j) {
        condition c;
        if (!wj.is_object() || !wj.contains("var") || !wj.contains("op") ||
            !(wj.contains("value") || wj.contains("other")))
            return fail(errc::bad_format,
                        "dialog: " + where + ": a condition needs var, op and value (or other)");
        c.variable = wj["var"].get<std::string>();
        auto op = parse_op(wj["op"].get<std::string>());
        if (!op)
            return std::unexpected(op.error());
        c.comparison = *op;
        if (wj.contains("mask"))
            c.mask = wj["mask"].get<std::int64_t>();
        if (wj.contains("other")) {
            if (wj.contains("value") && wj["value"].is_string())
                return fail(errc::bad_format,
                            "dialog: " + where + ": '" + c.variable +
                                "' is compared with 'other' and with a text 'value': 'other' "
                                "compares numbers, and the text would be passed over");
            c.other = wj["other"].get<std::string>();
        } else if (wj["value"].is_string()) {
            // A test of text: equal or not, of the whole text (no mask, no order).
            c.of_text = true;
            c.text = wj["value"].get<std::string>();
            if (c.comparison != condition::op::eq && c.comparison != condition::op::ne)
                return fail(errc::bad_format,
                            "dialog: " + where + ": '" + c.variable +
                                "' is compared with a text, and a text is compared only with == "
                                "or !=");
            if (wj.contains("mask"))
                return fail(errc::bad_format, "dialog: " + where + ": '" + c.variable +
                                                  "' is compared with a text: a mask is for a "
                                                  "number");
            if (const auto why = text_fault(c.text); !why.empty())
                return fail(errc::bad_format, "dialog: " + where + ": the text '" + c.variable +
                                                  "' is compared with: " + why);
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
        return fail(errc::bad_format, "dialog: " + where + " must be an array of strings");
    for (const auto& s : j) {
        if (!s.is_string())
            return fail(errc::bad_format, "dialog: " + where + " must be an array of strings");
        out.push_back(s.get<std::string>());
    }
    return out;
}

bool valid_target(const conversation& c, const std::string& t) {
    return t.empty() || t == "$previous" || t == "$end" || c.find(t);
}

} // namespace

core::result<conversation> parse_conversation(const json& doc) {
    conversation c;
    if (!doc.is_object() || !doc.contains("states") || !doc["states"].is_object())
        return fail(errc::bad_format, "dialog: a conversation needs a 'states' object");
    if (const auto old = old_names::used_in(doc); !old.empty())
        return fail(errc::bad_format, "dialog: '" + old + "' is now '" + old_names::renamed(old) + "'");
    if (!doc.contains("bin") || !doc["bin"].is_string())
        return fail(errc::bad_format, "dialog: a conversation needs a 'bin' file name");
    c.bin = doc["bin"].get<std::string>();
    if (doc.contains("on_end")) {
        if (!doc["on_end"].is_array())
            return fail(errc::bad_format, "dialog: 'on_end' must be an array");
        for (const auto& ej : doc["on_end"]) {
            end_rule r;
            if (ej.contains("when")) {
                auto w = parse_conditions(ej["when"], "an on_end rule");
                if (!w)
                    return std::unexpected(w.error());
                r.when = std::move(*w);
            }
            auto fx = parse_effects(ej.value("effects", json::array()), "an on_end rule");
            if (!fx)
                return std::unexpected(fx.error());
            r.effects = std::move(*fx);
            if (ej.contains("actions")) {
                auto a = parse_strings(ej["actions"], "an on_end rule");
                if (!a)
                    return std::unexpected(a.error());
                r.actions = std::move(*a);
            }
            c.on_end.push_back(std::move(r));
        }
    }
    if (doc.contains("init")) {
        if (!doc["init"].is_array())
            return fail(errc::bad_format, "dialog: 'init' must be an array");
        for (const auto& ij : doc["init"]) {
            init_rule r;
            if (ij.contains("when")) {
                auto w = parse_conditions(ij["when"], "an init rule");
                if (!w)
                    return std::unexpected(w.error());
                r.when = std::move(*w);
            }
            auto fx = parse_effects(ij.value("effects", json::array()), "an init rule");
            if (!fx)
                return std::unexpected(fx.error());
            r.effects = std::move(*fx);
            if (ij.contains("actions")) {
                auto a = parse_strings(ij["actions"], "an init rule's 'actions'");
                if (!a)
                    return std::unexpected(a.error());
                r.actions = std::move(*a);
            }
            c.init.push_back(std::move(r));
        }
    }
    if (doc.contains("insert_species")) {
        if (!doc["insert_species"].is_object())
            return fail(errc::bad_format, "dialog: 'insert_species' must be an object of node numbers to variables");
        for (const auto& [node, var] : doc["insert_species"].items()) {
            if (!var.is_string())
                return fail(errc::bad_format, "dialog: 'insert_species' variables must be strings");
            c.insert_species[std::atoi(node.c_str())] = var.get<std::string>();
        }
    }
    if (doc.contains("world_inputs")) {
        auto w = parse_strings(doc["world_inputs"], "'world_inputs'");
        if (!w)
            return std::unexpected(w.error());
        c.world_inputs = std::move(*w);
    }
    if (doc.contains("derived")) {
        if (!doc["derived"].is_object())
            return fail(errc::bad_format, "dialog: 'derived' must be an object");
        for (const auto& [name, dj] : doc["derived"].items()) {
            if (!dj.is_object() || !dj.contains("of"))
                return fail(errc::bad_format, "dialog: derived '" + name + "' needs 'of'");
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
        return fail(errc::bad_format, "dialog: a conversation needs a non-empty 'start' list");
    for (const auto& rj : doc["start"]) {
        start_rule r;
        if (!rj.is_object() || !rj.contains("state") || !rj["state"].is_string())
            return fail(errc::bad_format, "dialog: a start rule needs a 'state'");
        r.state = rj["state"].get<std::string>();
        if (rj.contains("when")) {
            auto w = parse_conditions(rj["when"], "a start rule");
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
            return fail(errc::bad_format, "dialog: state '" + id + "' must be an object");
        st.ends = sj.value("end", false);
        if (sj.contains("switch")) {
            if (!sj["switch"].is_array())
                return fail(errc::bad_format, "dialog: 'switch' in '" + id + "' must be an array");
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
        if (sj.contains("on_enter")) {
            auto fx = parse_effects(sj["on_enter"], "state '" + id + "'");
            if (!fx)
                return std::unexpected(fx.error());
            st.on_enter = std::move(*fx);
        }
        if (sj.contains("actions")) {
            auto a = parse_strings(sj["actions"], "'actions' in '" + id + "'");
            if (!a)
                return std::unexpected(a.error());
            st.enter_actions = std::move(*a);
        }
        auto parse_choice = [&](const nlohmann::json& cj) -> core::result<conv_choice> {
            conv_choice ch;
            ch.target = cj.value("target", "");
            if (cj.contains("effects")) {
                auto fx = parse_effects(cj["effects"], "a choice in '" + id + "'");
                if (!fx)
                    return std::unexpected(fx.error());
                ch.effects = std::move(*fx);
            }
            if (cj.contains("actions")) {
                auto a = parse_strings(cj["actions"], "'actions' of a choice in '" + id + "'");
                if (!a)
                    return std::unexpected(a.error());
                ch.actions = std::move(*a);
            }
            return ch;
        };
        if (sj.contains("choices")) {
            if (!sj["choices"].is_array())
                return fail(errc::bad_format, "dialog: 'choices' in '" + id + "' must be an array");
            for (const auto& cj : sj["choices"]) {
                auto ch = parse_choice(cj);
                if (!ch)
                    return std::unexpected(ch.error());
                st.choices.push_back(std::move(*ch));
            }
        }
        if (sj.contains("list")) {
            if (!sj["list"].is_array())
                return fail(errc::bad_format, "dialog: 'list' in '" + id + "' must be an array");
            for (const auto& lj : sj["list"]) {
                conv_state::line line;
                if (!lj.is_object() || !lj.contains("text") || !lj["text"].is_number_integer())
                    return fail(errc::bad_format, "dialog: a line of '" + id + "' needs a 'text' number");
                line.text = lj["text"].get<int>();
                if (lj.contains("when")) {
                    auto w = parse_conditions(lj["when"], "state '" + id + "'");
                    if (!w)
                        return std::unexpected(w.error());
                    line.when = std::move(*w);
                }
                auto ch = parse_choice(lj);
                if (!ch)
                    return std::unexpected(ch.error());
                line.choice = std::move(*ch);
                st.list.push_back(std::move(line));
            }
        }
        if (sj.contains("figures")) {
            auto f = parse_strings(sj["figures"], "'figures' in '" + id + "'");
            if (!f)
                return std::unexpected(f.error());
            st.figures = std::move(*f);
        }
        st.entry_var = sj.value("entry_var", "");
        const bool has_node = st.node >= 0;
        if (!st.ends && st.branches.empty() && !has_node)
            return fail(errc::bad_format, "dialog: state '" + id + "' has no node, switch or end");
        if (!st.branches.empty() && (has_node || !st.choices.empty()))
            return fail(errc::bad_format, "dialog: state '" + id + "' mixes a switch with a node");
        c.states[id] = std::move(st);
    }

    for (const auto& r : c.start) {
        if (!c.find(r.state))
            return fail(errc::bad_format,
                        "dialog: a start rule names missing state '" + r.state + "'");
    }
    for (const auto& [id, st] : c.states) {
        for (const auto& b : st.branches) {
            if (b.target.empty() || !valid_target(c, b.target))
                return fail(errc::bad_format, "dialog: state '" + id +
                                                  "' switches to missing state '" + b.target + "'");
        }
        for (const auto& line : st.list)
            if (!valid_target(c, line.choice.target))
                return fail(errc::bad_format, "dialog: state '" + id + "' has a line leading to missing state '" +
                                                  line.choice.target + "'");
        for (const auto& ch : st.choices) {
            if (!valid_target(c, ch.target))
                return fail(errc::bad_format, "dialog: state '" + id +
                                                  "' has a choice leading to missing state '" +
                                                  ch.target + "'");
        }
        if (!st.continue_to.empty() && !valid_target(c, st.continue_to))
            return fail(errc::bad_format, "dialog: state '" + id +
                                              "' continues to missing state '" + st.continue_to +
                                              "'");
    }
    return c;
}

conversation_runner::conversation_runner(const conversation& c,
                                         std::map<std::string, std::int64_t>& variables,
                                         action_fn actions, text_map* texts)
    : conv_(&c), variables_(&variables), texts_(texts ? texts : &own_texts_),
      actions_(std::move(actions)) {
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
        if (!st || st->ends) {
            current_ = nullptr;
            finish();
            return;
        }
        if (st->remember)
            previous_ = st->id;
        for (const auto& e : st->on_enter)
            apply(e, *variables_, texts_);
        run_actions(st->enter_actions);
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
    refresh_derived();
    make_lines();
    return true;
}

void conversation_runner::make_lines() {
    lines_.clear();
    if (!current_)
        return;
    for (std::size_t i = 0; i < current_->list.size(); ++i) {
        const auto& line = current_->list[i];
        const bool ok = std::all_of(line.when.begin(), line.when.end(), [&](const condition& w) {
            return holds(w, *variables_, texts_);
        });
        if (ok && !hides(line.choice))
            lines_.push_back(i);
    }
}

void conversation_runner::hide_actions(std::vector<std::string> prefixes) {
    hidden_ = std::move(prefixes);
    make_lines();
}

bool conversation_runner::hides(const conv_choice& choice) const {
    return std::any_of(choice.actions.begin(), choice.actions.end(), [&](const std::string& a) {
        return std::any_of(hidden_.begin(), hidden_.end(),
                           [&](const std::string& p) { return a.starts_with(p); });
    });
}

const conv_choice* conversation_runner::choice_at(std::size_t n) const {
    if (!current_ || !current_->continue_to.empty())
        return nullptr;
    const std::size_t shown = current_->list.empty() ? 0 : lines_.size();
    if (n >= shown + current_->choices.size())
        return nullptr;
    return n < shown ? &current_->list[lines_[n]].choice : &current_->choices[n - shown];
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
    const conv_choice& ch = n < shown ? current_->list[lines_[n]].choice : current_->choices[n - shown];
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

std::string conversation_runner::filled(std::string prose) const {
    if (!current_)
        return prose;
    std::size_t at = 0;
    for (const auto& name : current_->figures) {
        at = prose.find('[', at);
        if (at == std::string::npos || at + 1 >= prose.size())
            break;
        const auto value = variables_->find(name);
        prose[at + 1] = static_cast<char>('0' + (value == variables_->end() ? 0 : value->second));
        at += 2;
    }
    return prose;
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
                use(w.variable, as::text, where, "a condition compares it with a text");
                continue;
            }
            if (!w.other.empty()) {
                use(w.variable, as::number, where, "a condition compares it with another variable");
                use(w.other, as::number, where,
                    "a condition compares another variable with it ('other')");
                continue;
            }
            use(w.variable, as::number, where, "a condition compares it with a number");
        }
    };
    const auto effects = [&](const std::vector<effect>& fx, const std::string& where) {
        for (const auto& e : fx)
            switch (e.what) {
            case effect::kind::set_text:
                use(e.variable, as::text, where, "an effect sets it to a text");
                break;
            case effect::kind::set:
                use(e.variable, as::number, where, "an effect sets it to a number");
                break;
            case effect::kind::add:
                use(e.variable, as::number, where, "an effect adds to it");
                break;
            case effect::kind::clamp:
                use(e.variable, as::number, where, "an effect clamps it");
                break;
            case effect::kind::copy:
                use(e.variable, as::same_as, where, "an effect copies '" + e.source + "' to it",
                    e.source);
                break;
            }
    };
    for (const auto& r : c.start)
        conditions(r.when, "a start rule");
    for (const auto& r : c.init) {
        conditions(r.when, "an init rule");
        effects(r.effects, "an init rule");
    }
    for (const auto& r : c.on_end) {
        conditions(r.when, "an on_end rule");
        effects(r.effects, "an on_end rule");
    }
    for (const auto& name : c.world_inputs)
        use(name, as::number, "world_inputs", "the game fills it in as a number");
    for (const auto& [node, name] : c.insert_species)
        use(name, as::number, "insert_species", "it holds the place of a species");
    for (const auto& [name, d] : c.derived) {
        const std::string where = "derived '" + name + "'";
        use(name, as::number, where, "it is computed as a number");
        use(d.of, as::number, where, "it is added up ('of')");
        for (const auto& more : d.plus)
            use(more, as::number, where, "it is added up ('plus')");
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
        use(st.node_var, as::number, where, "'node_var' adds it to the node");
        use(st.music_var, as::number, where, "'music_var' adds it to the tune");
        use(st.entry_var, as::number, where, "'entry_var' names the option highlighted first");
        for (const auto& name : st.figures)
            use(name, as::number, where, "'figures' sets it into the words as a digit");
    }
    return out;
}

core::result<std::vector<condition>> read_conditions(const nlohmann::json& list,
                                                     const std::string& where) {
    return parse_conditions(list, where);
}

} // namespace starspeed::games::dialog

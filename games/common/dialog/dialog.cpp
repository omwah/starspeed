#include "games/common/dialog/dialog.h"

#include <set>

namespace starspeed::games::dialog {

using core::errc;
using core::fail;
using nlohmann::json;

namespace {

core::result<condition::op> parse_op(const std::string& s) {
    if (s == "==") return condition::op::eq;
    if (s == "!=") return condition::op::ne;
    if (s == "<") return condition::op::lt;
    if (s == "<=") return condition::op::le;
    if (s == ">") return condition::op::gt;
    if (s == ">=") return condition::op::ge;
    return fail(errc::bad_format, "dialog: unknown comparison '" + s + "'");
}

core::result<std::vector<effect>> parse_effects(const json& j, const std::string& where) {
    std::vector<effect> out;
    if (!j.is_array()) return fail(errc::bad_format, "dialog: " + where + ": 'effects' must be an array");
    for (const auto& e : j) {
        effect fx;
        if (!e.is_object() || !e.contains("var") || !e["var"].is_string()) return fail(errc::bad_format, "dialog: " + where + ": an effect needs a 'var'");
        fx.variable = e["var"].get<std::string>();
        if (e.contains("set") && e["set"].is_number_integer()) fx.what = effect::kind::set, fx.value = e["set"].get<std::int64_t>();
        else if (e.contains("add") && e["add"].is_number_integer()) fx.what = effect::kind::add, fx.value = e["add"].get<std::int64_t>();
        else return fail(errc::bad_format, "dialog: " + where + ": an effect needs an integer 'set' or 'add'");
        out.push_back(std::move(fx));
    }
    return out;
}

}  // namespace

core::result<graph> parse_graph(const json& doc) {
    graph g;
    if (!doc.is_object() || !doc.contains("nodes") || !doc["nodes"].is_object()) return fail(errc::bad_format, "dialog: a graph needs a 'nodes' object");
    if (!doc.contains("start") || !doc["start"].is_string()) return fail(errc::bad_format, "dialog: a graph needs a 'start' node");
    g.start = doc["start"].get<std::string>();

    for (const auto& [id, nj] : doc["nodes"].items()) {
        node n;
        n.id = id;
        if (!nj.is_object() || !nj.contains("text") || !nj["text"].is_string()) return fail(errc::bad_format, "dialog: node '" + id + "' needs a 'text' string id");
        n.text = nj["text"].get<std::string>();
        n.next = nj.value("next", "");
        if (nj.contains("on_enter")) {
            auto fx = parse_effects(nj["on_enter"], "node '" + id + "'");
            if (!fx) return std::unexpected(fx.error());
            n.on_enter = std::move(*fx);
        }
        if (nj.contains("choices")) {
            if (!nj["choices"].is_array()) return fail(errc::bad_format, "dialog: node '" + id + "': 'choices' must be an array");
            for (const auto& cj : nj["choices"]) {
                choice c;
                if (!cj.is_object() || !cj.contains("text") || !cj["text"].is_string()) return fail(errc::bad_format, "dialog: a choice in '" + id + "' needs a 'text' string id");
                c.text = cj["text"].get<std::string>();
                c.target = cj.value("target", "");
                if (cj.contains("when")) {
                    if (!cj["when"].is_array()) return fail(errc::bad_format, "dialog: 'when' in '" + id + "' must be an array");
                    for (const auto& wj : cj["when"]) {
                        condition cond;
                        if (!wj.is_object() || !wj.contains("var") || !wj.contains("op") || !wj.contains("value")) {
                            return fail(errc::bad_format, "dialog: a condition in '" + id + "' needs var, op and value");
                        }
                        cond.variable = wj["var"].get<std::string>();
                        auto op = parse_op(wj["op"].get<std::string>());
                        if (!op) return std::unexpected(op.error());
                        cond.comparison = *op;
                        cond.value = wj["value"].get<std::int64_t>();
                        c.when.push_back(std::move(cond));
                    }
                }
                if (cj.contains("effects")) {
                    auto fx = parse_effects(cj["effects"], "a choice in '" + id + "'");
                    if (!fx) return std::unexpected(fx.error());
                    c.effects = std::move(*fx);
                }
                n.choices.push_back(std::move(c));
            }
        }
        g.nodes[id] = std::move(n);
    }

    // Every reference must lead somewhere.
    if (!g.find(g.start)) return fail(errc::bad_format, "dialog: start node '" + g.start + "' does not exist");
    for (const auto& [id, n] : g.nodes) {
        if (!n.next.empty() && !g.find(n.next)) return fail(errc::bad_format, "dialog: node '" + id + "' continues to missing node '" + n.next + "'");
        for (const auto& c : n.choices) {
            if (!c.target.empty() && !g.find(c.target)) return fail(errc::bad_format, "dialog: node '" + id + "' has a choice leading to missing node '" + c.target + "'");
        }
    }
    return g;
}

bool holds(const condition& c, const std::map<std::string, std::int64_t>& vars) {
    auto it = vars.find(c.variable);
    const std::int64_t v = it == vars.end() ? 0 : it->second;
    switch (c.comparison) {
    case condition::op::eq: return v == c.value;
    case condition::op::ne: return v != c.value;
    case condition::op::lt: return v < c.value;
    case condition::op::le: return v <= c.value;
    case condition::op::gt: return v > c.value;
    case condition::op::ge: return v >= c.value;
    }
    return false;
}

void apply(const effect& e, std::map<std::string, std::int64_t>& vars) {
    if (e.what == effect::kind::set) vars[e.variable] = e.value;
    else vars[e.variable] += e.value;
}

runner::runner(const graph& g, std::map<std::string, std::int64_t>& variables) : graph_(&g), variables_(&variables) { enter(g.start); }

void runner::enter(const std::string& id) {
    current_ = id.empty() ? nullptr : graph_->find(id);
    if (current_) {
        for (const auto& e : current_->on_enter) apply(e, *variables_);
    }
}

std::vector<std::size_t> runner::offered() const {
    std::vector<std::size_t> out;
    if (!current_) return out;
    for (std::size_t i = 0; i < current_->choices.size(); ++i) {
        const auto& c = current_->choices[i];
        bool ok = true;
        for (const auto& w : c.when) ok = ok && holds(w, *variables_);
        if (ok) out.push_back(i);
    }
    return out;
}

bool runner::choose(std::size_t n) {
    const auto list = offered();
    if (n >= list.size()) return false;
    const choice& c = current_->choices[list[n]];
    for (const auto& e : c.effects) apply(e, *variables_);
    enter(c.target);
    return true;
}

void runner::advance() {
    if (!current_ || !current_->choices.empty()) return;
    enter(current_->next);
}

std::vector<std::string> runner::string_ids(const graph& g) {
    std::set<std::string> ids;
    for (const auto& [id, n] : g.nodes) {
        ids.insert(n.text);
        for (const auto& c : n.choices) ids.insert(c.text);
    }
    return {ids.begin(), ids.end()};
}

}  // namespace starspeed::games::dialog

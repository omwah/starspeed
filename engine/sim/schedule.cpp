#include "sim/schedule.h"

#include <stdexcept>

namespace starspeed::sim {

std::size_t schedule::index_of(std::string_view name) const {
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        if (systems_[i].name == name)
            return i;
    }
    throw std::invalid_argument("schedule: unknown system '" + std::string(name) + "'");
}

void schedule::check_new(const std::string& name) const {
    if (contains(name))
        throw std::invalid_argument("schedule: duplicate system '" + name + "'");
}

bool schedule::contains(std::string_view name) const {
    for (const auto& s : systems_) {
        if (s.name == name)
            return true;
    }
    return false;
}

void schedule::add(std::string name, system_fn fn) {
    check_new(name);
    systems_.push_back({std::move(name), std::move(fn)});
}

void schedule::insert_before(std::string_view anchor, std::string name, system_fn fn) {
    check_new(name);
    const auto at = index_of(anchor);
    systems_.insert(systems_.begin() + static_cast<std::ptrdiff_t>(at),
                    entry{std::move(name), std::move(fn)});
}

void schedule::insert_after(std::string_view anchor, std::string name, system_fn fn) {
    check_new(name);
    const auto at = index_of(anchor) + 1;
    systems_.insert(systems_.begin() + static_cast<std::ptrdiff_t>(at),
                    entry{std::move(name), std::move(fn)});
}

void schedule::replace(std::string_view name, system_fn fn) {
    systems_[index_of(name)].fn = std::move(fn);
}

void schedule::wrap(std::string_view name, std::function<system_fn(system_fn)> wrapper) {
    auto& e = systems_[index_of(name)];
    e.fn = wrapper(std::move(e.fn));
}

void schedule::remove(std::string_view name) {
    systems_.erase(systems_.begin() + static_cast<std::ptrdiff_t>(index_of(name)));
}

std::vector<std::string> schedule::names() const {
    std::vector<std::string> out;
    for (const auto& s : systems_)
        out.push_back(s.name);
    return out;
}

void schedule::run(world& w) const {
    // Index loop: a system may legitimately add systems for later ticks.
    for (std::size_t i = 0; i < systems_.size(); ++i)
        systems_[i].fn(w);
}

} // namespace starspeed::sim

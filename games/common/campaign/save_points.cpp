#include "games/common/hooks/save_points.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

namespace starspeed::games::hooks {

namespace {

/// Whether a name is plain: 1 to 32 of lower-case letters, digits and '_'.
bool plain(const std::string& name) {
    return !name.empty() && name.size() <= save_points::longest_name &&
           std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
           });
}

/// A name that is a string and plain, or the refusal naming the place.
std::string name_at(const nlohmann::json& value, const std::string& where) {
    if (!value.is_string() || !plain(value.get<std::string>()))
        throw std::runtime_error(where + " must be a plain name (1 to 32 of a-z, 0-9, _)");
    return value.get<std::string>();
}

} // namespace

/// Whether the screen is one of the checkpoints.
bool save_points::is_checkpoint(std::string_view screen) const {
    return std::ranges::find(checkpoints, screen) != checkpoints.end();
}

/// Where a save made on the screen resumes (empty where it may not be made).
std::string save_points::resume_for(std::string_view screen) const {
    if (!declared)
        return {};
    if (is_checkpoint(screen))
        return std::string(screen);
    if (const auto page = inside.find(std::string(screen)); page != inside.end())
        return page->second;
    return {};
}

/// Whether saving is allowed on the screen.
bool save_points::allows(std::string_view screen) const {
    return !declared || is_checkpoint(screen) || inside.contains(std::string(screen));
}

/// Reads the file.
void read_save_points(const nlohmann::json& file, save_points& out) {
    if (!file.is_object())
        throw std::runtime_error("it must be an object");
    for (const auto& [key, value] : file.items())
        if (key != "checkpoints" && key != "inside" && key != "refusal")
            throw std::runtime_error("there is nothing called \"" + key +
                                     "\" (it has \"checkpoints\", "
                                     "\"inside\" and \"refusal\")");
    if (!file.contains("checkpoints") || !file.at("checkpoints").is_array() ||
        file.at("checkpoints").empty() || file.at("checkpoints").size() > save_points::most_names)
        throw std::runtime_error("\"checkpoints\" must be a list of 1 to " +
                                 std::to_string(save_points::most_names) + " names of screens");
    save_points read;
    read.declared = true;
    for (std::size_t i = 0; i < file.at("checkpoints").size(); ++i) {
        auto name =
            name_at(file.at("checkpoints")[i], "\"checkpoints\", entry " + std::to_string(i + 1));
        if (read.is_checkpoint(name))
            throw std::runtime_error("\"checkpoints\" names \"" + name + "\" twice");
        read.checkpoints.push_back(std::move(name));
    }
    if (file.contains("inside")) {
        const auto& inside = file.at("inside");
        if (!inside.is_object() || inside.size() > save_points::most_names)
            throw std::runtime_error("\"inside\" must be an object of at most " +
                                     std::to_string(save_points::most_names) + " pages");
        for (const auto& [page, checkpoint] : inside.items()) {
            if (!plain(page))
                throw std::runtime_error("\"inside\": \"" + page + "\" is not a plain name");
            if (read.is_checkpoint(page))
                throw std::runtime_error("\"inside\": \"" + page + "\" is a checkpoint itself");
            auto target = name_at(checkpoint, "\"inside\"." + page);
            if (!read.is_checkpoint(target))
                throw std::runtime_error("\"inside\": \"" + page + "\" is inside \"" + target +
                                         "\", which is not one of the checkpoints");
            read.inside[page] = std::move(target);
        }
    }
    if (file.contains("refusal")) {
        const auto& said = file.at("refusal");
        if (!said.is_string() || said.get<std::string>().empty() ||
            said.get<std::string>().size() > save_points::longest_refusal ||
            !std::ranges::all_of(said.get<std::string>(),
                                 [](char c) { return c >= 0x20 && c < 0x7F; }))
            throw std::runtime_error("\"refusal\" must be 1 to " +
                                     std::to_string(save_points::longest_refusal) +
                                     " printable ASCII letters");
        read.refusal = said.get<std::string>();
    }
    out = std::move(read);
}

} // namespace starspeed::games::hooks

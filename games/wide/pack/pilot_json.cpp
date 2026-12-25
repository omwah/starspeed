#include "games/wide/pack/pilot_json.h"

#include "wide/formats/png_read.h"

#include <algorithm>
#include <initializer_list>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>

namespace starspeed::games::pack {

namespace {

using json = nlohmann::json;

constexpr std::size_t most_suits = 4, most_schemes = 8, most_names = 200, most_letters = 40;

struct fault {
    std::string why;
};

void need(bool holds, const std::string& why) {
    if (!holds)
        throw fault{why};
}

std::string words(const json& of, const char* key, const std::string& where) {
    need(of.contains(key) && of.at(key).is_string(), where + "'" + key + "' must be a text");
    auto text = of.at(key).get<std::string>();
    need(!text.empty() && text.size() <= most_letters,
         where + "'" + key + "' must be 1 to " + std::to_string(most_letters) + " bytes");
    return text;
}

void only(const json& of, std::initializer_list<std::string_view> keys, const std::string& where) {
    need(of.is_object(), where + "must be an object");
    for (const auto& [key, value] : of.items())
        need(std::ranges::find(keys, std::string_view(key)) != keys.end(),
             where + "there is no '" + key + "'");
}

const json& list(const json& of, const char* key, std::size_t most, const std::string& where) {
    need(of.contains(key) && of.at(key).is_array() && !of.at(key).empty() &&
             of.at(key).size() <= most,
         where + "'" + key + "' must be a list of 1 to " + std::to_string(most));
    return of.at(key);
}

std::shared_ptr<const content::image> picture(const std::string& name, const vfs::vfs& files,
                                              const std::string& where) {
    const std::string at = "pictures/" + name + ".png";
    need(name.find_first_of("/\\.") == std::string::npos && files.exists(at),
         where + "there is no picture '" + name + "' (" + at + ")");
    const auto bytes = files.read(at);
    need(bytes.has_value(), where + at + " cannot be read");
    auto image = formats::decode_png(*bytes);
    need(image.has_value() && image->pal.has_value() &&
             image->format == content::pixel_format::indexed8,
         where + at + " must be a palette picture");
    return std::make_shared<const content::image>(std::move(*image));
}

screens::pilot_suit read_suit(const json& given, const pilot_sprites& sprites) {
    only(given, {"id", "name", "costume", "ramps", "schemes"}, "a suit: ");
    screens::pilot_suit suit;
    suit.id = words(given, "id", "a suit: ");
    const std::string where = "suit '" + suit.id + "': ";
    suit.name = words(given, "name", where);
    suit.costume = words(given, "costume", where);
    auto sheet = sprites(suit.costume);
    need(sheet.has_value(), where + (sheet ? std::string() : sheet.error().message));
    suit.sheet = std::move(*sheet);
    need(suit.sheet->tag_index(screens::pilot_standing_tag) >= 0,
         where + "its costume '" + suit.costume + "' has no tag '" +
             std::string(screens::pilot_standing_tag) + "'");
    need(suit.sheet->palette.has_value(),
         where + "its costume '" + suit.costume + "' carries no colours");
    need(given.contains("ramps") && given.at("ramps").is_object() && !given.at("ramps").empty(),
         where + "'ramps' must name at least one run of palette entries");
    for (const auto& [id, run] : given.at("ramps").items()) {
        need(run.is_array() && run.size() == 2 && run[0].is_number_integer() &&
                 run[1].is_number_integer() && run[0].get<long long>() >= 1 &&
                 run[0].get<long long>() <= 255 && run[1].get<long long>() >= 1 &&
                 run[1].get<long long>() <= 256 - run[0].get<long long>(),
             where + "ramp '" + id + "' must be [first, count] within entries 1 to 255");
        suit.ramps.push_back({id, run[0].get<int>(), run[1].get<int>()});
    }
    std::set<std::string> ids;
    for (const auto& offered : list(given, "schemes", most_schemes, where)) {
        only(offered, {"id", "name", "colours"}, where + "a scheme: ");
        screens::pilot_scheme scheme;
        scheme.id = words(offered, "id", where);
        need(ids.insert(scheme.id).second, where + "the scheme '" + scheme.id + "' is there twice");
        scheme.name = words(offered, "name", where);
        need(offered.contains("colours") && offered.at("colours").is_object(),
             where + "'colours' must be an object of ramps");
        for (const auto& [ramp, value] : offered.at("colours").items()) {
            const auto run =
                std::ranges::find_if(suit.ramps, [&](const auto& r) { return r.id == ramp; });
            need(run != suit.ramps.end(), where + "there is no ramp '" + ramp + "'");
            need(value.is_array() && value.size() == static_cast<std::size_t>(run->count) &&
                     std::ranges::all_of(value,
                                         [](const json& n) {
                                             return n.is_number_integer() &&
                                                    n.get<long long>() >= 1 &&
                                                    n.get<long long>() <= 255;
                                         }),
                 where + "ramp '" + ramp + "' takes " + std::to_string(run->count) +
                     " palette entries from 1 to 255");
            scheme.colours[ramp] = value.get<std::vector<std::uint8_t>>();
        }
        suit.schemes.push_back(std::move(scheme));
    }
    return suit;
}

} // namespace

core::result<screens::pilot_page> read_pilot_page(const std::string& text, std::string_view path,
                                                  const vfs::vfs& files,
                                                  const pilot_sprites& sprites) {
    screens::pilot_page page;
    try {
        const auto file = json::parse(text);
        only(file, {"background", "words", "name_length", "names", "suits"}, "");
        if (file.contains("background"))
            page.background = picture(words(file, "background", ""), files, "");
        need(file.contains("words"), "'words' is missing");
        const auto& said = file.at("words");
        only(said, {"title", "suit", "colours", "name", "another", "begin", "back"}, "words: ");
        page.words = {words(said, "title", "words: "),   words(said, "suit", "words: "),
                      words(said, "colours", "words: "), words(said, "name", "words: "),
                      words(said, "another", "words: "), words(said, "begin", "words: "),
                      words(said, "back", "words: ")};
        if (file.contains("name_length")) {
            const auto& n = file.at("name_length");
            need(n.is_number_integer() &&
                     n.get<long long>() >= screens::shortest_pilot_name_limit &&
                     n.get<long long>() <= screens::longest_pilot_name,
                 "'name_length' must be a whole number from " +
                     std::to_string(screens::shortest_pilot_name_limit) + " to " +
                     std::to_string(screens::longest_pilot_name));
            page.name_length = n.get<int>();
        }
        for (const auto& name : list(file, "names", most_names, "")) {
            need(name.is_string(), "'names' must hold texts");
            const auto suggested = name.get<std::string>();
            need(!suggested.empty() &&
                     suggested.size() <= static_cast<std::size_t>(page.name_length) &&
                     screens::shown_pilot_name(suggested) == suggested,
                 "the name '" + suggested + "' must be 1 to " + std::to_string(page.name_length) +
                     " printable ASCII letters");
            page.names.push_back(suggested);
        }
        std::set<std::string> ids;
        for (const auto& given : list(file, "suits", most_suits, "")) {
            auto suit = read_suit(given, sprites);
            need(ids.insert(suit.id).second, "the suit '" + suit.id + "' is there twice");
            page.suits.push_back(std::move(suit));
        }
    } catch (const fault& f) {
        return core::fail(core::errc::invalid, std::string(path) + ": " + f.why);
    } catch (const json::exception& e) {
        return core::fail(core::errc::invalid, std::string(path) + ": " + e.what());
    }
    return page;
}

} // namespace starspeed::games::pack

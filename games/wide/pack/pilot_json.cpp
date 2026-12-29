#include "games/wide/pack/pilot_json.h"

#include "core/json_fault.h"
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

/// An example of what a key of pilot.json that takes a text may say, for a wrong one to be told by.
std::string example_of(std::string_view key) {
    const std::string_view value = key == "id"            ? "flight"
                                   : key == "costume"     ? "pilot_1"
                                   : key == "background"  ? "pilot_room"
                                   : key == "title"       ? "Select your character"
                                   : key == "looks_title" ? "Change your suit"
                                   : key == "looks_done"  ? "Done"
                                                          : "Begin";
    return "\"" + std::string(key) + "\": \"" + std::string(value) + "\"";
}

std::string words(const json& of, const char* key, const std::string& where) {
    const std::string wanted = " Give it a text of 1 to " + std::to_string(most_letters) +
                               " bytes, for example " + example_of(key) + ".";
    need(of.contains(key) && of.at(key).is_string(),
         where + "'" + key + "' is missing or is not a text." + wanted);
    auto text = of.at(key).get<std::string>();
    need(!text.empty() && text.size() <= most_letters,
         where + "'" + key + "' is empty or too long." + wanted);
    return text;
}

void only(const json& of, std::initializer_list<std::string_view> keys, const std::string& where) {
    std::string known;
    for (const auto key : keys)
        known += (known.empty() ? "'" : ", '") + std::string(key) + "'";
    need(of.is_object(),
         where + "This must be an object, written { ... }, whose keys are " + known + ".");
    for (const auto& [key, value] : of.items())
        need(std::ranges::find(keys, std::string_view(key)) != keys.end(),
             where + "There is no key '" + key + "' here. The keys are " + known + ".");
}

const json& list(const json& of, const char* key, std::size_t most, const std::string& where) {
    const std::string_view example =
        std::string_view(key) == "names"   ? "\"names\": [\"Ada\", \"Marrow\"]"
        : std::string_view(key) == "suits" ? "\"suits\": [{\"id\": \"flight\", ...}]"
                                           : "\"schemes\": [{\"id\": \"blue\", ...}]";
    need(of.contains(key) && of.at(key).is_array() && !of.at(key).empty() &&
             of.at(key).size() <= most,
         where + "'" + key + "' must be a list of 1 to " + std::to_string(most) +
             " entries, for example " + std::string(example) + ".");
    return of.at(key);
}

std::shared_ptr<const content::image> picture(const std::string& name, const vfs::vfs& files,
                                              const std::string& where) {
    const std::string at = "pictures/" + name + ".png";
    need(name.find_first_of("/\\.") == std::string::npos,
         where + "'" + name +
             "' is not a picture's name. Give the name of a file of pictures/ without the folder "
             "and without '.png', for example \"pilot_room\" for pictures/pilot_room.png.");
    need(files.exists(at), where + "There is no picture '" + name + "'. Add the file " + at +
                               " to the pack, or give the name of a picture it has.");
    const auto bytes = files.read(at);
    need(bytes.has_value(), where + "The picture " + at +
                                " cannot be read. Check that the file is whole and may be read.");
    auto image = formats::decode_png(*bytes);
    need(image.has_value() && image->pal.has_value() &&
             image->format == content::pixel_format::indexed8,
         where + at +
             " is not a palette picture. Save it as a PNG with a palette of up to 256 colours "
             "(indexed colour).");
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
    need(sheet.has_value(),
         where + "The costume '" + suit.costume +
             "' cannot be used: " + (sheet ? std::string() : sheet.error().message) +
             ". Give the name of a sprite of sprites/, for example \"costume\": \"pilot_1\".");
    suit.sheet = std::move(*sheet);
    need(suit.sheet->tag_index(screens::pilot_standing_tag) >= 0,
         where + "The costume '" + suit.costume + "' has no tag '" +
             std::string(screens::pilot_standing_tag) +
             "', which the page shows the pilot standing by. Add a tag of that name to the "
             "sprite.");
    need(suit.sheet->palette.has_value(),
         where + "The costume '" + suit.costume +
             "' has no palette for the schemes to change. Make its sprite from a palette picture; "
             "or, "
             "of a sprite in full colour, give it a 'dye_mask', a palette picture of the sheet's "
             "size that says which entry each pixel of the cloth is, for example \"dye_mask\": "
             "\"pilot_1_dyes.png\".");
    need(given.contains("ramps") && given.at("ramps").is_object() && !given.at("ramps").empty(),
         where + "'ramps' must be an object that names at least one run of palette entries, for "
                 "example \"ramps\": {\"cloth\": [144, 16]}.");
    for (const auto& [id, run] : given.at("ramps").items()) {
        need(run.is_array() && run.size() == 2 && run[0].is_number_integer() &&
                 run[1].is_number_integer() && run[0].get<long long>() >= 1 &&
                 run[0].get<long long>() <= 255 && run[1].get<long long>() >= 1 &&
                 run[1].get<long long>() <= 256 - run[0].get<long long>(),
             where + "The ramp '" + id +
                 "' must be [first, count], two whole numbers that stay within the palette entries "
                 "1 to 255, for example [144, 16].");
        suit.ramps.push_back({id, run[0].get<int>(), run[1].get<int>()});
    }
    std::set<std::string> ids;
    for (const auto& offered : list(given, "schemes", most_schemes, where)) {
        only(offered, {"id", "name", "colours"}, where + "a scheme: ");
        screens::pilot_scheme scheme;
        scheme.id = words(offered, "id", where);
        need(ids.insert(scheme.id).second,
             where + "The scheme id '" + scheme.id +
                 "' is used twice. Give each scheme of a suit its own id.");
        scheme.name = words(offered, "name", where);
        need(offered.contains("colours") && offered.at("colours").is_object(),
             where + "'colours' must be an object that gives palette entries for ramps of the "
                     "suit, for example \"colours\": {\"cloth\": [17, 18, 19]}.");
        for (const auto& [ramp, value] : offered.at("colours").items()) {
            const auto run =
                std::ranges::find_if(suit.ramps, [&](const auto& r) { return r.id == ramp; });
            need(run != suit.ramps.end(),
                 where + "The suit has no ramp '" + ramp +
                     "'. A scheme's 'colours' may name only the ramps of the suit's 'ramps'.");
            need(value.is_array() && value.size() == static_cast<std::size_t>(run->count) &&
                     std::ranges::all_of(value,
                                         [](const json& n) {
                                             return n.is_number_integer() &&
                                                    n.get<long long>() >= 1 &&
                                                    n.get<long long>() <= 255;
                                         }),
                 where + "The ramp '" + ramp + "' needs a list of exactly " +
                     std::to_string(run->count) +
                     " palette entries, each a whole number from 1 to 255.");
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
        const auto file = json::parse(text, nullptr, false);
        need(!file.is_discarded(),
             "This is not JSON" + core::json_fault_note(text) +
                 ". The file must be one JSON object, for example {\"words\": {...}, \"names\": "
                 "[\"Ada\"], \"suits\": [...]}.");
        only(file, {"background", "words", "name_length", "names", "suits"}, "");
        if (file.contains("background"))
            page.background = picture(words(file, "background", ""), files, "");
        need(file.contains("words"),
             "'words' is missing. It gives what the page says, for example \"words\": {\"title\": "
             "\"Select your character\", \"suit\": \"Suit\", ...}.");
        const auto& said = file.at("words");
        only(said,
             {"title", "suit", "colours", "name", "another", "begin", "back", "looks_title",
              "looks_done"},
             "words: ");
        page.words = {words(said, "title", "words: "),
                      words(said, "suit", "words: "),
                      words(said, "colours", "words: "),
                      words(said, "name", "words: "),
                      words(said, "another", "words: "),
                      words(said, "begin", "words: "),
                      words(said, "back", "words: "),
                      {},
                      {}};
        if (said.contains("looks_title"))
            page.words.looks_title = words(said, "looks_title", "words: ");
        if (said.contains("looks_done"))
            page.words.looks_done = words(said, "looks_done", "words: ");
        if (file.contains("name_length")) {
            const auto& n = file.at("name_length");
            need(n.is_number_integer() &&
                     n.get<long long>() >= screens::shortest_pilot_name_limit &&
                     n.get<long long>() <= screens::longest_pilot_name,
                 "'name_length' must be a whole number from " +
                     std::to_string(screens::shortest_pilot_name_limit) + " to " +
                     std::to_string(screens::longest_pilot_name) +
                     ", for example \"name_length\": " +
                     std::to_string(screens::longest_pilot_name) + ".");
            page.name_length = n.get<int>();
        }
        for (const auto& name : list(file, "names", most_names, "")) {
            need(name.is_string(),
                 "'names' holds something that is not a text. Write each name in quotes, for "
                 "example \"names\": [\"Ada\", \"Marrow\"].");
            const auto suggested = name.get<std::string>();
            need(!suggested.empty() &&
                     suggested.size() <= static_cast<std::size_t>(page.name_length) &&
                     screens::shown_pilot_name(suggested) == suggested,
                 "The name '" + suggested + "' cannot be used. A name is 1 to " +
                     std::to_string(page.name_length) +
                     " printable ASCII letters, for example \"Ada\".");
            page.names.push_back(suggested);
        }
        std::set<std::string> ids;
        for (const auto& given : list(file, "suits", most_suits, "")) {
            auto suit = read_suit(given, sprites);
            need(ids.insert(suit.id).second,
                 "The suit id '" + suit.id + "' is used twice. Give each suit its own id.");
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

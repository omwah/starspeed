#include "games/wide/pack/pilot_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"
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
    const std::string value = key == "id"            ? "flight"
                              : key == "costume"     ? "pilot_1"
                              : key == "background"  ? "pilot_room"
                              : key == "title"       ? core::tr("pilot_json.select_your_character")
                              : key == "looks_title" ? core::tr("pilot_json.change_your_suit")
                              : key == "looks_done"  ? "Done"
                                                     : "Begin";
    return "\"" + std::string(key) + "\": \"" + value + "\"";
}

std::string words(const json& of, const char* key, const std::string& where) {
    const std::string wanted =
        core::tr("pilot_json.give_text_1_bytes", {std::to_string(most_letters), example_of(key)});
    need(of.contains(key) && of.at(key).is_string(),
         core::tr("pilot_json.missing_not_text", {where, key, wanted}));
    auto text = of.at(key).get<std::string>();
    need(!text.empty() && text.size() <= most_letters,
         core::tr("pilot_json.empty_too_long", {where, key, wanted}));
    return text;
}

void only(const json& of, std::initializer_list<std::string_view> keys, const std::string& where) {
    std::string known;
    for (const auto key : keys)
        known += (known.empty() ? "'" : ", '") + std::string(key) + "'";
    need(of.is_object(), core::tr("pilot_json.must_object_written_whose_keys", {where, known}));
    for (const auto& [key, value] : of.items())
        need(std::ranges::find(keys, std::string_view(key)) != keys.end(),
             core::tr("pilot_json.there_no_key_here_keys", {where, key, known}));
}

const json& list(const json& of, const char* key, std::size_t most, std::string_view where) {
    const std::string_view example =
        std::string_view(key) == "names"   ? "\"names\": [\"Ada\", \"Marrow\"]"
        : std::string_view(key) == "suits" ? "\"suits\": [{\"id\": \"flight\", ...}]"
                                           : "\"schemes\": [{\"id\": \"blue\", ...}]";
    need(of.contains(key) && of.at(key).is_array() && !of.at(key).empty() &&
             of.at(key).size() <= most,
         core::tr("pilot_json.must_list_1_entries",
                  {std::string(where), key, std::to_string(most), std::string(example)}));
    return of.at(key);
}

std::shared_ptr<const content::image> picture(const std::string& name, const vfs::vfs& files,
                                              const std::string& where) {
    const std::string at = "pictures/" + name + ".png";
    need(name.find_first_of("/\\.") == std::string::npos,
         core::tr("pilot_json.not_pictures_name_give_name", {where, name}));
    need(files.exists(at), core::tr("pilot_json.there_no_picture_add_file", {where, name, at}));
    const auto bytes = files.read(at);
    need(bytes.has_value(), core::tr("pilot_json.picture_cannot_read_check_file", {where, at}));
    auto image = formats::decode_png(*bytes);
    need(image.has_value() &&
             (image->pal.has_value() || image->format == content::pixel_format::rgba8),
         core::tr("pilot_json.picture_has_no_colours", {where, at}));
    return std::make_shared<const content::image>(std::move(*image));
}

/// The colour `value` of a cloth: red, green and blue, or a name (a number is no colour here, as a
/// cloth has no palette).
content::rgb cloth_colour(const json& value, const std::string& where, const std::string& ramp,
                          const ui::colour_names* names) {
    need(value.is_array() || value.is_string(),
         core::tr("pilot_json.cloth_colour_must", {where, ramp}));
    std::string why;
    const auto read = sequence::colour_of(value, ramp, 0, names, why);
    need(read.has_value(),
         value.is_array() ? core::tr("pilot_json.cloth_colour_must", {where, ramp}) : where + why);
    return ui::rgb_of_own(*read);
}

/// The ramp `id` of a suit that is a cloth its costume's mask shows in a colour.
screens::pilot_ramp read_cloth(const json& given, const std::string& where, const std::string& id,
                               const ui::colour_names* names) {
    need(given.size() == 2 && given.contains("mask") && given.contains("colours") &&
             given.at("colours").is_array() && !given.at("colours").empty(),
         core::tr("pilot_json.cloth_must_mask_colours", {where, id}));
    screens::pilot_ramp ramp{id};
    ramp.mask = cloth_colour(given.at("mask"), where, id, names);
    need(*ramp.mask != content::rgb{}, core::tr("pilot_json.cloth_mask_black", {where, id}));
    for (const auto& one : given.at("colours"))
        ramp.drawn.push_back(cloth_colour(one, where, id, names));
    return ramp;
}

screens::pilot_suit read_suit(const json& given, const pilot_sprites& sprites,
                              const ui::colour_names* names) {
    only(given, {"id", "name", "costume", "ramps", "schemes"}, "a suit: ");
    screens::pilot_suit suit;
    suit.id = words(given, "id", "a suit: ");
    const std::string where = "suit '" + suit.id + "': ";
    suit.name = words(given, "name", where);
    suit.costume = words(given, "costume", where);
    auto sheet = sprites(suit.costume);
    need(sheet.has_value(),
         core::tr("pilot_json.costume_cannot_used_give_name",
                  {where, suit.costume, (sheet ? std::string() : sheet.error().message)}));
    suit.sheet = std::move(*sheet);
    need(suit.sheet->tag_index(screens::pilot_standing_tag) >= 0,
         core::tr("pilot_json.costume_has_no_tag_which",
                  {where, suit.costume, std::string(screens::pilot_standing_tag)}));
    need(suit.sheet->palette || suit.sheet->masked,
         core::tr("pilot_json.costume_has_no_palette_schemes", {where, suit.costume}));
    need(given.contains("ramps") && given.at("ramps").is_object() && !given.at("ramps").empty(),
         core::tr("pilot_json.ramps_must_object_names_least", {where}));
    for (const auto& [id, run] : given.at("ramps").items()) {
        need(suit.ramps.empty() || suit.ramps.front().mask.has_value() == run.is_object(),
             core::tr("pilot_json.ramps_of_two_kinds", {where}));
        if (run.is_object()) {
            need(suit.sheet->masked,
                 core::tr("pilot_json.cloth_needs_full_colour", {where, id, suit.costume}));
            auto cloth = read_cloth(run, where, id, names);
            for (const auto& other : suit.ramps)
                need(other.mask != cloth.mask,
                     core::tr("pilot_json.cloth_mask_used_twice", {where, other.id, id}));
            suit.ramps.push_back(std::move(cloth));
            continue;
        }
        need(run.is_array() && run.size() == 2 && run[0].is_number_integer() &&
                 run[1].is_number_integer() && run[0].get<long long>() >= 1 &&
                 run[0].get<long long>() <= 255 && run[1].get<long long>() >= 1 &&
                 run[1].get<long long>() <= 256 - run[0].get<long long>(),
             core::tr("pilot_json.ramp_must_first_count_two", {where, id}));
        need(suit.sheet->palette.has_value(),
             core::tr("pilot_json.run_needs_palette", {where, id, suit.costume}));
        suit.ramps.push_back({id, run[0].get<int>(), run[1].get<int>()});
    }
    std::set<std::string> ids;
    for (const auto& offered : list(given, "schemes", most_schemes, where)) {
        only(offered, {"id", "name", "colours"}, where + "a scheme: ");
        screens::pilot_scheme scheme;
        scheme.id = words(offered, "id", where);
        need(ids.insert(scheme.id).second,
             core::tr("pilot_json.scheme_id_used_twice_give", {where, scheme.id}));
        scheme.name = words(offered, "name", where);
        need(offered.contains("colours") && offered.at("colours").is_object(),
             core::tr("pilot_json.colours_must_object_gives_palette", {where}));
        for (const auto& [ramp, value] : offered.at("colours").items()) {
            const auto run =
                std::ranges::find_if(suit.ramps, [&](const auto& r) { return r.id == ramp; });
            need(run != suit.ramps.end(),
                 core::tr("pilot_json.suit_has_no_ramp_schemes", {where, ramp}));
            if (run->mask) {
                need(value.is_array() && value.size() == run->drawn.size(),
                     core::tr("pilot_json.cloth_needs_as_many",
                              {where, ramp, std::to_string(run->drawn.size())}));
                for (const auto& one : value)
                    scheme.cloths[ramp].push_back(cloth_colour(one, where, ramp, names));
                continue;
            }
            need(value.is_array() && value.size() == static_cast<std::size_t>(run->count) &&
                     std::ranges::all_of(value,
                                         [](const json& n) {
                                             return n.is_number_integer() &&
                                                    n.get<long long>() >= 1 &&
                                                    n.get<long long>() <= 255;
                                         }),
                 core::tr("pilot_json.ramp_needs_list_exactly_palette",
                          {where, ramp, std::to_string(run->count)}));
            scheme.colours[ramp] = value.get<std::vector<std::uint8_t>>();
        }
        suit.schemes.push_back(std::move(scheme));
    }
    return suit;
}

} // namespace

core::result<screens::pilot_page> read_pilot_page(const std::string& text, std::string_view path,
                                                  const vfs::vfs& files,
                                                  const pilot_sprites& sprites,
                                                  const ui::colour_names* names) {
    screens::pilot_page page;
    try {
        const auto file = json::parse(text, nullptr, false);
        need(!file.is_discarded(),
             core::tr("pilot_json.not_json_file_must_one", {core::json_fault_note(text)}));
        only(file, {"background", "words", "name_length", "names", "suits"}, "");
        if (file.contains("background"))
            page.background = picture(words(file, "background", ""), files, "");
        need(file.contains("words"), core::tr("pilot_json.words_missing_gives_what_page"));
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
                 core::tr("pilot_json.name_length_must_whole_number",
                          {std::to_string(screens::shortest_pilot_name_limit),
                           std::to_string(screens::longest_pilot_name)}));
            page.name_length = n.get<int>();
        }
        for (const auto& name : list(file, "names", most_names, "")) {
            need(name.is_string(), core::tr("pilot_json.names_holds_something_not_text"));
            const auto suggested = name.get<std::string>();
            need(!suggested.empty() &&
                     suggested.size() <= static_cast<std::size_t>(page.name_length) &&
                     screens::shown_pilot_name(suggested) == suggested,
                 core::tr("pilot_json.name_cannot_used_name_1",
                          {suggested, std::to_string(page.name_length)}));
            page.names.push_back(suggested);
        }
        std::set<std::string> ids;
        for (const auto& given : list(file, "suits", most_suits, "")) {
            auto suit = read_suit(given, sprites, names);
            need(ids.insert(suit.id).second,
                 core::tr("pilot_json.suit_id_used_twice_give", {suit.id}));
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

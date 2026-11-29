// The `.BIN` files: dialogue, lists of texts and clusters.
#include "formats/original/cluster.h"
#include "formats/original/dialog_bin.h"
#include "formats/original/text_list.h"
#include "import/exporter_internal.h"

namespace starspeed::import::detail {

namespace {

template <typename Range> toml::array numbers(const Range& r) {
    toml::array a;
    for (const auto v : r)
        a.push_back(static_cast<std::int64_t>(v));
    return a;
}

toml::table cluster_toml(const content::cluster& c) {
    toml::array systems;
    for (std::size_t i = 0; i < c.systems.size(); ++i) {
        const auto& s = c.systems[i];
        toml::table t;
        t.insert("number", static_cast<std::int64_t>(i));
        t.insert("name", to_utf8(s.name));
        t.insert("x", s.x);
        t.insert("y", s.y);
        t.insert("z", s.z);
        t.insert("species", s.species);
        t.insert("header_reserved", numbers(s.header_reserved));
        t.insert("header_fields", numbers(s.header_fields));
        t.insert("trailer", numbers(s.trailer));
        t.insert("state", numbers(s.state));
        t.insert("deposits", numbers(s.deposits));
        systems.push_back(std::move(t));
    }
    toml::table t;
    t.insert("system", std::move(systems));
    return t;
}

toml::table text_list_toml(const std::vector<std::string>& texts) {
    toml::array list;
    for (std::size_t i = 0; i < texts.size(); ++i) {
        toml::table t;
        t.insert("number", static_cast<std::int64_t>(i));
        t.insert("text", to_lines(texts[i]));
        list.push_back(std::move(t));
    }
    toml::table t;
    t.insert("text", std::move(list));
    return t;
}

/// Each node with the texts it shows. A text's number is its place among the file's texts, which is
/// how a conversation graph's own lists name one.
toml::table dialogue_toml(const formats::dialog_bin& d) {
    std::map<std::uint16_t, int> number_at;
    std::vector<std::uint16_t> starts;
    for (int k = 0;; ++k) {
        const auto at = d.offset_of(k);
        if (at == formats::no_text)
            break;
        number_at[at] = k;
        starts.push_back(at);
    }
    std::vector<bool> used(starts.size(), false);
    // The text's number, or -1 for an offset that does not begin a text.
    auto number = [&](std::uint16_t offset) -> std::int64_t {
        const auto it = number_at.find(offset);
        if (it == number_at.end())
            return -1;
        used[static_cast<std::size_t>(it->second)] = true;
        return it->second;
    };

    toml::array nodes;
    for (std::size_t n = 0; n < d.nodes.size(); ++n) {
        const auto& node = d.nodes[n];
        toml::table t;
        t.insert("number", static_cast<std::int64_t>(n));
        if (node.prose != formats::no_text) {
            t.insert("says", to_lines(d.prose(n)));
            t.insert("says_text", number(node.prose));
        }
        toml::array options, option_texts;
        for (const auto& o : d.options(n))
            options.push_back(to_lines(o));
        for (std::size_t k = 0; k < node.left_count; ++k)
            option_texts.push_back(number(node.left[k]));
        for (std::size_t k = 0; k < node.right_count; ++k)
            option_texts.push_back(number(node.right[k]));
        t.insert("options", std::move(options));
        t.insert("option_texts", std::move(option_texts));
        t.insert("list_options", node.left_count);
        nodes.push_back(std::move(t));
    }
    toml::table t;
    t.insert("node", std::move(nodes));
    toml::array others;
    for (std::size_t k = 0; k < starts.size(); ++k) {
        if (used[k])
            continue;
        toml::table o;
        o.insert("number", static_cast<std::int64_t>(k));
        o.insert("text", to_lines(d.text_at(starts[k])));
        others.push_back(std::move(o));
    }
    if (!others.empty())
        t.insert("other_text", std::move(others));
    return t;
}

} // namespace

void exporter::data_file(const std::string& file, core::byte_view data) {
    // The layouts are strict about the file's size, so at most one of them fits.
    if (auto cluster = formats::parse_cluster(data); cluster && !cluster->systems.empty()) {
        put_toml("clusters/" + stem(file) + ".toml", cluster_toml(*cluster),
                 "The star systems of " + file + ". `state` and `deposits` are the file's bytes.");
        return;
    }
    if (auto texts = formats::parse_text_list(data)) {
        put_toml("text/" + stem(file) + ".toml", text_list_toml(*texts),
                 "The numbered texts of " + file + ".");
        return;
    }
    auto dialogue = formats::parse_dialog_bin(data);
    if (!dialogue || dialogue->nodes.empty())
        return skip(file, "not a cluster, a list of texts or a dialogue file" +
                              (dialogue ? std::string() : " (" + dialogue.error().message + ")"));
    put_toml("text/dialogue/" + stem(file) + ".toml", dialogue_toml(*dialogue),
             "The dialogue of " + file +
                 ". `options` are in the order the game numbers them, from 0:\n"
                 "the first `list_options` are the left list, the rest the buttons.");
}

} // namespace starspeed::import::detail

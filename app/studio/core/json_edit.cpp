#include "studio/core/json_edit.h"

#include "core/json_fault.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// How deep lists and objects may go: a set file goes a few deep.
constexpr int most_nesting = 256;

/// A value of the text, and where it lies in it.
struct node {
    std::size_t begin = 0, end = 0;
    char kind = 's';        ///< '{', '[', or 's' for anything else
    std::size_t member = 0; ///< where the member starts (its key), or the element
    std::string key;        ///< the member's key (empty in a list)
    std::vector<node> children;
};

/// Finds where the values of a text known to be JSON lie.
class scanner {
public:
    explicit scanner(std::string_view text) : text_(text) {
        if (text_.starts_with("\xEF\xBB\xBF"))
            at_ = 3;
    }

    core::result<node> value(int depth) {
        space();
        node out;
        out.begin = at_;
        if (at_ >= text_.size() || depth > most_nesting)
            return core::fail(core::errc::bad_format, tr("json_edit.lists_objects_go_too_deep"));
        const char c = text_[at_];
        if (c == '{' || c == '[') {
            out.kind = c;
            ++at_;
            const char close = c == '{' ? '}' : ']';
            std::set<std::string> keys;
            for (space(); at_ < text_.size() && text_[at_] != close; space()) {
                const std::size_t member = at_;
                std::string key;
                if (c == '{') {
                    const std::size_t from = at_;
                    string();
                    key = json::parse(text_.substr(from, at_ - from)).get<std::string>();
                    if (!keys.insert(key).second)
                        return core::fail(core::errc::bad_format,
                                          tr("json_edit.key_given_twice", {key}));
                    space();
                    ++at_; // ':'
                }
                auto inner = value(depth + 1);
                if (!inner)
                    return inner;
                inner->member = member;
                inner->key = std::move(key);
                out.children.push_back(std::move(*inner));
                space();
                if (at_ < text_.size() && text_[at_] == ',')
                    ++at_;
            }
            ++at_; // the closing bracket
        } else if (c == '"') {
            string();
        } else {
            while (at_ < text_.size() &&
                   std::string_view(",}] \t\r\n").find(text_[at_]) == std::string_view::npos)
                ++at_;
        }
        out.end = at_;
        return out;
    }

private:
    std::string_view text_;
    std::size_t at_ = 0;

    void space() {
        while (at_ < text_.size() &&
               std::string_view(" \t\r\n").find(text_[at_]) != std::string_view::npos)
            ++at_;
    }
    void string() {
        for (++at_; at_ < text_.size() && text_[at_] != '"'; ++at_)
            if (text_[at_] == '\\')
                ++at_;
        ++at_;
    }
};

core::result<node> scan_anew(std::string_view text) {
    // (Judged as JSON first: the scanner then has only to find where its values lie. Its depth
    // is counted before, as the parser goes down a level a call.)
    if (nests_too_deep(text))
        return core::fail(core::errc::bad_format, tr("json_edit.lists_objects_go_too_deep"));
    if (!json::accept(text.begin(), text.end()))
        return core::fail(core::errc::bad_format,
                          tr("json_edit.not_json", {core::json_fault_note(text)}));
    return scanner(text).value(0);
}

/// The same, taken again for a text of the last few: the panels ask one file for value after value,
/// and some of them at every picture.
core::result<std::shared_ptr<const node>> scan(std::string_view text) {
    struct scanned {
        std::string text;
        std::shared_ptr<const node> root;
    };
    constexpr std::size_t most_kept = 8;
    thread_local std::vector<scanned> kept; // (the latest asked for first)
    const auto found =
        std::ranges::find_if(kept, [&](const scanned& one) { return one.text == text; });
    if (found != kept.end()) {
        std::rotate(kept.begin(), found, found + 1);
        return kept.front().root;
    }
    auto made = scan_anew(text);
    if (!made)
        return std::unexpected(made.error());
    if (kept.size() == most_kept)
        kept.pop_back();
    kept.insert(kept.begin(), {std::string(text), std::make_shared<const node>(std::move(*made))});
    return kept.front().root;
}

/// The index in `list` that `part` names: a number, or the `id` or `name` of one of its objects.
std::optional<std::size_t> element_of(std::string_view text, const node& list,
                                      const std::string& part) {
    std::size_t index = 0;
    const auto* const end = part.data() + part.size();
    if (const auto [p, error] = std::from_chars(part.data(), end, index);
        error == std::errc{} && p == end)
        return index < list.children.size() ? std::optional(index) : std::nullopt;
    for (const char* const key : {"id", "name"})
        for (std::size_t i = 0; i < list.children.size(); ++i)
            for (const auto& member : list.children[i].children)
                if (member.key == key && list.children[i].kind == '{') {
                    const auto value =
                        json::parse(text.substr(member.begin, member.end - member.begin));
                    if (value.is_string() && value.get<std::string>() == part)
                        return i;
                }
    return std::nullopt;
}

std::optional<std::size_t> child_of(std::string_view text, const node& in,
                                    const std::string& part) {
    if (in.kind == '[')
        return element_of(text, in, part);
    for (std::size_t i = 0; i < in.children.size(); ++i)
        if (in.children[i].key == part)
            return i;
    return std::nullopt;
}

core::error no_place(std::string_view at) {
    return {core::errc::not_found, tr("json_edit.there_no", {std::string(at)})};
}

/// The node the first `count` parts lead to, or null.
const node* walk(std::string_view text, const node& root, const std::vector<std::string>& parts,
                 std::size_t count) {
    const node* at = &root;
    for (std::size_t i = 0; i < count; ++i) {
        const auto child = child_of(text, *at, parts[i]);
        if (!child)
            return nullptr;
        at = &at->children[*child];
    }
    return at;
}

/// The start of the line `at` is on, if only blanks come before it there.
std::optional<std::string> indent_of(std::string_view text, std::size_t at) {
    std::size_t from = at;
    while (from > 0 && (text[from - 1] == ' ' || text[from - 1] == '\t'))
        --from;
    if (from > 0 && text[from - 1] != '\n')
        return std::nullopt;
    return std::string(text.substr(from, at - from));
}

/// How the lines end where `at` is: as the line before it does.
std::string line_end(std::string_view text, std::size_t at) {
    const auto end = text.substr(0, at).rfind('\n');
    return end != std::string_view::npos && end > 0 && text[end - 1] == '\r' ? "\r\n" : "\n";
}

} // namespace

std::vector<std::string> place_parts(std::string_view at) {
    std::vector<std::string> out;
    while (!at.empty()) {
        const auto slash = at.find('/');
        const auto part = at.substr(0, slash);
        std::string key;
        for (std::size_t i = 0; i < part.size(); ++i) {
            const char next = part[i] == '~' && i + 1 < part.size() ? part[i + 1] : ' ';
            if (next == '0' || next == '1') {
                key += next == '1' ? '/' : '~';
                ++i;
            } else {
                key += part[i];
            }
        }
        if (!key.empty())
            out.push_back(std::move(key));
        if (slash == std::string_view::npos)
            break;
        at.remove_prefix(slash + 1);
    }
    return out;
}

std::string place_part(std::string_view key) {
    std::string out;
    for (std::size_t i = 0; i < key.size(); ++i) {
        const char next = i + 1 < key.size() ? key[i + 1] : ' ';
        if (key[i] == '/')
            out += "~1";
        else if (key[i] == '~' && (next == '0' || next == '1'))
            out += "~0";
        else
            out += key[i];
    }
    return out;
}

std::string place_of_parts(const std::vector<std::string>& parts, std::size_t count) {
    std::string out;
    for (std::size_t i = 0; i < count; ++i)
        out += (i ? "/" : "") + place_part(parts[i]);
    return out;
}

bool nests_too_deep(std::string_view text) {
    int depth = 0;
    bool in_string = false, escaped = false;
    for (const char c : text) {
        if (in_string) {
            if (escaped)
                escaped = false;
            else if (c == '\\')
                escaped = true;
            else if (c == '"')
                in_string = false;
        } else if (c == '"') {
            in_string = true;
        } else if (c == '{' || c == '[') {
            if (++depth > most_nesting)
                return true;
        } else if (c == '}' || c == ']') {
            --depth;
        }
    }
    return false;
}

std::string one_line(const json& value) {
    if (value.is_object()) {
        std::string out = "{";
        bool first = true;
        for (const auto& [key, inner] : value.items()) {
            out += (first ? "" : ", ") + json(key).dump() + ": " + one_line(inner);
            first = false;
        }
        return out + "}";
    }
    if (value.is_array()) {
        std::string out = "[";
        for (std::size_t i = 0; i < value.size(); ++i)
            out += (i ? ", " : "") + one_line(value[i]);
        return out + "]";
    }
    return value.dump(-1, ' ', false, json::error_handler_t::replace);
}

core::result<json> parse_json(std::string_view text) {
    if (auto found = scan(text); !found)
        return std::unexpected(found.error());
    return json::parse(text.begin(), text.end());
}

core::result<json> json_at(std::string_view text, std::string_view at) {
    const auto root = scan(text);
    if (!root)
        return std::unexpected(root.error());
    const auto parts = place_parts(at);
    const node* const found = walk(text, **root, parts, parts.size());
    if (!found)
        return std::unexpected(no_place(at));
    return json::parse(text.substr(found->begin, found->end - found->begin));
}

core::result<std::string> json_spelled_at(std::string_view text, std::string_view at) {
    const auto root = scan(text);
    if (!root)
        return std::unexpected(root.error());
    const auto parts = place_parts(at);
    const node* const found = walk(text, **root, parts, parts.size());
    if (!found)
        return std::unexpected(no_place(at));
    return std::string(text.substr(found->begin, found->end - found->begin));
}

core::result<std::string> json_spell(std::string_view text, std::string_view at,
                                     std::string_view spelled) {
    const auto root = scan(text);
    if (!root)
        return std::unexpected(root.error());
    const auto parts = place_parts(at);
    const node* const found = walk(text, **root, parts, parts.size());
    if (!found)
        return std::unexpected(no_place(at));
    return std::string(text).replace(found->begin, found->end - found->begin, spelled);
}

core::result<std::string> json_set(std::string_view text, std::string_view at, const json& value) {
    const auto root = scan(text);
    if (!root)
        return std::unexpected(root.error());
    const auto parts = place_parts(at);
    if (parts.empty())
        return core::fail(core::errc::invalid, tr("json_edit.name_place_file_not_whole"));
    const node* const parent = walk(text, **root, parts, parts.size() - 1);
    if (!parent || parent->kind == 's')
        return std::unexpected(no_place(at));
    const std::string& last = parts.back();
    std::string out(text);
    if (const auto found = child_of(text, *parent, last)) {
        const node& old = parent->children[*found];
        // (The same value keeps its own spelling.)
        if (json::parse(text.substr(old.begin, old.end - old.begin)) != value)
            out.replace(old.begin, old.end - old.begin, one_line(value));
        return out;
    }
    if (parent->kind == '[' && last != "-")
        return std::unexpected(no_place(at));
    const std::string added =
        (parent->kind == '{' ? json(last).dump() + ": " : std::string()) + one_line(value);
    if (parent->children.empty()) {
        out.replace(parent->begin + 1, parent->end - parent->begin - 2, added);
        return out;
    }
    const auto& before = parent->children.back();
    const auto indent = indent_of(text, before.member);
    out.insert(before.end,
               (indent ? "," + line_end(text, before.member) + *indent : std::string(", ")) +
                   added);
    return out;
}

core::result<std::string> json_append_alike(std::string_view text, std::string_view list,
                                            const json& value) {
    const auto root = scan(text);
    if (!root)
        return std::unexpected(root.error());
    const auto parts = place_parts(list);
    const node* const held = walk(text, **root, parts, parts.size());
    if (!held || held->kind != '[')
        return core::fail(core::errc::not_found,
                          tr("json_edit.there_no_list", {std::string(list)}));
    const auto last = std::string(list) + "/-";
    if (held->children.empty() || !value.is_object() || value.empty())
        return json_set(text, last, value);
    const node& before = held->children.back();
    const auto indent = indent_of(text, before.member);
    if (before.kind != '{' || before.children.empty() || !indent ||
        !indent_of(text, before.children.front().member))
        return json_set(text, last, value);
    // (What stands between the bracket and the first member, and after the last one.)
    const std::string lead(
        text.substr(before.begin + 1, before.children.front().member - before.begin - 1));
    const std::string tail(
        text.substr(before.children.back().end, before.end - 1 - before.children.back().end));
    // (How much further in a line of what lies inside starts, where such have lines of their own.)
    const auto inner_indent = *indent_of(text, before.children.front().member);
    const bool deep =
        inner_indent.size() > indent->size() && inner_indent.starts_with(*indent) &&
        std::ranges::any_of(before.children, [&](const node& one) {
            return !one.children.empty() && indent_of(text, one.children.front().member);
        });
    const auto laid = [&](const json& inner) {
        if (!deep || !inner.is_structured() || inner.empty())
            return one_line(inner);
        const auto lines = inner.dump(static_cast<int>(inner_indent.size() - indent->size()),
                                      inner_indent.back(), false, json::error_handler_t::replace);
        std::string out;
        for (const char c : lines)
            out += c == '\n' ? line_end(text, before.member) + inner_indent : std::string(1, c);
        return out;
    };
    std::string made = "{";
    for (const auto& [key, inner] : value.items())
        made += (made.size() == 1 ? "" : ",") + lead + json(key).dump() + ": " + laid(inner);
    std::string out(text);
    out.insert(before.end, "," + line_end(text, before.member) + *indent + made + tail + "}");
    return out;
}

core::result<std::string> json_replace(std::string_view text, std::string_view list,
                                       std::size_t first, std::size_t count,
                                       const std::vector<json>& values) {
    const auto root = scan(text);
    if (!root)
        return std::unexpected(root.error());
    const auto parts = place_parts(list);
    const node* const held = walk(text, **root, parts, parts.size());
    if (!held || held->kind != '[' || count == 0 || values.empty() ||
        first + count > held->children.size())
        return core::fail(core::errc::not_found,
                          tr("json_edit.there_no_such_elements", {std::string(list)}));
    const node& from = held->children[first];
    const auto indent = indent_of(text, from.member);
    const std::string between =
        indent ? "," + line_end(text, from.member) + *indent : std::string(", ");
    std::string made;
    for (const auto& one : values)
        made += (made.empty() ? "" : between) + one_line(one);
    std::string out(text);
    out.replace(from.begin, held->children[first + count - 1].end - from.begin, made);
    return out;
}

core::result<std::string> json_remove(std::string_view text, std::string_view at) {
    const auto root = scan(text);
    if (!root)
        return std::unexpected(root.error());
    const auto parts = place_parts(at);
    if (parts.empty())
        return core::fail(core::errc::invalid, tr("json_edit.name_place_file_not_whole"));
    const node* const parent = walk(text, **root, parts, parts.size() - 1);
    const auto found = parent ? child_of(text, *parent, parts.back()) : std::nullopt;
    if (!found)
        return std::unexpected(no_place(at));
    const auto& all = parent->children;
    std::string out(text);
    if (all.size() == 1)
        out.erase(parent->begin + 1, parent->end - parent->begin - 2);
    else if (*found + 1 < all.size()) // (up to where the next one starts)
        out.erase(all[*found].member, all[*found + 1].member - all[*found].member);
    else // (and the comma and blanks before it)
        out.erase(all[*found - 1].end, all[*found].end - all[*found - 1].end);
    return out;
}

} // namespace starspeed::studio

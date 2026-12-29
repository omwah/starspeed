#include "formats/original/dialog_bin.h"

#include "core/words.h"

namespace starspeed::formats {

using core::errc;
using core::fail;

std::string dialog_bin::text_at(std::uint16_t offset) const {
    if (offset == no_text || offset >= pool.size())
        return {};
    std::string out;
    for (std::size_t i = offset; i < pool.size() && pool[i] != 0; ++i)
        out += static_cast<char>(pool[i]);
    return out;
}

std::uint16_t dialog_bin::offset_of(int k) const {
    std::size_t at = 0;
    for (int i = 0; i < k && at < pool.size(); ++i) {
        while (at < pool.size() && pool[at] != 0)
            ++at;
        ++at;
    }
    return k >= 0 && at < pool.size() ? static_cast<std::uint16_t>(at) : no_text;
}

int dialog_bin::number_of(std::uint16_t offset) const {
    int k = 0;
    for (std::size_t at = 0; at < pool.size(); ++k) {
        if (at == offset)
            return k;
        while (at < pool.size() && pool[at] != 0)
            ++at;
        ++at;
    }
    return -1;
}

std::vector<std::string> dialog_bin::options(std::size_t n) const {
    const auto& node = nodes.at(n);
    std::vector<std::string> out;
    for (std::size_t i = 0; i < node.left_count; ++i)
        out.push_back(text_at(node.left[i]));
    for (std::size_t i = 0; i < node.right_count; ++i)
        out.push_back(text_at(node.right[i]));
    return out;
}

core::result<void> check_dialog_limits(const dialog_bin& bin, dialog_limits limits) {
    for (std::size_t i = 0; i < bin.nodes.size(); ++i) {
        const auto& n = bin.nodes[i];
        if (n.left_count > limits.left || n.right_count > limits.right)
            return fail(errc::bad_format,
                        core::tr("dialog_bin.dialogue_node_has_choices_buttons",
                                 {std::to_string(i), std::to_string(n.left_count),
                                  std::to_string(n.right_count), std::to_string(limits.left),
                                  std::to_string(limits.right)}));
    }
    return {};
}

core::result<dialog_bin> parse_dialog_bin(core::byte_view file, dialog_limits limits) {
    core::byte_reader r(file);
    const std::size_t count = r.u16();
    if (!r.ok())
        return fail(errc::bad_format, core::tr("dialog_bin.dialogue_file_too_short"));
    dialog_bin bin;
    bin.nodes.resize(count);
    for (auto& n : bin.nodes) {
        for (auto& w : n.left)
            w = r.u16();
        n.right[0] = r.u16();
        n.right[1] = r.u16();
        n.prose = r.u16();
        n.right[2] = n.prose; // a third button reads the same word
        n.left_count = r.u16();
        n.right_count = r.u16();
    }
    const std::size_t pool_size = r.u16();
    const auto pool = r.bytes(pool_size);
    if (!r.ok())
        return fail(errc::bad_format, core::tr("dialog_bin.dialogue_node_table_text_pool"));
    // The last text's terminator follows the pool; nothing else may.
    if (r.remaining() > 1 || (r.remaining() == 1 && r.u8() != 0))
        return fail(errc::bad_format, core::tr("dialog_bin.dialogue_data_after_text_pool"));
    bin.pool.assign(pool.begin(), pool.end());

    for (std::size_t i = 0; i < count; ++i) {
        const auto& n = bin.nodes[i];
        const std::string where = core::tr("dialog_bin.dialogue_node", {std::to_string(i)});
        if (n.left_count > n.left.size() || n.right_count > n.right.size())
            return fail(errc::bad_format, core::tr("dialog_bin.has_too_many_options", {where}));
        auto check = [&](std::uint16_t off, const char* what) -> core::result<void> {
            if (off != no_text && off >= pool_size)
                return fail(errc::bad_format,
                            core::tr("dialog_bin.points_outside_text_pool", {where, what}));
            return {};
        };
        for (std::size_t k = 0; k < n.left_count; ++k) {
            if (n.left[k] == no_text)
                return fail(errc::bad_format,
                            core::tr("dialog_bin.counted_option_has_no_text", {where}));
            if (auto c = check(n.left[k], core::tr("dialog_bin.option").c_str()); !c)
                return std::unexpected(c.error());
        }
        for (std::size_t k = 0; k < n.right_count; ++k) {
            if (n.right[k] == no_text)
                return fail(errc::bad_format,
                            core::tr("dialog_bin.counted_button_has_no_text", {where}));
            if (auto c = check(n.right[k], "a button"); !c)
                return std::unexpected(c.error());
        }
        if (auto c = check(n.prose, core::tr("dialog_bin.prose").c_str()); !c)
            return std::unexpected(c.error());
    }
    if (auto c = check_dialog_limits(bin, limits); !c)
        return std::unexpected(c.error());
    return bin;
}

} // namespace starspeed::formats

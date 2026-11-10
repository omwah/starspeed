#include "formats/original/cat.h"

namespace starspeed::formats {

using core::errc;
using core::fail;

core::result<std::vector<cat_entry>> parse_cat(core::byte_view file) {
    core::byte_reader r(file);
    const std::size_t count = r.u16();
    if (!r.ok())
        return fail(errc::bad_format, "cat: file is shorter than its count word");
    std::vector<cat_entry> entries;
    for (std::size_t i = 0; i < count; ++i) {
        cat_entry e;
        e.name = std::string(r.text(12));
        r.u32();
        e.size = r.u32();
        e.offset = r.u32();
        if (!r.ok())
            return fail(errc::bad_format, "cat: directory is truncated");
        if (static_cast<std::uint64_t>(e.offset) + e.size > file.size()) {
            return fail(errc::bad_format, "cat: member '" + e.name + "' lies outside the file");
        }
        entries.push_back(std::move(e));
    }
    return entries;
}

core::byte_view cat_member(core::byte_view file, const cat_entry& e) {
    return file.subspan(e.offset, e.size);
}

} // namespace starspeed::formats

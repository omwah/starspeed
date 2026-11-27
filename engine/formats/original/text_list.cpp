#include "formats/original/text_list.h"

namespace starspeed::formats {

using core::errc;
using core::fail;

core::result<std::vector<std::string>> parse_text_list(core::byte_view file) {
    core::byte_reader r(file);
    const std::size_t count = r.u16();
    std::vector<std::uint16_t> offsets;
    for (std::size_t i = 0; i < count && r.ok(); ++i)
        offsets.push_back(r.u16());
    const std::size_t size = r.u16();
    const auto texts = r.bytes(size);
    if (!r.ok() || count == 0)
        return fail(errc::bad_format, "text list: the file is too short for its header");
    if (r.remaining() > 1 || (r.remaining() == 1 && r.u8() != 0))
        return fail(errc::bad_format, "text list: data after the texts");

    std::vector<std::string> out;
    for (const auto offset : offsets) {
        if (offset >= size)
            return fail(errc::bad_format, "text list: an offset points outside the texts");
        std::string text;
        for (std::size_t i = offset; i < size && texts[i] != 0; ++i)
            text += static_cast<char>(texts[i]);
        out.push_back(std::move(text));
    }
    return out;
}

} // namespace starspeed::formats

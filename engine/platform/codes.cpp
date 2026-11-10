#include "platform/codes.h"

#include <cctype>

namespace starspeed::platform {

input::input_code make_code(std::string_view device, std::string_view name) {
    std::string out(device);
    out += ':';
    for (char c : name) {
        out += (c == ' ' || c == '-')
                   ? '_'
                   : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

} // namespace starspeed::platform

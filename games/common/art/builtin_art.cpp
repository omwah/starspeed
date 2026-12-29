#include "games/common/art/builtin_art.h"

#include <lodepng.h>
#include <map>
#include <utility>

namespace starspeed::games::art {

const content::image* builtin_picture(std::string_view name) {
    static std::map<std::string, content::image, std::less<>> read;
    auto at = read.find(name);
    if (at == read.end()) {
        content::image made;
        const auto file = builtin_file(std::string(name) + ".png");
        unsigned w = 0, h = 0;
        std::vector<unsigned char> pixels;
        if (!file.empty() &&
            lodepng::decode(pixels, w, h, reinterpret_cast<const unsigned char*>(file.data()),
                            file.size()) == 0) {
            made.format = content::pixel_format::rgba8;
            made.width = static_cast<int>(w), made.height = static_cast<int>(h);
            made.pixels = std::move(pixels);
        }
        at = read.emplace(std::string(name), std::move(made)).first;
    }
    return at->second.width > 0 ? &at->second : nullptr;
}

} // namespace starspeed::games::art

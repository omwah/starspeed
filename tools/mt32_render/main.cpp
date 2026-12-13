// starspeed-mt32-render: see mt32_render/mt32_render.h.
#include "mt32_render/mt32_render.h"

#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    return starspeed::tools::mt32_render::run(args, std::cout, std::cerr);
}

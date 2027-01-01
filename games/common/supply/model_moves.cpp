#include "games/common/supply/model_moves.h"

#include "core/words.h"

namespace starspeed::games::supply {

std::string not_of_model(const model_moves& moves, const std::string& model,
                         const std::string& name, bool clip) {
    if (!moves.fault.empty())
        return core::tr("scene3d_director.model_cannot_move", {model, moves.fault});
    std::vector<std::string> has;
    if (clip)
        for (const auto& one : moves.clips)
            has.push_back(one.name);
    else
        has = moves.parts;
    if (has.empty())
        return core::tr(clip ? "scene3d_director.model_has_no_clips"
                             : "scene3d_director.model_has_no_parts",
                        {model, name});
    // (Where a file of shared clips was refused, the clip may be one of its.)
    std::string left_out;
    if (clip)
        for (const auto& why : moves.left_out)
            left_out += " " + why;
    std::string known;
    for (const auto& one : has)
        known += (known.empty() ? "'" : ", '") + one + "'";
    return core::tr(clip ? "scene3d_director.model_has_no_clip"
                         : "scene3d_director.model_has_no_part",
                    {model, name, known}) +
           (left_out.empty() ? std::string() : "." + left_out);
}

} // namespace starspeed::games::supply

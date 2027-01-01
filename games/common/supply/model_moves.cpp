#include "games/common/supply/model_moves.h"

#include "core/words.h"

namespace starspeed::games::supply {

std::string not_of_model(const model_moves& moves, const std::string& model,
                         const std::string& name, moved_kind kind) {
    if (!moves.fault.empty())
        return core::tr("scene3d_director.model_cannot_move", {model, moves.fault});
    std::vector<std::string> has;
    const char *no_such = nullptr, *none_at_all = nullptr;
    switch (kind) {
    case moved_kind::clip:
        for (const auto& one : moves.clips)
            has.push_back(one.name);
        no_such = "scene3d_director.model_has_no_clip";
        none_at_all = "scene3d_director.model_has_no_clips";
        break;
    case moved_kind::part:
        has = moves.parts;
        no_such = "scene3d_director.model_has_no_part";
        none_at_all = "scene3d_director.model_has_no_parts";
        break;
    case moved_kind::shape:
        has = moves.shapes;
        no_such = "scene3d_director.model_has_no_shape";
        none_at_all = "scene3d_director.model_has_no_shapes";
        break;
    case moved_kind::expression:
        has = moves.expression_names();
        no_such = "scene3d_director.model_has_no_expression";
        none_at_all = "scene3d_director.model_has_no_expressions";
        break;
    }
    if (has.empty())
        return core::tr(none_at_all, {model, name});
    // (Where a file of shared clips was refused, the clip may be one of its.)
    std::string left_out;
    if (kind == moved_kind::clip)
        for (const auto& why : moves.left_out)
            left_out += " " + why;
    std::string known;
    for (const auto& one : has)
        known += (known.empty() ? "'" : ", '") + one + "'";
    return core::tr(no_such, {model, name, known}) +
           (left_out.empty() ? std::string() : "." + left_out);
}

} // namespace starspeed::games::supply

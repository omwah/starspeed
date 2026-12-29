#pragma once
// What the commands of lights, shine and particles share: the model a command names, the files
// they change, and the scripts that name a light or an emitter and would stop without it.

#include "studio/core/data_edit.h"
#include "studio/core/looks.h"

#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::studio {

/// Said where the pack does not ask for lighting, without which nothing of it is drawn.
extern const char* const not_asked;

/// Refuses a change to a pack whose format has no lighting yet: `why` says what was not done, as
/// "The studio did not change rooms/berth.json".
core::result<void> has_lighting_format(const held_game& game, const std::string& why);

/// Has `edit` make the file `file` with `text` where the pack has none, which only a pack whose
/// format has lighting may have.
core::result<void> made_ready(studio_session& on, const held_game& game, data_edit& edit,
                              const std::string& file, const char* text);

/// A model as a command names it.
struct chosen_model {
    std::string entry;               ///< the name the file has its looks under, or is to have
    std::vector<std::string> models; ///< the models that take them, as <set>:<mesh>
};

/// Refuses a name no model of the pack has.
core::result<void> is_a_model(const project& pack, const held_game& game, const std::string& name);

/// The model called `name`, by the names `looks` (one kind of a looks file's entries) has.
template <class Look>
core::result<chosen_model> model_named(const project& pack, const held_game& game,
                                       const std::map<std::string, Look>& looks,
                                       const std::string& name) {
    if (const auto ok = is_a_model(pack, game, name); !ok)
        return std::unexpected(ok.error());
    chosen_model out;
    out.entry = entry_of(looks, name);
    if (out.entry.empty())
        out.entry = name;
    // (A model with an entry of its own takes nothing from the one by the mesh's name alone.)
    for (const auto& model : models_called(pack, game, out.entry))
        if (model == out.entry || !looks.contains(model))
            out.models.push_back(model);
    return out;
}

/// The scenes whose set files have a body of one of the models.
std::vector<std::string> scenes_with(const project& pack, const std::vector<std::string>& models);

/// Says what else a change to the model's looks changes.
void say_who_has_it(data_edit& edit, const project& pack, const chosen_model& model,
                    const std::string& what);

/// A light or an emitter a script names, on a body of a model or on one that may be of it.
struct named_piece {
    std::string path, id;
    bool of_model; ///< a clip's body is known; a hand-written call is on any body
};

/// What scripts call a piece of a model by, and how it is told of.
struct piece_words {
    const char* one;       ///< "light"
    const char* a_one;     ///< the key of "a light"
    std::string_view call; ///< the call of a hand-written script, as ":light("
    /// The clips of a timeline that name one: each body and the piece's name.
    std::vector<std::pair<std::string, std::string>> (*clips)(const nlohmann::ordered_json&);
};
extern const piece_words light_words, emitter_words;

/// Those the pack's scripts name on bodies of the models, and in hand-written calls.
std::vector<named_piece> pieces_named(const project& pack, const std::vector<std::string>& models,
                                      const piece_words& words);

/// Says which scripts may now stop, as the model `model` gets its first piece, `id`. (A body of a
/// model with none takes a call for any as nothing.)
void say_first(data_edit& edit, const project& pack, const chosen_model& model,
               const std::string& id, const piece_words& words);

/// Refuses to take the piece `id` off the model while a script names it. Where another model has
/// one of the name too (`elsewhere`), a hand-written call may mean that, and is only said.
core::result<void> not_named_by_scripts(data_edit& edit, const project& pack,
                                        const chosen_model& model, const std::string& id,
                                        bool elsewhere, const piece_words& words);

/// The arguments of a change to looks or strengths, to which no saved game holds.
std::vector<argument> with_preview(std::vector<argument> takes);

} // namespace starspeed::studio

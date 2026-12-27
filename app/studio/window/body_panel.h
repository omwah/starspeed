#pragma once
// Where the sun and worlds of a star system stand, as the Encounter and the Systems workspace both
// show and change it beside their layout views: the inspector's list and fields, and what the
// `body.` commands say.

#include <array>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

namespace starspeed::studio {

class app;
class layout_bodies;
class layout_view;

class body_panel {
public:
    /// `kept_in` is what keeps a place moved here, as `body.list` says it: `encounter` or
    /// `layout`. `changed` is called after each change.
    body_panel(app& owner, layout_view& layout, std::string kept_in, std::function<void()> changed);

    /// What the commands are asked about: {"encounter": name} or {"system": name}, or null.
    void about(nlohmann::ordered_json subject) { subject_ = std::move(subject); }
    /// Asks where they stand, and has the views show them there; false where it is not known.
    bool read();
    /// What `body.list` says (null: nothing).
    const nlohmann::ordered_json& list() const { return list_; }
    /// Whether the studio may write the file a move goes to.
    bool editable() const;
    /// Puts the body `id` at `to` for what is shown; false with `why` where it cannot be.
    bool move(const std::string& id, const std::array<double, 3>& to, std::string& why);

    /// The sun or world chosen, by its id (empty: none).
    const std::string& chosen() const { return chosen_; }
    void choose(const std::string& id) { chosen_ = id; }

    /// The list of them; false where there are none.
    bool rows();
    /// The fields of the one chosen.
    void inspector();
    /// What the studio cannot change of them, in the checker's words.
    void problems() const;

private:
    app& owner_;
    layout_view& layout_;
    std::string kept_in_;
    std::function<void()> changed_;
    nlohmann::ordered_json subject_, list_;
    nlohmann::ordered_json edit_; ///< a field being typed in
    std::string chosen_;
};

/// The sun and worlds as `panel` lists them, for the layout views.
std::unique_ptr<layout_bodies> listed_bodies(body_panel& panel);

} // namespace starspeed::studio

#pragma once
// The window's Systems workspace: the star systems of the pack on a chart and
// on the star map in three dimensions, the form of the one
// chosen, the goods it and the peoples trade in, and where its sun and worlds stand. Every change
// is one of the `system.`, `price.` and `body.` commands, and so one step of the history. What is
// shown is read by the game's own readers, once after each change: a command that shows a system
// reads the whole game again, which is too slow for each click.

#include "studio/core/held_game.h"
#include "studio/core/system_file.h"

#include <SDL3/SDL.h>
#include <array>
#include <imgui.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace starspeed::studio {

class app;
class body_panel;
class layout_view;
struct studio_session;
struct system_map;

class system_view {
public:
    /// The panels in the middle, one over the other.
    enum class tab { chart, goods, bodies, map };

    system_view(app& owner, studio_session& on, SDL_Renderer* renderer);
    ~system_view();
    system_view(const system_view&) = delete;
    system_view& operator=(const system_view&) = delete;

    /// Opens the system that files call `name` (empty: the one open, else the first).
    void open(const std::string& name);
    /// Brings a panel of the middle to the front.
    void show(tab which) { show_next_ = which; }
    /// Reads the pack again.
    void read();
    void frame();
    /// Puts the panels in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);
    /// Has the layout load the game again (the pack's files have changed).
    void forget_layout();

    /// What files call the system shown (empty: the pack has none).
    std::string system() const;
    /// The name it is shown by.
    std::string shown_name() const;
    /// Whether the sun and worlds are what the middle shows.
    bool showing_bodies() const { return bodies_seen_; }
    /// Whether the star map in three dimensions is.
    bool showing_map() const;
    /// Makes a move by the arrow keys on that map, which is held until the keys rest, a change at
    /// once: before the pack is saved, closed or changed otherwise, and before another workspace.
    void put_waiting();
    body_panel& bodies() { return *bodies_; }

    // ---- for tests
    // -------------------------------------------------------------------------------
    /// Where a system was last drawn on the chart, from above or from the side.
    std::optional<ImVec2> chart_place(const std::string& system, bool side = false) const;
    /// Where a price was last drawn: `people` empty is that at the system shown.
    std::optional<ImVec2> price_place(const std::string& people, const std::string& item,
                                      bool sells) const;
    /// Asks what mentions the system shown, and shows it with what takes the system out.
    void ask_removal();
    /// The next click on the chart puts a new system `name` there, looking like `like`.
    void place_new(const std::string& name, const std::string& like = {});
    /// What files call the system that the next new one looks like (empty: none).
    const std::string& new_like() const { return new_like_; }
    layout_view& layout() { return *layout_; }
    system_map& map();

private:
    using json = nlohmann::ordered_json;
    enum class grip { none, press, move, height, pan };
    /// A price chosen in the table.
    struct cell {
        std::string people; ///< empty: at the system shown
        int item = 0;
        bool sells = true;
        friend bool operator==(const cell&, const cell&) = default;
    };

    // system_view.cpp
    void list_panel();
    void new_system();
    void form_panel();
    void place_fields(const json& who, const content::star_system& system);
    void deposit_fields(const json& who, const content::star_system& system);
    void words_field(const json& who);
    void elsewhere(const content::star_system& system);
    void removal(const content::star_system& system);
    void changes_panel();
    void mentions_panel();
    void bodies_panel();
    void choose(std::size_t at);
    /// Drops what was found of the system shown before another is.
    void shown_anew();
    /// Runs a command that changes the pack and reads the pack again. Its answer is kept, to be
    /// told in the panel What changed.
    std::optional<json> change(const std::string& command, const json& args);
    /// `system.set` of one value.
    bool set(const json& who, const std::string& name, json value);
    /// The arguments that name a system.
    json naming(const system_place& place) const;
    const system_place* place() const;
    const content::star_system* shown() const;
    ImU32 holder_ink(int people) const;
    /// Who holds a system, in words.
    std::string holder_words(int people) const;

    // system_chart.cpp
    void chart_panel();
    void chart_keys();
    void chart_above(ImVec2 size);
    void chart_side(ImVec2 size);
    void fit_chart(ImVec2 size, float side_height);
    /// The system `at` as it is shown: where it is dragged to, while it is.
    content::star_system as_moved(std::size_t at) const;
    /// Puts the system moved where it is.
    void put_moved();
    void put_new(int x, int y);
    /// The systems of the cluster shown that a new game has, and the one shown.
    std::vector<std::size_t> on_chart() const;

    // system_map.cpp
    void map_panel();
    void map_ready();
    void map_keys();
    void map_picture(ImVec2 size);
    void near_map(const std::array<double, 2>& at,
                  const std::optional<std::array<double, 2>>& middle);
    void map_measure();
    void map_form(const json& who, const content::star_system& system);
    void map_whole(const json& look, const std::vector<std::pair<json, std::string>>& shapes);
    /// Where the map has the system `at`: moved, while it is.
    std::array<int, 3> map_at(std::size_t at) const;
    std::optional<std::pair<std::size_t, std::size_t>> map_pair() const;
    void move_map(std::array<int, 3> by);
    void put_map();
    void pick_on_map(std::size_t at, bool with_others);

    // system_goods.cpp
    void goods_panel();
    void price_editor();
    void goods_table();
    void goods_keys();
    /// The peoples with a column in the table, by number.
    std::vector<int> traders() const;
    int price_of(const cell& what) const;
    bool own_price(const cell& what) const;
    void set_price(const cell& what, std::optional<int> price);
    void adjust(const cell& what, const json& by, bool outright);

    app& owner_;
    studio_session& on_;

    std::optional<held_game> game_;
    std::vector<system_place> places_;
    std::size_t at_ = 0; ///< which of them is shown
    std::string trouble_;
    int reads_ = 0; ///< how often the pack was read
    json edited_;   ///< a field being typed in
    std::optional<tab> show_next_;
    json go_to_; ///< a resource to open once the frame is drawn
    json files_; ///< what other files have of the system shown (null: not looked for yet)

    // what the last change did, and what mentions the system shown
    json told_, mentions_;
    bool numbers_checked_ = false, show_mentions_ = false, show_changes_ = false;

    // a new system
    std::string new_name_, new_like_;
    bool adding_ = false;
    std::optional<std::array<int, 3>> add_at_;

    // the chart
    bool fit_ = true;
    bool side_left_ = false; ///< the strip below is seen from the left, not from the front
    double scale_ = 1, side_scale_ = 1;
    std::array<double, 3> middle_{};
    grip grip_ = grip::none;
    std::size_t held_ = 0;
    ImVec2 pressed_at_{};
    std::array<int, 3> held_from_{};
    /// A system on its way to another place, by the pointer or by the keys.
    struct moving {
        std::size_t system = 0;
        std::array<int, 3> to{};
    };
    std::optional<moving> moved_;
    bool by_keys_ = false; ///< it is moved by the arrow keys
    std::map<std::pair<std::size_t, bool>, ImVec2> chart_places_;

    // the star map in three dimensions
    std::unique_ptr<system_map> map_;

    // the goods
    cell cell_;
    bool type_price_ = false, show_cell_ = false;
    std::map<std::tuple<std::string, int, bool>, ImVec2> price_places_;

    // the sun and worlds
    std::unique_ptr<layout_view> layout_;
    std::unique_ptr<body_panel> bodies_;
    bool bodies_stale_ = true, bodies_seen_ = false;
    std::string bodies_trouble_;
    int own_size_ = 0; ///< the player's ship's radius (0: not asked yet)
};

} // namespace starspeed::studio

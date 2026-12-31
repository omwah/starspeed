#include "games/common/script/lua_pages.h"

#include "core/words.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/page_keys.h"
#include "games/common/screens/form_json.h"
#include "games/common/screens/mod_page.h"
#include "games/common/script/lua_store.h"
#include "games/common/world/components.h"
#include "script/lua_fail.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <lauxlib.h>
#include <lua.h>
#include <utility>

namespace starspeed::games::script {

namespace {

using screens::page_answer;
using screens::page_colour;
using screens::page_content;
using screens::page_words;
using starspeed::script::lua_mod;
using maker_of_pages = std::function<std::unique_ptr<ui::screen>(screens::page_source)>;

constexpr std::size_t most_entries = 4000; ///< lines, rows or cells of a page
constexpr std::size_t most_letters = 2000; ///< of one piece of words
constexpr std::size_t most_columns = 8;

template <class T> using read_result = std::expected<T, std::string>;

/// The lettering's characters: ASCII, with new lines kept.
std::string lettering(std::string_view text) {
    std::string out;
    for (const char c : text.substr(0, most_letters)) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '\n' || (byte >= 0x20 && byte < 0x7F))
            out += c;
        else if (byte < 0x20)
            out += ' ';
        else if ((byte & 0xC0) != 0x80) // (one mark for a whole character of several bytes)
            out += '?';
    }
    return out;
}

/// Makes each number of `value` that is exactly whole a whole one: Lua holds what a division
/// gives (40 / 2) with a fraction, and a form takes it as the 20 it is.
void whole_numbers(nlohmann::json& value) {
    constexpr double most = 9007199254740992.0; // (above it a number stands for more than one)
    if (value.is_structured())
        for (auto& child : value)
            whole_numbers(child);
    else if (value.is_number_float())
        if (const double number = value.get<double>();
            std::abs(number) <= most && std::trunc(number) == number)
            value = static_cast<std::int64_t>(number);
}

/// Pushes the field `name` of the table at `table`, read raw.
int field(lua_State* l, int table, const char* name) {
    table = lua_absindex(l, table);
    lua_pushstring(l, name);
    return lua_rawget(l, table);
}

read_result<std::string> string_field(lua_State* l, int table, const char* name,
                                      std::string_view otherwise) {
    const int type = field(l, table, name);
    std::string out(otherwise);
    if (type == LUA_TSTRING) {
        std::size_t size = 0;
        const char* const text = lua_tolstring(l, -1, &size);
        out.assign(text, size);
    }
    lua_pop(l, 1);
    if (type != LUA_TSTRING && type != LUA_TNIL)
        return std::unexpected(core::tr("lua_pages.not_string", {std::string(name)}));
    return out;
}

read_result<int> number_field(lua_State* l, int table, const char* name, int otherwise) {
    const int type = field(l, table, name);
    int is_integer = 0;
    const lua_Integer value = lua_tointegerx(l, -1, &is_integer);
    lua_pop(l, 1);
    if (type == LUA_TNIL)
        return otherwise;
    if (type != LUA_TNUMBER || !is_integer || value < 0 || value > 100000)
        return std::unexpected(core::tr("lua_pages.not_small_whole_number", {std::string(name)}));
    return static_cast<int>(value);
}

/// The words at `at`: a string, a whole number, or a table with `text`.
read_result<page_words> words_at(lua_State* l, int at) {
    at = lua_absindex(l, at);
    page_words out;
    if (lua_type(l, at) == LUA_TSTRING || lua_isinteger(l, at)) {
        lua_pushvalue(l, at); // (a number is turned into a string in a copy)
        std::size_t size = 0;
        const char* const text = lua_tolstring(l, -1, &size);
        out.text = lettering({text, size});
        lua_pop(l, 1);
        return out;
    }
    if (!lua_istable(l, at))
        return std::unexpected(core::tr("lua_pages.words_string_whole_number_table"));
    const auto text = string_field(l, at, "text", "");
    if (!text)
        return std::unexpected(text.error());
    out.text = lettering(*text);
    field(l, at, "bold");
    out.bold = lua_toboolean(l, -1) != 0;
    lua_pop(l, 1);
    const auto colour = string_field(l, at, "colour", "green");
    if (!colour)
        return std::unexpected(colour.error());
    static constexpr std::pair<std::string_view, page_colour> colours[] = {
        {"green", page_colour::green}, {"white", page_colour::white},
        {"red", page_colour::red},     {"yellow", page_colour::yellow},
        {"blue", page_colour::blue},   {"grey", page_colour::grey}};
    const auto found = std::find_if(std::begin(colours), std::end(colours),
                                    [&](const auto& c) { return c.first == *colour; });
    if (found == std::end(colours))
        return std::unexpected(core::tr("lua_pages.there_no_colour", {lettering(*colour)}));
    out.colour = found->second;
    return out;
}

/// Calls `each` for the entries of the list in the field `name`, each on the top of the stack.
template <class Each>
read_result<void> each_of(lua_State* l, int table, const char* name, std::size_t most, Each each) {
    const int type = field(l, table, name);
    if (type == LUA_TNIL) {
        lua_pop(l, 1);
        return {};
    }
    if (type != LUA_TTABLE) {
        lua_pop(l, 1);
        return std::unexpected(core::tr("lua_pages.not_list", {std::string(name)}));
    }
    const auto count = static_cast<std::size_t>(lua_rawlen(l, -1));
    if (count > most) {
        lua_pop(l, 1);
        return std::unexpected(
            core::tr("lua_pages.has_more_than_entries", {std::string(name), std::to_string(most)}));
    }
    for (std::size_t i = 1; i <= count; ++i) {
        lua_rawgeti(l, -1, static_cast<lua_Integer>(i));
        const read_result<void> read = each();
        lua_pop(l, 1);
        if (!read) {
            lua_pop(l, 1);
            return std::unexpected("'" + std::string(name) + "' entry " + std::to_string(i) + ": " +
                                   read.error());
        }
    }
    lua_pop(l, 1);
    return {};
}

/// One page while it is up: its function, what it was opened with, and the choices of what it
/// shows.
class open_page {
public:
    open_page(std::shared_ptr<lua_pages> pages, std::string name, int argument,
              maker_of_pages maker, bool over_menu)
        : pages_(std::move(pages)), name_(std::move(name)), argument_(argument),
          maker_(std::move(maker)), over_menu_(over_menu) {}
    open_page(const open_page&) = delete;
    open_page& operator=(const open_page&) = delete;
    ~open_page() {
        if (pages_->there.expired())
            return;
        drop_choices();
        luaL_unref(pages_->mod->state(), LUA_REGISTRYINDEX, argument_);
    }

    std::optional<page_content> show();
    page_answer choose(std::size_t index);
    page_answer act(int function, const screens::form_value& value);
    void refuse(const std::string& why) {
        pages_->mod->switch_off({pages_->mod->id(),
                                 starspeed::script::script_error_kind::host,
                                 "page '" + name_ + "': " + why,
                                 {}});
    }
    void tell(const std::string& why) const {
        if (pages_->runtime)
            pages_->runtime->log(pages_->mod->id(),
                                 core::tr("lua_pages.page_not_shown", {name_, why}));
    }
    const std::string& name() const { return name_; }
    std::shared_ptr<const bool> closed_by_choice() const { return closed_; }

private:
    bool live() const { return !pages_->there.expired() && pages_->mod->active(); }
    void drop_choices() {
        for (const int choice : choices_)
            luaL_unref(pages_->mod->state(), LUA_REGISTRYINDEX, choice);
        choices_.clear();
    }
    /// Runs the function `choices_[index]`, given `value`, and reads what it returns.
    page_answer run(std::size_t index, const screens::form_value& value);
    read_result<page_content> read(lua_State* l);

    std::shared_ptr<lua_pages> pages_;
    std::string name_;
    int argument_; ///< in the registry (`LUA_REFNIL` for none)
    maker_of_pages maker_;
    bool over_menu_;           ///< (and so are the pages it opens)
    std::vector<int> choices_; ///< of a list's lines or a form's items, in the registry
    std::shared_ptr<bool> closed_ = std::make_shared<bool>(false);
};

/// The screen's source for a page; `argument` is a reference in the registry, which the page takes
/// over. `over_menu`: it is opened over the first menus or Pause.
screens::page_source source_of(std::shared_ptr<lua_pages> pages, std::string name, int argument,
                               maker_of_pages maker, bool over_menu = false) {
    const auto page = std::make_shared<open_page>(std::move(pages), std::move(name), argument,
                                                  std::move(maker), over_menu);
    screens::page_source source;
    source.over_menu = over_menu;
    source.name = page->name();
    source.closed_by_choice = page->closed_by_choice();
    source.show = [page] { return page->show(); };
    source.choose = [page](std::size_t index) { return page->choose(index); };
    source.act = [page](int function, const screens::form_value& value) {
        return page->act(function, value);
    };
    source.refuse = [page](const std::string& why) { page->refuse(why); };
    source.tell = [page](const std::string& why) { page->tell(why); };
    return source;
}

read_result<page_content> open_page::read(lua_State* l) {
    if (!lua_istable(l, -1))
        return std::unexpected(core::tr("lua_pages.function_did_not_return_table"));
    const int table = lua_gettop(l);
    page_content out;
    const auto title = string_field(l, table, "title", "");
    const auto kind = string_field(l, table, "kind", "text");
    if (!title)
        return std::unexpected(title.error());
    if (!kind)
        return std::unexpected(kind.error());
    out.title = lettering(*title);
    read_result<void> read;
    if (*kind == "text" || *kind == "list") {
        const bool list = *kind == "list";
        out.what = list ? page_content::kind::list : page_content::kind::text;
        read = each_of(l, table, "lines", most_entries, [&]() -> read_result<void> {
            auto words = words_at(l, -1);
            if (!words)
                return std::unexpected(words.error());
            out.lines.push_back(std::move(*words));
            if (!list)
                return {};
            int choice = LUA_NOREF;
            if (lua_istable(l, -1)) {
                const int type = field(l, -1, "choose");
                if (type == LUA_TFUNCTION) {
                    choice = luaL_ref(l, LUA_REGISTRYINDEX);
                } else {
                    lua_pop(l, 1);
                    if (type != LUA_TNIL)
                        return std::unexpected(core::tr("lua_pages.choose_not_function"));
                }
            }
            choices_.push_back(choice);
            return {};
        });
    } else if (*kind == "table") {
        out.what = page_content::kind::table;
        read = each_of(l, table, "columns", most_columns, [&]() -> read_result<void> {
            if (!lua_istable(l, -1))
                return std::unexpected(core::tr("lua_pages.column_table"));
            const auto name = string_field(l, -1, "title", "");
            const auto width = number_field(l, -1, "width", 8);
            if (!name)
                return std::unexpected(name.error());
            if (!width)
                return std::unexpected(width.error());
            out.columns.push_back({lettering(*name), *width});
            return {};
        });
        if (read)
            read = each_of(l, table, "rows", most_entries, [&]() -> read_result<void> {
                if (!lua_istable(l, -1))
                    return std::unexpected(core::tr("lua_pages.row_list"));
                const int row = lua_gettop(l);
                std::vector<page_words> cells;
                for (std::size_t c = 0; c < out.columns.size(); ++c) {
                    page_words words;
                    if (lua_rawgeti(l, row, static_cast<lua_Integer>(c) + 1) != LUA_TNIL) {
                        auto given = words_at(l, -1);
                        if (!given) {
                            lua_pop(l, 1);
                            return std::unexpected(given.error());
                        }
                        words = std::move(*given);
                    }
                    lua_pop(l, 1);
                    cells.push_back(std::move(words));
                }
                out.rows.push_back(std::move(cells));
                return {};
            });
    } else if (*kind == "free") {
        out.what = page_content::kind::free;
        read = each_of(l, table, "cells", most_entries, [&]() -> read_result<void> {
            auto words = words_at(l, -1);
            if (!words)
                return std::unexpected(words.error());
            if (!lua_istable(l, -1))
                return std::unexpected(core::tr("lua_pages.cell_table_row_column"));
            const auto row = number_field(l, -1, "row", 1);
            const auto column = number_field(l, -1, "column", 1);
            if (!row)
                return std::unexpected(row.error());
            if (!column)
                return std::unexpected(column.error());
            if (*row < 1 || *column < 1 || static_cast<std::size_t>(*row) > most_entries)
                return std::unexpected(core::tr("lua_pages.rows_columns_counted_from_1"));
            out.cells.push_back({*row - 1, *column - 1, std::move(*words)});
            return {};
        });
    } else if (*kind == "form") {
        out.what = page_content::kind::form;
        auto form = store_to_json(l, table, false, nullptr, &choices_);
        if (!form)
            return std::unexpected(
                core::tr("lua_pages.table_function_returned_cannot_shown", {form.error()}));
        whole_numbers(*form);
        out.form = std::make_shared<const nlohmann::json>(std::move(*form));
    } else {
        return std::unexpected(core::tr("lua_pages.there_no_kind_page", {lettering(*kind)}));
    }
    if (!read)
        return std::unexpected(read.error());
    return out;
}

std::optional<page_content> open_page::show() {
    if (!live())
        return std::nullopt;
    const auto function = pages_->functions.find(name_);
    if (function == pages_->functions.end())
        return std::nullopt;
    drop_choices();
    lua_mod& mod = *pages_->mod;
    lua_State* const l = mod.state();
    lua_rawgeti(l, LUA_REGISTRYINDEX, function->second);
    lua_rawgeti(l, LUA_REGISTRYINDEX, argument_);
    const auto drawn = pages_->runtime ? pages_->runtime->random_drawn() : 0;
    if (const auto ran = mod.call(1, 1); !ran) {
        mod.switch_off(ran.error());
        return std::nullopt;
    }
    // (Nothing to show: what the function asked for, a room say, comes in the page's place.)
    if (lua_type(l, -1) == LUA_TSTRING && std::string_view(lua_tostring(l, -1)) == "close") {
        lua_pop(l, 1);
        *closed_ = true;
        return std::nullopt;
    }
    auto content = read(l);
    lua_pop(l, 1);
    if (!content) {
        refuse(content.error());
        return std::nullopt;
    }
    if (content->what == page_content::kind::form && pages_->runtime &&
        pages_->runtime->random_drawn() != drawn) {
        refuse(core::tr("lua_pages.function_drew_random_number_function"));
        return std::nullopt;
    }
    return std::move(*content);
}

page_answer open_page::choose(std::size_t index) {
    return run(index, {});
}

page_answer open_page::act(int function, const screens::form_value& value) {
    return run(static_cast<std::size_t>(function), value);
}

page_answer open_page::run(std::size_t index, const screens::form_value& value) {
    const auto close = [] { return page_answer{page_answer::what::close, nullptr}; };
    if (!live())
        return close();
    if (index >= choices_.size() || choices_[index] == LUA_NOREF)
        return {};
    lua_mod& mod = *pages_->mod;
    lua_State* const l = mod.state();
    lua_rawgeti(l, LUA_REGISTRYINDEX, choices_[index]);
    int given = 1;
    if (const auto* const on = std::get_if<bool>(&value))
        lua_pushboolean(l, *on ? 1 : 0);
    else if (const auto* const number = std::get_if<int>(&value))
        lua_pushinteger(l, *number);
    else if (const auto* const text = std::get_if<std::string>(&value))
        lua_pushlstring(l, text->data(), text->size());
    else
        given = 0;
    if (const auto ran = mod.call(given, 1); !ran) {
        mod.switch_off(ran.error());
        return close();
    }
    const int answer = lua_gettop(l);
    const auto done = [&](page_answer out) {
        lua_settop(l, answer - 1);
        return out;
    };
    const auto bad = [&](const std::string& why) {
        refuse(why);
        return done(close());
    };
    if (lua_isnil(l, answer))
        return done({});
    if (lua_type(l, answer) == LUA_TSTRING && std::string_view(lua_tostring(l, answer)) == "close")
        return done(close());
    if (lua_istable(l, answer)) {
        const auto open = string_field(l, answer, "open", "");
        if (!open)
            return bad(open.error());
        if (!open->empty()) {
            const std::string own = "mod." + mod.id() + ".";
            const std::string name = open->starts_with(own) ? *open : own + *open;
            if (!pages_->functions.contains(name))
                return bad(core::tr("lua_pages.choice_opens_which_no_page", {lettering(*open)}));
            field(l, answer, "arg");
            const int argument = luaL_ref(l, LUA_REGISTRYINDEX);
            auto next =
                maker_ ? maker_(source_of(pages_, name, argument, maker_, over_menu_)) : nullptr;
            if (!next)
                return done({});
            return done({page_answer::what::open, std::move(next)});
        }
    }
    return bad(core::tr("lua_pages.choice_returns_nothing_close_open"));
}

/// A mod's line under a menu's own.
class mods_line final : public hooks::menu_lines_forward {
public:
    mods_line(std::unique_ptr<hooks::menu_lines> next, std::shared_ptr<lua_pages> pages,
              std::string menu, std::string label, std::string page)
        : menu_lines_forward(std::move(next)), pages_(std::move(pages)), menu_(std::move(menu)),
          label_(std::move(label)), page_(std::move(page)) {}

    std::vector<hooks::menu_line> below(hooks::campaign_view& view,
                                        std::string_view menu) override {
        auto lines = base().below(view, menu);
        if (menu != menu_ || pages_->there.expired() || !pages_->mod->active())
            return lines;
        auto maker = view.page_maker();
        if (!maker)
            return lines;
        const bool over_menu = menu != "system_view"; // (that one is a page of the game itself)
        lines.push_back(
            {{label_, true}, [pages = pages_, page = page_, maker = std::move(maker), over_menu] {
                 auto screen = maker(source_of(pages, page, LUA_REFNIL, maker, over_menu));
                 return screen ? ui::screen_action::push(std::move(screen))
                               : ui::screen_action::none();
             }});
        return lines;
    }

private:
    std::shared_ptr<lua_pages> pages_;
    std::string menu_, label_, page_;
};

/// A mod's line on a system's page that enters a room.
class mods_room_line final : public hooks::menu_lines_forward {
public:
    mods_room_line(std::unique_ptr<hooks::menu_lines> next, std::shared_ptr<lua_pages> pages,
                   std::string label, std::string room, std::string entry, int system)
        : menu_lines_forward(std::move(next)), pages_(std::move(pages)), label_(std::move(label)),
          room_(std::move(room)), entry_(std::move(entry)), system_(system) {}

    std::vector<hooks::menu_line> below(hooks::campaign_view& view,
                                        std::string_view menu) override {
        auto lines = base().below(view, menu);
        if (menu != "system_view" || pages_->there.expired() || !pages_->mod->active() ||
            !at_its_system(view))
            return lines;
        auto maker = view.room_over_system_page(room_, entry_);
        if (!maker)
            return lines;
        lines.push_back({{label_, true}, [maker = std::move(maker)] {
                             auto screen = maker();
                             return screen ? ui::screen_action::push(std::move(screen))
                                           : ui::screen_action::none();
                         }});
        return lines;
    }

private:
    /// Whether the ship is at the system the line is for (the campaign asks for a page's lines
    /// only where the ship is at the page's system).
    bool at_its_system(hooks::campaign_view& view) const {
        if (system_ < 0)
            return true;
        const auto& world = view.world();
        for (const auto player : world.view<const player_tag, const location>()) {
            const auto at = world.get<location>(player).system;
            const auto* const info =
                world.valid(at) ? world.try_get<star_system_info>(at) : nullptr;
            return info && info->index == system_;
        }
        return false;
    }

    std::shared_ptr<lua_pages> pages_;
    std::string label_, room_, entry_;
    int system_;
};

/// A mod's key for a page.
class mods_key final : public hooks::page_keys_forward {
public:
    mods_key(std::unique_ptr<hooks::page_keys> next, std::shared_ptr<lua_pages> pages,
             std::string action, std::string page)
        : page_keys_forward(std::move(next)), pages_(std::move(pages)), action_(std::move(action)),
          page_(std::move(page)) {}

    std::unique_ptr<ui::screen> pressed(hooks::campaign_view& view,
                                        const input::input_state& in) override {
        // (A key with Alt held is the program's.)
        const bool alt = in.code_down("key:left_alt") || in.code_down("key:right_alt");
        if (!alt && !pages_->there.expired() && pages_->mod->active() && in.pressed(action_))
            if (auto maker = view.page_maker()) {
                auto source = source_of(pages_, page_, LUA_REFNIL, maker);
                source.close_action = action_; // (the key that opened the page closes it too)
                if (auto screen = maker(std::move(source)))
                    return screen;
            }
        return base().pressed(view, in);
    }

    std::vector<std::unique_ptr<ui::screen>> all(hooks::campaign_view& view) override {
        auto out = base().all(view);
        if (!pages_->there.expired() && pages_->mod->active())
            if (auto maker = view.page_maker())
                if (auto screen = maker(source_of(pages_, page_, LUA_REFNIL, maker)))
                    out.push_back(std::move(screen));
        return out;
    }

private:
    std::shared_ptr<lua_pages> pages_;
    std::string action_, page_;
};

} // namespace

std::string own_page(lua_State* l, const std::string& mod, int argument) {
    std::size_t size = 0;
    const char* const text = luaL_checklstring(l, argument, &size);
    const std::string_view name(text, size);
    const std::string own = "mod." + mod + ".";
    if (name.starts_with(own) && name.size() > own.size())
        return std::string(name);
    if (name.empty() || name == own || name.starts_with("mod."))
        starspeed::script::lua_fail(l, "lua_pages.no_page_mods_which", {text, own.c_str()});
    return own + std::string(name);
}

void lay_menu_line(hooks::mod_host& host, std::shared_ptr<lua_pages> pages, std::string menu,
                   std::string label, std::string page) {
    host.decorate<mods_line, hooks::menu_lines>(std::move(pages), std::move(menu), lettering(label),
                                                std::move(page));
}

void lay_room_line(hooks::mod_host& host, std::shared_ptr<lua_pages> pages, std::string label,
                   std::string room, std::string entry, int system) {
    host.decorate<mods_room_line, hooks::menu_lines>(std::move(pages), lettering(label),
                                                     std::move(room), std::move(entry), system);
}

void lay_page_key(hooks::mod_host& host, std::shared_ptr<lua_pages> pages, std::string action,
                  std::string page) {
    host.decorate<mods_key, hooks::page_keys>(std::move(pages), std::move(action), std::move(page));
}

std::function<std::unique_ptr<ui::screen>(hooks::campaign_view&)>
page_to_open(lua_State* l, std::shared_ptr<lua_pages> pages, std::string page, int argument) {
    // (The value is let go with the last copy of the function, whether or not the page was made.)
    struct kept {
        std::shared_ptr<lua_pages> pages;
        int value; ///< (none once a page has it)
        kept(std::shared_ptr<lua_pages> of, int at) : pages(std::move(of)), value(at) {}
        kept(const kept&) = delete;
        kept& operator=(const kept&) = delete;
        ~kept() {
            if (!pages->there.expired())
                luaL_unref(pages->mod->state(), LUA_REGISTRYINDEX, value);
        }
    };
    lua_settop(l, std::max(lua_gettop(l), argument));
    lua_pushvalue(l, argument);
    const int value = luaL_ref(l, LUA_REGISTRYINDEX);
    return [held = std::make_shared<kept>(std::move(pages), value),
            page = std::move(page)](hooks::campaign_view& view) -> std::unique_ptr<ui::screen> {
        const auto& of = held->pages;
        auto maker = view.page_maker();
        if (of->there.expired() || !of->mod->active() || !maker)
            return nullptr;
        // (The page has the reference from here on, and lets it go. A second one is not made: no
        // call of Lua's is around this one, and with the mod's memory spent it would end the
        // program.)
        return maker(source_of(of, page, std::exchange(held->value, LUA_NOREF), maker));
    };
}

} // namespace starspeed::games::script

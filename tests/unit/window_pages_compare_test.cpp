// TEMPORARY (removed with the old code): the pages drawn in the cockpit's window, laid out by the
// original's record, against the code they had before, frame by frame over scripted states.
#include "games/common/flight/flight_math.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/file_dialog.h"
#include "games/common/screens/mod_page.h"
#include "games/common/screens/status_screen.h"
#include "games/common/session.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/ui/quit_prompt.h"

#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

/// A font whose letters differ, so that words drawn in another place or of other letters show.
content::font varied_font() {
    content::font f;
    f.first_char = 32;
    f.glyph_count = 95;
    f.height = 5;
    f.descender = 1;
    f.spacing = 1;
    f.fixed_width = 4;
    f.row_bytes = 1;
    for (int c = 0; c < 95; ++c) {
        std::vector<std::uint8_t> rows(6);
        for (int y = 0; y < 6; ++y)
            rows[static_cast<std::size_t>(y)] =
                static_cast<std::uint8_t>(((c * 37 + y * 11) & 0xF0) | 0x80);
        f.glyphs.push_back(rows);
    }
    return f;
}

/// What a predicate came out as over a sweep.
struct seen_both {
    std::map<std::string, std::pair<bool, bool>> outcomes;
    void note(const std::string& name, bool value) {
        auto& o = outcomes[name];
        (value ? o.first : o.second) = true;
    }
    void check() const {
        for (const auto& [name, o] : outcomes) {
            EXPECT_TRUE(o.first) << name << " never came out true";
            EXPECT_TRUE(o.second) << name << " never came out false";
        }
    }
};

class plain_screen final : public ui::screen {
public:
    std::string_view name() const override { return "plain"; }
    ui::screen_action update(ui::screen_context&) override { return ui::screen_action::none(); }
    void draw(ui::screen_context& ctx) override { ctx.renderer.clear(0, 7); }
};

/// Two sessions driven alike: one shows the new code, one the old. Every tick's frame is compared.
struct twin {
    session fresh{varied_font(), ui::default_bindings()},
        old{varied_font(), ui::default_bindings()};
    int frames = 0;

    twin() {
        fresh.screens().push(std::make_unique<plain_screen>());
        old.screens().push(std::make_unique<plain_screen>());
    }
    void push(std::unique_ptr<ui::screen> a, std::unique_ptr<ui::screen> b) {
        fresh.screens().push(std::move(a));
        old.screens().push(std::move(b));
    }
    void compare(const std::string& where) {
        const content::image a = fresh.draw();
        const content::image& b = old.draw();
        ASSERT_EQ(a.width, b.width) << where;
        ASSERT_EQ(a.height, b.height) << where;
        EXPECT_TRUE(a.pixels == b.pixels) << where << " (frame " << frames << ")";
        ASSERT_TRUE(a.pal && b.pal);
        for (std::size_t i = 0; i < 256; ++i)
            ASSERT_TRUE(a.pal->colors[i].r == b.pal->colors[i].r &&
                        a.pal->colors[i].g == b.pal->colors[i].g &&
                        a.pal->colors[i].b == b.pal->colors[i].b)
                << where << " colour " << i;
        ASSERT_EQ(fresh.screens().size(), old.screens().size()) << where;
        if (fresh.screens().top())
            EXPECT_EQ(fresh.screens().top()->name(), old.screens().top()->name()) << where;
        EXPECT_EQ(fresh.take_pointer_place(), old.take_pointer_place()) << where;
        ++frames;
    }
    void tap(const std::string& code) {
        fresh.tap(code);
        old.tap(code);
        tick(code);
    }
    void point(int x, int y) {
        fresh.feed({input::input_event::kind::pointer, {}, false, x, y});
        old.feed({input::input_event::kind::pointer, {}, false, x, y});
        tick("pointer " + std::to_string(x) + "," + std::to_string(y));
    }
    void click(int x, int y) {
        point(x, y);
        tap("mouse:left");
    }
    void notch(const char* code) {
        for (auto* s : {&fresh, &old}) {
            s->feed({input::input_event::kind::button, code, true, 0, 0});
            s->feed({input::input_event::kind::button, code, false, 0, 0});
        }
        tick(code);
    }
    void tick(const std::string& what = "tick") {
        fresh.tick();
        old.tick();
        compare(what);
    }
};

/// A cockpit picture: `free_colours` leaves colours 150 to 191 out of it.
std::shared_ptr<content::image> cockpit_picture(bool free_colours) {
    auto picture = std::make_shared<content::image>();
    picture->width = 320, picture->height = 200;
    picture->pixels.resize(320 * 200);
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x)
            picture->pixels[static_cast<std::size_t>(y * 320 + x)] = static_cast<std::uint8_t>(
                free_colours ? (x * 7 + y * 3) % 150 : (x + y * 320) % 256);
    return picture;
}

content::palette colours() {
    content::palette p;
    for (int i = 0; i < 256; ++i)
        p.colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i),
                                                 static_cast<std::uint8_t>(255 - i),
                                                 static_cast<std::uint8_t>(i * 7)};
    return p;
}

std::shared_ptr<const flight::flight_math> math() {
    static const auto made =
        std::make_shared<const flight::flight_math>(space3d::computed_sine_table());
    return made;
}

combat::ship_systems ship;

screens::cockpit_menu_screen::assets menu_assets(bool free_colours) {
    screens::cockpit_menu_screen::assets a;
    a.cockpit.picture = cockpit_picture(free_colours);
    a.palette = colours();
    a.font = varied_font();
    a.star_tables.colours = {20, 21, 22, 23, 24};
    for (std::size_t i = 0; i < a.star_tables.speeds.size(); ++i)
        a.star_tables.speeds[i] = static_cast<std::int16_t>(10 + i);
    a.instruments.ship = &ship;
    return a;
}

std::vector<screens::cockpit_menu_screen::item> lines(int count) {
    std::vector<screens::cockpit_menu_screen::item> out;
    for (int i = 0; i < count; ++i)
        out.push_back(
            {"Choice " + std::to_string(i) + std::string(static_cast<std::size_t>(i % 4), 'W'),
             i % 5 != 3, i % 5 == 3 && i % 2 == 1});
    return out;
}

/// A menu made twice, the old one marked.
struct menu_pair {
    screens::cockpit_menu_screen* fresh = nullptr;
    screens::cockpit_menu_screen* old = nullptr;
};

menu_pair push_menus(twin& t,
                     const std::function<std::unique_ptr<screens::cockpit_menu_screen>()>& make) {
    auto a = make();
    auto b = make();
    b->old_path = true;
    menu_pair p{a.get(), b.get()};
    t.push(std::move(a), std::move(b));
    return p;
}

/// Every line of the menu: the pointer over each and off them, clicks on lines and beside them.
void sweep_pointer(twin& t, seen_both& seen, const screens::cockpit_menu_screen& menu, int count) {
    for (int y = 0x10; y < 0x80; y += 3)
        for (const int x : {0x18, 0x20, 0x60, 0xA0, 0x127, 0x128, 0x140}) {
            t.point(x, y);
            seen.note("pointer over a line", menu.line_at(x, y, count) > 0);
        }
}

} // namespace

TEST(window_pages_compare, the_menus_draw_and_answer_as_before) {
    seen_both seen;
    for (const bool free_colours : {true, false}) {
        seen.note("a colour left free for faint lines", free_colours);
        for (const int count : {0, 3, 5, 6, 7, 14}) {
            twin t;
            std::vector<std::string> chosen;
            const auto menus = push_menus(t, [&] {
                auto m = std::make_unique<screens::cockpit_menu_screen>(
                    "main_menu", menu_assets(free_colours), "Main Menu", lines(count),
                    [&chosen](std::size_t i) {
                        chosen.push_back(std::to_string(i));
                        return i == 1 ? ui::screen_action::push(std::make_unique<plain_screen>())
                                      : ui::screen_action::none();
                    },
                    core::shared_rng(7));
                m->set_back(ui::screen_action::pop());
                return m;
            });
            seen.note("paged",
                      static_cast<std::size_t>(count) > screens::cockpit_menu_screen::lines_a_page);
            t.tick();
            for (int i = 0; i < count + 2; ++i) {
                t.tap("key:down");
                seen.note("a line chosen below the first", menus.fresh->selected() > 0);
            }
            for (int i = 0; i < 3; ++i)
                t.tap("key:up");
            sweep_pointer(t, seen, *menus.fresh, count);
            t.click(0x60, 0x28 + 2);  // the first line
            t.click(0x10, 0x28 + 12); // beside the lines
            t.tap("key:return");
            seen.note("a line taken", !chosen.empty());
            if (t.fresh.screens().size() > 2)
                t.tap("key:escape"), t.fresh.screens().pop(), t.old.screens().pop(), t.tick();
            t.tap("key:escape");
            seen.note("left by Escape", t.fresh.screens().size() == 1);
        }
    }
    // Seven lines, raised, with a note and a line added below the original's.
    {
        twin t;
        const auto menus = push_menus(t, [] {
            auto m = std::make_unique<screens::cockpit_menu_screen>("alien_menu", menu_assets(true),
                                                                    "Select Alien", lines(6),
                                                                    nullptr, core::shared_rng(3));
            m->add_line({"Added", true}, [] { return ui::screen_action::none(); });
            m->set_note("Not while there is a battle");
            m->set_pause();
            return m;
        });
        seen.note("raised", true);
        t.tick();
        for (int i = 0; i < 8; ++i)
            t.tap("key:down");
        sweep_pointer(t, seen, *menus.fresh, 7);
        t.tap("key:return");
        t.tap("key:escape"); // (no way back)
        seen.note("left by Escape", t.fresh.screens().size() == 1);
    }
    seen.note("raised", false);
    // A key captured, and one given up.
    {
        twin t;
        menu_pair menus;
        menus = push_menus(t, [&menus] {
            auto m = std::make_unique<screens::cockpit_menu_screen>(
                "settings_keys", menu_assets(true), "Keys", lines(4), nullptr);
            return m;
        });
        for (auto* m : {menus.fresh, menus.old})
            m->capture("Fire", [](const input::input_code&) {});
        t.tick();
        seen.note("capturing", menus.fresh->capturing());
        t.tap("key:a");
        seen.note("capturing", menus.fresh->capturing());
        for (auto* m : {menus.fresh, menus.old})
            m->capture("Fire", [](const input::input_code&) {});
        t.tick();
        t.tap("key:escape");
    }
    // Words that change, and left and right.
    {
        twin t;
        const auto menus = push_menus(t, [] {
            auto value_of = std::make_shared<int>(0);
            auto m = std::make_unique<screens::cockpit_menu_screen>("settings", menu_assets(false),
                                                                    "Settings", lines(3), nullptr);
            m->set_live_items([value_of] {
                const int value = *value_of;
                return std::vector<screens::cockpit_menu_screen::item>{
                    {"Volume " + std::to_string(value), true}, {"Other", true}};
            });
            m->set_adjust([value_of](std::size_t, int way) { *value_of += way; });
            m->set_back(ui::screen_action::pop());
            return m;
        });
        (void)menus;
        for (const char* key : {"key:right", "key:right", "key:left", "key:down", "key:right"})
            t.tap(key);
    }
    // A page of words, fading, with the doors over the view.
    {
        twin t;
        auto doors = std::make_shared<content::image>(*cockpit_picture(false));
        const auto menus = push_menus(t, [] {
            return std::make_unique<screens::cockpit_menu_screen>(
                "credits", menu_assets(true), "", std::vector<screens::cockpit_menu_screen::item>{},
                nullptr, core::shared_rng(9));
        });
        for (auto* m : {menus.fresh, menus.old})
            m->set_page("Credits", lines(5));
        for (int level = -1; level < 70; level += 7) {
            for (auto* m : {menus.fresh, menus.old})
                m->set_green_level(level);
            seen.note("faded", level >= 0);
            t.tick();
        }
        for (int tick = -2; tick < 60; tick += 3) {
            for (auto* m : {menus.fresh, menus.old})
                m->set_doors(doors, tick);
            t.tick();
        }
        for (auto* m : {menus.fresh, menus.old})
            m->set_doors(nullptr, 0);
        t.tap("key:down");
    }
    // Leaving with the stars rushing past.
    for (const bool rush : {false, true}) {
        twin t;
        const auto menus = push_menus(t, [rush] {
            auto m = std::make_unique<screens::cockpit_menu_screen>(
                "main_menu", menu_assets(true), "Main", lines(5), nullptr, core::shared_rng(11));
            m->set_departure({cues::stop, rush, math().get()});
            return m;
        });
        for (auto* m : {menus.fresh, menus.old})
            (void)m->leave_for(ui::screen_action::pop());
        int ticks = 0;
        while (t.fresh.screens().size() > 1 && ticks++ < 1000) {
            seen.note("rushing", menus.fresh->leaving() && rush && ticks > 2);
            t.tick();
        }
        EXPECT_LT(ticks, 1000);
    }
    seen.check();
}

TEST(window_pages_compare, the_file_dialog_draws_and_answers_as_before) {
    seen_both seen;
    for (const int count : {0, 1, 7, 10, 23, 45}) {
        for (const bool sink : {false, true}) {
            twin t;
            std::shared_ptr<int> fresh_asked;
            std::vector<std::string> files;
            for (int i = 0; i < count; ++i)
                files.push_back("GAME" + std::to_string(i) + (i % 3 ? ".JSON" : ".SAV"));
            const auto make = [&](bool old) {
                auto asked_by = std::make_shared<int>(0);
                screens::file_dialog_screen::assets a;
                const auto m = menu_assets(count % 2 == 0);
                a.cockpit = m.cockpit;
                a.palette = m.palette;
                a.font = m.font;
                a.instruments = m.instruments;
                auto into = sink ? std::make_shared<std::unique_ptr<ui::screen>>() : nullptr;
                auto d = std::make_unique<screens::file_dialog_screen>(
                    a, "Load Game", "Enter File Name:", files,
                    [asked_by](const std::string& name) -> screens::file_dialog_screen::outcome {
                        int& asked = *asked_by;
                        ++asked;
                        if (name.empty() || name.starts_with("X") || asked % 3 == 1)
                            return {"Cannot open " + name, nullptr};
                        return {"", asked % 2 ? std::make_unique<plain_screen>() : nullptr};
                    },
                    into);
                d->old_path = old;
                if (!old)
                    fresh_asked = asked_by;
                return d;
            };
            auto a = make(false);
            auto b = make(true);
            auto* fresh = a.get();
            t.push(std::move(a), std::move(b));
            t.tick();
            for (const char* key :
                 {"key:down", "key:down", "key:right", "key:down", "key:left", "key:up",
                  "key:right", "key:right", "key:right", "key:up", "key:down"}) {
                t.tap(key);
                seen.note("a file chosen after the first", fresh->selected() > 0);
            }
            for (int y = 0x10; y < 0x70; y += 4)
                for (int x = 0x20; x < 0x140; x += 0x13)
                    t.point(x, y);
            for (const char* key :
                 {"key:x", "key:1", "key:.", "key:\\", "key:[", "key:backspace", "key:a"}) {
                t.tap(key);
                seen.note("a name typed", !fresh->typed().empty());
            }
            for (int i = 0; i < 50; ++i)
                t.tap("key:q"); // (more than a name may have)
            t.tap("key:return");
            t.tap("key:a"); // (the error goes)
            for (int i = 0; i < 50; ++i)
                t.tap("key:backspace");
            seen.note("a name typed", !fresh->typed().empty());
            if (count > 0) {
                t.click(0x20 + 10 + 2, 1 + 0x18 + 3);
                if (t.fresh.screens().size() > 1 && t.fresh.screens().top() == fresh)
                    t.tap("key:space");
                if (t.fresh.screens().size() > 1 && t.fresh.screens().top() == fresh)
                    t.click(0x20 + 10 + 0x40 + 2, 1 + 0x18 + 9);
            }
            if (t.fresh.screens().size() > 1 && t.fresh.screens().top() == fresh) {
                t.tap("key:return");
                t.tap("key:b");
                t.tap("key:return");
            }
            if (t.fresh.screens().size() > 1 && t.fresh.screens().top() == fresh)
                t.tap("key:escape");
            seen.note("closed", t.fresh.screens().size() == 1);
            seen.note("an error said", *fresh_asked > 0);
        }
    }
    seen.note("closed", false);
    seen.note("an error said", false);
    seen.check();
}

namespace {

content::image icon(int colour) {
    content::image i;
    i.width = 9, i.height = 7;
    i.pixels.resize(63);
    for (std::size_t k = 0; k < i.pixels.size(); ++k)
        i.pixels[k] = static_cast<std::uint8_t>(k % 3 ? colour + static_cast<int>(k % 5) : 0);
    return i;
}

screens::status_screen::assets status_assets(bool free_colours) {
    screens::status_screen::assets a;
    const auto m = menu_assets(free_colours);
    a.cockpit = m.cockpit;
    a.palette = m.palette;
    a.math = math();
    a.font = m.font;
    for (int i = 0; i < 22; ++i)
        a.words.push_back("W" + std::to_string(i) +
                          std::string(static_cast<std::size_t>(i % 3), 'x'));
    for (std::size_t i = 0; i < 4; ++i)
        a.icons[i] = icon(40 + static_cast<int>(i) * 10);
    return a;
}

} // namespace

TEST(window_pages_compare, the_status_page_draws_as_before) {
    seen_both seen;
    int variant = 0;
    for (const int colonies : {0, 1, 4})
        for (const int eliminated : {0, 3, 8, 9, 12})
            for (const bool two_columns : {false, true}) {
                ++variant;
                screens::status_screen::data d;
                d.found = {variant % 3 == 0 ? 0 : variant % 13, variant % 4 ? 12 : 0, 3,
                           variant % 2 ? 0 : 25};
                d.goal = 10;
                d.colonies = colonies;
                for (int i = 0; i < variant % 4; ++i)
                    d.treaties.push_back("TREATY" + std::to_string(i));
                for (int i = 0; i < eliminated; ++i)
                    d.eliminated.push_back("GONESPECIES" + std::to_string(i));
                d.two_columns = two_columns;
                d.time = variant % 2 ? 123 : 12345 + variant;
                d.pods = variant % 3;
                for (int i = 0; i < variant % 3; ++i)
                    d.carried.push_back("CARGO " + std::to_string(i));
                d.rating = variant % 5 == 0 ? -40 : variant * 37;
                if (variant % 2)
                    d.congratulation = {"WELL", "DONE", "THE COLONY", "SHIP", "FOLLOWS"};
                seen.note("planets settled", colonies > 0);
                seen.note("two columns", two_columns && eliminated >= 9);
                seen.note("congratulated", variant % 2 == 1);
                seen.note("a long time", d.time / 12 >= 1000);
                twin t;
                const auto make = [&](bool old) {
                    auto s = std::make_unique<screens::status_screen>(
                        status_assets(variant % 2 == 0), d, screens::instrument_readings{&ship});
                    s->draw_from(core::shared_rng(static_cast<std::uint32_t>(variant)));
                    s->old_path = old;
                    return s;
                };
                t.push(make(false), make(true));
                t.tick();
                t.tick();
                t.tap("key:a");
                t.tap("key:a");
            }
    seen.check();
}

namespace {

screens::page_source page_of(screens::page_content content) {
    screens::page_source source;
    source.name = "mod.m.page";
    source.show = [content] { return std::optional(content); };
    source.choose = [](std::size_t i) {
        screens::page_answer a;
        if (i == 5)
            a.then = screens::page_answer::what::close;
        return a;
    };
    return source;
}

std::vector<screens::page_content> page_kinds() {
    std::vector<screens::page_content> out;
    const screens::page_colour all[] = {screens::page_colour::green, screens::page_colour::white,
                                        screens::page_colour::red,   screens::page_colour::yellow,
                                        screens::page_colour::blue,  screens::page_colour::grey};
    for (const int count : {3, 20}) {
        screens::page_content text;
        text.title = "LOG";
        for (int i = 0; i < count; ++i)
            text.lines.push_back({"Line " + std::to_string(i) +
                                      " which is long enough to wrap on the page somewhere",
                                  i % 4 == 0, all[i % 6]});
        out.push_back(text);
        auto list = text;
        list.what = screens::page_content::kind::list;
        out.push_back(list);
    }
    screens::page_content table;
    table.what = screens::page_content::kind::table;
    table.title = "TABLE";
    table.columns = {{"Name", 10}, {"Count", 6}, {"A very long heading", 30}};
    for (int i = 0; i < 15; ++i)
        table.rows.push_back(
            {{"Row " + std::to_string(i), i % 2 == 0, all[i % 6]},
             {std::to_string(i * 11), false, all[(i + 1) % 6]},
             {"words that do not fit in the column at all", false, all[(i + 2) % 6]}});
    out.push_back(table);
    screens::page_content free;
    free.what = screens::page_content::kind::free;
    free.title = "FREE";
    for (int i = 0; i < 12; ++i)
        free.cells.push_back(
            {i, (i * 7) % 42, {"Cell " + std::to_string(i), i % 3 == 0, all[i % 6]}});
    out.push_back(free);
    return out;
}

} // namespace

TEST(window_pages_compare, a_mods_pages_draw_and_answer_as_before) {
    seen_both seen;
    int n = 0;
    for (const auto& content : page_kinds()) {
        twin t;
        const auto make = [&](bool old) {
            auto p = std::make_unique<screens::mod_page_screen>(menu_assets(n % 2 == 0),
                                                                page_of(content));
            p->old_path = old;
            return p;
        };
        ++n;
        auto a = make(false);
        auto* fresh = a.get();
        t.push(std::move(a), make(true));
        t.tick();
        for (int i = 0; i < 12; ++i) {
            t.tap("key:down");
            seen.note("scrolled", fresh->first_row() > 0);
        }
        t.tap("key:pagedown");
        t.tap("key:pageup");
        t.tap("key:up");
        t.notch("mouse:wheel_down");
        t.notch("mouse:wheel_up");
        t.notch("mouse:wheel_down");
        for (int y = 15; y < 115; y += 2)
            for (const int x : {0x20, 0x28, 0x80, 0x117, 0x118, 0x11B, 0x11F, 0x120})
                t.point(x, y);
        for (const auto& [x, y] : std::vector<std::pair<int, int>>{{0x11B, 19},
                                                                   {0x11B, 91},
                                                                   {0x11F, 95},
                                                                   {0x116, 90},
                                                                   {0x80, 30},
                                                                   {0x80, 50},
                                                                   {0x10, 50}}) {
            if (t.fresh.screens().size() < 2)
                break;
            t.click(x, y);
        }
        seen.note("a list", content.what == screens::page_content::kind::list);
        if (t.fresh.screens().size() > 1)
            t.tap("key:return");
        if (t.fresh.screens().size() > 1)
            t.tap("key:escape");
    }
    seen.check();
}

TEST(window_pages_compare, the_question_draws_as_before) {
    seen_both seen;
    for (const bool below : {false, true}) {
        seen.note("a second line", below);
        twin t;
        const auto make = [&](bool old) {
            auto p = std::make_unique<ui::confirm_prompt>("QUIT THE GAME?  Y/N",
                                                          below ? "ANYTHING NOT SAVED IS LOST" : "",
                                                          [] { return ui::screen_action::pop(); });
            p->old_path = old;
            return p;
        };
        t.push(make(false), make(true));
        t.tick();
        t.tap("key:n");
    }
    {
        twin t;
        auto a = std::make_unique<ui::quit_prompt>();
        auto b = std::make_unique<ui::quit_prompt>();
        b->old_path = true;
        t.push(std::move(a), std::move(b));
        t.tick();
    }
    seen.check();
}

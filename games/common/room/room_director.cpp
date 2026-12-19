// A room as it is played (see the header).
#include "games/common/room/room_director.h"

#include <algorithm>
#include <initializer_list>
#include <limits>
#include <tuple>

namespace starspeed::games::room {

namespace {

std::string in_quotes(std::string_view key) {
    return "'" + std::string(key) + "'";
}

/// Whether (`x`, `y`) is inside the polygon `points` (each moved by `dx`, `dy`), by the crossings
/// of a line from it to the right (even: outside), in whole numbers.
bool in_polygon(const std::vector<std::pair<int, int>>& points, int dx, int dy, int x, int y) {
    bool inside = false;
    const std::size_t n = points.size();
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const long long xi = points[i].first + dx, yi = points[i].second + dy;
        const long long xj = points[j].first + dx, yj = points[j].second + dy;
        if ((yi > y) == (yj > y))
            continue;
        // (x < xi + (xj - xi) * (y - yi) / (yj - yi), multiplied out by (yj - yi).)
        const long long left = (x - xi) * (yj - yi);
        const long long right = (xj - xi) * (y - yi);
        if (yj > yi ? left < right : left > right)
            inside = !inside;
    }
    return inside;
}

} // namespace

director::director(room_setup setup)
    : setup_(std::move(setup)), rng_(static_cast<std::uint32_t>(setup_.seed)) {}

core::result<void> director::take_set(const room_set& set) {
    walks_ = set.walks;
    walk_behinds_ = set.walk_behinds;
    scale_ = set.scale;
    for (const auto& list : {&set.objects, &set.actors})
        for (const auto& one : *list)
            if (auto made = add(one); !made)
                return std::unexpected(made.error());
    return {};
}

core::result<int> director::add(const object_record& record) {
    if (count() >= ceilings::objects)
        return core::fail(core::errc::invalid, "a room has " + std::to_string(ceilings::objects) +
                                                   " objects at the most (a technical ceiling)");
    if (find(record.id) >= 0)
        return core::fail(core::errc::invalid,
                          "there is an object with the id " + in_quotes(record.id) + " already");
    object made;
    made.record = record;
    made.order = made_++;
    if (!record.sprite.empty()) {
        if (!setup_.sprite)
            return core::fail(core::errc::not_found, "the game has no sprites");
        auto sheet = setup_.sprite(record.sprite);
        if (!sheet)
            return core::fail(core::errc::not_found,
                              "the object " + in_quotes(record.id) + ": the sprite " +
                                  in_quotes(record.sprite) + ": " + sheet.error().message);
        made.sheet = *sheet;
        for (const auto& [name, state] : record.states)
            if (made.sheet->tag_index(state.tag) < 0)
                return core::fail(core::errc::invalid,
                                  "the object " + in_quotes(record.id) + ": the state " +
                                      in_quotes(name) + ": the sprite " + in_quotes(record.sprite) +
                                      " has no tag " + in_quotes(state.tag));
        made.figure.emplace(made.sheet);
    }
    if (record.actor) {
        if (!made.sheet)
            return core::fail(core::errc::invalid,
                              "the actor " + in_quotes(record.id) + " needs a costume");
        if (const auto missing = costume_fault(*made.sheet); !missing.empty())
            return core::fail(core::errc::invalid, "the actor " + in_quotes(record.id) +
                                                       ": its costume " + in_quotes(record.sprite) +
                                                       " " + missing);
        if (player() >= 0 && record.actor->player)
            return core::fail(core::errc::invalid,
                              "the actor " + in_quotes(record.id) +
                                  " is the player's, and the room has a player's actor already");
        made.faces = record.actor->faces;
        made.eight = std::ranges::all_of(
            std::initializer_list<std::string_view>{"walk_se", "walk_sw", "walk_ne", "walk_nw"},
            [&](std::string_view tag) { return made.sheet->tag_index(tag) >= 0; });
        made.fx = static_cast<std::int64_t>(record.x) * 256;
        made.fy = static_cast<std::int64_t>(record.y) * 256;
    }
    made.state = record.state;
    objects_.push_back(std::move(made));
    const int index = count() - 1;
    if (!record.state.empty())
        static_cast<void>(set_state(index, record.state));
    if (record.actor && room_for_events())
        pose(index);
    return index;
}

std::string costume_fault(const animation::sprite_sheet& sheet) {
    std::string missing;
    for (const auto tag : costume_needs)
        if (sheet.tag_index(tag) < 0)
            missing += (missing.empty() ? "" : ", ") + std::string(tag);
    return missing.empty() ? std::string()
                           : "has not the tags " + missing +
                                 " (an actor stands and walks each of the four straight ways; "
                                 "mirror_as makes one from another)";
}

int director::find(std::string_view id) const {
    for (int i = 0; i < count(); ++i)
        if (objects_[static_cast<std::size_t>(i)].record.id == id)
            return i;
    return -1;
}

core::result<void> director::set_state(int index, std::string_view state) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (o.record.actor)
        return core::fail(core::errc::invalid,
                          "the actor " + in_quotes(o.record.id) +
                              " has no states: it stands, walks and talks the way it faces "
                              "(a:play plays a tag of its costume)");
    const auto found = o.record.states.find(state);
    if (found == o.record.states.end())
        return core::fail(core::errc::invalid, "the object " + in_quotes(o.record.id) +
                                                   " has no state " + in_quotes(state));
    if (o.figure)
        if (auto room = room_for_events(); !room)
            return room;
    o.state = found->first;
    o.talk_line = 0; // (the script takes the object over from its talking)
    if (o.figure)
        show(index, found->second.tag);
    return {};
}

core::result<void> director::play(int index, std::string_view tag) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.figure)
        return core::fail(core::errc::invalid,
                          "the object " + in_quotes(o.record.id) + " has no sprite to play");
    if (auto room = room_for_events(); !room)
        return room;
    if (o.figure->sheet().tag_index(tag) < 0)
        return core::fail(core::errc::invalid, "the sprite " + in_quotes(o.record.sprite) +
                                                   " has no tag " + in_quotes(tag));
    o.talk_line = 0; // (the script takes the object over from its talking)
    show(index, tag);
    return {};
}

void director::show(int index, bool shown) {
    objects_[static_cast<std::size_t>(index)].record.shown = shown;
}

void director::place(int index, int x, int y) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (o.record.actor) {
        if (o.walk != 0)
            end_walk(index, walk_end::stopped);
        o.fx = static_cast<std::int64_t>(x) * 256;
        o.fy = static_cast<std::int64_t>(y) * 256;
    }
    o.record.x = x;
    o.record.y = y;
}

void director::rename(int index, std::optional<std::string> name) {
    objects_[static_cast<std::size_t>(index)].record.name = std::move(name);
}

std::vector<int> director::draw_order() const {
    std::vector<int> out(objects_.size());
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = static_cast<int>(i);
    std::ranges::stable_sort(out, [this](int a, int b) {
        const auto& oa = objects_[static_cast<std::size_t>(a)];
        const auto& ob = objects_[static_cast<std::size_t>(b)];
        if (oa.record.layer != ob.record.layer)
            return oa.record.layer < ob.record.layer;
        const int ya = oa.record.baseline.value_or(oa.record.y);
        const int yb = ob.record.baseline.value_or(ob.record.y);
        if (ya != yb)
            return ya < yb;
        return oa.order < ob.order;
    });
    return out;
}

std::vector<drawn> director::draw_list() const {
    const auto objects = draw_order();
    if (walk_behinds_.empty()) {
        std::vector<drawn> out;
        out.reserve(objects.size());
        for (const int i : objects)
            out.push_back({i, -1});
        return out;
    }
    struct keyed {
        int layer, y, kind, order;
        drawn what;
    };
    std::vector<keyed> all;
    for (const int i : objects) {
        const auto& r = objects_[static_cast<std::size_t>(i)].record;
        all.push_back({r.layer,
                       r.baseline.value_or(r.y),
                       0,
                       objects_[static_cast<std::size_t>(i)].order,
                       {i, -1}});
    }
    for (std::size_t k = 0; k < walk_behinds_.size(); ++k)
        all.push_back(
            {0, walk_behinds_[k].baseline, 1, static_cast<int>(k), {-1, static_cast<int>(k)}});
    std::ranges::stable_sort(all, [](const keyed& a, const keyed& b) {
        return std::tie(a.layer, a.y, a.kind, a.order) < std::tie(b.layer, b.y, b.kind, b.order);
    });
    std::vector<drawn> out;
    out.reserve(all.size());
    for (const auto& k : all)
        out.push_back(k.what);
    return out;
}

int director::scale_of(int index) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor || !o.record.actor->scaled || !scale_)
        return 100;
    return scale_->at(o.record.y);
}

bool director::pointable(int index) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    return o.record.shown && o.record.name.has_value() &&
           (o.figure || o.record.area.what != area_record::kind::sprite);
}

bool director::hits(int index, int x, int y) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    const auto& a = o.record.area;
    switch (a.what) {
    case area_record::kind::sprite: {
        if (!o.figure)
            return false;
        const int percent = scale_of(index);
        if (percent == 100)
            return o.figure->hits(x - o.record.x, y - o.record.y);
        // (A scaled actor: inside its frame as drawn, and on the pixel of its frame that place
        // comes from, rounded down.)
        const auto b = bounds(index);
        if (!b || x < b->x || y < b->y || x >= b->x + b->w || y >= b->y + b->h)
            return false;
        const auto unscale = [percent](long long v) {
            const long long n = v * 100;
            return static_cast<int>(n >= 0 ? n / percent : -((-n + percent - 1) / percent));
        };
        return o.figure->hits(unscale(static_cast<long long>(x) - o.record.x),
                              unscale(static_cast<long long>(y) - o.record.y));
    }
    case area_record::kind::box: {
        const long long left = static_cast<long long>(o.record.x) + a.x;
        const long long top = static_cast<long long>(o.record.y) + a.y;
        return x >= left && x < left + a.w && y >= top && y < top + a.h;
    }
    case area_record::kind::poly:
        return in_polygon(a.points, o.record.x, o.record.y, x, y);
    }
    return false;
}

int director::hit(int x, int y) const {
    const auto order = draw_order();
    for (auto at = order.rbegin(); at != order.rend(); ++at)
        if (pointable(*at) && hits(*at, x, y))
            return *at;
    return -1;
}

std::optional<render::rect> director::bounds(int index) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    const auto& a = o.record.area;
    switch (a.what) {
    case area_record::kind::sprite: {
        if (!o.figure)
            return std::nullopt;
        const int percent = scale_of(index);
        if (percent == 100)
            return o.figure->bounds(o.record.x, o.record.y);
        // (As it is drawn: from where its top left corner scales to where its bottom right does.)
        const auto b = o.figure->bounds(0, 0);
        if (!b)
            return std::nullopt;
        const screens::sprite_scale scale{percent, 100};
        const int left = scale.of(b->x), top = scale.of(b->y);
        return render::rect{o.record.x + left, o.record.y + top,
                            std::max(1, scale.of(b->x + b->w) - left),
                            std::max(1, scale.of(b->y + b->h) - top)};
    }
    case area_record::kind::box:
        return render::rect{o.record.x + a.x, o.record.y + a.y, a.w, a.h};
    case area_record::kind::poly: {
        int left = std::numeric_limits<int>::max(), top = left;
        int right = std::numeric_limits<int>::min(), bottom = right;
        for (const auto& [px, py] : a.points) {
            left = std::min(left, px);
            right = std::max(right, px);
            top = std::min(top, py);
            bottom = std::max(bottom, py);
        }
        return render::rect{o.record.x + left, o.record.y + top, right - left + 1,
                            bottom - top + 1};
    }
    }
    return std::nullopt;
}

std::vector<int> director::key_order() const {
    struct place {
        int index;
        long long x, y;
    };
    std::vector<place> found;
    for (int i = 0; i < count(); ++i) {
        if (!pointable(i))
            continue;
        const auto b = bounds(i);
        if (!b)
            continue;
        found.push_back(
            {i, static_cast<long long>(b->x) * 2 + b->w, static_cast<long long>(b->y) * 2 + b->h});
    }
    std::ranges::stable_sort(found, [this](const place& a, const place& b) {
        if (a.x != b.x)
            return a.x < b.x;
        if (a.y != b.y)
            return a.y < b.y;
        return objects_[static_cast<std::size_t>(a.index)].order <
               objects_[static_cast<std::size_t>(b.index)].order;
    });
    std::vector<int> out;
    out.reserve(found.size());
    for (const auto& p : found)
        out.push_back(p.index);
    return out;
}

void director::step() {
    walk_on();
    for (int i = 0; i < count(); ++i) {
        auto& o = objects_[static_cast<std::size_t>(i)];
        if (!o.figure)
            continue;
        o.figure->step();
        for (const auto& e : o.figure->body().events())
            fire(i, e);
        if (!o.figure->ended())
            continue;
        ++o.ends;
        // (A state whose tag has ended goes on to its next.)
        const auto state = o.record.states.find(o.state);
        if (state != o.record.states.end() && !state->second.next.empty())
            static_cast<void>(set_state(i, state->second.next));
    }
    ++tick_;
    std::erase_if(captions_, [this](const caption& c) { return c.until >= 0 && c.until <= tick_; });
    for (std::size_t at = 0; at < lines_.size();) {
        if (lines_[at].until >= 0 && lines_[at].until <= tick_)
            end_line(at, false);
        else
            ++at;
    }
    // (An object whose words have gone stopped talking as they went.)
    for (int i = 0; i < count(); ++i)
        if (const auto& o = objects_[static_cast<std::size_t>(i)];
            o.talk_line != 0 && o.talk_until <= tick_)
            stop_talking(i);
    if (choice_ && choice_->until >= 0 && choice_->until <= tick_ && choice_->fallback >= 1)
        answer(choice_->fallback);
}

// ---- speech
// --------------------------------------------------------------------------------------

std::int64_t speaking_ticks(int letters) {
    return std::clamp<std::int64_t>(70 + 4 * static_cast<std::int64_t>(std::max(letters, 0)), 70,
                                    1400);
}

int choice_up::shown_as(int number) const {
    for (std::size_t i = 0; i < numbers.size(); ++i)
        if (numbers[i] == number)
            return static_cast<int>(i);
    return -1;
}

core::result<std::int64_t> director::say(line words) {
    // (Words in place of what their object says: those go first.)
    if (words.object >= 0) {
        for (std::size_t at = 0; at < lines_.size();) {
            if (lines_[at].object == words.object)
                end_line(at, false);
            else
                ++at;
        }
    }
    if (lines_.size() >= static_cast<std::size_t>(ceilings::lines))
        return core::fail(core::errc::invalid, "more than " + std::to_string(ceilings::lines) +
                                                   " words said up at once (a technical ceiling)");
    const std::size_t bytes = words.text.size() + words.speaker.size();
    if (bytes > ceilings::said_bytes - said_bytes_)
        return core::fail(core::errc::invalid,
                          "the words said up at once would come to more than " +
                              std::to_string(ceilings::said_bytes) +
                              " bytes all told (a technical ceiling)");
    said_bytes_ += bytes;
    words.id = next_line_++;
    if (words.object >= 0 && words.object < count() && !words.tag.empty() &&
        words.talk_until > tick_) {
        auto& o = objects_[static_cast<std::size_t>(words.object)];
        if (o.figure && o.figure->sheet().tag_index(words.tag) >= 0) {
            if (auto room = room_for_events(); !room)
                return std::unexpected(room.error());
            show(words.object, words.tag);
            o.talk_line = words.id;
            o.talk_tag = words.tag;
            o.talk_until = words.talk_until;
        }
    }
    lines_.push_back(std::move(words));
    return lines_.back().id;
}

void director::end_line(std::size_t at, bool skipped) {
    const line gone = std::move(lines_[at]);
    lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(at));
    said_bytes_ -= gone.text.size() + gone.speaker.size();
    if (gone.waited)
        line_ends_[gone.id] = skipped;
    if (gone.object >= 0 && gone.object < count() &&
        objects_[static_cast<std::size_t>(gone.object)].talk_line == gone.id)
        stop_talking(gone.object);
}

void director::stop_talking(int index) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    o.talk_line = 0;
    if (o.record.actor) {
        // (An actor stands or walks again the way it faces; where too many names have fired in
        // this tick already, it is left as it is.)
        if (o.figure && o.figure->tag() == o.talk_tag && room_for_events())
            pose(index);
        return;
    }
    if (!o.figure || o.figure->tag() != o.talk_tag)
        return;
    // (Back to its state's tag, from its start; where too many names have fired in this tick
    // already, it is left as it is.)
    const auto state = o.record.states.find(o.state);
    if (state != o.record.states.end() && room_for_events())
        show(index, state->second.tag);
}

void director::unsay(std::int64_t id) {
    for (std::size_t at = 0; at < lines_.size(); ++at)
        if (lines_[at].id == id) {
            end_line(at, false);
            return;
        }
}

void director::unsay_all() {
    while (!lines_.empty())
        end_line(lines_.size() - 1, false);
}

bool director::line_up(std::int64_t id) const {
    return std::ranges::any_of(lines_, [id](const line& l) { return l.id == id; });
}

std::optional<bool> director::take_line_end(std::int64_t id) {
    const auto at = line_ends_.find(id);
    if (at == line_ends_.end())
        return std::nullopt;
    const bool skipped = at->second;
    line_ends_.erase(at);
    return skipped;
}

bool director::skip_lines() {
    bool any = false;
    for (std::size_t at = 0; at < lines_.size();)
        if (lines_[at].skippable) {
            end_line(at, true);
            any = true;
        } else {
            ++at;
        }
    return any;
}

std::pair<int, int> director::speaker_place(int index) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    if (o.figure)
        if (const auto head = o.figure->point("head", 0, 0)) {
            const screens::sprite_scale scale{scale_of(index), 100};
            return {o.record.x + scale.of(head->first), o.record.y + scale.of(head->second)};
        }
    if (const auto b = bounds(index))
        return {b->x + b->w / 2, b->y};
    return {o.record.x, o.record.y};
}

// ---- choices
// -------------------------------------------------------------------------------------

core::result<int> director::put_choice(choice_up choice, std::optional<line> question) {
    std::size_t bytes = 0;
    for (const auto& answer : choice.answers)
        bytes += answer.size();
    if (choice.answers.size() > static_cast<std::size_t>(ceilings::answers) ||
        bytes > ceilings::answer_bytes)
        return core::fail(core::errc::invalid,
                          "a choice has " + std::to_string(ceilings::answers) + " answers and " +
                              std::to_string(ceilings::answer_bytes) +
                              " bytes of them all told at the most (technical ceilings)");
    drop_choice();
    if (question) {
        auto said = say(std::move(*question));
        if (!said)
            return std::unexpected(said.error());
        choice.question = *said;
    }
    choice.serial = ++choices_made_;
    // (A script's choice is told by its number among the script's, a talk's offers not counted.)
    if (!choice.talk)
        choice.number = ++script_choices_;
    choice_ = std::move(choice);
    return choice_->serial;
}

void director::answer(int number) {
    if (!choice_)
        return;
    answered_ = std::pair{choice_->serial, number};
    if (!choice_->talk)
        answers_told_.emplace_back(
            choice_->name.empty() ? std::to_string(choice_->number) : choice_->name, number);
    drop_choice();
}

void director::drop_choice() {
    if (!choice_)
        return;
    const auto question = choice_->question;
    choice_.reset();
    if (question != 0)
        unsay(question);
}

std::optional<int> director::take_answer(int serial) {
    if (!answered_ || answered_->first != serial)
        return std::nullopt;
    const int number = answered_->second;
    answered_.reset();
    return number;
}

std::vector<std::pair<std::string, int>> director::take_answers_told() {
    return std::exchange(answers_told_, {});
}

// ---- talks
// ---------------------------------------------------------------------------------------

std::uint64_t director::ask_talk(std::string name, int species, int object) {
    talk_ = talk_asked{std::move(name), species, object, ++talks_asked_};
    return talk_->serial;
}

std::optional<talk_asked> director::take_talk() {
    return std::exchange(talk_, std::nullopt);
}

void director::show(int index, std::string_view tag) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    // (The player keeps the names of the tick's frames until it steps: only those this tag's
    // first frame fires are new.)
    const std::size_t before = o.figure->body().events().size();
    o.figure->show(tag);
    ++o.ends;
    const auto& fired = o.figure->body().events();
    for (std::size_t i = before; i < fired.size(); ++i)
        fire(index, fired[i]);
}

void director::fire(int index, const std::string& name) {
    if (events_tick_ != tick_) {
        events_tick_ = tick_;
        events_counted_ = 0;
    }
    if (events_counted_ >= ceilings::events) {
        if (fault_.empty())
            fault_ = "its objects' frames fired more than " + std::to_string(ceilings::events) +
                     " names in one tick (a technical ceiling)";
        return;
    }
    ++events_counted_;
    events_.emplace_back(index, name);
}

core::result<void> director::room_for_events() const {
    if (events_tick_ == tick_ && events_counted_ >= ceilings::events)
        return core::fail(core::errc::invalid,
                          "the room's objects have fired " + std::to_string(ceilings::events) +
                              " names of their frames in this tick already (a technical ceiling): "
                              "no tag is played again before the next");
    return {};
}

core::result<void> director::room_for_order() const {
    if (sound_orders_.size() >= static_cast<std::size_t>(ceilings::sound_orders))
        return core::fail(core::errc::invalid,
                          "more than " + std::to_string(ceilings::sound_orders) +
                              " sounds started or stopped and tunes asked for in one tick (a "
                              "technical ceiling)");
    return {};
}

std::vector<std::pair<int, std::string>> director::take_events() {
    return std::exchange(events_, {});
}

int director::random(int below) {
    return rng_.below(static_cast<std::int16_t>(std::clamp(below, 1, 32767)));
}

core::result<std::int64_t> director::add_caption(caption words) {
    if (captions_.size() >= static_cast<std::size_t>(ceilings::captions))
        return core::fail(core::errc::invalid, "more than " + std::to_string(ceilings::captions) +
                                                   " captions up at once (a technical ceiling)");
    words.id = next_caption_++;
    captions_.push_back(std::move(words));
    return captions_.back().id;
}

void director::clear_caption(std::int64_t id) {
    std::erase_if(captions_, [id](const caption& c) { return c.id == id; });
}

void director::clear_captions() {
    captions_.clear();
}

core::result<std::int64_t> director::sound(std::string cue) {
    if (auto room = room_for_order(); !room)
        return std::unexpected(room.error());
    const bool loops = setup_.cue_loops && setup_.cue_loops(cue);
    if (loops && playing_.size() >= static_cast<std::size_t>(ceilings::sounds))
        return core::fail(core::errc::invalid, "more than " + std::to_string(ceilings::sounds) +
                                                   " sounds that loop playing at once (a "
                                                   "technical ceiling)");
    const std::int64_t handle = next_sound_++;
    if (loops)
        playing_.push_back(handle);
    sound_orders_.push_back({sound_order::kind::start, handle, std::move(cue), 0});
    return handle;
}

core::result<void> director::stop_sound(std::int64_t handle, std::int64_t fade_ticks) {
    if (auto room = room_for_order(); !room)
        return room;
    std::erase(playing_, handle);
    sound_orders_.push_back({sound_order::kind::stop, handle, {}, fade_ticks});
    return {};
}

core::result<void> director::music(std::string cue) {
    if (auto room = room_for_order(); !room)
        return room;
    sound_orders_.push_back({sound_order::kind::music, 0, std::move(cue), 0});
    return {};
}

std::vector<sound_order> director::take_sounds() {
    return std::exchange(sound_orders_, {});
}

// ---- actors and walking
// ----------------------------------------------------------------------------

facing facing_toward(std::int64_t dx, std::int64_t dy, bool eight, facing now) {
    if (dx == 0 && dy == 0)
        return now;
    const std::int64_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    const facing across = dx > 0 ? facing::e : facing::w;
    const facing down = dy > 0 ? facing::s : facing::n;
    if (!eight)
        return ax >= ay ? across : down;
    // (Within 22.5 degrees of a straight way: tan 22.5 is 0.414..., taken as 414 / 1000.)
    if (ay * 1000 <= ax * 414)
        return across;
    if (ax * 1000 <= ay * 414)
        return down;
    if (dy > 0)
        return dx > 0 ? facing::se : facing::sw;
    return dx > 0 ? facing::ne : facing::nw;
}

int director::player() const {
    for (int i = 0; i < count(); ++i)
        if (const auto& a = objects_[static_cast<std::size_t>(i)].record.actor; a && a->player)
            return i;
    return -1;
}

std::string director::costume_tag(int index, std::string_view action) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.sheet)
        return {};
    const auto tag = [&](facing f) {
        return std::string(action) + "_" + std::string(facing_name(f));
    };
    const auto has = [&](const std::string& t) { return o.sheet->tag_index(t) >= 0; };
    if (const auto exact = tag(o.faces); has(exact))
        return exact;
    facing across = o.faces, down = o.faces;
    switch (o.faces) {
    case facing::se:
        across = facing::e, down = facing::s;
        break;
    case facing::sw:
        across = facing::w, down = facing::s;
        break;
    case facing::ne:
        across = facing::e, down = facing::n;
        break;
    case facing::nw:
        across = facing::w, down = facing::n;
        break;
    default:
        return {};
    }
    for (const auto f : {across, down})
        if (const auto t = tag(f); has(t))
            return t;
    return {};
}

void director::pose(int index) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor || !o.figure)
        return;
    std::string want;
    if (o.talk_line != 0) {
        want = costume_tag(index, "talk");
        if (!want.empty())
            o.talk_tag = want;
    }
    if (want.empty())
        want = costume_tag(index, o.walk != 0 ? "walk" : "stand");
    if (want.empty() || o.figure->tag() == want)
        return;
    show(index, want);
}

void director::face(int index, facing way) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor || o.faces == way)
        return;
    o.faces = way;
    if (room_for_events())
        pose(index);
}

void director::face_toward(int index, int x, int y) {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor)
        return;
    face(index, facing_toward(static_cast<std::int64_t>(x) * 256 - o.fx,
                              static_cast<std::int64_t>(y) * 256 - o.fy, o.eight, o.faces));
}

core::result<std::int64_t> director::walk(int index, int x, int y, bool waited) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor)
        return core::fail(core::errc::invalid, "the object " + in_quotes(o.record.id) +
                                                   " is no actor: it does not walk");
    if (!walks_ || walks_->empty())
        return core::fail(core::errc::invalid,
                          "the room has no walkable areas to walk in (its set file's 'walkable')");
    if (paths_tick_ != tick_) {
        paths_tick_ = tick_;
        paths_found_ = 0;
        paths_work_ = 0;
    }
    if (paths_found_ >= walk_ceilings::paths)
        return core::fail(core::errc::invalid,
                          "more than " + std::to_string(walk_ceilings::paths) +
                              " walks asked for in one tick (a technical ceiling)");
    ++paths_found_;
    // (The work of all the ways found in a tick is counted together, and held to its ceiling.)
    walk_work work;
    work.spent = paths_work_;
    work.most = setup_.walk_work;
    auto way = walks_->find({o.record.x, o.record.y}, {x, y}, work);
    paths_work_ = work.spent;
    if (way.given_up)
        return core::fail(core::errc::invalid,
                          "the ways asked for in this tick would take more than " +
                              std::to_string(setup_.walk_work) +
                              " edge tests to find (a technical ceiling)");
    if (o.walk != 0)
        end_walk(index, walk_end::stopped);
    const std::int64_t id = next_walk_++;
    if (waited)
        waited_walks_.insert(id);
    o.walk = id;
    o.walk_reaches = way.reaches;
    o.path = std::move(way.points);
    o.leg = 0;
    // (Where it stands already, it has arrived at once.)
    while (o.leg < o.path.size() && static_cast<std::int64_t>(o.path[o.leg].first) * 256 == o.fx &&
           static_cast<std::int64_t>(o.path[o.leg].second) * 256 == o.fy)
        ++o.leg;
    if (o.leg >= o.path.size()) {
        end_walk(index, o.walk_reaches ? walk_end::arrived : walk_end::short_of);
        return id;
    }
    const auto& next = o.path[o.leg];
    o.faces = facing_toward(static_cast<std::int64_t>(next.first) * 256 - o.fx,
                            static_cast<std::int64_t>(next.second) * 256 - o.fy, o.eight, o.faces);
    if (room_for_events())
        pose(index);
    return id;
}

void director::stop(int index) {
    if (objects_[static_cast<std::size_t>(index)].walk != 0)
        end_walk(index, walk_end::stopped);
}

void director::end_walk(int index, walk_end how) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    const std::int64_t id = std::exchange(o.walk, 0);
    o.path.clear();
    o.leg = 0;
    if (waited_walks_.erase(id) != 0)
        walk_ends_[id] = how;
    if (room_for_events())
        pose(index);
}

bool director::walk_up(std::int64_t id) const {
    return id != 0 && std::ranges::any_of(objects_, [id](const object& o) { return o.walk == id; });
}

std::optional<walk_end> director::take_walk_end(std::int64_t id) {
    const auto at = walk_ends_.find(id);
    if (at == walk_ends_.end())
        return std::nullopt;
    const auto how = at->second;
    walk_ends_.erase(at);
    return how;
}

void director::walk_on() {
    for (int i = 0; i < count(); ++i) {
        auto& o = objects_[static_cast<std::size_t>(i)];
        if (o.walk == 0)
            continue;
        // (Its step: its speed in 256ths of a unit a tick, rounded down, at its scale where it
        // walks slower or faster with it; one 256th at the least.)
        const auto& a = *o.record.actor;
        std::int64_t budget = static_cast<std::int64_t>(a.speed) * 256 / 70;
        if (a.scale_speed)
            budget = budget * scale_of(i) / 100;
        budget = std::max<std::int64_t>(budget, 1);
        const facing before = o.faces;
        while (budget > 0 && o.leg < o.path.size()) {
            const std::int64_t tx = static_cast<std::int64_t>(o.path[o.leg].first) * 256;
            const std::int64_t ty = static_cast<std::int64_t>(o.path[o.leg].second) * 256;
            const std::int64_t dx = tx - o.fx, dy = ty - o.fy;
            const auto length = static_cast<std::int64_t>(
                whole_root(static_cast<std::uint64_t>(dx * dx + dy * dy)));
            if (length <= budget) {
                o.fx = tx, o.fy = ty;
                budget -= length;
                ++o.leg;
                if (o.leg < o.path.size()) {
                    const auto& next = o.path[o.leg];
                    o.faces = facing_toward(static_cast<std::int64_t>(next.first) * 256 - o.fx,
                                            static_cast<std::int64_t>(next.second) * 256 - o.fy,
                                            o.eight, o.faces);
                }
            } else {
                // (Along the line to the point, cut toward zero: the same on every machine. Where
                // both ways cut to nothing, a step of a 256th along the longer way, so that every
                // walk comes to its end.)
                std::int64_t sx = dx * budget / length, sy = dy * budget / length;
                if (sx == 0 && sy == 0) {
                    const bool across = (dx < 0 ? -dx : dx) >= (dy < 0 ? -dy : dy);
                    sx = across ? (dx > 0 ? 1 : -1) : 0;
                    sy = across ? 0 : (dy > 0 ? 1 : -1);
                }
                o.fx += sx;
                o.fy += sy;
                budget = 0;
            }
        }
        // (Its place in whole units: the nearest, a half rounded up.)
        o.record.x = static_cast<int>((o.fx + 128) >> 8);
        o.record.y = static_cast<int>((o.fy + 128) >> 8);
        if (o.leg >= o.path.size())
            end_walk(i, o.walk_reaches ? walk_end::arrived : walk_end::short_of);
        else if (o.faces != before && room_for_events())
            pose(i);
    }
}

} // namespace starspeed::games::room

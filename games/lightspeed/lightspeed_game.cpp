#include "games/lightspeed/lightspeed_game.h"

#include <fstream>

#include "formats/original/bin.h"
#include "formats/original/cluster.h"
#include "formats/original/exe.h"
#include "formats/original/fnt.h"
#include "formats/original/pic.h"
#include "games/common/world/world_save.h"
#include "games/lightspeed/embedded_dialogs.h"
#include "import/manifest.h"

namespace starspeed::games::lightspeed {

using core::errc;
using core::fail;

namespace {

/// Race numbers of the species that have a sample conversation.
constexpr int race_fel = 5;

core::result<core::byte_vector> read_file(const vfs::vfs& files, const std::string& name) {
    return files.read(name);
}

/// The readable texts of a data file, as strings "<file>#<n>".
void add_bin_text(content::string_table& strings, const std::string& file, core::byte_view data) {
    const auto runs = formats::find_text_runs(data, 3);
    for (std::size_t i = 0; i < runs.size(); ++i) strings.set(file + "#" + std::to_string(i), formats::unwrap_text(runs[i].text));
}

}  // namespace

core::result<std::unique_ptr<lightspeed_game>> lightspeed_game::load(const vfs::vfs& files, const std::filesystem::path& save_dir) {
    auto detected = import::detect_game(files);
    if (!detected) return std::unexpected(detected.error());
    if (detected->build->id != "lightspeed-1990") return fail(errc::unsupported, "this is not Lightspeed; the pack for " + detected->build->description + " is not written yet");

    std::unique_ptr<lightspeed_game> g(new lightspeed_game);
    g->files_ = &files;
    g->save_dir_ = save_dir;
    g->build_id_ = detected->build->id;

    // Text and tables from the program file.
    auto manifest = import::shipped_manifest(g->build_id_);
    if (!manifest) return std::unexpected(manifest.error());
    auto exe = files.read(detected->exe_name);
    if (!exe) return std::unexpected(exe.error());
    auto prog = formats::build_program_image(*exe);
    if (!prog) return std::unexpected(prog.error());
    auto content = import::extract_content(*prog, *manifest);
    if (!content) return std::unexpected(content.error());
    g->strings_ = std::move(content->strings);

    // The body font: the second font of SPACE.FNT.
    auto fnt_bytes = read_file(files, "space.fnt");
    if (!fnt_bytes) return std::unexpected(fnt_bytes.error());
    auto fonts = formats::parse_fnt(*fnt_bytes);
    if (!fonts) return std::unexpected(fonts.error());
    if (fonts->size() < 2 || (*fonts)[1].glyphs.empty()) return fail(errc::bad_format, "space.fnt has no usable font");
    g->font_ = (*fonts)[1];

    // The texts of the sample conversation, and the conversation itself.
    if (auto bin = files.read("fel1.bin")) {
        add_bin_text(g->strings_, "fel1.bin", *bin);
        const auto text = embedded_dialog("fel");
        auto graph = dialog::parse_graph(nlohmann::json::parse(text, nullptr, false));
        if (!graph) return fail(graph.error().code, "sample conversation: " + graph.error().message);
        g->conversations_[race_fel] = std::make_shared<const dialog::graph>(std::move(*graph));
    }
    g->serializers_ = world_serializers();
    return g;
}

std::shared_ptr<const content::image> lightspeed_game::backdrop() {
    if (backdrop_) return backdrop_;
    // The title backdrop: the first terrain picture the program names.
    if (const auto* name = strings_.find("terrain.picture.1")) {
        if (auto bytes = files_->read(*name)) {
            if (auto img = formats::load_pic_image(*bytes)) backdrop_ = std::make_shared<const content::image>(std::move(*img));
        }
    }
    return backdrop_;
}

std::unique_ptr<ui::screen> lightspeed_game::make_title_screen() {
    std::vector<screens::title_screen::entry> entries;
    auto label = [&](int i) { return strings_.get("menu.title." + std::to_string(i)); };
    entries.push_back({label(0), true, [this] { return ui::screen_action::push(start_new_game(1)); }});
    entries.push_back({label(1), files_->exists("clust2.bin"), [this] { return ui::screen_action::push(start_new_game(2)); }});
    entries.push_back({label(2), has_save(), [this]() -> ui::screen_action {
                           auto loaded = load_game();
                           return loaded ? ui::screen_action::push(std::move(*loaded)) : ui::screen_action::none();
                       }});
    entries.push_back({label(3), false, nullptr});  // not in this slice
    entries.push_back({label(4), false, nullptr});
    return std::make_unique<screens::title_screen>("STARSPEED", std::move(entries), backdrop());
}

std::unique_ptr<ui::screen> lightspeed_game::start_new_game(int cluster_index) {
    const std::string file = "clust" + std::to_string(cluster_index) + ".bin";
    auto bytes = files_->read(file);
    if (!bytes) return nullptr;
    auto cluster = formats::parse_cluster(*bytes);
    if (!cluster) return nullptr;
    world_.clear();
    const auto systems = spawn_cluster(world_, *cluster);
    ensure_player(world_, systems.empty() ? entt::null : systems.front());
    current_cluster_ = cluster_index;
    ticks_ = 0;
    return make_chart();
}

std::unique_ptr<ui::screen> lightspeed_game::make_chart() {
    std::vector<entt::entity> systems;
    for (auto e : world_.view<star_system_info>()) systems.push_back(e);
    // View order is newest first; the chart wants file order.
    std::sort(systems.begin(), systems.end(), [](entt::entity a, entt::entity b) { return entt::to_integral(a) < entt::to_integral(b); });
    screens::environment env{world_, strings_};
    return std::make_unique<screens::starmap_screen>(
        env, std::move(systems),
        [this](entt::entity system) -> std::unique_ptr<ui::screen> {
            return std::make_unique<screens::system_screen>(screens::environment{world_, strings_}, system,
                                                           [this](int race) { return make_conversation(race); });
        },
        [this] { (void)save_game(); });
}

std::unique_ptr<ui::screen> lightspeed_game::make_conversation(int race) {
    auto it = conversations_.find(race);
    if (it == conversations_.end()) return nullptr;
    const auto player = ensure_player(world_);
    return std::make_unique<screens::dialog_screen>(it->second, world_.get<variables>(player).values, strings_,
                                                    screens::race_name(strings_, race));
}

core::result<void> lightspeed_game::save_game() {
    save::save_header header;
    header.game = build_id_;
    header.tick = ticks_;
    auto doc = save::write_save(world_, serializers_, header);
    doc["cluster"] = current_cluster_;
    std::error_code ec;
    std::filesystem::create_directories(save_dir_, ec);
    std::ofstream out(save_path(), std::ios::binary);
    out << save::to_text(doc);
    if (!out) return fail(errc::io, "cannot write " + save_path().string());
    return {};
}

core::result<std::unique_ptr<ui::screen>> lightspeed_game::load_game() {
    std::ifstream in(save_path(), std::ios::binary);
    if (!in) return fail(errc::not_found, "no saved game at " + save_path().string());
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto doc = save::parse_text(text);
    if (!doc) return std::unexpected(doc.error());
    entt::registry loaded;
    auto header = save::read_save(*doc, serializers_, loaded);
    if (!header) return std::unexpected(header.error());
    if (header->game != build_id_) return fail(errc::invalid, "this save is for " + header->game + ", not " + build_id_);
    world_ = std::move(loaded);
    current_cluster_ = doc->value("cluster", 1);
    ticks_ = header->tick;
    return make_chart();
}

}  // namespace starspeed::games::lightspeed

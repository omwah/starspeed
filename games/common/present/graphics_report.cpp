#include "games/common/present/graphics_report.h"

#include "render/raster.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <string>

namespace starspeed::games::present {

std::string software_reason(std::string_view creation_error) {
    if (creation_error.empty())
        return "unknown";
    if (creation_error.find("no Vulkan device") != std::string_view::npos)
        return "no vulkan device";
    // (A feature the device lacks names itself after the words `render::missing_feature` puts
    // before it, up to the end or a colon.)
    const std::string missing = render::missing_feature("");
    if (const auto at = creation_error.find(missing); at != std::string_view::npos) {
        auto name = creation_error.substr(at + missing.size());
        name = name.substr(0, name.find(':'));
        if (!name.empty())
            return "no " + std::string(name);
    }
    if (creation_error.find("shader") != std::string_view::npos ||
        creation_error.find("pipeline") != std::string_view::npos)
        return "pipelines not made";
    if (creation_error.find("cannot be the GPU's") != std::string_view::npos ||
        creation_error.find("swapchain cannot be set") != std::string_view::npos)
        return "the window cannot use the gpu";
    return "device creation failed";
}

bool software_forced(bool flag, const char* environment_value) {
    if (flag)
        return true;
    std::string v = environment_value ? environment_value : "";
    for (auto& ch : v)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return !v.empty() && v != "0" && v != "false" && v != "no" && v != "off";
}

std::vector<std::string> removed_executor_words(bool no_flag, const char* environment_value) {
    constexpr std::string_view why =
        " is no longer taken, so it is ignored. A pack game's pictures are made either wholly by "
        "the GPU or wholly by the processor; for the processor, run with --renderer=software.";
    std::vector<std::string> out;
    if (no_flag)
        out.push_back("--no-gpu-executor" + std::string(why));
    // (Set to anything, and not something that asks for the executor: it asks for none.)
    if (environment_value && *environment_value && !software_forced(false, environment_value))
        out.push_back("STARSPEED_GPU_EXECUTOR=" + std::string(environment_value) + std::string(why));
    return out;
}

renderer_decision choose_renderer(std::optional<settings::renderer_choice> command_line,
                                  const char* environment_renderer,
                                  const char* environment_software,
                                  settings::renderer_choice from_settings) {
    renderer_decision out;
    if (command_line) {
        out.choice = *command_line;
        out.source = renderer_source::command_line;
        return out;
    }
    if (environment_renderer && *environment_renderer) {
        if (const auto named = settings::renderer_of(environment_renderer)) {
            out.choice = *named;
            out.source = renderer_source::environment;
            return out;
        }
        out.warning = "STARSPEED_RENDERER=" + std::string(environment_renderer) +
                      " is not auto, gpu or software: not taken";
    }
    if (software_forced(false, environment_software)) {
        out.choice = settings::renderer_choice::software;
        out.source = renderer_source::environment;
        return out;
    }
    out.choice = from_settings;
    out.source = from_settings == settings::renderer_choice::automatic ? renderer_source::usual
                                                                       : renderer_source::settings;
    return out;
}

std::string chosen_software_reason(const renderer_decision& decision) {
    return decision.source == renderer_source::settings ? "chosen" : "forced";
}

std::string renderer_words(const renderer_decision& decision) {
    const char* where = "default";
    switch (decision.source) {
    case renderer_source::settings:
        where = "settings";
        break;
    case renderer_source::environment:
        where = "environment";
        break;
    case renderer_source::command_line:
        where = "command line";
        break;
    case renderer_source::usual:
        break;
    }
    return "renderer " + settings::renderer_word(decision.choice) + " (" + where + ")";
}

bool gpu_opened(bool game_draws_on_gpu, settings::renderer_choice choice, bool executor_asked) {
    if (choice == settings::renderer_choice::software)
        return false;
    return game_draws_on_gpu || executor_asked;
}

settings::scaling_choice scaling_in_use(settings::scaling_choice chosen, bool game_smooth) {
    if (chosen != settings::scaling_choice::automatic)
        return chosen;
    return game_smooth ? settings::scaling_choice::linear : settings::scaling_choice::nearest;
}

std::string ellipsize(std::string_view text, std::size_t most) {
    if (text.size() <= most)
        return std::string(text);
    if (most < 3)
        return std::string(text.substr(0, most));
    return std::string(text.substr(0, most - 3)) + "...";
}

std::string ellipsize_to_width(std::string_view text, const content::font& font, int pixels) {
    const auto wide = [&font](std::string_view words) {
        return render::raster::text_width(font, words);
    };
    if (wide(text) <= pixels)
        return std::string(text);
    // (The most of the text that, with the dots after it, fits.)
    for (std::size_t keep = text.size(); keep-- > 0;) {
        const std::string cut = std::string(text.substr(0, keep)) + "...";
        if (wide(cut) <= pixels)
            return cut;
    }
    std::string dots = "...";
    while (!dots.empty() && wide(dots) > pixels)
        dots.pop_back();
    return dots;
}

std::string graphics_path(const render::gpu_surface* gpu, std::string_view why_software) {
    if (gpu && !gpu->lost()) {
        std::string out = "vulkan, " + gpu->name();
        if (const auto driver = gpu->driver(); !driver.empty())
            out += ", " + driver;
        return out;
    }
    if (gpu)
        return "software (device lost)";
    return "software (" + std::string(why_software) + ")";
}

std::string graphics_line(const render::gpu_surface* gpu, std::string_view why_software) {
    return "graphics: " + graphics_path(gpu, why_software);
}

std::string executor_words(bool gpu_executor) {
    return gpu_executor ? "frames made by the gpu executor" : "frames made in software";
}

namespace {
constexpr std::uint64_t second_ns = 1'000'000'000;
double ms(std::uint64_t ns) {
    return static_cast<double>(ns) / 1e6;
}
} // namespace

void frame_meter::add(std::uint64_t now, std::uint64_t frame, std::uint64_t simulation,
                      std::uint64_t drawing, std::uint64_t present,
                      const core::stage_totals& stages) {
    samples_.push_back({now, frame, simulation, drawing, present, stages});
    while (!samples_.empty() && now - samples_.front().at > second_ns)
        samples_.pop_front();
}

double frame_meter::average_frame_ms() const {
    if (samples_.empty())
        return 0;
    double sum = 0;
    for (const auto& s : samples_)
        sum += ms(s.frame);
    return sum / static_cast<double>(samples_.size());
}

double frame_meter::average_fps() const {
    if (samples_.size() < 2)
        return 0;
    const std::uint64_t span = samples_.back().at - samples_.front().at;
    if (span == 0)
        return 0;
    return static_cast<double>(samples_.size() - 1) * 1e9 / static_cast<double>(span);
}

double frame_meter::worst_frame_ms() const {
    std::uint64_t worst = 0;
    for (const auto& s : samples_)
        worst = std::max(worst, s.frame);
    return ms(worst);
}

std::string frame_meter::text_lines(std::string_view path) const {
    if (samples_.empty())
        return {};
    double sim = 0, draw = 0, present = 0;
    for (const auto& s : samples_) {
        sim += ms(s.simulation);
        draw += ms(s.drawing);
        present += ms(s.present);
    }
    const double n = static_cast<double>(samples_.size());
    char line[160];
    std::string out = std::string(path) + "\n";
    // (Under 40 characters with a frame time of two digits, as the smallest window shows.)
    const double fps = average_fps();
    if (fps > 0)
        std::snprintf(line, sizeof line, "frame %.1f ms avg, %.1f worst, %.1f fps\n",
                      average_frame_ms(), worst_frame_ms(), fps);
    else
        std::snprintf(line, sizeof line, "frame %.1f ms avg, %.1f worst, - fps\n",
                      average_frame_ms(), worst_frame_ms());
    out += line;
    std::snprintf(line, sizeof line, "sim %.2f  draw %.2f  present %.2f ms", sim / n, draw / n,
                  present / n);
    out += line;
    const auto st = average_stages();
    if (st.total() == 0)
        return out;
    // (Each line under 40 characters at times under 100 ms.)
    using core::stage;
    const auto at = [&st](stage s) { return ms(st.at(s)); };
    std::snprintf(line, sizeof line, "\n2d %.2f world %.2f blend %.2f", at(stage::screen),
                  at(stage::world), at(stage::layer_blend));
    out += line;
    std::snprintf(line, sizeof line, "\nmesh %.2f paint %.2f glow %.2f", at(stage::mesh_build),
                  at(stage::mesh_paint), at(stage::mesh_glows));
    out += line;
    std::snprintf(line, sizeof line, "\nsubmit %.2f wait %.2f read %.2f", at(stage::mesh_submit),
                  at(stage::mesh_wait), at(stage::mesh_read));
    out += line;
    std::snprintf(line, sizeof line, "\ncopy %.2f comp %.2f rgba %.2f", at(stage::mesh_copy),
                  at(stage::composite), at(stage::to_rgba));
    out += line;
    std::snprintf(line, sizeof line, "\nupload %.2f present %.2f", at(stage::upload),
                  at(stage::present));
    out += line;
    // (The GPU executor's stages, where it made the pictures.)
    const bool executor = st.at(stage::frame_compare) + st.at(stage::frame_upload) +
                              st.at(stage::frame_compose) + st.at(stage::frame_present) +
                              st.at(stage::frame_meshes) >
                          0;
    if (executor) {
        std::snprintf(line, sizeof line, "\ngpu: up %.2f comp %.2f present %.2f",
                      at(stage::frame_upload), at(stage::frame_compose), at(stage::frame_present));
        out += line;
        // (The rows compared, out of `up`: what finding the rows to send costs; and the layer of
        // meshes the executor drew itself, out of `comp`.)
        std::snprintf(line, sizeof line, "\ngpu: rows compared %.2f meshes %.2f",
                      at(stage::frame_compare), at(stage::frame_meshes));
        out += line;
    }
    std::snprintf(line, sizeof line, "\nMB a frame: up %.2f back %.2f",
                  static_cast<double>(st.uploaded) / 1e6, static_cast<double>(st.read_back) / 1e6);
    out += line;
    if (executor) {
        std::snprintf(line, sizeof line, " cpu %d%%", cpu_layer_percent());
        out += line;
    }
    return out;
}

int frame_meter::cpu_layer_percent() const {
    if (samples_.empty())
        return 0;
    std::uint64_t layers = 0;
    for (const auto& s : samples_)
        layers += s.stages.cpu_layers;
    return static_cast<int>(layers * 100 / samples_.size());
}

core::stage_totals frame_meter::average_stages() const {
    core::stage_totals sum;
    for (const auto& s : samples_)
        sum += s.stages;
    if (samples_.empty())
        return sum;
    const auto n = static_cast<std::uint64_t>(samples_.size());
    for (auto& v : sum.ns)
        v /= n;
    sum.uploaded /= n;
    sum.read_back /= n;
    return sum;
}

std::string frame_meter::stages_log_line() const {
    if (samples_.empty())
        return {};
    const auto st = average_stages();
    std::string out = "stages, ms a frame:";
    char part[64];
    for (std::size_t i = 0; i < core::stage_count; ++i) {
        const auto s = static_cast<core::stage>(i);
        std::snprintf(part, sizeof part, "%s %s %.3f", i == 0 ? "" : ",", core::stage_name(s),
                      ms(st.at(s)));
        out += part;
    }
    std::snprintf(part, sizeof part, "; kB a frame: up %llu, back %llu",
                  static_cast<unsigned long long>(st.uploaded / 1000),
                  static_cast<unsigned long long>(st.read_back / 1000));
    out += part;
    std::snprintf(part, sizeof part, "; cpu layers %d%%", cpu_layer_percent());
    out += part;
    return out;
}

std::string pacing_words(bool vsync_asked, bool vsync_working) {
    if (!vsync_asked)
        return vsync_working ? "low latency not possible: vsync" : "low latency (no vsync)";
    return vsync_working ? "vsync on" : "vsync asked, not possible: paced";
}

std::optional<bool> vsync_choice(const char* words) {
    std::string v = words ? words : "";
    for (auto& ch : v)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (v == "on" || v == "1" || v == "vsync")
        return true;
    if (v == "low-latency" || v == "low_latency" || v == "off" || v == "0")
        return false;
    return std::nullopt;
}

std::optional<bool> interpolation_choice(const char* words) {
    std::string v = words ? words : "";
    for (auto& ch : v)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (v == "on" || v == "1")
        return true;
    if (v == "off" || v == "0")
        return false;
    return std::nullopt;
}

std::optional<int> antialias_choice(const char* words) {
    std::string v = words ? words : "";
    for (auto& ch : v)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (v == "off" || v == "0")
        return 0;
    if (v == "4" || v == "4x" || v == "on")
        return 4;
    if (v == "8" || v == "8x")
        return 8;
    return std::nullopt;
}

bool tick_stats_wanted(const char* environment_value) {
    return environment_value && std::string_view(environment_value) == "1";
}

void tick_meter::add(std::uint64_t now, int ticks) {
    samples_.push_back({now, ticks, has_last_ && now >= last_at_ ? now - last_at_ : 0});
    last_at_ = now;
    has_last_ = true;
    while (!samples_.empty() && now - samples_.front().at > second_ns)
        samples_.pop_front();
}

void tick_meter::clear() {
    samples_.clear();
    has_last_ = false;
}

int tick_meter::ticks_run() const {
    int sum = 0;
    for (const auto& s : samples_)
        sum += s.ticks;
    return sum;
}

int tick_meter::frames() const {
    return static_cast<int>(samples_.size());
}

int tick_meter::never_drawn() const {
    int sum = 0;
    for (const auto& s : samples_)
        sum += std::max(s.ticks - 1, 0);
    return sum;
}

double tick_meter::longest_gap_ms() const {
    std::uint64_t worst = 0;
    for (const auto& s : samples_)
        worst = std::max(worst, s.gap);
    return ms(worst);
}

std::string tick_meter::text_lines() const {
    if (samples_.empty())
        return {};
    char line[160];
    std::snprintf(line, sizeof line, "ticks %d/s  frames %d/s\nnever drawn %d/s  gap %.1f ms",
                  ticks_run(), frames(), never_drawn(), longest_gap_ms());
    return line;
}

std::string tick_meter::log_line() const {
    char line[160];
    std::snprintf(line, sizeof line,
                  "ticks %d/s, frames %d/s, never drawn %d/s, longest gap %.1f ms", ticks_run(),
                  frames(), never_drawn(), longest_gap_ms());
    return line;
}

original_models_choice original_models_asked(const char* value) {
    original_models_choice out;
    if (!value)
        return out;
    std::string v(value);
    for (auto& c : v)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (v.empty())
        return out;
    out.given = true;
    if (v == "0" || v == "false" || v == "no" || v == "off")
        return out;
    if (v == "1" || v == "on" || v == "true" || v == "yes") {
        out.per_unit = 4;
        return out;
    }
    int n = 0;
    const auto [end, error] = std::from_chars(v.data(), v.data() + v.size(), n);
    if (error == std::errc{} && end == v.data() + v.size() && n >= 2 &&
        n <= render::two_plane_renderer::max_pixels_per_unit) {
        out.per_unit = n;
        return out;
    }
    out.given = false;
    out.warning = "STARSPEED_GPU_MODELS=" + std::string(value) +
                  " is not understood (off, on, or 2 to 16 pixels a unit); it is not taken";
    return out;
}

} // namespace starspeed::games::present

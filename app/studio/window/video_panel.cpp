// The window's maker of videos (see the header).
#include "studio/window/video_panel.h"

#include "studio/window/strings.h"

#include <SDL3/SDL.h>
#include <array>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <system_error>

namespace starspeed::studio {

namespace {

constexpr std::array<const char*, 4> sizes{"720p", "1080p", "1440p", "4k"};

/// Where a video of `scene` is offered to be written: the user's folder of videos, else the
/// folder the studio was started in.
std::string usual_file(const std::string& scene) {
    const char* videos = SDL_GetUserFolder(SDL_FOLDER_VIDEOS);
    std::error_code error;
    const std::filesystem::path dir =
        videos ? std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(videos)))
               : std::filesystem::current_path(error);
    const auto file = (dir / (scene + ".mp4")).u8string();
    return {file.begin(), file.end()};
}

} // namespace

video_panel::~video_panel() {
    stop_ = true;
    if (thread_.joinable())
        thread_.join();
}

void video_panel::give_up() {
    if (!making())
        return;
    stop_ = true;
    thread_.join();
    job_.reset();
}

void video_panel::ask(const preview_of& what) {
    if (!making()) {
        replace_asked_ = false;
        if (what.name != what_.name || file_.empty())
            file_ = usual_file(what.name);
        what_ = what;
    }
    wanted_ = true;
}

void video_panel::start(const project& pack, const std::filesystem::path& game, std::string& said,
                        bool& bad) {
    const std::filesystem::path out{std::u8string(file_.begin(), file_.end())};
    const auto ending = out.extension();
    if (ending != ".mp4" && ending != ".mkv" && ending != ".mov") {
        said = tr("video.ending");
        bad = true;
        return;
    }
    auto job =
        video_job::prepare(pack, game, what_, sizes[static_cast<std::size_t>(size_)], fps_, out);
    if (!job) {
        said = job.error().message;
        bad = true;
        return;
    }
    job_ = std::move(*job);
    stop_ = false;
    done_ = false;
    thread_ = std::thread([this] {
        const auto made = job_->run(&stop_);
        failed_ = !made.has_value();
        result_ = made ? *made : made.error().message;
        done_ = true;
    });
}

void video_panel::draw(const project& pack, const std::filesystem::path& game, std::string& said,
                       bool& bad) {
    if (making() && done_) {
        thread_.join();
        job_.reset();
        bad = failed_ && !stop_;
        said = stop_ ? tr("video.stopped") : failed_ ? result_ : tr("video.made", {file_});
    }
    const std::string title = tr("video.title", {what_.name}) + "###video";
    if (wanted_) {
        ImGui::OpenPopup(title.c_str());
        wanted_ = false;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    const float wide = ImGui::GetFontSize() * 28;
    ImGui::BeginDisabled(making());
    ImGui::SetNextItemWidth(wide / 4);
    if (ImGui::BeginCombo(tr("video.size").c_str(), sizes[static_cast<std::size_t>(size_)])) {
        for (int i = 0; i < static_cast<int>(sizes.size()); ++i)
            if (ImGui::Selectable(sizes[static_cast<std::size_t>(i)], i == size_))
                size_ = i;
        ImGui::EndCombo();
    }
    ImGui::TextUnformatted(tr("video.fps").c_str());
    ImGui::SameLine();
    ImGui::RadioButton("30", &fps_, 30);
    ImGui::SameLine();
    ImGui::RadioButton("60", &fps_, 60);
    ImGui::TextUnformatted(tr("video.file").c_str());
    ImGui::SetNextItemWidth(wide);
    if (ImGui::InputText("##video-file", &file_))
        replace_asked_ = false;
    ImGui::EndDisabled();
    if (making())
        ImGui::TextUnformatted(tr("video.making", {std::to_string(job_->seconds_made())}).c_str());
    else if (!said.empty()) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wide);
        ImGui::TextUnformatted(said.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::Spacing();
    if (making()) {
        if (ImGui::Button(tr("video.stop").c_str()))
            stop_ = true;
    } else if (replace_asked_) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wide);
        ImGui::TextUnformatted(tr("video.there").c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button(tr("video.replace").c_str())) {
            replace_asked_ = false;
            start(pack, game, said, bad);
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("video.keep").c_str()) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            replace_asked_ = false;
    } else {
        if (ImGui::Button(tr("video.make").c_str())) {
            std::error_code error;
            if (std::filesystem::exists(
                    std::filesystem::path(std::u8string(file_.begin(), file_.end())), error))
                replace_asked_ = true;
            else
                start(pack, game, said, bad);
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("video.close").c_str()) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace starspeed::studio

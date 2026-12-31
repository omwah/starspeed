#pragma once
/// What tells a picture the GPU drew wrongly from one it drew rightly and handed over wrongly, for
/// tests that failed: the blocks the wrong pixels lie in and what they hold, and pictures drawn on
/// textures made for them, over and over, in the ways a cure could draw or read them.
///
/// Why blocks: Intel's GPUs keep what is drawn compressed, in blocks of 4 x 4 pixels taken in
/// pairs, with marks elsewhere that say which are. A block read without its marks shows the
/// compressed bytes. That is a guess at a fault seen now and then on one, never proven: red
/// (255,0,0,255) came back as 255,15,0,240, its 32 bits turned by four.

#include "content/content.h"
#include "gpu_frame_check.h"
#include "platform/gpu_layer.h"
#include "platform/gpu_parts.h"
#include "platform/sdl_gpu.h"
#include "platform/shaders/shaders.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace starspeed::test {

/// Whether the pixel `at` differs beyond what blending rounds. (A colour is told by what it comes
/// to over black: a nearly clear one's own rounds.)
inline bool pixel_off(const content::image& got, const content::image& wanted, std::size_t at) {
    const auto* a = &got.pixels[at * 4];
    const auto* b = &wanted.pixels[at * 4];
    bool off = std::abs(a[3] - b[3]) > 4;
    for (std::size_t c = 0; c < 3; ++c)
        off = off || std::abs(a[c] * a[3] - b[c] * b[3]) > 5 * 255;
    return off;
}

/// The pixel `at` as one number, its red lowest, as the device holds it.
inline std::uint32_t pixel_word(const content::image& p, std::size_t at) {
    return p.pixels[at * 4] | std::uint32_t{p.pixels[at * 4 + 1]} << 8 |
           std::uint32_t{p.pixels[at * 4 + 2]} << 16 | std::uint32_t{p.pixels[at * 4 + 3]} << 24;
}

/// The wrong pixels of `got` by the blocks of 4 x 4 they lie in, how many hold the wanted colour
/// turned by four bits, and what the first pair of blocks with one holds.
inline std::string told_blocks(const content::image& got, const content::image& wanted) {
    if (got.width != wanted.width || got.height != wanted.height ||
        got.pixels.size() != wanted.pixels.size() || got.width <= 0)
        return "blocks: no two pictures of one size";
    const auto across = static_cast<std::size_t>(got.width),
               down = static_cast<std::size_t>(got.height);
    const std::size_t wide = (across + 3) / 4;
    std::vector<int> blocks(wide * ((down + 3) / 4));
    std::size_t wrong = 0, turned = 0, first = 0;
    for (std::size_t at = 0; at < across * down; ++at) {
        if (!pixel_off(got, wanted, at))
            continue;
        if (wrong++ == 0)
            first = at;
        const auto w = pixel_word(wanted, at);
        turned += pixel_word(got, at) == (w << 4 | w >> 28);
        ++blocks[at / across / 4 * wide + at % across / 4];
    }
    if (wrong == 0)
        return "blocks: no pixel wrong beyond rounding";
    const auto some = std::ranges::count_if(blocks, [](int n) { return n > 0; });
    const auto whole = std::ranges::count(blocks, 16);
    std::string out = "blocks: " + std::to_string(wrong) + " wrong pixels in " +
                      std::to_string(some) + " blocks of 4 x 4, " + std::to_string(whole) +
                      " of them wrong all over; " + std::to_string(turned) +
                      " hold the wanted colour turned by four bits";
    const std::size_t left = first % across / 8 * 8, top = first / across / 4 * 4;
    out += "\n  the pair at " + std::to_string(left) + "," + std::to_string(top) +
           " (each pixel as alpha, blue, green, red), and what is wanted there:";
    for (std::size_t y = top; y < std::min(top + 4, down); ++y) {
        out += "\n   ";
        for (const auto* p : {&got, &wanted}) {
            for (std::size_t x = left; x < std::min(left + 8, across); ++x) {
                char text[16];
                std::snprintf(text, sizeof text, " %08x", pixel_word(*p, y * across + x));
                out += text;
            }
            out += p == &got ? "  |" : "";
        }
    }
    return out;
}

/// What the last layer that `surface` drew holds now, against `truth`: the layer read again, and,
/// of the picture its particles were laid on before that was copied over the layer, their box. (The
/// first right: the layer was read back wrongly. Both wrong: the laying was, or what it read. Only
/// the first wrong: the copy was.)
inline std::string told_of_laid(platform::sdl_gpu_surface& surface, const content::image& truth) {
    const auto* with = surface.layers_drawn_with();
    if (!with)
        return "no layer to read again";
    std::string error;
    const auto told = [&](SDL_GPUTexture* texture, const SDL_Rect& in) -> std::string {
        auto* cmd = texture ? SDL_AcquireGPUCommandBuffer(surface.device()) : nullptr;
        if (!cmd)
            return "not there";
        const auto p =
            read_texture(surface.device(), cmd, texture, truth.width, truth.height, error);
        if (p.pixels.size() != truth.pixels.size())
            return "not read (" + error + ")";
        std::size_t off = 0;
        for (int y = in.y; y < in.y + in.h; ++y)
            for (int x = in.x; x < in.x + in.w; ++x)
                off += pixel_off(p, truth, static_cast<std::size_t>(y * truth.width + x));
        return off == 0 ? "right" : std::to_string(off) + " pixels wrong";
    };
    const auto& box = with->particles_box();
    return "the layer read again: " + told(with->texture(), {0, 0, truth.width, truth.height}) +
           "; the particles' box, " + std::to_string(box.x) + "," + std::to_string(box.y) + " of " +
           std::to_string(box.w) + " x " + std::to_string(box.h) +
           ", of the picture they were laid on: " +
           told(with->laid(), {box.x, box.y, box.w, box.h});
}

/// Pictures drawn on textures made for each and read back, in turn in each way below, for `seconds`
/// (at least `least` of each). `wrong` counts those that came back wrong of `rounds` of each way,
/// and `later` those of them that were right when read a second time.
struct fresh_targets {
    enum way : std::size_t {
        as_drawn,   ///< drawn and read in one command buffer, as the program does
        never_read, ///< on a texture no shader can read
        read_apart, ///< read in a command buffer of its own, the drawing waited for
        storage,    ///< on a texture a compute shader may write (some drivers compress none)
        laid, ///< a box of it drawn, not cleared first, and copied over another, as particles are
        laid_cleared,  ///< the same, cleared first
        laid_apart,    ///< the same, not cleared, copied and read in command buffers of their own
        after_waiting, ///< as the first, once the device has done all it was given to make it
        settled, ///< as the first, cleared and waited for before, as the program's targets are
        ways
    };
    static constexpr std::array<const char*, ways> names{
        "drawn and read at once",
        "on a texture no shader reads",
        "read apart, after waiting",
        "on a texture for storage too",
        "a box laid and copied",
        "a box laid and copied, cleared first",
        "a box laid and copied apart, after waiting",
        "drawn once its making was waited for",
        "cleared and waited for first (settle_targets)"};

    std::size_t rounds = 0;
    std::array<std::size_t, ways> wrong{}, later{};
    std::string first; ///< what the first wrong picture held
    std::string error; ///< why it stopped, where it could not go on

    std::size_t all_wrong() const {
        std::size_t n = 0;
        for (const auto w : wrong)
            n += w;
        return n;
    }

    std::string told() const {
        std::string out = "fresh textures drawn on, " + std::to_string(rounds) + " of each way:";
        for (std::size_t n = 0; n < ways; ++n)
            out += std::string("\n    ") + names[n] + ": " + std::to_string(wrong[n]) + " wrong" +
                   (wrong[n] ? ", " + std::to_string(later[n]) + " of them right when read again"
                             : "");
        if (!first.empty())
            out += "\n  the first wrong, " + first;
        if (!error.empty())
            out += "\n  given up: " + error;
        return out;
    }

    static constexpr int width = 256, height = 160;
    static constexpr SDL_Rect box{32, 32, 160, 96}; ///< what the ways that lay draw

    /// What is drawn: plain colours, squares, a slope and noise, so that some blocks pack and some
    /// not; `other` is its negative. (The memory of a texture let go of is taken again: with one
    /// picture a drawing that was lost would show the same picture, drawn there before.)
    static content::image pattern(bool other) {
        content::image p;
        p.width = width, p.height = height;
        p.format = content::pixel_format::rgba8;
        std::uint32_t noise = 1;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                noise = noise * 1664525u + 1013904223u;
                const int part = x / 64;
                const std::array<int, 4> c =
                    part == 0   ? std::array{255, 0, 0, 255}
                    : part == 1 ? std::array{(x / 5 + y / 5) % 2 ? 250 : 0, 120, 5, 255}
                    : part == 2 ? std::array{x - 128, y, 128, 255}
                                : std::array{static_cast<int>(noise >> 24),
                                             static_cast<int>(noise >> 16 & 255), 0, 255};
                for (std::size_t k = 0; k < 4; ++k)
                    p.pixels.push_back(
                        static_cast<std::uint8_t>(other && k < 3 ? 255 - c[k] : c[k]));
            }
        return p;
    }

    static fresh_targets run(SDL_GPUDevice* device, double seconds, std::size_t least = 1) {
        fresh_targets out;
        const std::array<content::image, 2> pictures{pattern(false), pattern(true)};
        // (Let go of at the end, whatever became of them; the device keeps what it still uses.)
        struct owned {
            SDL_GPUDevice* device;
            SDL_GPUShader *vertex = nullptr, *fragment = nullptr;
            SDL_GPUGraphicsPipeline* pipeline = nullptr;
            SDL_GPUSampler* nearest = nullptr;
            std::array<SDL_GPUTexture*, 2> sources{};
            ~owned() {
                if (vertex)
                    SDL_ReleaseGPUShader(device, vertex);
                if (fragment)
                    SDL_ReleaseGPUShader(device, fragment);
                if (pipeline)
                    SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
                if (nearest)
                    SDL_ReleaseGPUSampler(device, nearest);
                for (auto* source : sources)
                    if (source)
                        SDL_ReleaseGPUTexture(device, source);
            }
        } with{device};
        namespace shaders = platform::shaders;
        const auto failed = [&out](const char* what) {
            out.error = std::string(what) + ": " + SDL_GetError();
        };
        with.vertex =
            platform::make_shader(device, shaders::quad_vertex, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
        with.fragment = platform::make_shader(device, shaders::quad_fragment,
                                              SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
        with.nearest = platform::make_sampler(device, SDL_GPU_FILTER_NEAREST);
        bool filled = true;
        for (std::size_t n = 0; n < pictures.size(); ++n) {
            with.sources[n] = platform::make_texture(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                                     SDL_GPU_TEXTUREUSAGE_SAMPLER, width, height);
            filled = filled && with.sources[n] && fill(device, with.sources[n], pictures[n]);
        }
        if (with.vertex && with.fragment) {
            SDL_GPUColorTargetDescription target{};
            target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            SDL_GPUGraphicsPipelineCreateInfo pipe{};
            pipe.vertex_shader = with.vertex;
            pipe.fragment_shader = with.fragment;
            pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pipe.target_info.color_target_descriptions = &target;
            pipe.target_info.num_color_targets = 1;
            with.pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipe);
        }
        if (!with.pipeline || !with.nearest || !filled) {
            failed("what is drawn with was not made");
            return out;
        }

        const auto draw = [&](SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* on, std::size_t which,
                              const SDL_Rect* cut, SDL_GPULoadOp load) {
            SDL_GPUColorTargetInfo target{};
            target.texture = on;
            target.load_op = load;
            target.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
            if (cut)
                SDL_SetGPUScissor(pass, cut);
            SDL_BindGPUGraphicsPipeline(pass, with.pipeline);
            const SDL_GPUTextureSamplerBinding picture{with.sources[which], with.nearest};
            SDL_BindGPUFragmentSamplers(pass, 0, &picture, 1);
            const float place[8] = {-1, 1, 1, -1, 0, 0, 1, 1};
            SDL_PushGPUVertexUniformData(cmd, 0, place, sizeof place);
            SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
            SDL_EndGPURenderPass(pass);
        };
        const auto begin = [&] { return SDL_AcquireGPUCommandBuffer(device); };
        const auto apart = [&](SDL_GPUCommandBuffer*& cmd) {
            SDL_SubmitGPUCommandBuffer(cmd);
            SDL_WaitForGPUIdle(device);
            cmd = begin();
            return cmd != nullptr;
        };
        const auto until = SDL_GetTicksNS() + static_cast<Uint64>(std::max(0.0, seconds) * 1e9);
        do {
            for (std::size_t n = 0; n < ways; ++n) {
                const bool lays = n >= laid && n <= laid_apart;
                const std::size_t which = (out.rounds + n) % 2; // (the other one is laid on it)
                auto wanted = pictures[which];
                for (int y = box.y; lays && y < box.y + box.h; ++y) {
                    const auto from = (y * width + box.x) * 4;
                    std::copy_n(pictures[1 - which].pixels.begin() + from, box.w * 4,
                                wanted.pixels.begin() + from);
                }
                SDL_GPUTextureUsageFlags usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
                if (n != never_read)
                    usage |= SDL_GPU_TEXTUREUSAGE_SAMPLER;
                if (n == storage)
                    usage |= SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
                const auto format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
                SDL_GPUTexture* const on =
                    platform::make_texture(device, format, usage, width, height);
                SDL_GPUTexture* const over =
                    lays ? platform::make_texture(device, format, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
                                                  width, height)
                         : nullptr;
                if (on && n == after_waiting)
                    SDL_WaitForGPUIdle(device);
                if (on && n == settled)
                    platform::settle_targets(device, {on});
                SDL_GPUCommandBuffer* cmd = on && (over || !lays) ? begin() : nullptr;
                content::image got;
                if (cmd) {
                    draw(cmd, on, which, nullptr, SDL_GPU_LOADOP_CLEAR);
                    if (lays) {
                        draw(cmd, over, 1 - which, &box,
                             n == laid_cleared ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_DONT_CARE);
                        if (n != laid_apart || apart(cmd)) {
                            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
                            SDL_GPUTextureLocation from{}, to{};
                            from.texture = over, to.texture = on;
                            from.x = to.x = static_cast<Uint32>(box.x);
                            from.y = to.y = static_cast<Uint32>(box.y);
                            SDL_CopyGPUTextureToTexture(copy, &from, &to,
                                                        static_cast<Uint32>(box.w),
                                                        static_cast<Uint32>(box.h), 1, false);
                            SDL_EndGPUCopyPass(copy);
                        }
                    }
                    if (cmd && (n == read_apart || n == laid_apart))
                        apart(cmd);
                    if (cmd)
                        got = read_texture(device, cmd, on, width, height, out.error);
                }
                if (got.pixels.size() != wanted.pixels.size()) {
                    if (out.error.empty())
                        failed(names[n]);
                } else if (got.pixels != wanted.pixels) {
                    ++out.wrong[n];
                    if (out.first.empty())
                        out.first = std::string(names[n]) + ": " + told_difference(got, wanted) +
                                    "; " + told_blocks(got, wanted);
                    if (auto* again = begin())
                        out.later[n] +=
                            read_texture(device, again, on, width, height, out.error).pixels ==
                            wanted.pixels;
                }
                for (auto* texture : {on, over})
                    if (texture)
                        SDL_ReleaseGPUTexture(device, texture);
                if (!out.error.empty())
                    return out;
            }
            ++out.rounds;
        } while (out.rounds < least || SDL_GetTicksNS() < until);
        return out;
    }

private:
    static bool fill(SDL_GPUDevice* device, SDL_GPUTexture* texture,
                     const content::image& picture) {
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = static_cast<Uint32>(picture.pixels.size());
        SDL_GPUTransferBuffer* const sent = SDL_CreateGPUTransferBuffer(device, &info);
        void* const to = sent ? SDL_MapGPUTransferBuffer(device, sent, false) : nullptr;
        SDL_GPUCommandBuffer* const cmd = to ? SDL_AcquireGPUCommandBuffer(device) : nullptr;
        if (to) {
            std::memcpy(to, picture.pixels.data(), picture.pixels.size());
            SDL_UnmapGPUTransferBuffer(device, sent);
        }
        if (cmd) {
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
            SDL_GPUTextureTransferInfo from{};
            from.transfer_buffer = sent;
            SDL_GPUTextureRegion region{};
            region.texture = texture;
            region.w = static_cast<Uint32>(picture.width);
            region.h = static_cast<Uint32>(picture.height);
            region.d = 1;
            SDL_UploadToGPUTexture(copy, &from, &region, false);
            SDL_EndGPUCopyPass(copy);
        }
        const bool done = cmd && SDL_SubmitGPUCommandBuffer(cmd) && SDL_WaitForGPUIdle(device);
        if (sent)
            SDL_ReleaseGPUTransferBuffer(device, sent);
        return done;
    }
};

/// How long `fresh_targets` draws where a test has failed.
constexpr double fresh_targets_seconds = 10;

} // namespace starspeed::test

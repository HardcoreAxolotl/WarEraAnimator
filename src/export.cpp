#include "export.hpp"

#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <format>
#include <fstream>
#include <optional>
#include <utility>
#include <vector>

#include "include/core/SkPixmap.h"
#include "include/core/SkSurface.h"
#include "shell.hpp"
#include "sound.hpp"

namespace {

// All sounds of the film in one file of plain numbers. It is gone together with this object.
class SoundTrack {
public:
    explicit SoundTrack(std::filesystem::path file) : file_(std::move(file)) {}
    ~SoundTrack() {
        std::error_code ignored;
        std::filesystem::remove(file_, ignored);
    }
    bool write(const animation::Scene& scene, const Assets& assets, const std::atomic<bool>& cancel) const {
        const std::vector<animation::Clip> clips = clips_of(scene, assets);
        const std::int64_t all = std::llround(scene.length / scene.frames_per_second * animation::sound_rate);
        std::ofstream stream(file_, std::ios::binary);
        constexpr std::int64_t part = 10 * animation::sound_rate;
        for (std::int64_t first = 0; first < all && !cancel; first += part) {
            const animation::Samples samples = mix(clips, scene.frames_per_second, first, std::min(part, all - first));
            stream.write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(samples.size() * sizeof(float)));
        }
        stream.close();
        return static_cast<bool>(stream);
    }
    // What FFmpeg has to know about it.
    std::string input() const { return std::format("-f f32le -ar {} -ac 2 -i {} ", animation::sound_rate, quote("file:" + std::filesystem::absolute(file_).string())); }

private:
    std::filesystem::path file_;
};

}  // namespace

std::string export_film(const animation::Scene& scene, const Assets& assets,
                        const std::filesystem::path& file, std::atomic<float>& done, const std::atomic<bool>& cancel) {
    std::signal(SIGPIPE, SIG_IGN);  // if FFmpeg stops, get an error from fwrite instead of closing the editor

    std::optional<SoundTrack> sound;
    if (!clips_of(scene, assets).empty()) {
        sound.emplace(file.string() + ".sound");
        if (!sound->write(scene, assets, cancel)) return "cannot write the sound next to the video";
    }

    // The bt709 parts keep the colors the same on phones and computers.
    const std::string command = std::format(
        "ffmpeg -y -v error -f rawvideo -pix_fmt rgba -s {}x{} -r {} -i - {}"
        "-vf scale=out_color_matrix=bt709:out_range=tv,format=yuv420p -c:v libx264 -crf 18 -preset veryfast "
        "-colorspace bt709 -color_primaries bt709 -color_trc bt709 {}-movflags +faststart -f mp4 {}",
        scene.width, scene.height, scene.frames_per_second, sound ? sound->input() : "", sound ? "-c:a aac -b:a 192k " : "",
        quote(std::filesystem::absolute(file).string()));
    FILE* pipe = popen(command.c_str(), "w");
    if (!pipe) return "cannot start FFmpeg";

    const SkImageInfo info =
        SkImageInfo::Make(scene.width, scene.height, kRGBA_8888_SkColorType, kPremul_SkAlphaType);
    // Leave one processor thread for the editor itself.
    const int workers = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
    std::vector<sk_sp<SkSurface>> surfaces;
    for (int i = 0; i < workers; ++i) surfaces.push_back(SkSurfaces::Raster(info));

    bool written = std::ranges::none_of(surfaces, [](const auto& surface) { return surface == nullptr; });
    for (int first = 0; first < scene.length && written && !cancel; first += workers) {
        const int count = std::min(workers, scene.length - first);
        std::vector<std::jthread> threads;
        for (int i = 0; i < count; ++i) {
            threads.emplace_back([&, i] { draw_scene(*surfaces[i]->getCanvas(), assets, scene, first + i); });
        }
        threads.clear();  // waits for all of them
        for (int i = 0; i < count && written; ++i) {
            SkPixmap pixels;
            surfaces[i]->peekPixels(&pixels);
            const std::size_t size = pixels.computeByteSize();
            written = std::fwrite(pixels.addr(), 1, size, pipe) == size;
        }
        done = static_cast<float>(first + count) / static_cast<float>(scene.length);
    }
    const int result = pclose(pipe);
    if (cancel) return "cancelled, the video is not complete";
    if (!written || result != 0) return "FFmpeg could not write the video (is it installed, and is the folder writable?)";
    return "";
}

void Exporter::start(animation::Scene scene, Assets assets, std::filesystem::path file) {
    if (running_) return;
    running_ = true;
    cancel_ = false;
    done_ = 0.0f;
    scene.look_through = {};  // the film has its own cameras
    thread_ = std::jthread([this, scene = std::move(scene), assets = std::move(assets), file = std::move(file)] {
        const std::string error = export_film(scene, assets, file, done_, cancel_);
        {
            const std::scoped_lock lock(mutex_);
            message_ = error.empty() ? "Exported " + file.string() : "Export: " + error;
        }
        running_ = false;
    });
}

std::string Exporter::message() {
    const std::scoped_lock lock(mutex_);
    return message_;
}

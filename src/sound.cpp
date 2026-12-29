#include "sound.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <format>
#include <stdexcept>

#include "shell.hpp"

using animation::sound_rate;

std::shared_ptr<const animation::Samples> read_sound(const std::filesystem::path& file) {
    if (!std::filesystem::is_regular_file(file)) throw std::runtime_error("This file is not there.");
    // At most 30 minutes, or one wrong file would fill the memory.
    const std::string command = std::format("ffmpeg -nostdin -v quiet -i {} -vn -t 1800 -f f32le -ac 2 -ar {} -",
                                            quote("file:" + std::filesystem::absolute(file).string()), sound_rate);
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) throw std::runtime_error("FFmpeg cannot be started.");
    auto samples = std::make_shared<animation::Samples>();
    std::array<float, 16384> part{};
    while (const std::size_t count = std::fread(part.data(), sizeof(float), part.size(), pipe)) samples->insert(samples->end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(count));
    pclose(pipe);
    samples->resize(samples->size() / 2 * 2);
    if (samples->empty()) throw std::runtime_error("There is no sound in this file, or FFmpeg is not installed.");
    return samples;
}

std::vector<animation::Clip> clips_of(const animation::Scene& scene, const Assets& assets) {
    std::vector<animation::Clip> clips;
    for (const animation::Sound& sound : scene.sounds) {
        if (const auto found = assets.sounds->find(sound.file); found != assets.sounds->end()) clips.push_back({&sound, found->second});
    }
    return clips;
}

void SoundPlayer::update(const animation::Scene& scene, const Assets& assets, bool playing, double frame) {
    constexpr std::int64_t ahead = sound_rate / 5;     // how much is sent before it is heard
    constexpr std::int64_t too_far = sound_rate / 8;   // from the picture: then it jumps
    if (!playing || scene.sounds.empty()) {
        if (playing_ && stream_) SDL_ClearAudioStream(stream_);
        playing_ = false;
        return;
    }
    if (!stream_) {
        if (!error.empty()) return;  // it did not work before either
        const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, sound_rate};
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)) stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (!stream_) {
            error = std::string("No sound: ") + SDL_GetError();
            return;
        }
        SDL_ResumeAudioStreamDevice(stream_);
    }
    const std::int64_t now = std::llround(frame / scene.frames_per_second * sound_rate);
    std::int64_t waiting = SDL_GetAudioStreamQueued(stream_) / static_cast<int>(2 * sizeof(float));
    if (!playing_ || std::abs(next_ - waiting - now) > too_far) {  // it begins, or the red line was moved
        SDL_ClearAudioStream(stream_);
        next_ = now;
        waiting = 0;
        playing_ = true;
    }
    if (waiting >= ahead) return;
    const animation::Samples samples = mix(clips_of(scene, assets), scene.frames_per_second, next_, ahead - waiting);
    SDL_PutAudioStreamData(stream_, samples.data(), static_cast<int>(samples.size() * sizeof(float)));
    next_ += ahead - waiting;
}

void SoundPlayer::close() {
    if (stream_) SDL_DestroyAudioStream(stream_);  // and its device
    stream_ = nullptr;
}

#pragma once

#include <SDL3/SDL_audio.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "animation/mix.hpp"
#include "render.hpp"

// Reads any sound file that FFmpeg knows, also the sound of a video. Throws when it cannot. Slow: use a Task.
std::shared_ptr<const animation::Samples> read_sound(const std::filesystem::path& file);

// The sounds of the scene together with their files. Files that are not loaded are left out.
std::vector<animation::Clip> clips_of(const animation::Scene& scene, const Assets& assets);

// Lets you hear the film while it plays in the editor.
class SoundPlayer {
public:
    ~SoundPlayer() { close(); }
    void update(const animation::Scene& scene, const Assets& assets, bool playing, double frame);
    void close();  // before SDL_Quit()
    std::string error;  // why there is no sound, or empty

private:
    SDL_AudioStream* stream_ = nullptr;
    std::int64_t next_ = 0;  // the first moment of the film that was not sent to the speakers yet
    bool playing_ = false;
};

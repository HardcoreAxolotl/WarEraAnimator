#include "animation/mix.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace animation {
namespace {

struct Placed {
    std::int64_t start = 0, end = 0;  // moments of the film
    std::int64_t skip = 0;
    double fade_in = 0, fade_out = 0;  // moments
    float volume = 1;
};

Placed place(const Clip& clip, double rate) {
    const Sound& sound = *clip.sound;
    const auto moment = [&](double frame) { return static_cast<std::int64_t>(std::llround(frame / rate * sound_rate)); };
    Placed out{.start = moment(sound.start), .end = moment(sound.end), .skip = std::llround(std::max(0.0f, sound.skip) * sound_rate),
               .fade_in = std::max(0.0f, sound.fade_in) * sound_rate, .fade_out = std::max(0.0f, sound.fade_out) * sound_rate, .volume = sound.volume};
    out.end = std::min(out.end, out.start + static_cast<std::int64_t>(clip.samples->size() / 2) - out.skip);  // the file can be shorter
    return out;
}

float strength(const Placed& at, std::int64_t moment) {
    double part = 1;
    if (at.fade_in > 0) part = std::min(part, static_cast<double>(moment - at.start) / at.fade_in);
    if (at.fade_out > 0) part = std::min(part, static_cast<double>(at.end - moment) / at.fade_out);
    return at.volume * static_cast<float>(std::clamp(part, 0.0, 1.0));
}

// How much a voice speaks around every hundredth of a second, from 0 to 1. Music gives way just before it, and comes back slowly.
class Speech {
public:
    Speech(const std::vector<Clip>& clips, double rate, std::int64_t first, std::int64_t count) : first_block_(first / block - 1) {
        const std::int64_t blocks = count / block + 4;
        std::vector<float> loud(static_cast<std::size_t>(blocks + before + after), 0.0f);  // begins `before` blocks earlier
        for (const Clip& clip : clips) {
            if (!clip.samples || clip.sound->kind != SoundKind::voice) continue;
            const Placed at = place(clip, rate);
            for (std::size_t i = 0; i < loud.size(); ++i) {
                const std::int64_t from = (first_block_ - before + static_cast<std::int64_t>(i)) * block;
                for (std::int64_t moment = std::max(from, at.start); moment < std::min(from + block, at.end); moment += 4) {
                    const float sample = (*clip.samples)[static_cast<std::size_t>(moment - at.start + at.skip) * 2];
                    loud[i] = std::max(loud[i], std::min(1.0f, std::abs(sample) * strength(at, moment) / 0.04f));
                    any_ = true;
                }
            }
        }
        if (!any_) return;
        for (std::int64_t i = 0; i < blocks; ++i) {
            float most = 0;
            for (std::int64_t k = -before; k < after; ++k) {
                const float fade = k >= 0 ? 1.0f - static_cast<float>(k) / after : 1.0f - static_cast<float>(-k) / before;
                most = std::max(most, loud[static_cast<std::size_t>(i + before + k)] * std::min(1.0f, fade * 1.6f));
            }
            speaks_.push_back(most);
        }
    }
    float at(std::int64_t moment) const {
        if (!any_) return 0;
        const double place = static_cast<double>(moment) / block - static_cast<double>(first_block_);
        const auto i = static_cast<std::size_t>(place);
        return std::lerp(speaks_[i], speaks_[i + 1], static_cast<float>(place - static_cast<double>(i)));
    }

private:
    static constexpr std::int64_t block = sound_rate / 100, before = 45, after = 12;
    std::int64_t first_block_;
    std::vector<float> speaks_;
    bool any_ = false;
};

// Loud moments are rounded off instead of cracking.
float limit(float value) {
    constexpr float free = 0.8f;
    const float size = std::abs(value);
    return size <= free ? value : std::copysign(free + (1 - free) * std::tanh((size - free) / (1 - free)), value);
}

}  // namespace

Samples mix(const std::vector<Clip>& clips, double frames_per_second, std::int64_t first, std::int64_t count) {
    Samples out(static_cast<std::size_t>(std::max<std::int64_t>(0, count)) * 2, 0.0f);
    std::optional<Speech> speech;  // only made when there is something that has to give way
    for (const Clip& clip : clips) {
        if (!clip.samples || clip.samples->empty()) continue;
        const Placed at = place(clip, frames_per_second);
        const std::int64_t from = std::max(first, at.start), to = std::min(first + count, at.end);
        if (from >= to) continue;
        const float quieter = clip.sound->kind == SoundKind::music ? 0.60f : clip.sound->kind == SoundKind::effect ? 0.55f : 0.0f;
        if (quieter > 0 && !speech) speech.emplace(clips, frames_per_second, first, count);
        for (std::int64_t moment = from; moment < to; ++moment) {
            const float loud = strength(at, moment) * (quieter > 0 ? 1 - quieter * speech->at(moment) : 1.0f);
            const auto in = static_cast<std::size_t>(moment - at.start + at.skip) * 2, to_place = static_cast<std::size_t>(moment - first) * 2;
            out[to_place] += (*clip.samples)[in] * loud;
            out[to_place + 1] += (*clip.samples)[in + 1] * loud;
        }
    }
    for (float& value : out) value = limit(value);
    return out;
}

}  // namespace animation

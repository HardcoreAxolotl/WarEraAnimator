#pragma once

#include <algorithm>
#include <string>

#include "animation/scene.hpp"
#include "player_card.hpp"
#include "units.hpp"

// Who rides a unit: their round picture on top of it, and their name below it. Edit this file to change it.
// It never turns with the unit, so that faces and names can be read.
namespace rider_art {

constexpr float picture_size = 0.48f, name_size = 0.24f;     // compared to the length of the unit
constexpr float smallest_picture = 18, smallest_name = 11;   // pixels of a picture that is 720 high

// `length` is that of the unit, and `pixel` is one pixel of such a picture, both in the canvas's own measure.
inline float width_of(float length, float pixel) { return std::max(picture_size * length, smallest_picture * pixel); }

inline void draw(SkCanvas& canvas, const animation::Rider& rider, bool with_name, SkPoint middle, float length, float pixel, const player_card::Look& look) {
    if (rider.name.empty()) return;
    animation::PlayerCard card;
    card.name = rider.name;
    card.show_name = card.show_flag = card.show_level = card.show_damage = false;
    const float width = width_of(length, pixel);
    canvas.save();
    canvas.translate(middle.x(), middle.y());
    player_card::draw(canvas, card, width, look);
    if (with_name) {
        const float size = std::max(name_size * length, smallest_name * pixel), y = std::max(0.5f * length, 0.55f * width) + 0.75f * size;
        SkFont font(look.font, size);
        font.setSubpixel(true);
        font.setLinearMetrics(true);
        const float letters = font.measureText(rider.name.data(), rider.name.size(), SkTextEncoding::kUTF8);
        canvas.drawRRect(SkRRect::MakeRectXY(SkRect::MakeXYWH(-letters / 2 - 0.4f * size, y - 0.65f * size, letters + 0.8f * size, 1.3f * size), 0.3f * size, 0.3f * size), units::fill(player_card::dark));
        player_card::text_in_middle(canvas, rider.name, font, 0, y, player_card::white);
    }
    canvas.restore();
}

}  // namespace rider_art

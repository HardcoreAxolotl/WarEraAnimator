#include "announcements.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "include/core/SkFont.h"
#include "include/core/SkRRect.h"
#include "animation/events.hpp"
#include "map.hpp"
#include "map_icons.hpp"

using animation::Relation;
using animation::RelationChange;
using animation::Scene;

namespace {

constexpr double seconds_shown = 3.0;
constexpr double seconds_to_come = 0.35;

std::string words(const RelationChange& change, const std::string& a, const std::string& b, Relation before) {
    switch (change.relation) {
        case Relation::war: return a + " declared war on " + b;
        case Relation::ally: return a + " and " + b + " are now allies";
        default: return before == Relation::war ? a + " and " + b + " made peace" : a + " left the alliance with " + b;
    }
}

}  // namespace

void draw_announcements(SkCanvas& canvas, const Assets& assets, const Scene& scene, double frame) {
    if (!assets.world || !assets.art || !scene.map.shown || scene.map.relations.empty()) return;
    const warera::World& world = *assets.world;
    const MapArt& art = *assets.art;
    const float unit = static_cast<float>(std::min(scene.width, scene.height)) / 720.0f;
    float top = 34 * unit;
    using animation::EventKind;
    for (const animation::Event& event : animation::events_of(scene, animation::only(EventKind::war, EventKind::alliance, EventKind::peace))) {
        const double seconds = (frame - event.frame) / scene.frames_per_second;
        const auto found = std::ranges::find(scene.map.relations, event.id, &RelationChange::id);
        if (seconds < 0 || seconds >= seconds_shown || found == scene.map.relations.end() || !found->announce) continue;
        const RelationChange& change = *found;
        const warera::Country* a = world.country(change.a);
        const warera::Country* b = world.country(change.b);
        if (!a || !b) continue;
        const Relation original = original_relation(world, change.a, change.b);
        const Relation before = scene.map.relation_at(change.a, change.b, original, change.frame - 0.5);
        const std::string text = words(change, country_film_name(world, scene.map, change.a), country_film_name(world, scene.map, change.b), before);

        // It drops in, and fades out.
        const auto come = static_cast<float>(std::clamp(seconds / seconds_to_come, 0.0, 1.0));
        const float shown = 1 - (1 - come) * (1 - come) * (1 - come);
        const float alpha = shown * static_cast<float>(std::clamp((seconds_shown - seconds) / 0.4, 0.0, 1.0));

        SkFont font(art.font, 21 * unit);
        font.setSubpixel(true);
        const float text_width = font.measureText(text.data(), text.size(), SkTextEncoding::kUTF8);
        const float height = 42 * unit, flag_height = 19 * unit, flag_width = flag_height * 4 / 3, gap = 9 * unit;
        const float mark = 20 * unit;
        const float width = 2 * flag_width + mark + text_width + 6 * gap;
        const SkRect box = SkRect::MakeXYWH((static_cast<float>(scene.width) - width) / 2, top - (1 - shown) * 26 * unit, width, height);
        top += height + 8 * unit;

        canvas.saveLayerAlphaf(nullptr, alpha);
        const SkRRect round = SkRRect::MakeRectXY(box, 5 * unit, 5 * unit);
        canvas.drawRRect(round, map_icons::fill(map_look::rgb(0x0C1315, 0.95f)));
        const SkColor4f edge = change.relation == Relation::war ? map_look::rgb(0xB83A3A) : change.relation == Relation::ally ? map_look::rgb(0x3FA36F) : map_look::rgb(0x4B7FB8);
        canvas.drawRRect(round, map_icons::line(edge, 1.6f * unit));

        float x = box.left() + 1.5f * gap;
        const auto flag = [&](const std::string& code) {
            const auto found = art.flag_places.find(code);
            if (art.flags && found != art.flag_places.end()) {
                const SkRect place = SkRect::MakeXYWH(x, box.centerY() - flag_height / 2, flag_width, flag_height);
                canvas.save();
                canvas.clipRRect(SkRRect::MakeRectXY(place, 3 * unit, 3 * unit), true);
                canvas.drawImageRect(art.flags, found->second, place, SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear), nullptr,
                                     SkCanvas::kStrict_SrcRectConstraint);
                canvas.restore();
            }
            x += flag_width + gap;
        };
        flag(a->code);
        canvas.save();
        canvas.translate(x + mark / 2, box.centerY());
        canvas.scale(mark / 2, mark / 2);
        if (change.relation == Relation::war) {
            for (const float angle : {-45.0f, 45.0f}) {
                canvas.save();
                canvas.rotate(angle);
                map_icons::sword(canvas, map_look::rgb(0xFF6A6A));
                canvas.restore();
            }
        } else if (change.relation == Relation::ally) {
            map_icons::shield(canvas, map_look::rgb(0x5FD39A));
        } else {
            map_icons::dove(canvas, map_look::rgb(0x9CC8F5));
        }
        canvas.restore();
        x += mark + gap;
        flag(b->code);
        canvas.drawSimpleText(text.data(), text.size(), SkTextEncoding::kUTF8, x, box.centerY() + 7 * unit, font, map_icons::fill({0.94f, 0.96f, 0.97f, 1}));
        canvas.restore();
    }
}

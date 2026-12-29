#include "render.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <ranges>
#include <string_view>

#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPathEffect.h"
#include "include/core/SkRRect.h"
#include "include/effects/SkDashPathEffect.h"
#include "include/effects/SkTrimPathEffect.h"
#include "announcements.hpp"
#include "base_art.hpp"
#include "group_render.hpp"
#include "battle_card.hpp"
#include "map.hpp"
#include "night.hpp"
#include "player_card.hpp"
#include "rider_art.hpp"
#include "trails.hpp"
#include "units.hpp"

using animation::Object;
using animation::Pose;
using animation::Property;
using animation::Scene;
using animation::Shape;
using animation::Value;

namespace {

SkColor4f to_color(const Value& value, float alpha = 1.0f) { return {value[0], value[1], value[2], alpha}; }

SkPaint fill_paint(const SkColor4f& color) {
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor4f(color);
    return paint;
}

SkPaint stroke_paint(const SkColor4f& color, float width) {
    SkPaint paint = fill_paint(color);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(width);
    paint.setStrokeJoin(SkPaint::kRound_Join);
    return paint;
}

SkFont font_of(const Object& object, const sk_sp<SkTypeface>& typeface) {
    SkFont font(typeface, std::max(1.0f, object.height));
    font.setSubpixel(true);
    return font;
}

// The box around the letters when the text starts at 0, 0.
SkRect text_bounds(const Object& object, const SkFont& font) {
    SkRect bounds;
    font.measureText(object.text.data(), object.text.size(), SkTextEncoding::kUTF8, &bounds);
    return bounds;
}

// The part of a path between two places on it, from 0 to 1.
SkPath path_shape(const Object& object, double from = 0, double to = 1) {
    const auto curve = animation::curve_of(object.path);
    SkPathBuilder builder;
    const int steps = std::clamp(static_cast<int>(object.path.points.size()) * 24, 2, 800);
    for (int i = 0; i <= steps; ++i) {
        const Value point = curve->at(from + (to - from) * i / steps);
        if (i == 0) builder.moveTo(point[0], point[1]);
        else builder.lineTo(point[0], point[1]);
    }
    return builder.detach();
}

SkRect local_bounds(const Object& object, const sk_sp<SkTypeface>& typeface) {
    if (object.shape == Shape::text) {
        const SkRect bounds = text_bounds(object, font_of(object, typeface));
        return SkRect::MakeXYWH(-bounds.width() / 2.0f, -bounds.height() / 2.0f, bounds.width(), bounds.height());
    }
    if (object.shape == Shape::unit) {
        const units::UnitInfo* unit = units::find(object.unit);
        const float height = object.width * (unit ? unit->width : 100.0f) / 100.0f;
        return SkRect::MakeXYWH(-object.width / 2.0f, -height / 2.0f, object.width, height);
    }
    if (object.shape == Shape::player) return player_card::bounds(object.player, object.width);
    if (object.shape == Shape::base) return base_art::bounds(object.player, object.width);
    if (object.shape == Shape::battle) return battle_card::bounds(object.battle, object.width);
    if (object.shape == Shape::path) return path_shape(object).getBounds().makeOutset(6, 6);
    return SkRect::MakeXYWH(-object.width / 2.0f, -object.height / 2.0f, object.width, object.height);
}

SkPath shape_path(const Object& object) {
    const SkRect box = SkRect::MakeXYWH(-object.width / 2.0f, -object.height / 2.0f, object.width, object.height);
    if (object.shape == Shape::ellipse) return SkPath::Oval(box);
    if (object.shape == Shape::triangle) {
        SkPathBuilder builder;
        builder.moveTo(0, box.top()).lineTo(box.right(), box.bottom()).lineTo(box.left(), box.bottom()).close();
        return builder.detach();
    }
    return SkPath::RRect(SkRRect::MakeRectXY(box, object.corner, object.corner));
}

// The first part of a text. It never cuts through the middle of a UTF-8 letter.
std::string_view first_letters(std::string_view text, float part) {
    const auto starts_letter = [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; };
    const auto letters = static_cast<float>(std::ranges::count_if(text, starts_letter));
    auto wanted = static_cast<int>(std::floor(letters * part + 0.001f));
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (starts_letter(text[i]) && wanted-- == 0) return text.substr(0, i);
    }
    return text;
}

void draw_text(SkCanvas& canvas, const Object& object, const Pose& pose, const sk_sp<SkTypeface>& typeface) {
    const SkFont font = font_of(object, typeface);
    // Placed by the full text, so the letters stay where they are while it is being typed.
    const SkRect bounds = text_bounds(object, font);
    const std::string_view text = first_letters(object.text, pose[Property::reveal][0]);

    const auto draw = [&](const SkPaint& paint) {
        canvas.drawSimpleText(text.data(), text.size(), SkTextEncoding::kUTF8, -bounds.centerX(), -bounds.centerY(),
                              font, paint);
    };
    // The outline goes behind the letters, so only its outer half shows.
    if (object.outline > 0.0f) draw(stroke_paint(to_color(object.outline_color), object.outline * 2.0f));
    draw(fill_paint(to_color(pose[Property::color])));
}

void draw_shape(SkCanvas& canvas, const Object& object, const Pose& pose) {
    const SkPath path = shape_path(object);
    const float reveal = pose[Property::reveal][0];
    const bool partly = reveal < 1.0f;

    canvas.drawPath(path, fill_paint(to_color(pose[Property::color], reveal)));
    if (object.outline <= 0.0f && !partly) return;

    // A shape without an outline still needs a line to draw while it is being revealed.
    SkPaint line = object.outline > 0.0f ? stroke_paint(to_color(object.outline_color), object.outline)
                                         : stroke_paint(to_color(pose[Property::color]), 4.0f);
    if (partly) line.setPathEffect(SkTrimPathEffect::Make(0.0f, reveal));
    canvas.drawPath(path, line);
}

sk_sp<SkImage> picture_of(const Assets& assets, const std::string& name) {
    const auto found = assets.pictures->find(name);
    return found == assets.pictures->end() ? nullptr : found->second;
}

void draw_image(SkCanvas& canvas, const Assets& assets, const Object& object, const Pose& pose) {
    const SkRect box = local_bounds(object, assets.typeface);
    const SkRRect round = SkRRect::MakeRectXY(box, object.corner, object.corner);
    const float reveal = pose[Property::reveal][0];
    canvas.save();
    if (reveal < 1.0f) canvas.clipRect(SkRect::MakeXYWH(box.left() - object.outline, box.top() - object.outline, (box.width() + 2 * object.outline) * reveal, box.height() + 2 * object.outline));
    canvas.save();
    canvas.clipRRect(round, true);
    if (const sk_sp<SkImage> image = picture_of(assets, object.image)) {
        canvas.drawImageRect(image, box, SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear));
    } else {  // there is no such file: a box with a cross
        canvas.drawPaint(fill_paint({0.35f, 0.36f, 0.40f, 1}));
        const SkPaint cross = stroke_paint({0.65f, 0.66f, 0.70f, 1}, std::max(box.width(), box.height()) * 0.01f);
        canvas.drawLine(box.left(), box.top(), box.right(), box.bottom(), cross);
        canvas.drawLine(box.right(), box.top(), box.left(), box.bottom(), cross);
    }
    canvas.restore();
    if (object.outline > 0.0f) canvas.drawRRect(round, stroke_paint(to_color(object.outline_color), object.outline));
    canvas.restore();
}

// `size`: on the board, the line grows slower than the path. See steady_size().
void draw_path(SkCanvas& canvas, const Object& object, const Pose& pose, double frame, float size) {
    const animation::Path& path = object.path;
    if (path.line == animation::PathLine::hidden || path.points.size() < 2) return;
    const float width = std::max(object.outline, 0.001f) * size;
    const SkColor4f color = to_color(pose[Property::color]);
    const double end = pose[Property::reveal][0];
    SkPaint line = stroke_paint(color, width);
    line.setStrokeCap(SkPaint::kRound_Cap);
    SkPaint dashed = line;
    const SkScalar dashes[]{width * 3, width * 3};
    dashed.setPathEffect(SkDashPathEffect::Make(dashes, 0));
    if (path.line != animation::PathLine::progress) {
        canvas.drawPath(path_shape(object, 0, end), path.line == animation::PathLine::solid ? line : dashed);
        return;
    }
    const double done = std::min(end, path.progress(frame));
    dashed.setAlphaf(0.6f);
    if (done < end) canvas.drawPath(path_shape(object, done, end), dashed);
    if (done > 0) canvas.drawPath(path_shape(object, 0, done), line);
}

player_card::Look look_of(const Assets& assets, const Scene& scene, const Object& object, const Pose& pose) {
    player_card::Look look{.picture = picture_of(assets, object.player.picture), .font = assets.typeface, .ring = to_color(pose[Property::color]), .flags = nullptr};
    if (assets.art) look.font = assets.art->font;
    const warera::Country* country = assets.world ? assets.world->country(object.player.country) : nullptr;
    if (country) {
        look.ring = country_unit_color(*assets.world, scene.map, country->id);
        if (assets.art && assets.art->flags) {
            if (const auto flag = assets.art->flag_places.find(country->code); flag != assets.art->flag_places.end()) {
                look.flags = assets.art->flags;
                look.flag = flag->second;
            }
        }
    }
    return look;
}

void draw_player(SkCanvas& canvas, const Assets& assets, const Scene& scene, const Object& object, const Pose& pose) {
    player_card::draw(canvas, object.player, object.width, look_of(assets, scene, object, pose));
}

void draw_base(SkCanvas& canvas, const Assets& assets, const Scene& scene, const Object& object, const Pose& pose, double frame) {
    const base_art::Moment now{static_cast<float>((frame - object.start) / scene.frames_per_second), base_is_busy(assets, scene, object, frame)};
    base_art::draw(canvas, object.player, object.army, object.width, look_of(assets, scene, object, pose), now);
}

void draw_battle(SkCanvas& canvas, const Assets& assets, const Scene& scene, const Object& object, double frame) {
    battle_card::Look look{.font = assets.art ? assets.art->font : assets.typeface, .flags = assets.art ? assets.art->flags : nullptr, .defender = {}, .attacker = {}};
    const auto side = [&](const std::string& id, const SkColor4f& other) {
        battle_card::Side out{.color = other};
        const warera::Country* country = assets.world ? assets.world->country(id) : nullptr;
        if (!country) return out;
        out.color = country_unit_color(*assets.world, scene.map, id);
        if (assets.art) {
            if (const auto flag = assets.art->flag_places.find(country->code); flag != assets.art->flag_places.end()) out.flag = flag->second;
        }
        return out;
    };
    look.defender = side(object.battle.defender, {0.25f, 0.55f, 0.80f, 1});
    look.attacker = side(object.battle.attacker, {0.80f, 0.30f, 0.28f, 1});
    battle_card::draw(canvas, object.battle, object.width, look, frame, scene.frames_per_second);
}

void draw_unit(SkCanvas& canvas, const Object& object, const Pose& pose, const SkMatrix& world, const SkMatrix& ground,
               double seconds) {
    const units::UnitInfo* info = units::find(object.unit);
    if (!info) return;
    const float size = object.width / 100.0f;  // units are drawn 100 long

    units::Unit unit;
    unit.color = to_color(pose[Property::color]);
    unit.aim = pose[Property::aim][0];
    unit.seconds = static_cast<float>(seconds);
    unit.fire = pose.fire;
    unit.seed = object.id;
    // How far the ground has moved along the unit, so the tracks roll with it and stop with it.
    const SkPoint place = ground.mapPoint({0, 0});
    const SkVector forward = ground.mapVector(size, 0);
    const float length = forward.length();
    if (length > 0.0f) unit.travelled = -forward.dot(place) / (length * length);
    // The light always comes from the same side of the picture, whichever way the unit is turned.
    if (const std::optional<SkMatrix> inverse = world.invert()) {
        unit.shadow = inverse->mapVector(1, 1);
        unit.shadow.normalize();
    }

    canvas.scale(size, size);
    const float reveal = pose[Property::reveal][0];
    if (reveal < 1.0f) canvas.clipRect(SkRect::MakeLTRB(-150, -150, -60 + 140 * reveal, 150));  // from the back to the front
    info->draw(canvas, unit);
}

SkMatrix local_matrix(const Pose& pose) {
    const Value& position = pose[Property::position];
    const Value& scale = pose[Property::scale];
    SkMatrix matrix = SkMatrix::Translate(position[0], position[1]);
    matrix.preRotate(pose[Property::rotation][0]);
    matrix.preScale(scale[0], scale[1]);
    return matrix;
}

}  // namespace

// How much bigger than on the map. Only for things on the map itself: what moves with them gets it from them.
float object_size(const Scene& scene, const Object& object, double frame) {
    if (object.parent != 0 || object.shape == Shape::path || !scene.on_board(object)) return 1.0f;
    return animation::steady_size(scene.camera_at(frame).zoom, object.made_at_zoom) * scene.map.things;
}

animation::Pose scene_pose(const Scene& scene, const Object& object, double frame) {
    Pose pose = pose_at(object, frame, scene.frames_per_second);
    if (const auto place = scene.path_place(object, frame)) {
        pose[Property::position][0] += place->x;
        pose[Property::position][1] += place->y;
        if (object.face_travel) pose[Property::rotation][0] += place->heading;
    }
    return pose;
}

// The object in whose coordinates this one is placed. For something on a path that is the parent of the path.
static const Object* around(const Scene& scene, const Object& object) {
    const Object* path = scene.path_of(object.follows);
    return scene.find(path ? path->parent : object.parent);
}

// Like world_matrix, but without the camera: a tank's tracks must not roll because the camera moves.
SkMatrix on_the_ground(const Scene& scene, const Object& object, double frame) {
    SkMatrix matrix;
    for (const Object* one = &object; one; one = around(scene, *one)) matrix.postConcat(local_matrix(scene_pose(scene, *one, frame)));
    return matrix;
}

SkMatrix parent_matrix(const Scene& scene, const Object& object, double frame) {
    if (const Object* parent = around(scene, object)) return world_matrix(scene, *parent, frame);
    if (scene.on_board(object)) {
        SkMatrix matrix = map_matrix(scene, frame);
        matrix.preScale(1.0f / animation::map_units, 1.0f / animation::map_units);
        return matrix;
    }
    const Object* path = scene.path_of(object.follows);
    const Value& anchor = path ? path->anchor : object.anchor;
    SkMatrix matrix = SkMatrix::Scale(scene.ui_scale(), scene.ui_scale());
    matrix.preTranslate(anchor[0] * scene.ui_width(), anchor[1] * scene.ui_height());
    return matrix;
}

SkMatrix world_matrix(const Scene& scene, const Object& object, double frame) {
    SkMatrix matrix = SkMatrix::Concat(parent_matrix(scene, object, frame), local_matrix(scene_pose(scene, object, frame)));
    const float size = object_size(scene, object, frame);
    matrix.preScale(size, size);
    return matrix;
}

// Where a unit was a moment ago, for its trail. Measured on the ground, so the camera does not matter.
static void draw_object_trail(SkCanvas& canvas, const Scene& scene, const Object& object, double frame) {
    const units::UnitInfo* info = units::find(object.unit);
    if (!info || info->trail == trails::Kind::none) return;
    const Object* root = &object;
    while (const Object* parent = around(scene, *root)) root = parent;
    const double rate = scene.frames_per_second;
    // The size is the one of this moment, or the whole trail would change while the camera flies.
    const float size = on_the_ground(scene, object, frame).mapVector(object.width, 0).length() * object_size(scene, *root, frame);
    const auto at = [&](double ago) {
        const double then = frame - ago * rate;
        if (!object.exists_at(then)) return trails::Moment{};
        const SkMatrix now = on_the_ground(scene, object, then), before = on_the_ground(scene, object, then - 1);
        const SkVector ahead = now.mapVector(1, 0);
        const float step = (now.mapPoint({0, 0}) - before.mapPoint({0, 0})).length();
        return trails::Moment{now.mapPoint({0, 0}), std::atan2(ahead.y(), ahead.x()) * 57.29578f, std::min(1.0f, step * 25.0f / std::max(size, 0.001f)),
                              pose_at(object, then, rate)[Property::opacity][0] > 0.3f && scene.out_of_base(object, then) > 0};
    };
    canvas.save();
    canvas.concat(parent_matrix(scene, *root, frame));
    trails::draw(canvas, info->trail, at, size, frame / rate);
    canvas.restore();
}

static void draw_object(SkCanvas& canvas, const Assets& assets, const Scene& scene, const Object& object, double frame) {
    const Pose pose = pose_at(object, frame, scene.frames_per_second);
    float opacity = pose[Property::opacity][0];
    for (const Object* parent = scene.find(object.parent); parent; parent = scene.find(parent->parent)) {
        opacity *= pose_at(*parent, frame, scene.frames_per_second)[Property::opacity][0];
    }
    const float out = scene.out_of_base(object, frame);
    opacity *= gate_opacity(out);
    if (opacity <= 0.0f || pose[Property::reveal][0] <= 0.0f) return;

    canvas.save();
    // Fade the object as a whole, or the fill would shine through its outline.
    if (opacity < 1.0f) canvas.saveLayerAlphaf(nullptr, opacity);
    const SkMatrix world = world_matrix(scene, object, frame);
    canvas.concat(world);
    canvas.scale(gate_size(out), gate_size(out));
    switch (object.shape) {
        case Shape::text: draw_text(canvas, object, pose, assets.typeface); break;
        case Shape::unit: draw_unit(canvas, object, pose, world, on_the_ground(scene, object, frame), (frame - object.start) / scene.frames_per_second); break;
        case Shape::image: draw_image(canvas, assets, object, pose); break;
        case Shape::player: draw_player(canvas, assets, scene, object, pose); break;
        case Shape::base: draw_base(canvas, assets, scene, object, pose, frame); break;
        case Shape::battle: draw_battle(canvas, assets, scene, object, frame); break;
        case Shape::camera: break;  // only the editor shows it
        case Shape::path: draw_path(canvas, object, pose, frame, scene.on_board(object) ? animation::steady_size(scene.camera_at(frame).zoom, object.made_at_zoom) : 1.0f); break;
        default: draw_shape(canvas, object, pose); break;
    }
    if (opacity < 1.0f) canvas.restore();
    canvas.restore();
    if (object.shape != Shape::unit || object.rider.name.empty()) return;
    const player_card::Look look{.picture = picture_of(assets, object.rider.picture), .font = assets.art ? assets.art->font : assets.typeface, .ring = to_color(pose[Property::color]), .flags = nullptr};
    if (opacity < 1.0f) canvas.saveLayerAlphaf(nullptr, opacity);
    rider_art::draw(canvas, object.rider, object.rider_name, world.mapPoint({0, 0}), world.mapVector(object.width, 0).length() * gate_size(out),
                    static_cast<float>(std::min(scene.width, scene.height)) / 720.0f * gate_size(out), look);
    if (opacity < 1.0f) canvas.restore();
}

void draw_scene(SkCanvas& canvas, const Assets& assets, const Scene& scene, double frame) {
    if (assets.world && assets.art && scene.map.shown && !scene.map.world.empty()) {
        draw_map(canvas, *assets.art, *assets.world, scene, frame);
        draw_night(canvas, assets, scene, frame);
    } else {
        canvas.clear(to_color(scene.background));
    }
    // What drives out of a base comes from below it.
    const auto at_a_base = [&](const Object& object) {
        const Object* path = scene.path_of(object.follows);
        return path && (path->path.from_base != 0 || path->path.to_base != 0);
    };
    // The board from back to front: paths, groups, trails, everything else. Then the UI layer on top of it.
    const auto draw_layer = [&](bool board, bool paths) {
        for (const Object& object : scene.objects) {
            if (object.exists_at(frame) && scene.on_board(object) == board && (!board || ((object.shape == Shape::path) == paths && !at_a_base(object)))) draw_object(canvas, assets, scene, object, frame);
        }
    };
    draw_layer(true, true);
    draw_groups(canvas, assets, scene, frame);
    for (const Object& object : scene.objects) {
        if (object.trail && object.shape == Shape::unit && object.exists_at(frame)) draw_object_trail(canvas, scene, object, frame);
    }
    for (const Object& object : scene.objects) if (object.exists_at(frame) && at_a_base(object) && scene.on_board(object)) draw_object(canvas, assets, scene, object, frame);
    draw_layer(true, false);
    draw_announcements(canvas, assets, scene, frame);
    draw_calendar(canvas, assets, scene, frame);
    draw_layer(false, false);
}

int object_at(const sk_sp<SkTypeface>& typeface, const Scene& scene, double frame, SkPoint point) {
    // In the opposite order of drawing.
    struct Layer { bool board, paths, all; };
    for (const Layer layer : {Layer{false, false, true}, Layer{true, false, false}, Layer{true, true, false}}) {
        for (const Object& object : scene.objects | std::views::reverse) {
            const bool is_path = object.shape == Shape::path;
            if (object.shape == Shape::camera || object.locked) continue;
            if (!object.exists_at(frame) || scene.out_of_base(object, frame) <= 0 || scene.on_board(object) != layer.board || (!layer.all && is_path != layer.paths)) continue;
            const SkMatrix matrix = world_matrix(scene, object, frame);
            const std::optional<SkMatrix> inverse = matrix.invert();
            if (!inverse) continue;  // shrunk to nothing
            const SkPoint local = inverse->mapPoint(point);
            bool hit = false;
            if (is_path) {  // close to the line
                const auto curve = animation::curve_of(object.path);
                for (int i = 0; i <= 400 && !hit && object.path.points.size() > 1; ++i) {
                    const Value on_line = curve->at(i / 400.0);
                    hit = (matrix.mapPoint({on_line[0], on_line[1]}) - point).length() < 8.0f * scene.ui_scale();
                }
            } else if (object.shape == Shape::rectangle || object.shape == Shape::ellipse || object.shape == Shape::triangle) {
                hit = shape_path(object).contains(local.x(), local.y());
            } else {
                hit = local_bounds(object, typeface).contains(local.x(), local.y());
            }
            if (hit) return object.id;
        }
    }
    return 0;
}

std::array<SkPoint, 4> object_corners(const sk_sp<SkTypeface>& typeface, const Scene& scene, const Object& object,
                                      double frame) {
    const SkRect box = local_bounds(object, typeface);
    const SkMatrix matrix = world_matrix(scene, object, frame);
    return {matrix.mapPoint({box.left(), box.top()}), matrix.mapPoint({box.right(), box.top()}),
            matrix.mapPoint({box.right(), box.bottom()}), matrix.mapPoint({box.left(), box.bottom()})};
}

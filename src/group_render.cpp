#include "group_render.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <ranges>
#include <vector>

#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/effects/SkDashPathEffect.h"
#include "battle_card.hpp"
#include "include/core/SkFont.h"
#include "map.hpp"
#include "map_look.hpp"
#include "rider_art.hpp"
#include "trails.hpp"
#include "units.hpp"

using animation::Domain;
using animation::Group;
using animation::March;
using animation::Scene;
using animation::Stand;

namespace {

constexpr float degrees = 57.29578f;

// Everything about one group that is needed more than once for a picture.
using animation::random_at;
using animation::Shot;

struct Troop {
    const Group* group = nullptr;
    const units::UnitInfo* info = nullptr;
    std::shared_ptr<const March> march;
    SkColor4f color{};
    float size = 1;       // see steady_size()
    float length = 1;     // of a unit, in map units
    const Troop* target = nullptr;
    std::vector<double> dies;  // the frame for every unit. Very big: it survives
};

// 0 while it is inside a military unit, 1 outside.
float out_of_base(const Troop& troop, int member, double frame) {
    return troop.march->shown(member, std::min(frame, troop.dies[static_cast<std::size_t>(member)]), troop.size);
}

Stand stand_at(const Troop& troop, int member, double frame) {
    return troop.march->at(member, std::min(frame, troop.dies[static_cast<std::size_t>(member)]), troop.size);
}

std::vector<Troop> collect(const Assets& assets, const Scene& scene, double frame) {
    std::vector<Troop> troops;
    troops.reserve(scene.groups.size());  // or the pointers in "target" would break
    for (const Group& group : scene.groups) {
        const units::UnitInfo* info = units::find(group.unit);
        if (!info) continue;
        const float size = group_size(scene, group, frame);
        Troop& troop = troops.emplace_back(Troop{});
        troop.group = &group;
        troop.info = info;
        troop.march = march_of(assets, scene, group);
        troop.size = size;
        troop.length = group.length * size;
        troop.color = !group.country.empty() && assets.world ? country_unit_color(*assets.world, scene.map, group.country)
                                                             : SkColor4f{group.color[0], group.color[1], group.color[2], 1};
    }
    for (Troop& troop : troops) {
        const auto found = std::ranges::find(troops, troop.group->target, [](const Troop& other) { return other.group->id; });
        if (troop.group->target == 0 || found == troops.end() || &*found == &troop) continue;
        troop.target = &*found;
    }
    for (Troop& troop : troops) {
        troop.dies = animation::ends_of_units(scene, *troop.group);
        if (troop.group->after != animation::AfterArrival::explode) continue;
        for (int i = 0; i < static_cast<int>(troop.dies.size()); ++i) {  // a missile is gone when it is there
            double& dies = troop.dies[static_cast<std::size_t>(i)];
            dies = std::min(dies, troop.march->arrival(i));
        }
    }
    return troops;
}

SkPaint line_paint(const SkColor4f& color, float width) {
    SkPaint paint = units::stroke(color, width);
    paint.setStrokeCap(SkPaint::kRound_Cap);
    return paint;
}

// A pontoon bridge: planks across the way, on boats.
void draw_bridge(SkCanvas& canvas, const std::vector<animation::Spot>& line, float length) {
    const auto draw = [&](float width, const SkColor4f& color) {
        SkPathBuilder builder;
        builder.moveTo(line.front().x, line.front().y);
        for (const animation::Spot& spot : line) builder.lineTo(spot.x, spot.y);
        SkPaint paint = units::stroke(color, width * length);
        canvas.drawPath(builder.detach(), paint);
        return paint;
    };
    draw(0.98f, {0.05f, 0.07f, 0.09f, 0.55f});
    draw(0.88f, {0.40f, 0.34f, 0.25f, 1});
    double all = 0;
    const std::size_t count = std::max<std::size_t>(2, [&] { animation::spread_out(line, 2, all); return static_cast<std::size_t>(all / (0.2f * length)); }());
    const std::vector<animation::Spot> planks = animation::spread_out(line, count, all);
    for (std::size_t i = 0; i + 1 < planks.size(); ++i) {
        const SkVector ahead{planks[i + 1].x - planks[i].x, planks[i + 1].y - planks[i].y};
        const float far = std::max(ahead.length(), 1e-4f);
        const SkVector side{-ahead.y() / far * 0.44f * length, ahead.x() / far * 0.44f * length};
        const SkPoint middle{planks[i].x, planks[i].y};
        canvas.drawLine(middle - side, middle + side, units::stroke({0.16f, 0.13f, 0.09f, 0.9f}, 0.035f * length));
    }
}

void draw_ships(SkCanvas& canvas, const Troop& troop, double frame, double rate) {
    const units::UnitInfo* info = units::find("Landing ship");
    if (!info) return;
    const float length = troop.length * troop.march->ship_length();
    for (int ship = 0; ship < troop.march->ships(); ++ship) {
        if (troop.group->trails) {
            const auto at = [&](double ago) {
                const double then = frame - ago * rate;
                if (!troop.group->exists_at(then)) return trails::Moment{};
                const Stand stand = troop.march->ship_at(ship, then, troop.size);
                return trails::Moment{{stand.x, stand.y}, stand.heading, stand.speed, true};
            };
            trails::draw(canvas, info->trail, at, length, frame / rate);
        }
    }
    for (int ship = 0; ship < troop.march->ships(); ++ship) {
        const Stand stand = troop.march->ship_at(ship, frame, troop.size);
        units::Unit unit;
        unit.color = troop.color;
        unit.seconds = static_cast<float>(frame / rate) + static_cast<float>(ship);
        unit.speed = stand.speed;
        canvas.save();
        canvas.translate(stand.x, stand.y);
        canvas.rotate(stand.heading);
        canvas.scale(length / 100, length / 100);
        info->draw(canvas, unit);
        canvas.restore();
    }
}

void draw_route(SkCanvas& canvas, const Troop& troop, double frame, float pixel) {
    const double done = troop.march->progress(frame);
    constexpr int steps = 160;
    SkPathBuilder behind, ahead;
    const auto point = [&](double part) {
        const animation::Value place = troop.march->way(part);
        return SkPoint{place[0], place[1]};
    };
    behind.moveTo(point(0));
    ahead.moveTo(point(done));
    for (int i = 1; i <= steps; ++i) {
        const double part = static_cast<double>(i) / steps;
        if (part < done) behind.lineTo(point(part));
        else ahead.lineTo(point(part));
    }
    behind.lineTo(point(done));
    SkColor4f color = units::lighter(troop.color, 0.35f);
    canvas.drawPath(behind.detach(), line_paint(color, 2.6f * pixel));
    SkPaint dashed = line_paint({1, 1, 1, 0.62f}, 2.0f * pixel);
    const SkScalar dashes[]{8 * pixel, 7 * pixel};
    dashed.setPathEffect(SkDashPathEffect::Make(dashes, 0));
    canvas.drawPath(ahead.detach(), dashed);
}

// ---------------------------------------------------------------- the fight

// When they shoot is in animation/events.hpp.
std::optional<Shot> shot_of(const Troop& troop, int member, int number, double rate) {
    if (!troop.target || !troop.info->can_fire) return std::nullopt;
    return animation::shot_of(*troop.group, member, number, rate, troop.dies, troop.target->dies);
}

int shots_until(const Troop& troop, int member, double frame, double rate) { return animation::shots_until(*troop.group, member, frame, rate); }

template <class Do>
void for_recent_shots(const Troop& troop, double frame, double rate, Do&& act) {
    if (!troop.target || frame < troop.group->fight_start) return;
    for (int member = 0; member < static_cast<int>(troop.dies.size()); ++member) {
        const int newest = shots_until(troop, member, frame, rate);
        for (int number = std::max(0, newest - 2); number <= newest; ++number) {
            if (const auto shot = shot_of(troop, member, number, rate); shot && shot->fired <= frame && out_of_base(troop, member, shot->fired) > 0 && out_of_base(*troop.target, shot->target, shot->lands) > 0) act(member, number, *shot);
        }
    }
}

void draw_shots(SkCanvas& canvas, const Troop& troop, double frame, double rate) {
    for_recent_shots(troop, frame, rate, [&](int member, int number, const Shot& shot) {
        const Troop& enemy = *troop.target;
        const Stand from = stand_at(troop, member, shot.fired);
        const Stand to = stand_at(enemy, shot.target, shot.lands);
        // Not all of them hit the middle.
        const SkPoint end{to.x + (random_at(member, number, 11) - 0.5f) * 0.5f * enemy.length, to.y + (random_at(member, number, 12) - 0.5f) * 0.4f * enemy.length};
        SkVector way = end - SkPoint{from.x, from.y};
        const float distance = way.length();
        if (distance < 0.001f) return;
        way = way * (1.0f / distance);
        const SkPoint start = SkPoint{from.x, from.y} + way * (0.55f * troop.length);
        if (frame < shot.lands) {
            const auto part = static_cast<float>((frame - shot.fired) / (shot.lands - shot.fired));
            const SkPoint head = start + (end - start) * part;
            const SkPoint tail = head - way * std::min(0.45f * troop.length, (head - start).length());
            canvas.drawLine(tail, head, line_paint({1.0f, 0.93f, 0.80f, 0.30f}, 0.09f * troop.length));
            canvas.drawLine(tail, head, line_paint({1.0f, 0.97f, 0.90f, 0.95f}, 0.034f * troop.length));
            return;
        }
        units::Unit burst;
        burst.seconds = static_cast<float>((frame - shot.lands) / rate) * 1.5f;
        burst.seed = member * 31 + number;
        if (burst.seconds > 1.4f) return;
        canvas.save();
        canvas.translate(end.x(), end.y());
        const float scale = enemy.length * 0.42f / 100.0f;
        canvas.scale(scale, scale);
        units::draw_explosion(canvas, burst);
        canvas.restore();
    });
}

// The damage of every hit rises from whoever was hit, like in the game.
void draw_numbers(SkCanvas& canvas, const Troop& troop, const sk_sp<SkTypeface>& typeface, double frame, double rate, float pixel) {
    constexpr double seconds_shown = 1.2;
    const SkColor4f color = map_look::rgb(0xFFA24A);
    for_recent_shots(troop, frame, rate, [&](int member, int number, const Shot& shot) {
        const double since = (frame - shot.lands) / rate;
        if (since < 0 || since >= seconds_shown) return;
        const Troop& enemy = *troop.target;
        const Stand place = stand_at(enemy, shot.target, shot.lands);
        const std::string text = animation::short_number(troop.group->hit * (0.55 + 0.9 * random_at(member, number, 21)));
        const float size = std::max(0.26f * enemy.length, 13 * pixel) * (1 + 0.45f * static_cast<float>(std::exp(-since * 14)));
        const auto part = static_cast<float>(since / seconds_shown);
        const float alpha = std::clamp((1 - part) * 3.0f, 0.0f, 1.0f);
        SkFont font(typeface, size);
        font.setSubpixel(true);
        font.setLinearMetrics(true);
        const float width = font.measureText(text.data(), text.size(), SkTextEncoding::kUTF8);
        const float x = place.x + (random_at(member, number, 22) - 0.5f) * 1.5f * enemy.length - width / 2 + size * 0.4f;
        const float y = place.y - (0.25f + 0.75f * (1 - (1 - part) * (1 - part))) * enemy.length;
        canvas.drawSimpleText(text.data(), text.size(), SkTextEncoding::kUTF8, x, y, font, line_paint({0.03f, 0.04f, 0.05f, 0.85f * alpha}, size * 0.22f));
        battle_card::flame(canvas, x - size * 0.52f, y - size * 0.32f, size * 0.50f, {0.03f, 0.04f, 0.05f, 0.85f * alpha});
        battle_card::flame(canvas, x - size * 0.52f, y - size * 0.32f, size * 0.42f, {color.fR, color.fG, color.fB, alpha});
        canvas.drawSimpleText(text.data(), text.size(), SkTextEncoding::kUTF8, x, y, font, units::fill({color.fR, color.fG, color.fB, alpha}));
    });
}

// ---------------------------------------------------------------- one unit

void draw_flag(SkCanvas& canvas, const MapArt& art, const std::string& code, SkPoint place, float height) {
    const auto flag = art.flag_places.find(code);
    if (flag == art.flag_places.end()) return;
    const float width = height * 4 / 3;
    const SkRect box = SkRect::MakeXYWH(place.x() - width / 2, place.y() - height, width, height);
    const SkRRect round = SkRRect::MakeRectXY(box, height * 0.14f, height * 0.14f);
    canvas.drawRRect(round, line_paint({0.02f, 0.03f, 0.05f, 0.85f}, height * 0.16f));
    canvas.save();
    canvas.clipRRect(round, true);
    canvas.drawImageRect(art.flags, flag->second, box, SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear), nullptr,
                         SkCanvas::kStrict_SrcRectConstraint);
    canvas.restore();
}

void draw_member(SkCanvas& canvas, const Troop& troop, int member, double frame, double rate) {
    const double dies = troop.dies[static_cast<std::size_t>(member)];
    const float out = out_of_base(troop, member, frame);
    if (out <= 0) return;
    const Stand stand = stand_at(troop, member, frame);
    const double since = (frame - dies) / rate;  // seconds since it was destroyed
    const Domain domain = troop.info->place == units::Place::sea ? Domain::sea : troop.info->place == units::Place::air ? Domain::air : Domain::land;
    // Wrecks on land stay. Ships sink, and what flies is gone sooner.
    const float gone = since < 0 || domain == Domain::land ? 0.0f : static_cast<float>(std::clamp((since - 0.3) / (domain == Domain::sea ? 3.0 : 0.8), 0.0, 1.0));
    if (gone >= 1.0f && since > 4) return;

    units::Unit unit;
    unit.color = since < 0 ? troop.color : SkColor4f{0.13f, 0.12f, 0.12f, 1};
    unit.seconds = static_cast<float>(std::min(frame, dies) / rate) + random_at(troop.group->id, member) * 3;
    unit.seed = troop.group->id * 100 + member;
    unit.travelled = -stand.travelled * 100.0f;
    unit.speed = since < 0 ? stand.speed : 0.0f;
    unit.shadow = SkVector{0.7071f, 0.7071f};
    {
        const float angle = -stand.heading / degrees;
        const float c = std::cos(angle), s = std::sin(angle);
        unit.shadow = {0.7071f * (c - s), 0.7071f * (s + c)};
    }

    // The turret turns to whoever it shoots at next.
    if (troop.target && since < 0 && frame > troop.group->fight_start - rate && frame < troop.group->fight_end + rate) {
        const int newest = std::max(0, shots_until(troop, member, frame, rate));
        const auto aim_at = [&](int number) -> std::optional<float> {
            const auto shot = shot_of(troop, member, number, rate);
            if (!shot) return std::nullopt;
            const Stand enemy = stand_at(*troop.target, shot->target, frame);
            return std::remainder(std::atan2(enemy.y - stand.y, enemy.x - stand.x) * degrees - stand.heading, 360.0f);
        };
        for (int number = std::max(0, newest - 1); number <= newest; ++number) {
            const auto shot = shot_of(troop, member, number, rate);
            if (shot && frame >= shot->fired && frame < shot->fired + 0.5 * rate) unit.fire = static_cast<float>((frame - shot->fired) / (0.5 * rate));
        }
        const auto now = aim_at(newest), next = aim_at(newest + 1);
        const auto shot = shot_of(troop, member, newest + 1, rate);
        if (now && next && shot) {
            const auto turn = static_cast<float>(std::clamp(1.0 - (shot->fired - frame) / (0.5 * rate), 0.0, 1.0));
            unit.aim = *now + std::remainder(*next - *now, 360.0f) * turn * turn * (3 - 2 * turn);
        } else if (now) {
            unit.aim = *now;
        }
        const auto rises = static_cast<float>(std::clamp((frame - troop.group->fight_start) / rate + 1.0, 0.0, 1.0));
        const auto falls = static_cast<float>(std::clamp((troop.group->fight_end - frame) / rate + 1.0, 0.0, 1.0));
        unit.aim *= std::min(rises, falls);
    }

    canvas.save();
    canvas.translate(stand.x, stand.y);
    canvas.save();
    canvas.rotate(stand.heading);
    const float scale = troop.length / 100.0f * (1.0f - 0.15f * gone) * gate_size(out), alpha = (1.0f - gone) * gate_opacity(out);
    canvas.scale(scale, scale);
    if (alpha < 1) canvas.saveLayerAlphaf(nullptr, alpha);
    // A wreck has no engines running: the drawing stops at the moment it was hit.
    troop.info->draw(canvas, unit);
    if (alpha < 1) canvas.restore();
    canvas.restore();

    if (since >= 0) {
        const float size = troop.length;
        // smoke that keeps rising from it
        for (int i = 0; i < 6 && since < 8; ++i) {
            const auto age = static_cast<float>(std::fmod(since * 0.55 + i / 6.0, 1.0));
            const float strength = 0.45f * (1 - age) * std::min(1.0f, age * 6) * static_cast<float>(std::clamp((8 - since) / 3, 0.0, 1.0));
            canvas.drawCircle((age * 0.35f + 0.10f * (random_at(member, i) - 0.5f)) * size, -age * 0.75f * size, (0.08f + 0.17f * age) * size,
                              units::fill({0.10f, 0.10f, 0.11f, strength}));
        }
        if (since < 3) {
            units::Unit burst;
            burst.seconds = static_cast<float>(since);
            burst.seed = unit.seed;
            const float big = size * 1.25f / 100.0f;
            canvas.scale(big, big);
            units::draw_explosion(canvas, burst);
        }
    }
    canvas.restore();
}

// Nothing if nobody rides it.
const animation::Rider* rider_of(const Troop& troop, int member) {
    const std::vector<animation::Rider>& riders = troop.group->riders;
    return member < static_cast<int>(riders.size()) && !riders[static_cast<std::size_t>(member)].name.empty() ? &riders[static_cast<std::size_t>(member)] : nullptr;
}

void draw_riders(SkCanvas& canvas, const Assets& assets, const Troop& troop, double frame, double rate, float pixel) {
    player_card::Look look{.picture = nullptr, .font = assets.art ? assets.art->font : assets.typeface, .ring = troop.color, .flags = nullptr};
    // The first ones are on top, like the units.
    for (int member = static_cast<int>(troop.dies.size()) - 1; member >= 0; --member) {
        const animation::Rider* rider = rider_of(troop, member);
        if (!rider) continue;
        const float out = out_of_base(troop, member, frame);
        const auto left = static_cast<float>(1 - (frame - troop.dies[static_cast<std::size_t>(member)]) / (0.4 * rate));  // gone soon after a hit
        const float alpha = gate_opacity(out) * std::clamp(left, 0.0f, 1.0f);
        if (alpha <= 0) continue;
        const auto picture = assets.pictures->find(rider->picture);
        look.picture = picture == assets.pictures->end() ? nullptr : picture->second;
        const Stand stand = stand_at(troop, member, frame);
        if (alpha < 1) canvas.saveLayerAlphaf(nullptr, alpha);
        rider_art::draw(canvas, *rider, troop.group->rider_names, {stand.x, stand.y}, troop.length * gate_size(out), pixel * gate_size(out), look);
        if (alpha < 1) canvas.restore();
    }
}

}  // namespace

// ---------------------------------------------------------------- for everyone

SkPoint goal_of(const Scene& scene, const Group& group) {
    if (const animation::Object* path = scene.path_of(group.follows); path && !path->path.points.empty()) {
        const SkPoint end = on_the_ground(scene, *path, path->path.arrive).mapPoint({path->path.points.back()[0], path->path.points.back()[1]});
        return end;
    }
    return {group.to[0], group.to[1]};
}

animation::Body body_of(const std::string& unit) {
    animation::Body body{.domain = Domain::air};
    if (const units::UnitInfo* info = units::find(unit)) {
        body.domain = info->place == units::Place::sea ? Domain::sea : info->place == units::Place::air ? Domain::air : Domain::land;
        body.width = info->width / 100.0f;
        body.likes_columns = info->trail == trails::Kind::dust;
    }
    return body;
}

animation::IsLand land_of(const Assets& assets) {
    if (!assets.world) return {};
    return [world = assets.world](float x, float y) { return world->is_land({x / animation::map_units, y / animation::map_units}); };
}

std::shared_ptr<const March> march_of(const Assets& assets, const Scene& scene, const Group& original) {
    Group group = original;
    const std::optional<animation::Route> route = animation::route_of(scene, group);
    animation::Body body = body_of(group.unit);
    body.size = std::max(scene.map.things, 0.001f);
    if (!assets.world) return animation::march_of(group, body, {}, "", route);
    const animation::IsLand is_land = land_of(assets);
    return animation::march_of(group, body, is_land, assets.world->name, route);
}

float group_size(const Scene& scene, const Group& group, double frame) {
    return animation::steady_size(scene.camera_at(frame).zoom, group.made_at_zoom) * scene.map.things;
}

SkMatrix group_matrix(const Scene& scene, double frame) {
    SkMatrix matrix = map_matrix(scene, frame);
    matrix.preScale(1.0f / animation::map_units, 1.0f / animation::map_units);
    return matrix;
}

void draw_groups(SkCanvas& canvas, const Assets& assets, const Scene& scene, double frame) {
    if (scene.groups.empty()) return;
    const std::vector<Troop> troops = collect(assets, scene, frame);
    const double rate = scene.frames_per_second;
    const SkMatrix matrix = group_matrix(scene, frame);
    const float pixel = static_cast<float>(std::min(scene.width, scene.height)) / 720.0f / matrix.getScaleX();
    const SkRect picture = SkRect::MakeWH(static_cast<float>(scene.width), static_cast<float>(scene.height));

    canvas.save();
    canvas.concat(matrix);
    for (const Troop& troop : troops) {
        if (troop.group->route && troop.group->exists_at(frame)) draw_route(canvas, troop, frame, pixel);
    }
    for (const Troop& troop : troops) {
        if (!troop.group->exists_at(frame)) continue;
        for (const std::vector<animation::Spot>& bridge : troop.march->all_bridges()) draw_bridge(canvas, bridge, troop.length);
        draw_ships(canvas, troop, frame, rate);
    }
    const auto is_seen = [&](const Troop& troop, int member) {
        if (out_of_base(troop, member, frame) <= 0) return false;
        const Stand stand = stand_at(troop, member, frame);
        const SkRect box = matrix.mapRect(SkRect::MakeXYWH(stand.x - troop.length, stand.y - troop.length, 2 * troop.length, 2 * troop.length));
        return SkRect::Intersects(box, picture);
    };
    for (const Troop& troop : troops) {
        if (!troop.group->trails || !troop.group->exists_at(frame)) continue;
        for (int member = 0; member < static_cast<int>(troop.dies.size()); ++member) {
            const double dies = troop.dies[static_cast<std::size_t>(member)];
            const auto at = [&](double ago) {
                const double then = frame - ago * rate;
                if (then > dies || !troop.group->exists_at(then) || troop.march->is_carried(member, then) || troop.march->shown(member, then, troop.size) <= 0) return trails::Moment{};
                const Stand stand = troop.march->at(member, then, troop.size);
                return trails::Moment{{stand.x, stand.y}, stand.heading, stand.speed, true};
            };
            trails::draw(canvas, troop.info->trail, at, troop.length, frame / rate);
        }
    }
    // What flies is above everything else.
    for (const units::Place place : {units::Place::sea, units::Place::land, units::Place::air}) {
        for (const Troop& troop : troops) {
            if (troop.info->place != place || !troop.group->exists_at(frame)) continue;
            // The wrecks first, or they would lie on the living.
            for (const bool alive : {false, true}) {
                for (int member = static_cast<int>(troop.dies.size()) - 1; member >= 0; --member) {
                    if ((frame < troop.dies[static_cast<std::size_t>(member)]) == alive && is_seen(troop, member)) draw_member(canvas, troop, member, frame, rate);
                }
            }
        }
    }
    for (const Troop& troop : troops) {
        if (troop.group->exists_at(frame) && !troop.group->riders.empty()) draw_riders(canvas, assets, troop, frame, rate, pixel);
    }
    for (const Troop& troop : troops) {
        if (troop.group->exists_at(frame)) draw_shots(canvas, troop, frame, rate);
    }
    for (const Troop& troop : troops) {
        if (troop.group->numbers && troop.group->exists_at(frame)) draw_numbers(canvas, troop, assets.art ? assets.art->font : assets.typeface, frame, rate, pixel);
    }
    if (assets.art && assets.art->flags && assets.world) {
        for (const Troop& troop : troops) {
            const warera::Country* country = assets.world->country(troop.group->country);
            if (!troop.group->flags || !country || !troop.group->exists_at(frame)) continue;
            for (int member = 0; member < static_cast<int>(troop.dies.size()); ++member) {
                if (frame >= troop.dies[static_cast<std::size_t>(member)] || !is_seen(troop, member)) continue;
                const Stand stand = stand_at(troop, member, frame);
                if (out_of_base(troop, member, frame) < 1) continue;  // it would be bigger than the unit
                const float above = rider_of(troop, member) ? std::max(0.42f * troop.length, 0.58f * rider_art::width_of(troop.length, pixel)) : 0.42f * troop.length;
                draw_flag(canvas, *assets.art, country->code, {stand.x, stand.y - above}, std::max(0.24f * troop.length, 9 * pixel));
            }
        }
    }
    canvas.restore();
}

float base_is_busy(const Assets& assets, const Scene& scene, const animation::Object& base, double frame) {
    float busy = 0;
    // `out` is about the middle of the base, and the wall is farther away: the lights stay on a bit longer.
    const auto look = [&](const auto& out_at) {
        for (const int ago : {0, 6, -6, 12, -12, 18, -18}) {
            const float out = out_at(frame - ago * scene.frames_per_second / 30);
            if (out > 0 && out < 1) busy = std::max(busy, 1 - static_cast<float>(std::abs(ago)) / 24);
        }
    };
    for (const Group& group : scene.groups) {
        const animation::Object* path = scene.path_of(group.follows);
        const int from = path ? path->path.from_base : group.from_base, to = path ? path->path.to_base : group.to_base;
        if (!group.exists_at(frame) || (from != base.id && to != base.id)) continue;
        const auto march = march_of(assets, scene, group);
        const float size = group_size(scene, group, frame);
        for (int member = 0; member < group.count; ++member) look([&](double then) { return march->shown(member, then, size); });
    }
    for (const animation::Object& object : scene.objects) {
        const animation::Object* path = scene.path_of(object.follows);
        if (path && object.exists_at(frame) && (path->path.from_base == base.id || path->path.to_base == base.id)) look([&](double then) { return scene.out_of_base(object, then); });
    }
    return busy;
}

int group_at(const Assets& assets, const Scene& scene, double frame, SkPoint point) {
    const std::optional<SkMatrix> inverse = group_matrix(scene, frame).invert();
    if (!inverse) return 0;
    const SkPoint place = inverse->mapPoint(point);
    for (const Group& group : scene.groups | std::views::reverse) {
        if (!group.exists_at(frame) || group.locked) continue;
        const auto march = march_of(assets, scene, group);
        const float size = group_size(scene, group, frame);
        for (int member = 0; member < group.count; ++member) {
            if (march->shown(member, frame, size) <= 0) continue;
            const Stand stand = march->at(member, frame, size);
            if (std::hypot(stand.x - place.x(), stand.y - place.y()) < 0.5f * group.length * size) return group.id;
        }
    }
    return 0;
}

SkRect group_box(const Assets& assets, const Scene& scene, const Group& group, double frame) {
    SkRect box = SkRect::MakeEmpty();
    if (!group.exists_at(frame)) return box;
    const auto march = march_of(assets, scene, group);
    const float size = group_size(scene, group, frame), half = 0.5f * group.length * size;
    for (int member = 0; member < group.count; ++member) {
        if (march->shown(member, frame, size) <= 0) continue;
        const Stand stand = march->at(member, frame, size);
        box.join(SkRect::MakeLTRB(stand.x - half, stand.y - half, stand.x + half, stand.y + half));
    }
    return group_matrix(scene, frame).mapRect(box);
}

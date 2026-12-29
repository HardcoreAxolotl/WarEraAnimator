#include "map.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkShader.h"
#include "include/effects/SkDashPathEffect.h"
#include "include/effects/SkGradient.h"
#include "battle_card.hpp"
#include "map_icons.hpp"
#include "map_look.hpp"
#include "shake.hpp"

using animation::Camera;
using animation::Capture;
using animation::MapLayer;
using animation::Scene;
using warera::Border;
using warera::Region;
using warera::World;

namespace {

using map_icons::fill;
using map_icons::line;

constexpr SkSamplingOptions soft{SkFilterMode::kLinear, SkMipmapMode::kLinear};

std::size_t at(int index) { return static_cast<std::size_t>(index); }

float smooth(double from, double to, double value) {
    const double t = std::clamp((value - from) / (to - from), 0.0, 1.0);
    return static_cast<float>(t * t * (3.0 - 2.0 * t));
}

// Countries are numbers here: indexes into World::countries, or -1 for no country.
struct Countries {
    const World& world;
    const MapLayer& map;

    const animation::CountryLook* look(int owner) const {
        if (owner < 0 || map.looks.empty()) return nullptr;
        const auto found = map.looks.find(world.countries[at(owner)].id);
        return found == map.looks.end() ? nullptr : &found->second;
    }
    SkColor4f color(int owner) const {
        if (const auto* changed = look(owner); changed && changed->own_color) return {changed->color[0], changed->color[1], changed->color[2], 1};
        return owner < 0 ? map_look::no_country : world.countries[at(owner)].color;
    }
    const std::string& name(int owner) const {
        const auto* changed = look(owner);
        return changed && !changed->name.empty() ? changed->name : world.countries[at(owner)].name;
    }
    bool glows(int owner) const {
        const auto* changed = look(owner);
        return changed && changed->glow;
    }
    // The country's own color, but as bright as it gets, and then mixed with white.
    SkColor4f bright(int owner, float white) const {
        const SkColor4f own = color(owner);
        const float most = std::max({own.fR, own.fG, own.fB, 0.01f});
        const auto mix = [&](float part) { return std::lerp(part / most, 1.0f, white); };
        return {mix(own.fR), mix(own.fG), mix(own.fB), 1.0f};
    }
};

// ---------------------------------------------------------------- the land

// Land that cannot reach its owner's capital without leaving the country. The game puts dots on it.
std::vector<bool> find_cut_off(const World& world, const std::vector<int>& owners) {
    std::vector<bool> cut_off(owners.size(), false);
    if (!world.knows_capitals) return cut_off;
    for (std::size_t i = 0; i < owners.size(); ++i) cut_off[i] = owners[i] >= 0;
    std::vector<int> to_visit;
    for (std::size_t i = 0; i < owners.size(); ++i) {
        const Region& region = world.regions[i];
        if (!region.is_capital || owners[i] < 0 || world.country_index(region.first_owner) != owners[i]) continue;
        cut_off[i] = false;
        to_visit.push_back(static_cast<int>(i));
    }
    while (!to_visit.empty()) {
        const int here = to_visit.back();
        to_visit.pop_back();
        for (const int next : world.regions[at(here)].neighbors) {
            if (!cut_off[at(next)] || owners[at(next)] != owners[at(here)]) continue;
            cut_off[at(next)] = false;
            to_visit.push_back(next);
        }
    }
    return cut_off;
}

// The new color is a wobbling blob that grows from the attacker's side. The region's own shape is the stencil.
void draw_capture(SkCanvas& canvas, const Countries& countries, const Capture& capture, const SkPath& shape,
                  double frame, double seconds, float pixel) {
    const World& world = countries.world;
    const MapLayer& map = countries.map;
    const Region& region = world.regions[static_cast<std::size_t>(world.region_index(capture.region))];

    // It comes from the nearest neighbor that already belongs to the new owner, or else from the middle.
    SkPoint from = region.label;
    float nearest = 1e9f;
    for (const int index : region.neighbors) {
        const Region& neighbor = world.regions[static_cast<std::size_t>(index)];
        const float distance = (neighbor.label - region.label).length();
        if (distance < nearest && !capture.owner.empty() &&
            map.owner_at(neighbor.id, neighbor.owner, frame) == capture.owner) {
            nearest = distance;
            from = neighbor.label;
        }
    }
    // Start at the edge of the region, or nothing would be seen while the blob is still in the neighbor.
    from = {std::clamp(from.x(), region.bounds.left(), region.bounds.right()),
            std::clamp(from.y(), region.bounds.top(), region.bounds.bottom())};

    float reach = 0.0f;  // distance to the farthest corner
    for (const float x : {region.bounds.left(), region.bounds.right()}) {
        for (const float y : {region.bounds.top(), region.bounds.bottom()}) {
            reach = std::max(reach, (SkPoint{x, y} - from).length());
        }
    }
    const double progress = std::clamp((frame - capture.frame) / std::max(1, capture.length), 0.0, 1.0);
    double smooth = progress * progress * (3.0 - 2.0 * progress);
    if (capture.pushed_back) {  // most of the way in, a moment of doubt, and out again
        const auto soft = [](double part) { return part * part * (3.0 - 2.0 * part); };
        smooth = 0.72 * (progress < 0.4 ? soft(progress / 0.4) : progress < 0.55 ? 1.0 : 1.0 - soft((progress - 0.55) / 0.45));
    }

    constexpr int corners = 56;
    std::vector<SkPoint> edge;
    for (int i = 0; i < corners; ++i) {
        const double angle = i * 2.0 * std::numbers::pi / corners;
        const double wobble = 1.0 + 0.06 * std::sin(angle * 7 + seconds * 5) + 0.035 * std::sin(angle * 13 - seconds * 7);
        const double distance = reach * 1.12 * smooth * wobble;
        edge.push_back({from.x() + static_cast<float>(std::cos(angle) * distance),
                        from.y() + static_cast<float>(std::sin(angle) * distance)});
    }
    SkPathBuilder builder;
    builder.addPolygon(edge, true);
    const SkPath blob = builder.detach();

    SkPaint fill;
    fill.setAntiAlias(true);
    fill.setColor4f(countries.color(world.country_index(capture.owner)));
    canvas.save();
    canvas.clipPath(shape, true);
    canvas.drawPath(blob, fill);
    canvas.drawPath(blob, line({1, 1, 1, 1}, 4.0f * pixel));
    canvas.restore();
}

// Fills with a repeating picture. `size` is how big one tile is, in the units of the canvas.
SkPaint pattern_paint(const sk_sp<SkImage>& image, SkPoint start, float size, float strength) {
    SkMatrix matrix = SkMatrix::Translate(start.x(), start.y());
    matrix.preScale(size / static_cast<float>(image->width()), size / static_cast<float>(image->height()));
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setAlphaf(strength);
    paint.setShader(image->makeShader(SkTileMode::kRepeat, SkTileMode::kRepeat, soft, &matrix));
    return paint;
}

// The spots belong to the ground, but always have about the same size in the picture: while the camera
// comes closer, a finer layer slowly takes over from the one before.
void draw_spots(SkCanvas& canvas, const MapArt& art, const SkRect& seen, double zoom, float unit) {
    const double level = std::floor(std::log2(zoom));
    const auto part = static_cast<float>(std::log2(zoom) - level);
    const float size = 620.0f * unit / static_cast<float>(std::exp2(level));
    for (const bool finer : {false, true}) {
        SkPaint paint = pattern_paint(art.spots, {0, 0}, finer ? size / 2 : size, (finer ? part : 1.0f - part) * map_look::mottle_strength);
        paint.setBlendMode(SkBlendMode::kSrcATop);  // only where there is land
        canvas.drawRect(seen, paint);
    }
}

// ---------------------------------------------------------------- the sea

void draw_sea(SkCanvas& canvas, const World& world, const MapLayer& map, const SkRect& seen, float pixel) {
    canvas.clear(map_look::sea);
    if (!map.sea_lines) return;

    SkPathBuilder grid;
    constexpr float step = map_look::grid_step;
    for (float x = std::floor(seen.left() / step) * step; x <= seen.right(); x += step) {
        grid.moveTo(x, seen.top()).lineTo(x, seen.bottom());
    }
    for (int latitude = -80; latitude <= 80; latitude += static_cast<int>(step)) {
        const float y = warera::project(0, latitude).y();
        if (y >= seen.top() && y <= seen.bottom()) grid.moveTo(seen.left(), y).lineTo(seen.right(), y);
    }
    canvas.drawPath(grid.detach(), line(map_look::grid, 0.7f * pixel));

    SkPaint dashed = line(map_look::sea_route, 0.7f * pixel);
    dashed.setStrokeCap(SkPaint::kButt_Cap);
    const SkScalar dashes[]{5 * pixel, 4 * pixel};
    dashed.setPathEffect(SkDashPathEffect::Make(dashes, 0));
    for (const auto& [a, b] : world.sea_routes) {
        const SkPoint from = world.regions[at(a)].label, to = world.regions[at(b)].label;
        SkRect box = SkRect::MakeLTRB(std::min(from.x(), to.x()), std::min(from.y(), to.y()), std::max(from.x(), to.x()), std::max(from.y(), to.y()));
        box.outset(pixel, pixel);
        if (SkRect::Intersects(box, seen)) canvas.drawLine(from, to, dashed);
    }
}

// ---------------------------------------------------------------- battles

// A red line from the attacker's region that gets brighter towards the fight, with light running along it.
void draw_attack(SkCanvas& canvas, SkPoint from, SkPoint to, double seconds, float unit) {
    const SkVector way = to - from;
    const float length = way.length();
    if (length < 6 * unit) return;
    // Always bent upwards, like something that is thrown.
    const float side = way.x() < 0 ? 1.0f : -1.0f;
    const SkPoint bend = from + way * 0.5f + SkVector{-way.y(), way.x()} * (0.16f * side);
    SkPathBuilder builder;
    builder.moveTo(from).quadTo(bend, to);
    const SkPath path = builder.detach();

    const SkColor4f red = map_look::battle;
    const SkPoint ends[]{from, to};
    const auto shaded = [&](std::vector<SkColor4f> colors, std::vector<float> places, float width) {
        SkPaint paint = line(red, width);
        paint.setShader(SkShaders::LinearGradient(ends, {{colors, places, SkTileMode::kClamp}, {}}));
        canvas.drawPath(path, paint);
    };
    const auto faded = [&](float alpha) { return SkColor4f{red.fR, red.fG, red.fB, alpha}; };
    shaded({faded(0.05f), faded(0.22f)}, {0, 1}, 7 * unit);
    shaded({faded(0.30f), faded(0.90f)}, {0, 1}, 2.6f * unit);
    const auto run = static_cast<float>(std::fmod(seconds * 0.55, 1.0)) * 1.3f - 0.15f;
    const SkColor4f clear{1, 0.75f, 0.65f, 0}, light{1, 0.75f, 0.65f, 0.95f};
    const float start = std::clamp(run - 0.13f, 0.0f, 1.0f), middle = std::clamp(run, 0.0f, 1.0f), stop = std::clamp(run + 0.03f, 0.0f, 1.0f);
    if (run > 0.0f && run < 1.0f) shaded({clear, clear, light, clear, clear}, {0, start, middle, stop, 1}, 2.2f * unit);
}

void draw_battle_mark(SkCanvas& canvas, SkPoint place, bool uprising, double seconds, float unit) {
    const auto beat = static_cast<float>(std::fmod(seconds * 0.8, 1.0));
    const float size = map_look::battle_size * unit;
    canvas.save();
    canvas.translate(place.x(), place.y());
    canvas.scale(size, size);
    SkColor4f ring = map_look::battle;
    ring.fA = 0.8f * (1.0f - beat);
    canvas.drawPath(map_icons::polygon(4, 1.0f + 0.9f * beat), line(ring, 0.12f));
    map_icons::battle(canvas, uprising);
    canvas.restore();
}

// ---------------------------------------------------------------- names

struct Badge {
    std::string kind;
    int level = 0;  // 0: something in the ground, and not something that was built
};

struct Label {
    std::string text;
    SkPoint place;  // the middle of the text, in the picture
    SkSize space;   // how big the land under it is
    float size = 12;
    SkColor4f color;
    const SkRect* flag = nullptr;  // where it is in MapArt::flags
    bool star = false;             // a capital
    std::vector<Badge> badges = {};
};

float text_width(const SkFont& font, std::string_view text) { return font.measureText(text.data(), text.size(), SkTextEncoding::kUTF8); }

// Long names go on two lines, cut at the space that is nearest to the middle.
std::vector<std::string_view> split_name(std::string_view text) {
    if (text.size() < 12) return {text};
    std::size_t best = std::string_view::npos;
    const auto off_middle = [&](std::size_t place) { return std::abs(static_cast<int>(place * 2) - static_cast<int>(text.size())); };
    for (std::size_t i = text.find(' '); i != std::string_view::npos; i = text.find(' ', i + 1)) {
        if (best == std::string_view::npos || off_middle(i) < off_middle(best)) best = i;
    }
    if (best == std::string_view::npos) return {text};
    return {text.substr(0, best), text.substr(best + 1)};
}

void draw_text(SkCanvas& canvas, const SkFont& font, std::string_view text, float middle, float y, const SkColor4f& color, float alpha) {
    const float x = middle - text_width(font, text) / 2;
    SkColor4f edge = map_look::border;
    edge.fA = 0.75f * alpha;
    SkColor4f inside = color;
    inside.fA = 0.95f * alpha;
    canvas.drawSimpleText(text.data(), text.size(), SkTextEncoding::kUTF8, x, y, font, line(edge, font.getSize() * 0.20f));
    canvas.drawSimpleText(text.data(), text.size(), SkTextEncoding::kUTF8, x, y, font, fill(inside));
}

void draw_badges(SkCanvas& canvas, const MapArt& art, const std::vector<Badge>& badges, SkPoint middle, float size, float alpha) {
    static constexpr std::string_view roman[]{"", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X"};
    float x = middle.x() - size * static_cast<float>(badges.size() - 1);
    for (const Badge& badge : badges) {
        const SkRect box = SkRect::MakeLTRB(x - size * 1.4f, middle.y() - size * 1.4f, x + size * 1.4f, middle.y() + size * 1.8f);
        if (alpha < 1.0f) canvas.saveLayerAlphaf(&box, alpha);
        else canvas.save();
        canvas.translate(x, middle.y());
        canvas.save();
        canvas.scale(size * 0.86f, size * 0.86f);
        if (badge.level == 0) map_icons::resource(canvas, badge.kind);
        else map_icons::upgrade(canvas, badge.kind);
        canvas.restore();
        if (badge.level > 0) {
            SkFont font(art.font, size * 0.85f);
            font.setSubpixel(true);
            draw_text(canvas, font, roman[std::min(badge.level, 10)], 0, size * 1.12f,
                      map_look::rgb(0x7FE0B0), 1);
        }
        canvas.restore();
        x += size * 2;
    }
}

// Big places first. A name that does not fit, or would cover something else, moves a little or is left out.
void draw_labels(SkCanvas& canvas, const MapArt& art, std::vector<Label> labels, std::vector<SkRect>& taken, float unit, float alpha) {
    const SkRect picture = SkRect::Make(canvas.getDeviceClipBounds());
    std::ranges::stable_sort(labels, std::ranges::greater{}, [](const Label& label) { return label.space.width() * label.space.height(); });
    for (const Label& label : labels) {
        SkFont font(art.font, label.size);
        font.setSubpixel(true);
        const std::vector<std::string_view> lines = split_name(label.text);
        float width = 0;
        for (const std::string_view text : lines) width = std::max(width, text_width(font, text));
        if (width > label.space.width() * 1.25f) continue;

        const float line_height = label.size * 0.95f;
        const float text_height = line_height * static_cast<float>(lines.size());
        const float flag_height = label.flag ? map_look::flag_height * unit * label.size / (map_look::country_name_size * unit) : 0.0f;
        const float badge = label.badges.empty() ? 0.0f : map_look::badge_size * unit;
        const float above = std::max(flag_height > 0 ? flag_height + 3 * unit : 0.0f, badge > 0 ? badge * 2.3f : 0.0f);
        const float star = label.star ? label.size * 0.42f : 0.0f;

        const float half = std::max({width / 2 + star * 2.6f, badge * static_cast<float>(label.badges.size()), flag_height * 0.7f}) + 2 * unit;
        const SkRect around = SkRect::MakeLTRB(-half, -text_height / 2 - above, half, text_height / 2 + 2 * unit);
        SkPoint place = label.place;
        bool fits = false;
        for (const float move : {0.0f, 1.0f, -1.0f}) {
            place.fY = label.place.y() + move * (text_height / 2 + (move > 0 ? above : 0.0f) + (map_look::battle_size + 3) * unit);
            const SkRect box = around.makeOffset(place.x(), place.y());
            fits = std::ranges::none_of(taken, [&](const SkRect& other) { return SkRect::Intersects(other, box); });
            if (fits) {
                taken.push_back(box);
                break;
            }
        }
        if (!fits || !SkRect::Intersects(picture, taken.back())) continue;

        const float top = place.y() - text_height / 2;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            draw_text(canvas, font, lines[i], place.x(), top + line_height * (static_cast<float>(i) + 0.82f), label.color, alpha);
        }
        if (label.star) {
            const float first = text_width(font, lines.front());
            canvas.save();
            canvas.translate(place.x() - first / 2 - star * 1.5f, top + line_height * 0.5f);
            canvas.scale(star, star);
            SkColor4f color = label.color;
            color.fA = alpha;
            canvas.drawPath(map_icons::star(), line({0, 0, 0, 0.6f * alpha}, 0.5f));
            canvas.drawPath(map_icons::star(), fill(color));
            canvas.restore();
        }
        if (label.flag) {
            const float flag_width = flag_height * 4 / 3;
            const SkRect box = SkRect::MakeXYWH(place.x() - flag_width / 2, top - flag_height - 1 * unit, flag_width, flag_height);
            const SkRRect round = SkRRect::MakeRectXY(box, flag_height * 0.16f, flag_height * 0.16f);
            SkPaint paint;
            paint.setAlphaf(alpha * 0.92f);
            canvas.drawRRect(round, line({0.02f, 0.03f, 0.05f, 0.85f * alpha}, 2.2f * unit));
            canvas.save();
            canvas.clipRRect(round, true);
            canvas.drawImageRect(art.flags, *label.flag, box, soft, &paint, SkCanvas::kStrict_SrcRectConstraint);
            canvas.restore();
        }
        if (badge > 0) draw_badges(canvas, art, label.badges, {place.x(), top - badge * 1.15f}, badge, alpha);
    }
}

// A country has one name on every piece of land that hangs together.
std::vector<Label> country_labels(const MapArt& art, const Countries& countries, const std::vector<int>& owners, const SkMatrix& matrix, float unit) {
    const World& world = countries.world;
    std::vector<Label> labels;
    std::vector<bool> done(owners.size(), false);
    std::vector<int> piece;
    for (std::size_t first = 0; first < owners.size(); ++first) {
        if (done[first] || owners[first] < 0) continue;
        done[first] = true;
        piece.assign(1, static_cast<int>(first));
        SkRect bounds = SkRect::MakeEmpty();
        SkPoint middle{0, 0};
        float weight = 0;
        for (std::size_t i = 0; i < piece.size(); ++i) {
            const Region& region = world.regions[at(piece[i])];
            const float area = region.bounds.width() * region.bounds.height();
            bounds.join(region.bounds);
            middle += SkPoint{region.bounds.centerX(), region.bounds.centerY()} * area;
            weight += area;
            for (const int next : region.land_neighbors) {
                if (done[at(next)] || owners[at(next)] != owners[first]) continue;
                done[at(next)] = true;
                piece.push_back(next);
            }
        }
        middle = middle * (1.0f / std::max(weight, 1e-6f));

        // The middle can be in a bay or in another country. Then the nearest region gets the name.
        float nearest = 1e9f;
        SkPoint place = middle;
        for (const int index : piece) {
            const Region& region = world.regions[at(index)];
            if (region.bounds.contains(middle.x(), middle.y()) && world.levels.back().paths[at(index)].contains(middle.x(), middle.y())) {
                place = middle;
                break;
            }
            if (const float distance = (region.label - middle).length(); distance < nearest) {
                nearest = distance;
                place = region.label;
            }
        }
        const SkRect in_picture = matrix.mapRect(bounds);
        const warera::Country& country = world.countries[at(owners[first])];
        Label label{.text = countries.name(owners[first]),
                    .place = matrix.mapPoint(place),
                    .space = {in_picture.width(), in_picture.height()},
                    .size = std::clamp(std::sqrt(in_picture.width() * in_picture.height()) * 0.13f, map_look::small_country_name_size * unit,
                                       map_look::country_name_size * unit),
                    .color = countries.bright(owners[first], 0.72f)};
        const auto flag = art.flag_places.find(country.code);
        if (flag != art.flag_places.end() && in_picture.height() > 34 * unit) label.flag = &flag->second;
        labels.push_back(std::move(label));
    }
    return labels;
}

std::vector<Label> region_labels(const Countries& countries, const std::vector<int>& owners, const SkMatrix& matrix, const SkRect& seen, float unit) {
    const World& world = countries.world;
    const MapLayer& map = countries.map;
    std::vector<Label> labels;
    for (std::size_t i = 0; i < world.regions.size(); ++i) {
        const Region& region = world.regions[i];
        if (!SkRect::Intersects(region.bounds, seen)) continue;
        const SkRect in_picture = matrix.mapRect(region.bounds);
        Label label{.text = region.name,
                    .place = matrix.mapPoint(region.label),
                    .space = {in_picture.width(), in_picture.height()},
                    .size = map_look::region_name_size * unit,
                    .color = countries.bright(owners[i], 0.62f),
                    .star = map.capitals && region.is_capital};
        if (map.details) {
            if (!region.resource.empty()) label.badges.push_back({region.resource});
            for (const warera::Upgrade& upgrade : region.upgrades) label.badges.push_back({upgrade.kind, upgrade.level});
        }
        labels.push_back(std::move(label));
    }
    return labels;
}

}  // namespace

SkMatrix map_matrix(const Scene& scene, double frame) {
    const SkVector shake = shake_at(scene, frame);
    return still_map_matrix(scene, frame).postTranslate(shake.x(), shake.y());
}

SkMatrix still_map_matrix(const Scene& scene, double frame) {
    const Camera camera = scene.camera_at(frame);
    const auto zoom = static_cast<float>(camera.zoom);
    SkMatrix matrix = SkMatrix::Translate(static_cast<float>(scene.width / 2.0 - camera.x * camera.zoom),
                                          static_cast<float>(scene.height / 2.0 - camera.y * camera.zoom));
    matrix.preScale(zoom, zoom);
    return matrix;
}

// The battles that are shown at this frame. `owners` are indexes of countries, by region.
static std::vector<warera::Battle> battles_now(const World& world, const MapLayer& map, const std::vector<int>& owners, double frame) {
    std::vector<warera::Battle> battles;
    // Once the film gives a region to someone else, or the two make peace, the battle for it is over.
    if (map.battles) {
        for (const warera::Battle& battle : world.battles) {
            if (owners[at(battle.region)] != world.country_index(battle.defender)) continue;
            const auto now = map.relation_at(battle.attacker, battle.defender, animation::Relation::war, frame);
            if (now == animation::Relation::war) battles.push_back(battle);
        }
    }
    for (const animation::Attack& attack : map.attacks) {
        const int region = world.region_index(attack.region);
        if (region < 0 || frame < attack.start || (attack.end >= 0 && frame >= attack.end)) continue;
        if (owners[at(region)] == world.country_index(attack.attacker)) continue;
        battles.push_back({.from = world.region_index(attack.from), .region = region, .attacker = attack.attacker, .defender = {}, .card = {}});
    }
    return battles;
}

static std::vector<int> owners_now(const World& world, const MapLayer& map, double frame) {
    std::vector<int> owners;
    for (const Region& region : world.regions) owners.push_back(world.country_index(map.owner_at(region.id, region.owner, frame)));
    return owners;
}

static SkRect mark_of(SkPoint place, float unit) {
    const float size = map_look::battle_size * unit;
    return SkRect::MakeLTRB(place.x() - size, place.y() - size, place.x() + size, place.y() + size);
}

// Where the small cards of the game go: above the battles, with the numbers from when the world was pulled. The biggest
// battles come first. Where there is no room for a card, only the mark stays: come closer to see it.
static std::vector<MapCard> place_cards(const World& world, const MapLayer& map, const std::vector<warera::Battle>& battles, const SkMatrix& matrix, const SkRect& picture, float unit) {
    std::vector<MapCard> cards;
    if (!map.battle_cards) return cards;
    const auto damage = [](const warera::Battle* battle) {
        double sum = 0;
        for (const animation::BattleRound& round : battle->card.rounds) sum += round.defender_damage + round.attacker_damage;
        return sum;
    };
    std::vector<SkRect> marks;
    std::vector<const warera::Battle*> known;
    for (const warera::Battle& battle : battles) {
        marks.push_back(mark_of(matrix.mapPoint(world.regions[at(battle.region)].label), unit));
        if (!battle.card.rounds.empty() && !map.own_cards.contains(world.regions[at(battle.region)].id)) known.push_back(&battle);
    }
    std::ranges::stable_sort(known, std::ranges::greater{}, damage);
    const float wide = map_look::battle_card_width * unit;
    for (const warera::Battle* battle : known) {
        animation::BattleCard card = battle->card;
        card.small = true;
        card.start = 0;
        card.end = 100000;  // and drawn just before that: the last round is still being fought
        const SkPoint place = matrix.mapPoint(world.regions[at(battle->region)].label);
        const SkRect size = battle_card::bounds(card, wide);
        const float above = place.y() - (map_look::battle_size + 3) * unit - size.bottom();
        const SkRect box = size.makeOffset(place.x(), above);
        if (!SkRect::Intersects(box, picture) || std::ranges::any_of(marks, [&](const SkRect& other) { return SkRect::Intersects(other, box); })) continue;
        marks.push_back(box);
        cards.push_back({battle->region, battle->defender, battle->attacker, std::move(card), box});
    }
    return cards;
}

std::vector<MapCard> map_cards(const World& world, const Scene& scene, double frame) {
    const std::vector<warera::Battle> battles = battles_now(world, scene.map, owners_now(world, scene.map, frame), frame);
    const float unit = static_cast<float>(std::min(scene.width, scene.height)) / 720.0f;
    return place_cards(world, scene.map, battles, map_matrix(scene, frame), SkRect::MakeWH(static_cast<float>(scene.width), static_cast<float>(scene.height)), unit);
}

static void draw_battle_card(SkCanvas& canvas, const MapArt& art, const World& world, const MapLayer& map, const MapCard& one) {
    battle_card::Look look{.font = art.font, .flags = art.flags, .defender = {}, .attacker = {}};
    for (auto& [side, id] : {std::pair{&look.defender, &one.defender}, std::pair{&look.attacker, &one.attacker}}) {
        const warera::Country* country = world.country(*id);
        if (!country) continue;
        side->color = country_unit_color(world, map, *id);
        if (const auto flag = art.flag_places.find(country->code); flag != art.flag_places.end()) side->flag = flag->second;
    }
    canvas.save();
    canvas.translate(one.box.centerX(), one.box.centerY());
    battle_card::draw(canvas, one.card, one.box.width(), look, 99990, 30);
    canvas.restore();
}

void draw_map(SkCanvas& canvas, const MapArt& art, const World& world, const Scene& scene, double frame) {
    const MapLayer& map = scene.map;
    const Countries countries{world, map};
    const Camera camera = scene.camera_at(frame);
    const SkMatrix matrix = map_matrix(scene, frame);
    const warera::Level& level = world.level_for(camera.zoom);
    const double seconds = frame / scene.frames_per_second;
    const float unit = static_cast<float>(std::min(scene.width, scene.height)) / 720.0f;
    const double zoom = camera.zoom / unit;  // as if the film were 720 pixels high
    const auto pixel = static_cast<float>(1.0 / camera.zoom);  // in map units
    const float dot = pixel * unit;                            // the same, for a film that is 720 pixels high

    const float outside = 20 + 42 * unit;  // more than is seen, because the map can shake
    const SkVector half{(static_cast<float>(scene.width) / 2 + outside) * pixel, (static_cast<float>(scene.height) / 2 + outside) * pixel};
    const SkRect seen = SkRect::MakeLTRB(static_cast<float>(camera.x) - half.x(), static_cast<float>(camera.y) - half.y(),
                                         static_cast<float>(camera.x) + half.x(), static_cast<float>(camera.y) + half.y());
    // Not Intersects(): the box around a straight line is empty, and an empty box touches nothing.
    const auto is_seen = [&](const SkRect& box) {
        return box.right() >= seen.left() && box.left() <= seen.right() && box.bottom() >= seen.top() && box.top() <= seen.bottom();
    };

    const std::vector<int> owners = owners_now(world, map, frame);
    const std::vector<warera::Battle> battles = battles_now(world, map, owners, frame);

    SkPathBuilder coast, fronts;
    std::map<int, SkPathBuilder> inner_borders;  // by country
    for (const Border& border : level.borders) {
        if (!is_seen(border.bounds)) continue;
        const int owner = owners[at(border.a)];
        if (border.b < 0) coast.addPolygon(border.points, false);
        else if (owner != owners[at(border.b)]) fronts.addPolygon(border.points, false);
        else inner_borders[owner].addPolygon(border.points, false);
    }
    // Bright lines around the countries that glow.
    std::map<int, SkPathBuilder> glowing;
    if (!map.looks.empty()) {
        for (const Border& border : level.borders) {
            if (!is_seen(border.bounds)) continue;
            const int a = owners[at(border.a)], b = border.b < 0 ? -2 : owners[at(border.b)];
            if (a == b) continue;
            if (countries.glows(a)) glowing[a].addPolygon(border.points, false);
            if (b >= 0 && countries.glows(b)) glowing[b].addPolygon(border.points, false);
        }
    }
    const SkPath coast_path = coast.detach(), fronts_path = fronts.detach();

    canvas.save();
    canvas.concat(matrix);
    draw_sea(canvas, world, map, seen, dot);
    // The coast goes underneath everything, so only its outer half shows.
    SkPaint coast_line = line(map_look::border, 2 * map_look::coast_width(zoom) * dot);
    if (zoom < 20) coast_line.setStrokeJoin(SkPaint::kBevel_Join);  // round corners are slow, and too small to see here
    canvas.drawPath(coast_path, coast_line);

    // The land has its own layer, so that the spots and the shade can be kept off the sea.
    canvas.saveLayer(&seen, nullptr);
    for (std::size_t i = 0; i < world.regions.size(); ++i) {
        if (!is_seen(world.regions[i].bounds)) continue;
        const SkColor4f color = countries.color(owners[i]);
        canvas.drawPath(level.paths[i], fill(color));
        canvas.drawPath(level.paths[i], line(color, 0.8f * pixel));  // closes the seams
    }
    for (const Capture& capture : map.captures) {
        const int index = world.region_index(capture.region);
        if (index < 0 || frame < capture.frame || frame >= capture.frame + capture.length) continue;
        draw_capture(canvas, countries, capture, level.paths[at(index)], frame, seconds, dot);
    }

    const auto draw_pattern = [&](const sk_sp<SkImage>& image, std::size_t region, float size) {
        if (!is_seen(world.regions[region].bounds)) return;
        canvas.drawPath(level.paths[region], pattern_paint(image, world.regions[region].label, size * dot, map_look::pattern_strength));
    };
    if (map.cut_off_land) {
        const std::vector<bool> cut_off = find_cut_off(world, owners);
        for (std::size_t i = 0; i < cut_off.size(); ++i) {
            if (cut_off[i]) draw_pattern(art.dots, i, map_look::dots_size);
        }
    }
    for (const warera::Battle& battle : battles) draw_pattern(art.stripes, at(battle.region), map_look::stripes_size);
    draw_spots(canvas, art, seen, camera.zoom, unit);

    // Two dark steps along the edge of every country. They are wide, so a rougher map is good enough.
    // From far away they are too thin to see, and they would take most of the time.
    if (const float strength = map_look::shade_strength * smooth(6, 11, zoom); strength > 0.0f) {
        const float width = map_look::shade_width(zoom);
        SkPathBuilder edges;
        for (const Border& border : world.level_for(camera.zoom * 1.6 / width).borders) {
            const SkRect box = border.bounds.makeOutset(width * dot, width * dot);
            if (is_seen(box) && (border.b < 0 || owners[at(border.a)] != owners[at(border.b)])) edges.addPolygon(border.points, false);
        }
        const SkPath path = edges.detach();
        for (const float step : {1.0f, 0.5f}) {
            SkPaint paint = line({0, 0, 0, strength}, 2 * width * step * dot);
            paint.setBlendMode(SkBlendMode::kSrcATop);
            canvas.drawPath(path, paint);
        }
    }
    canvas.restore();

    for (auto& [owner, path] : inner_borders) {
        SkColor4f color = countries.bright(owner, 0.12f);
        color.fA = 0.62f;
        canvas.drawPath(path.detach(), line(color, map_look::region_border_width(zoom) * dot));
    }
    canvas.drawPath(fronts_path, line(map_look::border, map_look::country_border_width(zoom) * dot));

    for (auto& [owner, builder] : glowing) {
        const SkPath path = builder.detach();
        SkColor4f color = countries.bright(owner, 0.25f);
        const float width = map_look::country_border_width(zoom) * dot;
        color.fA = 0.22f;
        canvas.drawPath(path, line(color, width * 4.5f));
        color.fA = 1.0f;
        canvas.drawPath(path, line(color, width * 1.4f));
    }

    if (map.clouds) {
        // Up close they would only hide things.
        const float strength = map_look::cloud_strength * (1.0f - 0.75f * smooth(8, 40, zoom));
        canvas.drawRect(seen, pattern_paint(art.clouds, {static_cast<float>(seconds) * map_look::cloud_speed, 0}, map_look::cloud_size, strength));
        const SkColor4f colors[]{{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0.01f, map_look::dark_corners}};
        const float places[]{0, 0.55f, 1};
        SkPaint corners;
        corners.setShader(SkShaders::RadialGradient({static_cast<float>(camera.x), static_cast<float>(camera.y)}, half.length(),
                                                    {{colors, places, SkTileMode::kClamp}, {}}));
        canvas.drawRect(seen, corners);
    }
    canvas.restore();

    // ---- from here on in pixels of the picture ----
    for (const warera::Battle& battle : battles) {
        if (battle.from < 0) continue;
        draw_attack(canvas, matrix.mapPoint(world.regions[at(battle.from)].label), matrix.mapPoint(world.regions[at(battle.region)].label),
                    seconds, unit);
    }
    std::vector<SkRect> marks;
    for (const warera::Battle& battle : battles) {
        const SkPoint place = matrix.mapPoint(world.regions[at(battle.region)].label);
        draw_battle_mark(canvas, place, battle.from < 0, seconds, unit);
        marks.push_back(mark_of(place, unit));
    }

    for (const MapCard& card : place_cards(world, map, battles, matrix, canvas.getLocalClipBounds(), unit)) {
        draw_battle_card(canvas, art, world, map, card);
        marks.push_back(card.box);
    }

    // From far away the countries have names, and from near their regions.
    const float near = !map.region_names ? 0.0f : !map.country_names ? 1.0f : smooth(map_look::regions_from, map_look::regions_full, zoom);
    std::vector<SkRect> taken = marks;
    if (map.country_names && near < 1.0f) draw_labels(canvas, art, country_labels(art, countries, owners, matrix, unit), taken, unit, 1.0f - near);
    if (map.capitals && near < 1.0f && zoom >= 7.0) {  // from farther away there would be nothing but stars
        const float alpha = (1.0f - near) * smooth(7, 10, zoom) * 0.9f;
        for (std::size_t i = 0; i < world.regions.size(); ++i) {
            const Region& region = world.regions[i];
            if (!region.is_capital || !is_seen(SkRect::MakeXYWH(region.city_place.x(), region.city_place.y(), 0, 0))) continue;
            const SkPoint place = matrix.mapPoint(region.city_place);
            if (std::ranges::any_of(taken, [&](const SkRect& box) { return box.contains(place.x(), place.y()); })) continue;
            SkColor4f color = countries.bright(owners[i], 0.35f);
            color.fA = alpha;
            canvas.save();
            canvas.translate(place.x(), place.y());
            canvas.scale(4.2f * unit, 4.2f * unit);
            canvas.drawPath(map_icons::star(), line({0, 0, 0, 0.5f * alpha}, 0.5f));
            canvas.drawPath(map_icons::star(), fill(color));
            canvas.restore();
        }
    }
    if (near > 0.0f) {
        taken = marks;
        draw_labels(canvas, art, region_labels(countries, owners, matrix, seen, unit), taken, unit, near);
    }
}

SkColor4f country_unit_color(const World& world, const MapLayer& map, const std::string& country) {
    const Countries countries{world, map};
    const SkColor4f color = countries.color(world.country_index(country));
    const float most = std::max({color.fR, color.fG, color.fB, 0.01f});
    const float brighter = std::min(1.55f, 0.88f / most);
    return {color.fR * brighter, color.fG * brighter, color.fB * brighter, 1.0f};
}

std::string country_film_name(const World& world, const MapLayer& map, const std::string& country) {
    const int index = world.country_index(country);
    return index < 0 ? "No country" : Countries{world, map}.name(index);
}

animation::Relation original_relation(const World& world, const std::string& a, const std::string& b) {
    if (world.at_war(a, b)) return animation::Relation::war;
    return world.are_allies(a, b) ? animation::Relation::ally : animation::Relation::neutral;
}

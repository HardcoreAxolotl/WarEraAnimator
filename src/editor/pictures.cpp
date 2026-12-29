// The pictures of image and player objects: loads files, and downloads the faces of players.
#include <algorithm>
#include <exception>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

#include "editor/editor.hpp"
#include "include/codec/SkCodec.h"
#include "include/codec/SkJpegDecoder.h"
#include "include/codec/SkPngDecoder.h"
#include "include/codec/SkWebpDecoder.h"
#include "include/core/SkData.h"
#include "include/core/SkSurface.h"

using animation::Object;
using animation::Property;
using animation::Shape;

namespace {

constexpr int biggest_side = 4096;  // pixels. Graphics cards refuse much bigger ones

sk_sp<SkImage> read_picture(const std::filesystem::path& file) {
    const sk_sp<SkData> data = SkData::MakeFromFileName(file.c_str());
    if (!data) return nullptr;
    const SkCodecs::Decoder decoders[]{SkPngDecoder::Decoder(), SkJpegDecoder::Decoder(), SkWebpDecoder::Decoder()};
    const std::unique_ptr<SkCodec> codec = SkCodec::MakeFromData(data, decoders);
    if (!codec) return nullptr;
    sk_sp<SkImage> image = std::get<0>(codec->getImage());
    if (!image) return nullptr;
    if (const int side = std::max(image->width(), image->height()); side > biggest_side) {
        const float smaller = static_cast<float>(biggest_side) / static_cast<float>(side);
        const auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(std::max(1, static_cast<int>(static_cast<float>(image->width()) * smaller)),
                                                                          std::max(1, static_cast<int>(static_cast<float>(image->height()) * smaller))));
        if (!surface) return nullptr;
        surface->getCanvas()->scale(smaller, smaller);
        surface->getCanvas()->drawImage(image->withDefaultMipmaps(), 0, 0, SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear));
        image = surface->makeImageSnapshot();
    }
    return image->withDefaultMipmaps();  // still sharp when it is drawn small
}

// The export draws with the old list on other threads, so a change makes a new list.
void keep(Editor& editor, const std::string& name, sk_sp<SkImage> image) {
    auto pictures = *editor.assets.pictures;
    pictures[name] = std::move(image);
    editor.assets.pictures = std::make_shared<const std::map<std::string, sk_sp<SkImage>>>(std::move(pictures));
}

bool is_known(const Editor& editor, const std::string& name) {
    return name.empty() || editor.assets.pictures->contains(name) || editor.pictures.errors.contains(name);
}

// Calls it with the faces of players and the signs of military units, but only with those that are seen in the film.
template <class Use>
void for_faces(const animation::Scene& scene, Use&& use) {
    for (const Object& object : scene.objects) {
        if (object.shape == Shape::player || object.shape == Shape::base) use(object.player.picture);
        if (object.shape == Shape::unit) use(object.rider.picture);
    }
    for (const animation::Group& group : scene.groups) {
        for (std::size_t i = 0; i < group.riders.size() && i < static_cast<std::size_t>(group.count); ++i) use(group.riders[i].picture);
    }
}

void load_file(Editor& editor, const std::string& name) {
    std::filesystem::path file = name;
    std::error_code ignored;
    // A project that came from another computer can bring its pictures along in the same folder.
    if (!std::filesystem::exists(file, ignored)) file = editor.project_file.parent_path() / file.filename();
    if (sk_sp<SkImage> image = read_picture(file)) keep(editor, name, std::move(image));
    else editor.pictures.errors[name] = "This file is not there, or it is not a PNG, JPEG or WebP picture.";
}

}  // namespace

bool is_picture_file(const std::filesystem::path& file) {
    std::string type = file.extension().string();
    std::ranges::transform(type, type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return type == ".png" || type == ".jpg" || type == ".jpeg" || type == ".webp";
}

void update_pictures(Editor& editor) {
    Pictures& pictures = editor.pictures;
    if (const auto file = pictures.download.poll()) {
        if (sk_sp<SkImage> image = read_picture(*file)) keep(editor, pictures.downloading, std::move(image));
        else pictures.errors[pictures.downloading] = "The picture cannot be read.";
    } else if (!pictures.download.running() && !pictures.download.error.empty()) {
        pictures.errors[pictures.downloading] = std::exchange(pictures.download.error, "");
    }
    for (const Object& object : editor.scene.objects) {
        if (object.shape == Shape::image && !is_known(editor, object.image)) load_file(editor, object.image);
    }
    for_faces(editor.scene, [&](const std::string& picture) {
        if (is_known(editor, picture)) return;
        if (!picture.starts_with("http")) {  // chosen by hand, for someone who is made up
            load_file(editor, picture);
        } else if (!pictures.download.running()) {
            pictures.downloading = picture;
            pictures.download.start([address = picture, folder = editor.data_folder / "pictures"] { return warera::download_picture(address, folder); });
        }
    });
}

bool pictures_ready(const Editor& editor) {
    bool ready = std::ranges::all_of(editor.scene.objects, [&](const Object& object) { return object.shape != Shape::image || is_known(editor, object.image); });
    for_faces(editor.scene, [&](const std::string& picture) { ready &= is_known(editor, picture); });
    return ready;
}

Object& add_object(Editor& editor, Shape shape, const std::string& name) {
    Object& object = editor.scene.add(shape, name);
    object.anchor = {0.5f, 0.5f};  // in the UI, the middle of the picture is 0, 0
    if (editor.adds_to_board && editor.assets.world && editor.scene.map.shown) {
        editor.scene.set_layer(object, true, editor.frame);
    }
    // It does not depend on where the camera is right now: everything on the board has one scale.
    if (shape != Shape::unit) set_usual_size(editor, object);  // a unit has no kind yet
    editor.select(object.id);
    show_tab("Inspector");
    return object;
}

void set_image(Editor& editor, Object& object, const std::filesystem::path& file) {
    if (object.shape == Shape::base) {
        const std::string picture = std::filesystem::absolute(file).string();
        editor.pictures.errors.erase(picture);
        if (editor.image_for_member < 0) {
            object.player.picture = picture;
        } else if (editor.image_for_member < static_cast<int>(object.army.people.size())) {
            animation::UnitMember& one = object.army.people[static_cast<std::size_t>(editor.image_for_member)];
            change_riders(editor, {one.name, one.picture}, {one.name, picture});
            one.picture = picture;
        }
        return;  // it is loaded with the next picture
    }
    object.image = std::filesystem::absolute(file).string();
    editor.pictures.errors.erase(object.image);
    if (!is_known(editor, object.image)) load_file(editor, object.image);
    if (const auto found = editor.assets.pictures->find(object.image); found != editor.assets.pictures->end()) {
        object.height = object.width * static_cast<float>(found->second->height()) / static_cast<float>(found->second->width());
    }
}

void add_image(Editor& editor, const std::filesystem::path& file) {
    Object& object = add_object(editor, Shape::image, file.stem().string().empty() ? "Image" : file.stem().string());
    set_image(editor, object, file);
    editor.go_to(editor.frame);
    editor.placing = Placing::object;
}

static void add_card(Editor& editor, animation::PlayerCard card) {
    Object& object = add_object(editor, Shape::player, card.name);
    object.player = std::move(card);
    editor.go_to(editor.frame);
    editor.placing = Placing::object;
}

void add_military_unit(Editor& editor, const warera::json& unit) {
    using Pointer = warera::json::json_pointer;
    animation::PlayerCard card;
    card.is_unit = true;
    card.id = unit.value("_id", "");
    card.name = unit.value("name", "?");
    card.picture = unit.value("avatarUrl", "");
    card.country = unit.value("country", "");
    card.level = static_cast<int>(unit.value(Pointer("/leveling/level"), 0.0));
    card.members = static_cast<int>(unit.value("members", warera::json::array()).size());
    card.weekly_damage = unit.value(Pointer("/rankings/muWeeklyDamages/value"), 0.0);
    card.total_damage = unit.value(Pointer("/rankings/muDamages/value"), 0.0);
    add_card(editor, std::move(card));
}

void add_player(Editor& editor, const warera::json& player) {
    using Pointer = warera::json::json_pointer;
    animation::PlayerCard card;
    card.id = player.value("_id", "");
    card.name = player.value("username", "?");
    card.picture = player.value("avatarUrl", "");
    card.country = player.value("country", "");
    card.level = static_cast<int>(player.value(Pointer("/leveling/level"), 0.0));
    card.weekly_damage = player.value(Pointer("/rankings/weeklyUserDamages/value"), 0.0);
    card.total_damage = player.value(Pointer("/rankings/userDamages/value"), 0.0);
    add_card(editor, std::move(card));
}

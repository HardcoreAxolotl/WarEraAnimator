#pragma once

#include <filesystem>

#include "animation/scene.hpp"

namespace animation {

// Both throw a std::exception with a readable message when something is wrong.
void save_project(const Scene& scene, const std::filesystem::path& file);
// `before_rules`: it was made when units could still be anywhere, see allow() in rules.hpp.
Scene load_project(const std::filesystem::path& file, bool* before_rules = nullptr);

}  // namespace animation

#pragma once

#include <filesystem>

#include "animation/scene.hpp"

namespace animation {

// Both throw a std::exception with a readable message when something is wrong.
void save_project(const Scene& scene, const std::filesystem::path& file);
Scene load_project(const std::filesystem::path& file);

}  // namespace animation

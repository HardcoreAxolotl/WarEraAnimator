#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "animation/scene.hpp"

inline constexpr const char* editor_version = "1.5.1";
inline constexpr const char* issues_page = "https://github.com/HardcoreAxolotl/WarEraAnimator/issues";

// A problem with the editor, written down. It is saved on this computer. Nothing leaves it unless
// the user opens the page for a new issue.
struct Report {
    std::string text;                                        // what went wrong, in the words of the user
    std::vector<std::pair<std::string, std::string>> facts;  // what the editor knows about that moment
    const animation::Scene* project = nullptr;               // a copy goes with it
    std::string picture;                                     // the bytes of a PNG, or empty
};

std::string to_text(const Report& report);
std::string new_issue_page(const Report& report);  // with the words of the user already in it, and nothing else of the project
// Makes a new folder in `folder`, with report.md and what goes with it. `name` is usually the time.
std::filesystem::path write_report(const Report& report, const std::filesystem::path& folder, const std::string& name);

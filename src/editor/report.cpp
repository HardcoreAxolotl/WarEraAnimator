#include "editor/report.hpp"

#include <cctype>
#include <fstream>
#include <stdexcept>
#include <string_view>

#include "animation/project.hpp"

std::string to_text(const Report& report) {
    std::string text = "# Issue\n\n" + report.text + "\n\n";
    for (const auto& [name, value] : report.facts) text += "- " + name + ": " + value + "\n";
    return text;
}

std::string new_issue_page(const Report& report) {
    const auto encoded = [](std::string_view text) {
        constexpr const char* digits = "0123456789ABCDEF";
        std::string out;
        for (const char letter : text) {
            const auto byte = static_cast<unsigned char>(letter);
            if (std::isalnum(byte) || letter == '-' || letter == '_' || letter == '.') out += letter;
            else (out += '%') += digits[byte >> 4], out += digits[byte & 15];
        }
        return out;
    };
    std::string title = report.text.substr(0, report.text.find('\n'));
    if (title.size() > 80) {
        std::size_t end = 77;
        while (end > 0 && (static_cast<unsigned char>(title[end]) & 0xC0) == 0x80) --end;  // not through the middle of a letter
        title = title.substr(0, end) + "...";
    }
    std::string body = report.text + "\n\nEditor " + editor_version;
    if (body.size() > 1500) body = "(the text is long: paste it here)";  // an address cannot be very long
    return std::string(issues_page) + "/new?title=" + encoded(title) + "&body=" + encoded(body);
}

static void write(const std::filesystem::path& file, const std::string& bytes) {
    std::ofstream out(file, std::ios::binary);
    out << bytes;
    out.close();
    if (!out) throw std::runtime_error("cannot write " + file.string());
}

std::filesystem::path write_report(const Report& report, const std::filesystem::path& folder, const std::string& name) {
    std::filesystem::path place = folder / name;
    for (int i = 2; std::filesystem::exists(place); ++i) place = folder / (name + " (" + std::to_string(i) + ")");
    std::filesystem::create_directories(place);
    write(place / "report.md", to_text(report));
    if (!report.picture.empty()) write(place / "window.png", report.picture);
    if (report.project) animation::save_project(*report.project, place / "project.json");
    return place;
}

#include <imgui.h>

#include <algorithm>
#include <exception>
#include <string>
#include <utility>

#include "editor/editor.hpp"
#include "editor/ui.hpp"

using warera::ApiClient;
using warera::json;
using warera::KeyInfo;

namespace {

std::string text_of(const json& value) { return value.is_string() ? value.get<std::string>() : value.dump(); }

// Any answer of the server, as a tree to open and close. It works whatever fields the game adds.
void show_json(const std::string& name, const json& value) {
    if (!value.is_structured()) {
        ImGui::TextWrapped("%s: %s", name.c_str(), text_of(value).c_str());
        return;
    }
    std::string label = name + " (" + std::to_string(value.size()) + ")";
    if (value.is_object()) {
        label = name;
        for (const char* title : {"username", "name", "transactionType", "type"}) {  // say what it is without opening it
            if (value.contains(title) && value[title].is_string()) {
                label += ": " + value[title].get<std::string>();
                break;
            }
        }
    }
    if (!ImGui::TreeNode(name.c_str(), "%s", label.c_str())) return;
    if (value.is_array()) {
        for (std::size_t i = 0; i < value.size(); ++i) show_json(std::to_string(i + 1), value[i]);
    } else {
        for (const auto& [key, inner] : value.items()) show_json(key, inner);
    }
    ImGui::TreePop();
}

std::vector<json> find_players(const std::string& name) {
    const ApiClient api;
    const json found = api.call("search.searchAnything", {{"searchText", name}});
    std::vector<json> questions;
    for (const json& id : found.value("userIds", json::array())) questions.push_back({{"userId", id}});
    std::vector<json> players = api.call_many("user.getUserLite", questions);
    questions.clear();
    for (const json& id : found.value("muIds", json::array())) questions.push_back({{"muId", id}});
    if (!questions.empty()) {
        for (json& unit : api.call_many("mu.getById", questions)) {
            if (!unit.is_object()) continue;
            unit["is_unit"] = true;  // the server does not say what it is
            players.push_back(std::move(unit));
        }
    }
    std::erase_if(players, [](const json& player) { return !player.is_object(); });
    return players;
}

// Asks one thing. A refusal becomes part of the result, so the other questions still get their answers.
Answer ask(const ApiClient& api, std::string title, const std::string& procedure, const json& input) {
    Answer answer{.title = std::move(title), .data = {}, .error = {}};
    try {
        answer.data = api.call(procedure, input);
    } catch (const std::exception& error) {
        answer.error = error.what();
    }
    return answer;
}

std::vector<Answer> public_details(const std::string& player) {
    const ApiClient api;
    return {ask(api, "Profile", "user.getUserById", {{"userId", player}}),
            ask(api, "Equipment", "inventory.fetchCurrentEquipment", {{"userId", player}}),
            ask(api, "Companies", "company.getCompanies", {{"userId", player}})};
}

std::vector<Answer> private_details(const std::string& player, const KeyInfo& key) {
    const ApiClient api(warera::load_key(key.id));
    std::vector<Answer> answers{
        ask(api, "Money and items", "transaction.getPaginatedTransactions", {{"userId", player}, {"limit", 50}})};
    if (key.player_id == player) {  // the server answers these only about the owner of the key
        answers.push_back(ask(api, "Workers", "employee.getMyEmployees", json::object()));
        answers.push_back(ask(api, "Workforce", "employee.getMyWorkforceSummary", json::object()));
    }
    return answers;
}

void show_answers(const std::vector<Answer>& answers) {
    for (const Answer& answer : answers) {
        ImGui::PushID(answer.title.c_str());
        if (answer.error.empty()) show_json(answer.title, answer.data);
        else ImGui::TextWrapped("%s: %s", answer.title.c_str(), answer.error.c_str());
        ImGui::PopID();
    }
}

void show_unit(Editor& editor, const json& unit) {
    ImGui::SeparatorText(unit.value("name", "?").c_str());
    if (ui::main_button("Put its base in the film", {-FLT_MIN, 0})) load_unit(editor, unit.value("_id", ""));
    ImGui::SetItemTooltip("With all its members. Then click where it should be, and send units out of it.\nAsk them before you publish their names and picture");
    if (ui::wide_button("Only its picture")) add_military_unit(editor, unit);
    if (editor.assets.world) {
        const warera::Country* country = editor.assets.world->country(unit.value("country", ""));
        ImGui::Text("Country: %s", country ? country->name.c_str() : "?");
    }
    const auto number = [&](const char* path) { return unit.value(json::json_pointer(path), 0.0); };
    ImGui::Text("Members: %d", static_cast<int>(unit.value("members", json::array()).size()));
    ImGui::Text("Damage this week: %s (place %.0f)", animation::exact_number(number("/rankings/muWeeklyDamages/value")).c_str(), number("/rankings/muWeeklyDamages/rank"));
    ImGui::Text("Damage in total: %s (place %.0f)", animation::exact_number(number("/rankings/muDamages/value")).c_str(), number("/rankings/muDamages/rank"));
}

void show_profile(Editor& editor) {
    PlayersWindow& window = editor.players_window;
    const json& player = window.player;
    if (player.value("is_unit", false)) return show_unit(editor, player);
    const std::string id = player.value("_id", "");
    const std::string unit = player.contains("mu") && player["mu"].is_string() ? player["mu"].get<std::string>() : "";

    ImGui::SeparatorText(player.value("username", "?").c_str());
    if (ui::main_button("Put this player in the film", {-FLT_MIN, 0})) add_player(editor, player);
    ImGui::SetItemTooltip("Then click in the preview where they should be. Ask players before you publish their picture");
    if (!unit.empty() && ui::wide_button("Put their military unit in the film")) load_unit(editor, unit);
    if (editor.assets.world) {
        const warera::Country* country = editor.assets.world->country(player.value("country", ""));
        ImGui::Text("Country: %s", country ? country->name.c_str() : "?");
    }
    const auto number = [&](const char* path) { return player.value(json::json_pointer(path), 0.0); };
    ImGui::Text("Level: %.0f", number("/leveling/level"));
    ImGui::Text("Damage this week: %s (place %.0f)", animation::exact_number(number("/rankings/weeklyUserDamages/value")).c_str(),
                number("/rankings/weeklyUserDamages/rank"));
    ImGui::Text("Damage in total: %s (place %.0f)", animation::exact_number(number("/rankings/userDamages/value")).c_str(),
                number("/rankings/userDamages/rank"));

    if (window.public_task.running()) ImGui::TextDisabled("Loading...");
    if (!window.public_answers.empty() && ui::section("More about them", false)) show_answers(window.public_answers);

    if (!ui::section("Private details", false)) return;
    const std::vector<KeyInfo>& keys = editor.keys.list;
    // The user's own choice, or else the key that knows most about this player.
    const auto chosen = std::ranges::find(keys, window.chosen_key, &KeyInfo::id);
    const KeyInfo* key = chosen != keys.end() ? &*chosen : warera::best_key(keys, id, unit);
    if (ImGui::BeginCombo(ui::field("Key"), key ? key->name.c_str() : "(choose a key)")) {
        for (const KeyInfo& one : keys) {
            ImGui::PushID(one.id.c_str());
            if (ImGui::Selectable(one.name.c_str(), key == &one)) window.chosen_key = one.id;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (keys.empty()) {
        ImGui::TextWrapped("%s", editor.keys.reading.running() ? "Reading the keyring..." : "There are no keys yet.");
        if (ImGui::Button("Add a key...")) editor.settings_open = true;
    }
    ImGui::BeginDisabled(!key || window.private_task.running());
    if (ImGui::Button("Ask with this key")) {
        window.private_answers.clear();
        window.private_task.start([id, key = *key] { return private_details(id, key); });
    }
    ImGui::EndDisabled();
    if (window.private_task.running()) ImGui::TextDisabled("Loading...");
    if (!window.private_task.error.empty()) ui::problem(window.private_task.error.c_str());
    if (!window.private_answers.empty()) {
        ImGui::TextWrapped("Only you see this. It is not saved in the project.");
        show_answers(window.private_answers);
    }
}

}  // namespace

void show_players(Editor& editor) {
    PlayersWindow& window = editor.players_window;
    if (auto found = window.search_task.poll()) {
        window.found = std::move(*found);
        window.searched = true;
    }
    if (auto answers = window.public_task.poll()) window.public_answers = std::move(*answers);
    if (auto answers = window.private_task.poll()) window.private_answers = std::move(*answers);

    if (ImGui::Begin("Players")) {
        const ImGuiStyle& style = ImGui::GetStyle();
        ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Search").x - style.FramePadding.x * 2 - style.ItemSpacing.x);
        const bool enter = ImGui::InputTextWithHint("##name", "Name of a player or a unit", window.name, sizeof window.name, ImGuiInputTextFlags_EnterReturnsTrue);
        // Another player can only be chosen once the answers about this one are in, or they would get mixed up.
        const bool busy = window.search_task.running() || window.public_task.running() || window.private_task.running();
        ImGui::SameLine();
        ImGui::BeginDisabled(busy || window.name[0] == '\0');
        if ((ImGui::Button("Search") || enter) && !busy && window.name[0] != '\0') {
            window.searched = false;
            window.found.clear();
            window.search_task.start([name = std::string(window.name)] { return find_players(name); });
        }
        ImGui::EndDisabled();
        if (window.search_task.running()) ImGui::TextDisabled("Searching...");
        if (!window.search_task.error.empty()) ui::problem(window.search_task.error.c_str());
        if (window.searched && window.found.empty()) ui::hint("Nobody found.");
        if (window.found.empty() && window.player.empty() && !window.searched && !window.search_task.running()) ui::hint("Search a player or a military unit by name, then put them in your film.");

        ImGui::BeginDisabled(busy);
        for (const json& player : window.found) {
            const std::string id = player.value("_id", "");
            const bool is_unit = player.value("is_unit", false);
            const std::string label = (is_unit ? player.value("name", "?") + "  (military unit)" : player.value("username", "?")) + "##" + id;
            if (!ImGui::Selectable(label.c_str(), window.player.value("_id", "") == id)) continue;
            window.player = player;
            window.chosen_key.clear();
            window.public_answers.clear();
            window.private_answers.clear();
            window.private_task.error.clear();
            if (is_unit) continue;
            window.public_task.start([id] { return public_details(id); });
            read_keys(editor);
        }
        ImGui::EndDisabled();
        if (!window.player.empty()) show_profile(editor);
    }
    ImGui::End();
}

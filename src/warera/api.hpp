#pragma once

#include <atomic>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

// The only place that talks to War Era's server. Everything is a question with a name and a JSON input:
//
//     const json country = ApiClient().call("country.getCountryById", {{"countryId", id}});
//
// A call waits for the answer, so never make one on the thread that draws the window: use Task (task.hpp).
namespace warera {

using json = nlohmann::json;

// The server's own words, and its HTTP status (0 when it could not be reached).
struct ApiError : std::runtime_error {
    ApiError(int status, const std::string& message) : std::runtime_error(message), status(status) {}
    int status;
};

class ApiClient {
public:
    // Without a key it can ask everything that is public.
    explicit ApiClient(std::string key = "") : key_(std::move(key)) {}
    ~ApiClient();  // wipes the key from memory

    json call(const std::string& procedure, const json& input = json::object()) const;

    // The same question about many things, sent 20 at a time. One that failed comes back as null.
    std::vector<json> call_many(const std::string& procedure, const std::vector<json>& inputs) const;

    // Makes every running call stop soon, so the program can close.
    static void stop_all() { stopping = true; }
    static std::atomic<bool>* stop_flag() { return &stopping; }

private:
    std::string get(const std::string& path_and_input) const;

    static inline std::atomic<bool> stopping = false;
    std::string key_;
};

// Downloads a public picture of a player into the folder, and returns its file. The name of a picture never
// changes, so one that is already there is not asked for again. No key is ever sent.
std::filesystem::path download_picture(const std::string& address, const std::filesystem::path& folder);

}  // namespace warera

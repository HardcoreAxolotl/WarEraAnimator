#include "warera/api.hpp"

#include <curl/curl.h>
#include <strings.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <memory>
#include <mutex>
#include <thread>

namespace warera {
namespace {

constexpr const char* server = "https://api2.warera.io/trpc/";
constexpr std::size_t batch_size = 20;

std::string escape(const std::string& text) {
    const std::unique_ptr<char, decltype(&curl_free)> raw(
        curl_easy_escape(nullptr, text.data(), static_cast<int>(text.size())), curl_free);
    return raw.get();
}

std::size_t collect(char* data, std::size_t size, std::size_t count, void* into) {
    static_cast<std::string*>(into)->append(data, size * count);
    return size * count;
}

int check_stopping(void* stopping, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return *static_cast<std::atomic<bool>*>(stopping) ? 1 : 0;
}

void start_curl() {
    static std::once_flag started;
    std::call_once(started, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
}

// A refusal explains itself in error.message. Anything else (a web page, say) is only described.
std::string explain(int status, const std::string& body) {
    const json answer = json::parse(body, nullptr, false);
    if (answer.is_object() && answer.contains("error") && answer["error"].is_object()) {
        return answer["error"].value("message", "HTTP " + std::to_string(status));
    }
    return "the server answered with HTTP " + std::to_string(status);
}

}  // namespace

ApiClient::~ApiClient() { explicit_bzero(key_.data(), key_.size()); }

json ApiClient::call(const std::string& procedure, const json& input) const {
    return json::parse(get(procedure + "?input=" + escape(input.dump()))).at("result").at("data");
}

std::vector<json> ApiClient::call_many(const std::string& procedure, const std::vector<json>& inputs) const {
    std::vector<json> answers;
    for (std::size_t first = 0; first < inputs.size(); first += batch_size) {
        const std::size_t count = std::min(batch_size, inputs.size() - first);
        std::string names;
        json numbered = json::object();
        for (std::size_t i = 0; i < count; ++i) {
            names += (i ? "," : "") + procedure;
            numbered[std::to_string(i)] = inputs[first + i];
        }
        const json batch = json::parse(get(names + "?batch=1&input=" + escape(numbered.dump())));
        for (std::size_t i = 0; i < count; ++i) {
            const bool good = i < batch.size() && batch[i].contains("result");
            answers.push_back(good ? batch[i]["result"]["data"] : json());
        }
    }
    return answers;
}

std::string ApiClient::get(const std::string& path_and_input) const {
    start_curl();

    const std::string url = server + path_and_input;
    for (int attempt = 1;; ++attempt) {
        const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
        std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(nullptr, curl_slist_free_all);
        if (!key_.empty()) headers.reset(curl_slist_append(nullptr, ("X-API-Key: " + key_).c_str()));

        std::string body;
        // Redirects stay off, which is curl's default: the key must never follow one to another server.
        curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
        curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "animation-editor/0.1");
        curl_easy_setopt(curl.get(), CURLOPT_ACCEPT_ENCODING, "");  // let the server compress the big map
        curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 60L);
        curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);  // needed when threads use curl
        curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, collect);
        curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &body);
        curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, check_stopping);
        curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &stopping);

        const CURLcode result = curl_easy_perform(curl.get());
        long status = 0;
        curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
        if (result != CURLE_OK) throw ApiError(0, std::string("cannot reach the server: ") + curl_easy_strerror(result));
        if (status == 200) return body;

        const bool worth_waiting = status == 429 || status >= 500;  // too many requests, or a hiccup
        if (!worth_waiting || attempt == 4) throw ApiError(static_cast<int>(status), explain(static_cast<int>(status), body));
        for (int i = 0; i < attempt * 20 && !stopping; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (stopping) throw ApiError(0, "stopped");
    }
}

namespace {

constexpr std::size_t biggest_picture = 10'000'000;  // bytes

std::size_t collect_picture(char* data, std::size_t size, std::size_t count, void* into) {
    auto& bytes = *static_cast<std::string*>(into);
    if (bytes.size() + size * count > biggest_picture) return 0;  // stops the download
    bytes.append(data, size * count);
    return size * count;
}

}  // namespace

std::filesystem::path download_picture(const std::string& address, const std::filesystem::path& folder) {
    if (!address.starts_with("https://media.warera.io/")) throw ApiError(0, "this picture is not on War Era's server");
    const std::filesystem::path name = std::filesystem::path(address.substr(0, address.find_first_of("?#"))).filename();
    if (name.empty() || name == "." || name == "..") throw ApiError(0, "this picture has no name");
    const std::filesystem::path file = folder / name;
    if (std::filesystem::exists(file)) return file;

    start_curl();
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    std::string bytes;
    curl_easy_setopt(curl.get(), CURLOPT_URL, address.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "animation-editor/0.1");
    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, collect_picture);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &bytes);
    curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, check_stopping);
    curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, ApiClient::stop_flag());
    const CURLcode result = curl_easy_perform(curl.get());
    long status = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
    if (result != CURLE_OK) throw ApiError(0, std::string("cannot get the picture: ") + curl_easy_strerror(result));
    if (status != 200) throw ApiError(static_cast<int>(status), "the picture is not there anymore (HTTP " + std::to_string(status) + ")");

    // Under another name first: a half written file must never look like a finished one.
    std::filesystem::create_directories(folder);
    const std::filesystem::path unfinished = file.string() + ".part";
    std::ofstream(unfinished, std::ios::binary) << bytes;
    std::filesystem::rename(unfinished, file);
    return file;
}

}  // namespace warera

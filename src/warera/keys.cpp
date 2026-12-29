#include "warera/keys.hpp"

#include <libsecret/secret.h>

#include <algorithm>
#include <memory>
#include <stdexcept>

namespace warera {
namespace {

const SecretSchema* schema() {
    static const SecretSchema schema = {"io.warera.animator.ApiKey",
                                        SECRET_SCHEMA_NONE,
                                        {{"key_id", SECRET_SCHEMA_ATTRIBUTE_STRING},
                                         {"name", SECRET_SCHEMA_ATTRIBUTE_STRING},
                                         {"player_id", SECRET_SCHEMA_ATTRIBUTE_STRING},
                                         {"unit_id", SECRET_SCHEMA_ATTRIBUTE_STRING},
                                         {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING}},
                                        0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    return &schema;
}

void check(GError* error) {
    if (!error) return;
    const std::string message = error->message;
    g_error_free(error);
    throw std::runtime_error("keyring: " + message);
}

}  // namespace

std::vector<KeyInfo> list_keys() {
    GError* error = nullptr;
    // Only names and ids are read here, not the keys.
    GList* found = secret_password_search_sync(schema(), SECRET_SEARCH_ALL, nullptr, &error, nullptr);
    check(error);

    std::vector<KeyInfo> keys;
    for (GList* item = found; item; item = item->next) {
        GHashTable* attributes = secret_retrievable_get_attributes(SECRET_RETRIEVABLE(item->data));
        const auto read = [&](const char* name) {
            const auto* value = static_cast<const char*>(g_hash_table_lookup(attributes, name));
            return std::string(value ? value : "");
        };
        keys.push_back({read("key_id"), read("name"), read("player_id"), read("unit_id")});
        g_hash_table_unref(attributes);
    }
    g_list_free_full(found, g_object_unref);
    std::ranges::sort(keys, {}, &KeyInfo::name);
    return keys;
}

void save_key(KeyInfo info, const std::string& secret) {
    if (info.id.empty()) {
        const std::unique_ptr<char, decltype(&g_free)> id(g_uuid_string_random(), g_free);
        info.id = id.get();
    }
    GError* error = nullptr;
    const std::string label = "War Era key: " + info.name;
    secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, label.c_str(), secret.c_str(), nullptr, &error,
                               "key_id", info.id.c_str(), "name", info.name.c_str(), "player_id", info.player_id.c_str(),
                               "unit_id", info.unit_id.c_str(), nullptr);
    check(error);
}

std::string load_key(const std::string& id) {
    GError* error = nullptr;
    char* found = secret_password_lookup_sync(schema(), nullptr, &error, "key_id", id.c_str(), nullptr);
    check(error);
    if (!found) throw std::runtime_error("keyring: this key is not there any more");
    std::string secret = found;
    secret_password_free(found);  // wipes the memory before freeing it
    return secret;
}

void forget_key(const std::string& id) {
    GError* error = nullptr;
    secret_password_clear_sync(schema(), nullptr, &error, "key_id", id.c_str(), nullptr);
    check(error);
}

const KeyInfo* best_key(const std::vector<KeyInfo>& keys, const std::string& player_id, const std::string& unit_id) {
    const auto find = [&](std::string KeyInfo::* field, const std::string& wanted) -> const KeyInfo* {
        if (wanted.empty()) return nullptr;
        const auto found = std::ranges::find(keys, wanted, field);
        return found == keys.end() ? nullptr : &*found;
    };
    if (const KeyInfo* own = find(&KeyInfo::player_id, player_id)) return own;
    return find(&KeyInfo::unit_id, unit_id);
}

}  // namespace warera

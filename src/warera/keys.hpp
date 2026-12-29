#pragma once

#include <string>
#include <vector>

// API keys live in the system keyring (KWallet, GNOME Keyring...), never in a file of ours.
// All of these may wait for the user to unlock the keyring, so call them on a Task too.
// They throw a std::runtime_error when the keyring says no.
namespace warera {

// Everything about a key except the key itself. The keyring shows these openly.
struct KeyInfo {
    std::string id;
    std::string name;       // what the user calls it
    std::string player_id;  // whose key it is, or empty
    std::string unit_id;    // the military unit of that player, or empty
};

std::vector<KeyInfo> list_keys();
void save_key(KeyInfo info, const std::string& secret);  // makes an id if there is none
std::string load_key(const std::string& id);
void forget_key(const std::string& id);

// The key that knows most about this player: their own, else one from their unit, else nullptr.
const KeyInfo* best_key(const std::vector<KeyInfo>& keys, const std::string& player_id, const std::string& unit_id);

}  // namespace warera

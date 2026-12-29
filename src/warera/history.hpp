#pragma once

#include "animation/war_history.hpp"
#include "warera/world.hpp"

namespace warera {

// Who owned what in the last `days` days before this world was pulled, from the server's public news.
// It asks for a page of news for every few days, so call it from a Task.
animation::WarHistory download_history(const World& world, double days);

}  // namespace warera

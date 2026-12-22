#pragma once

#include "tob/Build.h"

namespace tob {

// Whether the player stands Nearby (6 m) and in Proximity (4 m) of the enemy, set on the Config's flags. One rule for the
// DPS (Context.cpp) and the defences; Defence.cpp has it.
void setReach(Config& config, const ModDB& db);

} // namespace tob

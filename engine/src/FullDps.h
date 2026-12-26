#pragma once

#include "tob/Build.h"

#include <map>
#include <mutex>
#include <optional>
#include <string>

namespace tob {

// Config "medium events per second: <Medium>": the events of every Full DPS part for a part worked out again with them
// (pooledMediumEvents, FullDps.cpp).
inline constexpr const char* kMediumEventsVar = "medium events per second: ";

// Each part of a Full DPS asks for the stacks the other skills keep up (LoadContext::fullDpsNumbed), each a load and a
// calculation of its own, and they are the same for every part: worked out once while the parts are. Set by fullDps on
// each part's thread; none elsewhere.
struct NumbedPasses {
    std::mutex mutex;
    std::map<std::string, std::optional<BuildState::PublishedNumbed>> known;   // by the skill and the skill slots' count
};
inline thread_local NumbedPasses* tNumbedPasses = nullptr;

} // namespace tob

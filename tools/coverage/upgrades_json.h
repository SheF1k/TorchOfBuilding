// tob_coverage --upgrades: the changes to a build that give the most DPS together (tob/UpgradeSets.h).
// It is that search: a set whose parts all do nothing until three or more are in can be missed.
//
// One JSON object in:
//   {"build": {<a build file>},
//    "options": [{"place": "Ring 1|prefix|0",      // required: options with one place exclude each other
//                 "change": [<JSON Patch>],        // what it replaces in the build: add, replace, remove, test
//                 "lines": ["+10% damage"],        // the modifier lines it gives; without "change" they go to
//                                                  // the build's "extra_lines"
//                 "what": "damage prefix",         // the same thing in another place has the same "what"
//                 "big": false,                    // a whole item or support
//                 "group": 0}],                    // each group has its own places in what is tried together
//    "empty": {"Ring 1|prefix|0": [<JSON Patch>]},  // how to empty a place; a place not listed is left as it is
//    "rules": {"elemental_resistance": "capped",    // or "not_lower"; "erosion_resistance" the same
//              "max_life": 10,                      // the most % it may fall; "max_energy_shield", "movement_speed"
//              "max_hit": 5000},
//    "max_changes": 3,                              // 1 to 10
//    "seconds": 30}                                 // of search; then the best so far (the default)
// "change" or "lines" is required in an option. Give "lines" with "change" too: an option that does nothing alone is
// found with what wakes it by its lines. Without them mark it "big", or the search may not try it with anything.
// Two options cannot be in one set when one changes inside what the other
// changes, or when one adds or removes an array element and the other touches that array (appending with "/-" is free).
// Passive skills never seal more than all Mana or Life, unless they do now.
//
// One JSON object out:
//   {"format": 1, "version": "...", "base": {"dps": 1.0},
//    "sets": [{"dps": 2.0, "gain": 1.0, "options": [{"index": 0, "place": "...", "what": "...",
//              "alone": 0.0,          // the gain with only this one
//              "loses": 0.5,          // the share of the set's DPS lost without it
//              "for_rules": false}]}],
//    "runs": 100, "stopped": false}
// Sets are the best few of each size, most DPS first. An unknown field, or a build or option that cannot be read, is an
// error and nothing is written. "format" works as in --json (json_report.h).

#pragma once

#include "tob/GameData.h"

#include <nlohmann/json.hpp>

#include <string>

namespace coverage {

inline constexpr int kUpgradesFormat = 1;

// Throws std::runtime_error (or what the engine throws) with why the request cannot be answered.
nlohmann::ordered_json upgradeReport(const tob::GameData& data, const nlohmann::json& request, int threads,
                                     const std::string& version);
// The request read from `text`, refusing what is nested too deep to be a build.
nlohmann::json parseUpgradeRequest(const std::string& text);

} // namespace coverage

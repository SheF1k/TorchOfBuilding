// tob_coverage --json: what --build prints (with --stat inert, all and sheet), as one JSON object.
//
// "format" is kFormat. Within one format fields are only added, never renamed or removed; a change that would do either
// takes the next number.
//
// Numbers are written so that they read back as the same double. JSON has no infinity or not-a-number: those are the
// strings "inf", "-inf" and "nan".

#pragma once

#include "tob/Build.h"
#include "tob/GameData.h"

#include <nlohmann/json.hpp>

#include <set>
#include <string>

namespace coverage {

inline constexpr int kFormat = 1;

// The stats a line parses into that the calculation does not use ("NOT MODELLED").
std::set<std::string> unusedStats(const std::string& line);
// A mod's conditions, "per", tags, scope, group and effect stat, as --stat all writes them after its source.
std::string modWhen(const tob::Mod& m);

nlohmann::ordered_json buildReport(const tob::GameData& data, const nlohmann::json& build, const std::string& version);
// The report on one line; bytes that are not UTF-8 are replaced rather than thrown on.
std::string dumpReport(const nlohmann::ordered_json& report);

} // namespace coverage

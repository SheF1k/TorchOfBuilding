// tob_coverage --serve: many builds in one process, the game data loaded once.
//
// One request a line:  {"id": <any JSON value>, "build": {<a build file>}}
// One answer a line:   {"id": <the same>, "result": {<what --json prints>}}  or  {"id": <the same>, "error": "<why>"}
//
// "id" is null when the request has none or its line cannot be read. Empty lines are skipped. A line has no length
// limit but memory; arrays and objects nest at most kMaxDepth deep.

#pragma once

#include "tob/GameData.h"

#include <iosfwd>
#include <string>

namespace coverage {

// Far past any build; without it a line of brackets overflows the stack.
inline constexpr int kMaxDepth = 256;

// Answers until `in` ends, each answer flushed as it is written.
void serve(const tob::GameData& data, std::istream& in, std::ostream& out, const std::string& version);

} // namespace coverage

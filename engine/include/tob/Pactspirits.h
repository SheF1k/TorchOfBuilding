#pragma once

#include <nlohmann/json_fwd.hpp>

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace tob::pact {

struct Variant {
    const char* name;
    int medium;
    int micro;
};
inline constexpr Variant kVariants[] = {
    {"1 Micro", 0, 1}, {"2 Micro", 0, 2}, {"3 Micro", 0, 3}, {"4 Micro", 0, 4}, {"5 Micro", 0, 5},
    {"1 Medium", 1, 0}, {"1 Medium + 1 Micro", 1, 1}, {"2 Medium", 2, 0}, {"3 Medium", 3, 0}, {"1 Medium + 2 Micro", 1, 2},
};
const Variant* variantNamed(const std::string& name);

inline constexpr int kPathOrder[] = {0, 1, 6, 2, 3, 7, 4, 5, 8};
inline constexpr int kChainSteps = 10;
inline constexpr int kMajorStep = 9;
int chainStep(int node);
int activeSteps(const nlohmann::json& p);
bool majorActive(const nlohmann::json& p);
bool nodeActive(const nlohmann::json& p, int node);
bool undeterminedOff(const nlohmann::json& p, int node);
bool undeterminedActive(const nlohmann::json& p, int node);

const nlohmann::json* fateNamed(const nlohmann::json& fates, const std::string& name);
std::vector<const nlohmann::json*> branchNodes(const nlohmann::json& pact);
std::map<std::string, int> fateCounts(const nlohmann::json& page);

using Lines = std::vector<std::string>;
const Lines& defaultUndetermined();
void addLines(Lines& out, const nlohmann::json& lines);
Lines fateLines(const nlohmann::json& fates, const nlohmann::json& chosen);

using Groups = std::vector<std::pair<std::string, Lines>>;
// Resolve the whole page so that a Dual Kismet can count its partner on another host.
// With keepWritten, any existing "lines" field (including []) is authoritative.
void writeLines(nlohmann::json& page, const nlohmann::json& pacts, const nlohmann::json& fates,
                std::vector<Groups>* groups = nullptr, bool keepWritten = false);

} // namespace tob::pact

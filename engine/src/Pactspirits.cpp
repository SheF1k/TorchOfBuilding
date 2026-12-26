#include "tob/Pactspirits.h"

#include "ParserRegex.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <regex>
#include <string_view>

namespace tob::pact {

const Lines& defaultUndetermined() {
    // The empty slot grants one game stat with both lines.
    static const Lines lines{"+6% damage", "+6% Minion Damage"};
    return lines;
}

const Variant* variantNamed(const std::string& name) {
    for (const Variant& v : kVariants)
        if (name == v.name) return &v;
    return nullptr;
}

const nlohmann::json* fateNamed(const nlohmann::json& fates, const std::string& name) {
    for (const auto& f : fates)
        if (f.value("name", "") == name) return &f;
    return nullptr;
}

// The 9 branch nodes in tlidb order: 6 Micro (inner ring), then 3 Medium (mid ring).
std::vector<const nlohmann::json*> branchNodes(const nlohmann::json& pact) {
    std::vector<const nlohmann::json*> out;
    for (const char* ring : {"Inner ring", "Mid ring"})
        for (const auto& n : pact["nodes"])
            if (n.value("ring", "") == ring) out.push_back(&n);
    return out;
}

int chainStep(int node) { return static_cast<int>(std::ranges::find(kPathOrder, node) - std::begin(kPathOrder)); }
int activeSteps(const nlohmann::json& p) { return std::clamp(p.value("active", kChainSteps), 0, kChainSteps); }
bool majorActive(const nlohmann::json& p) { return kMajorStep < activeSteps(p); }

// "undetermined_off" holds 0-4 for an extra Fate slot and -1 for the empty slot's own effect.
bool undeterminedOff(const nlohmann::json& p, int node) {
    for (const auto& n : p.value("undetermined_off", nlohmann::json::array()))
        if (n.is_number_integer() && n.get<int>() == node) return true;
    return false;
}

// The Undetermined slot hangs off the major node: off with it.
bool undeterminedActive(const nlohmann::json& p, int node) { return majorActive(p) && !undeterminedOff(p, node); }

// "alone_step" is a hover variant: one step switched by itself to show just that step's DPS.
static int aloneStep(const nlohmann::json& p) { return p.value("alone_step", -1); }
bool nodeActive(const nlohmann::json& p, int node) {
    return (chainStep(node) < activeSteps(p)) != (aloneStep(p) == chainStep(node));
}

namespace {

void splitLines(Lines& out, std::string_view text, std::string_view separator) {
    for (;;) {
        const auto end = text.find(separator);
        const auto part = text.substr(0, end);
        const auto first = part.find_first_not_of(" \t\r\n\f\v");
        if (first != std::string_view::npos)
            out.emplace_back(part.substr(first, part.find_last_not_of(" \t\r\n\f\v") - first + 1));
        if (end == std::string_view::npos) break;
        text.remove_prefix(end + separator.size());
    }
}

double number(const std::string& text) {
    double value = 0;
    const char* end = text.data() + text.size();
    return std::from_chars(text.data(), end, value).ptr == end ? value : 0.0;
}

int decimalsOf(const std::string& number) {
    const auto dot = number.find('.');
    return dot == std::string::npos ? 0 : static_cast<int>(number.size() - dot - 1);
}

// Use the range's upper end if no roll was picked. Clamp as the editor's roll slider does.
std::string resolveRolls(const std::string& text, const nlohmann::json& values) {
    static const std::regex range(R"(\(\s*(-?[\d.]+)\s*(?:\xE2\x80\x93|-)\s*(-?[\d.]+)\s*\))");
    std::string out;
    std::size_t last = 0, i = 0;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), range); it != std::sregex_iterator(); ++it) {
        const std::smatch& m = *it;
        double lo = number(m[1].str()), hi = number(m[2].str());
        if (lo > hi) std::swap(lo, hi);
        double value = i < values.size() && values[i].is_number() ? std::clamp(values[i].get<double>(), lo, hi) : hi;
        const int decimals = std::max(decimalsOf(m[1].str()), decimalsOf(m[2].str()));
        // Qt rounds exact halfway rolls away from zero. At a tie, value * 2^(decimals + 1) is an odd integer.
        if (std::abs(std::fmod(std::ldexp(value, decimals + 1), 2.0)) == 1.0)
            value = std::nextafter(value, std::copysign(std::numeric_limits<double>::infinity(), value));
        out.append(text, last, m.position() - last);
        out += std::format("{:.{}f}", value == 0.0 ? 0.0 : value, decimals);
        last = m.position() + m.length();
        ++i;
    }
    return out + text.substr(last);
}

// Star Trail boosts the branch's Micro Fates including its Undetermined slots. Several copies add.
// ASSUMED: no in-game rounding (the displayed line still has at most four decimal places).
const parser::Re& microFateBoostPattern() {
    static const parser::Re re(R"(^\+?(\d+(?:\.\d+)?)% for the effects of Micro Fates in the same Pact Branch$)");
    return re;
}

std::string scaleNumbers(const std::string& line, double factor) {
    static const std::regex digits(R"(\d+(?:\.\d+)?)");
    std::string out;
    std::size_t last = 0;
    for (auto it = std::sregex_iterator(line.begin(), line.end(), digits); it != std::sregex_iterator(); ++it) {
        const std::smatch& m = *it;
        out.append(line, last, m.position() - last);
        out += std::format("{:.10g}", std::round(number(m.str()) * factor * 1e4) / 1e4);
        last = m.position() + m.length();
    }
    return out + line.substr(last);
}

void append(Lines& to, const Lines& from) { to.insert(to.end(), from.begin(), from.end()); }

} // namespace

// Some node effects come joined with "; ": one line each for the engine.
void addLines(Lines& out, const nlohmann::json& lines) {
    for (const auto& l : lines) splitLines(out, l.get_ref<const std::string&>(), "; ");
}

Lines fateLines(const nlohmann::json& fates, const nlohmann::json& chosen) {
    if (!chosen.is_object()) return {};
    const nlohmann::json* f = fateNamed(fates, chosen.value("name", ""));
    if (!f) return {};
    std::string text;
    for (const auto& l : (*f)["lines"]) {
        if (!text.empty()) text += " | ";
        text += l.get_ref<const std::string&>();
    }
    Lines out;
    splitLines(out, resolveRolls(text, chosen.value("values", nlohmann::json::array())), " | ");
    // The pairing header describes the condition. Only the pair's actual effect goes to the engine.
    std::erase_if(out, [](const std::string& l) { return l.find("of this Kismet on the same pact page") != std::string::npos; });
    return out;
}

// Every active Fate on the page (branch nodes and Undetermined slots), by name.
std::map<std::string, int> fateCounts(const nlohmann::json& page) {
    std::map<std::string, int> counts;
    for (const auto& p : page) {
        if (!p.is_object() || p.value("kind", "") != "pact") continue;
        const auto chosen = p.value("fates", nlohmann::json::object());
        // ASSUMED: a Fate on a deactivated node does not pair a Dual Kismet.
        for (int i : kPathOrder)
            if (auto f = chosen.find(std::to_string(i)); f != chosen.end() && f->is_object() && nodeActive(p, i))
                ++counts[f->value("name", "")];
        const auto openSlots = p.value("undetermined", nlohmann::json::object()).value("slots", nlohmann::json::array());
        for (std::size_t e = 0; e < openSlots.size(); ++e)
            if (openSlots[e].is_object() && undeterminedActive(p, static_cast<int>(e))) ++counts[openSlots[e].value("name", "")];
    }
    return counts;
}

void writeLines(nlohmann::json& page, const nlohmann::json& pacts, const nlohmann::json& fates,
                std::vector<Groups>* groups, bool keepWritten) {
    const auto counts = fateCounts(page);
    std::map<std::string, int> seen;
    auto active = [&](const nlohmann::json& chosen) {
        if (!chosen.is_object()) return false;
        const std::string name = chosen.value("name", "");
        const nlohmann::json* f = fateNamed(fates, name);
        // A Dual Kismet pair gives its effect once, with the second copy.
        return f && (f->value("kind", "") != "Dual Kismet" ||
                     (counts.count(name) && counts.at(name) >= 2 && ++seen[name] % 2 == 0));
    };
    if (groups) groups->clear();
    for (auto& p : page) {
        if (!p.is_object() || p.value("kind", "") != "pact" || !pacts.contains(p.value("name", ""))) {
            if (groups) groups->push_back({});
            continue;
        }
        Groups parts = {{"Major node", {}}, {"Medium nodes", {}}, {"Micro nodes", {}}, {"Undetermined slot", {}}};
        auto& major = parts[0].second;
        auto& medium = parts[1].second;
        auto& micro = parts[2].second;
        auto& undLines = parts[3].second;
        const auto& pact = pacts[p.value("name", "")];
        const std::string level = std::to_string(std::clamp(p.value("level", 6), 1, 6));
        if (majorActive(p) != (aloneStep(p) == kMajorStep)) addLines(major, pact["levels"].value(level, nlohmann::json::array()));
        const auto nodes = branchNodes(pact);
        const auto chosen = p.value("fates", nlohmann::json::object());
        const auto und = p.value("undetermined", nlohmann::json::object());
        const bool undetermined = majorActive(p) && variantNamed(und.value("variant", "")) != nullptr;
        const auto openSlots = und.value("slots", nlohmann::json::array());
        std::vector<nlohmann::json> branchFates;
        for (std::size_t i = 0; i < nodes.size(); ++i)
            if (auto f = chosen.find(std::to_string(i)); f != chosen.end() && nodeActive(p, static_cast<int>(i))) branchFates.push_back(*f);
        if (undetermined)
            for (std::size_t e = 0; e < openSlots.size(); ++e)
                if (openSlots[e].is_object() && undeterminedActive(p, static_cast<int>(e))) branchFates.push_back(openSlots[e]);
        double microBoost = 0.0;
        for (const auto& f : branchFates)
            for (const auto& l : fateLines(fates, f))
                if (std::smatch m; parser::rxMatch(l, m, microFateBoostPattern())) microBoost += number(m[1].str());
        auto addFate = [&](const nlohmann::json& f, Lines& to) {
            if (!active(f)) return;
            const auto* fate = fateNamed(fates, f.value("name", ""));
            const bool isMicro = fate && fate->value("slot", "") == "micro";
            for (const auto& l : fateLines(fates, f)) {
                if (parser::rxMatch(l, microFateBoostPattern())) continue;
                to.push_back(isMicro && microBoost > 0.0 ? scaleNumbers(l, 1.0 + microBoost / 100.0) : l);
            }
        };
        Lines lines = major;
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (!nodeActive(p, static_cast<int>(i))) continue;
            Lines nodeLines;
            if (auto f = chosen.find(std::to_string(i)); f != chosen.end()) addFate(*f, nodeLines);
            else addLines(nodeLines, (*nodes[i])["lines"]);
            if (groups) append(i >= 6 ? medium : micro, nodeLines);
            append(lines, nodeLines);
        }
        if (majorActive(p)) {
            if (!undetermined) {
                if (undeterminedActive(p, -1)) undLines = defaultUndetermined();
            } else {
                for (std::size_t e = 0; e < openSlots.size(); ++e)
                    if (openSlots[e].is_object() && undeterminedActive(p, static_cast<int>(e))) addFate(openSlots[e], undLines);
            }
        }
        // Engine order: major, branch in tlidb order, then the Undetermined slot.
        append(lines, undLines);
        if (!keepWritten || !p.contains("lines")) p["lines"] = std::move(lines);
        if (groups) groups->push_back(std::move(parts));
    }
}

} // namespace tob::pact

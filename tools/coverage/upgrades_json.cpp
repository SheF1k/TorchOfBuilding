#include "upgrades_json.h"

#include "tob/Build.h"
#include "tob/Defence.h"
#include "tob/UpgradeSets.h"
#include "tob/Upgrades.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <map>
#include <optional>
#include <stdexcept>

using nlohmann::json;
using Json = nlohmann::ordered_json;

namespace coverage {
namespace {

// Far past any build; without it a file of brackets overflows the stack.
constexpr int kDepth = 256;

[[noreturn]] void fail(const std::string& why) { throw std::runtime_error(why); }

void onlyFields(const json& object, const std::string& where, std::initializer_list<const char*> known) {
    if (!object.is_object()) fail(where + " must be an object");
    for (const auto& [key, value] : object.items())
        if (std::ranges::find(known, key) == known.end()) fail("unknown field \"" + key + "\" in " + where);
}

// A JSON Patch path an option writes to. `shifts`: it adds or removes an array element, so the others move.
struct Touch {
    std::vector<std::string> path;
    bool shifts = false;
};

struct Option {
    tob::UpgradeOption search;
    json patch = json::array();
    std::vector<std::string> append;   // lines for "extra_lines", when there is no "change"
    std::vector<Touch> touches;
};

std::vector<std::string> segments(const std::string& pointer) {
    std::vector<std::string> out;
    for (std::size_t from = 0; from < pointer.size();) {
        const std::size_t to = std::min(pointer.find('/', from + 1), pointer.size());
        out.push_back(pointer.substr(from + 1, to - from - 1));
        from = to;
    }
    return out;
}

std::vector<Touch> touchesOf(const json& patch, const std::string& where) {
    if (!patch.is_array()) fail(where + " must be a JSON Patch array");
    std::vector<Touch> out;
    for (const json& op : patch) {
        onlyFields(op, where, {"op", "path", "value"});
        const std::string kind = op.at("op").get<std::string>();
        if (kind != "add" && kind != "replace" && kind != "remove" && kind != "test")
            fail(where + ": op must be add, replace, remove or test");
        const std::string path = op.at("path").get<std::string>();
        if (path.empty() || path.front() != '/') fail(where + ": path must start with /");
        if (kind == "test") continue;
        Touch t{segments(path), false};
        if (kind == "add" && !t.path.empty() && t.path.back() == "-") continue;   // appending moves nothing
        const std::string& last = t.path.back();
        t.shifts = kind != "replace" && !last.empty() && last.find_first_not_of("0123456789") == std::string::npos;
        if (t.shifts) t.path.pop_back();   // the whole array
        out.push_back(std::move(t));
    }
    return out;
}

bool clash(const Option& a, const Option& b) {
    for (const Touch& x : a.touches)
        for (const Touch& y : b.touches) {
            const std::size_t n = std::min(x.path.size(), y.path.size());
            if (std::equal(x.path.begin(), x.path.begin() + static_cast<std::ptrdiff_t>(n), y.path.begin())) return true;
        }
    return false;
}

std::vector<std::string> strings(const json& value, const std::string& where) {
    if (!value.is_array() || !std::ranges::all_of(value, [](const json& v) { return v.is_string(); }))
        fail(where + " must be an array of strings");
    return value.get<std::vector<std::string>>();
}

Option readOption(const json& o, const std::string& where) {
    onlyFields(o, where, {"place", "change", "lines", "what", "big", "group"});
    Option out;
    if (!o.contains("place") || !o.at("place").is_string()) fail(where + " needs a \"place\"");
    out.search.place = o.at("place").get<std::string>();
    if (o.contains("lines")) out.search.lines = strings(o.at("lines"), where + " lines");
    if (o.contains("change")) {
        out.patch = o.at("change");
        out.touches = touchesOf(out.patch, where + " change");
    } else {
        out.append = out.search.lines;
    }
    if (out.patch.empty() && out.append.empty()) fail(where + " needs \"change\" or \"lines\"");
    out.search.what = o.contains("what") ? o.at("what").get<std::string>()
                                         : (o.contains("change") ? out.patch.dump() : o.at("lines").dump());
    if (o.contains("big")) out.search.big = o.at("big").get<bool>();
    if (o.contains("group")) out.search.group = o.at("group").get<int>();
    return out;
}

std::optional<json> apply(const json& build, const std::vector<Option>& options, const std::vector<int>& in) {
    for (std::size_t a = 0; a < in.size(); ++a)
        for (std::size_t b = a + 1; b < in.size(); ++b)
            if (clash(options[static_cast<std::size_t>(in[a])], options[static_cast<std::size_t>(in[b])])) return std::nullopt;
    json out = build;
    try {
        for (int i : in)
            if (const Option& o = options[static_cast<std::size_t>(i)]; !o.patch.empty()) out = out.patch(o.patch);
        for (int i : in)
            for (const std::string& line : options[static_cast<std::size_t>(i)].append) out["extra_lines"].push_back(line);
    } catch (const json::exception&) {
        return std::nullopt;
    }
    return out;
}

struct Rules {
    enum Resistance { Any, NotLower, Capped };
    Resistance elemental = Any, erosion = Any;
    std::optional<double> life, shield, speed;
    double maxHit = 0.0;
};

Rules readRules(const json& r) {
    onlyFields(r, "rules",
               {"elemental_resistance", "erosion_resistance", "max_life", "max_energy_shield", "movement_speed", "max_hit"});
    Rules out;
    const auto resistance = [&](const char* name, Rules::Resistance& rule) {
        if (!r.contains(name)) return;
        const std::string v = r.at(name).get<std::string>();
        if (v != "capped" && v != "not_lower") fail(std::string("rules ") + name + " must be \"capped\" or \"not_lower\"");
        rule = v == "capped" ? Rules::Capped : Rules::NotLower;
    };
    resistance("elemental_resistance", out.elemental);
    resistance("erosion_resistance", out.erosion);
    const auto number = [&](const char* name) -> std::optional<double> {
        if (!r.contains(name)) return std::nullopt;
        if (!r.at(name).is_number() || r.at(name).get<double>() < 0.0) fail(std::string("rules ") + name + " must be 0 or more");
        return r.at(name).get<double>();
    };
    out.life = number("max_life");
    out.shield = number("max_energy_shield");
    out.speed = number("movement_speed");
    out.maxHit = number("max_hit").value_or(0.0);
    return out;
}

// How far a build is above each rule, `now` the build as it is: as UpgradeRules::margins in the app.
std::vector<double> margins(const Rules& rules, const tob::Defences& now, const tob::Defences& d) {
    std::vector<double> out;
    const auto sealed = [](const tob::Defences& of) { return std::max(of.manaSealNeeded, of.lifeSealNeeded); };
    out.push_back(std::max(100.0, sealed(now)) - sealed(d));
    const auto resistance = [&](Rules::Resistance rule, const tob::Defences::Resistance& was, const tob::Defences::Resistance& is) {
        if (rule == Rules::Capped) out.push_back(is.total - is.max);
        if (rule != Rules::NotLower) return;
        out.push_back(is.total - was.effective);
        out.push_back(is.max - was.effective);
    };
    resistance(rules.elemental, now.fire, d.fire);
    resistance(rules.elemental, now.cold, d.cold);
    resistance(rules.elemental, now.lightning, d.lightning);
    resistance(rules.erosion, now.erosion, d.erosion);
    const auto pool = [&](const std::optional<double>& most, double was, double is) {
        if (most && was > 0.0) out.push_back((is / was - 1.0) * 100.0 + *most);
    };
    pool(rules.life, now.maxLife, d.maxLife);
    pool(rules.shield, now.maxEnergyShield, d.maxEnergyShield);
    if (rules.speed) out.push_back(d.movementSpeed - now.movementSpeed + *rules.speed);
    if (rules.maxHit > 0.0)   // each type by itself; no more than ten times counts
        for (const double hit : {d.physicalEhp.maxHit, d.fireEhp.maxHit, d.coldEhp.maxHit, d.lightningEhp.maxHit, d.erosionEhp.maxHit})
            out.push_back((std::min(hit / rules.maxHit, 10.0) - 1.0) * 100.0);
    return out;
}

Json number(double v) { return std::isfinite(v) ? Json(v) : Json(nullptr); }

Json setJson(const tob::UpgradeSet& set, const std::vector<Option>& options, double base) {
    Json out = {{"dps", number(set.dps)}, {"gain", number(set.dps / base - 1.0)}, {"options", Json::array()}};
    for (std::size_t k = 0; k < set.options.size(); ++k) {
        const tob::UpgradeOption& o = options[static_cast<std::size_t>(set.options[k])].search;
        out["options"].push_back({{"index", set.options[k]},
                                  {"place", o.place},
                                  {"what", o.what},
                                  {"alone", number(set.alone[k] / base - 1.0)},
                                  {"loses", number(1.0 - set.without[k] / set.dps)},
                                  {"for_rules", static_cast<bool>(set.forRules[k])}});
    }
    return out;
}

} // namespace

json parseUpgradeRequest(const std::string& text) {
    return json::parse(text, [](int depth, json::parse_event_t, json&) {
        if (depth > kDepth) fail("nested too deep");
        return true;
    });
}

Json upgradeReport(const tob::GameData& data, const json& request, int threads, const std::string& version) {
    onlyFields(request, "the request", {"build", "options", "empty", "rules", "max_changes", "seconds"});
    if (!request.contains("build") || !request.at("build").is_object()) fail("\"build\" must be a build object");
    if (!request.contains("options") || !request.at("options").is_array()) fail("\"options\" must be an array");
    const json& build = request.at("build");

    std::vector<Option> options;
    for (const json& o : request.at("options")) {
        const std::string where = "option " + std::to_string(options.size());
        options.push_back(readOption(o, where));
        const Option& read = options.back();
        json alone = build;
        try {
            if (!read.patch.empty()) alone = alone.patch(read.patch);
            for (const std::string& line : read.append) alone["extra_lines"].push_back(line);
        } catch (const json::exception& e) {
            fail(where + " does not fit the build: " + e.what());
        }
    }
    std::map<std::string, json> empty;
    if (request.contains("empty")) {
        const json& places = request.at("empty");
        if (!places.is_object()) fail("\"empty\" must be an object");
        for (const auto& [place, patch] : places.items()) {
            if (std::ranges::none_of(options, [&](const Option& o) { return o.search.place == place; }))
                fail("\"empty\" has a place no option has: " + place);
            touchesOf(patch, "empty " + place);
            try {
                empty[place] = build.patch(patch);
            } catch (const json::exception& e) {
                fail("empty " + place + " does not fit the build: " + e.what());
            }
        }
    }
    const Rules rules = readRules(request.value("rules", json::object()));
    const json most = request.value("max_changes", json(3));
    if (!most.is_number_integer() || most.get<long long>() < 1 || most.get<long long>() > 10)
        fail("\"max_changes\" must be 1 to 10");
    const json seconds = request.value("seconds", json(30));
    if (!seconds.is_number() || !(seconds.get<double>() > 0.0) || seconds.get<double>() > 86400.0)
        fail("\"seconds\" must be above 0 and at most 86400");

    tob::useOneThread();
    const auto now = tob::calculateDefences(tob::loadBuild(data, build));
    if (!(tob::buildDps(data, build) > 0.0)) fail("the build has no DPS to improve");

    tob::UpgradeSearch search;
    for (const Option& o : options) search.options.push_back(o.search);
    search.with = [&](const std::vector<int>& in) { return apply(build, options, in); };
    search.without = [&](const std::string& place) -> std::optional<json> {
        const auto it = empty.find(place);
        return it == empty.end() ? build : it->second;
    };
    std::atomic<bool> stop{false};
    std::atomic<std::size_t> runs{0};
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds.get<double>());
    search.dps = [&](const json& b, const tob::UpgradeSearch::Look& look) {
        ++runs;
        const double dps = tob::buildDps(data, b, [&](const tob::Defences& d) { return look(margins(rules, now, d)); });
        if (std::chrono::steady_clock::now() >= end) stop = true;
        return dps;
    };
    search.rules = true;
    search.cancel = &stop;
    search.maxChanges = static_cast<int>(most.get<long long>());
    search.threads = threads;
    const tob::UpgradeSets found = tob::findUpgradeSets(search);

    Json out = {{"format", kUpgradesFormat}, {"version", version}, {"base", {{"dps", number(found.base)}}}, {"sets", Json::array()}};
    for (const tob::UpgradeSet& set : found.sets) out["sets"].push_back(setJson(set, options, found.base));
    out["runs"] = runs.load();
    out["stopped"] = found.stopped;
    return out;
}

} // namespace coverage

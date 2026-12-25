// tob_coverage --upgrades (tools/coverage/upgrades_json.h).
#include "build_fixtures.h"
#include "upgrades_json.h"

#include "tob/UpgradeSets.h"

using namespace tob;
using namespace buildtest;
using Catch::Approx;
using nlohmann::json;

namespace {

// attackData()'s build with Test Bolt, a ring that inflicts Frostbite and gloves that cap the elemental resistances.
json base() {
    json b = attackBuild(false, false);
    b["skills"]["main"] = "Test Bolt";
    b["skills"]["active"][0]["name"] = "Test Bolt";
    b["items"].push_back({{"slot", "Ring 1"}, {"name", "Test Ring"}, {"lines", {"Inflicts Frostbite when dealing Hit Cold Damage"}}});
    b["items"].push_back({{"slot", "Gloves"}, {"name", "Test Gloves"}, {"lines", {"+60% Elemental Resistance"}}});
    return b;
}

json option(const char* place, const char* line) { return {{"place", place}, {"lines", {line}}}; }

json patch(const char* op, const char* path, const json& value) {
    json p = json::object();
    p["op"] = op;
    p["path"] = path;
    p["value"] = value;
    return p;
}

json gloves(const char* what, const std::vector<std::string>& lines) {
    const json pair = {{"slot", "Gloves"}, {"name", what}, {"lines", lines}};
    json o = {{"place", "Gloves"}, {"what", what}, {"big", true}};
    o["change"] = json::array({patch("replace", "/items/2", pair)});
    return o;
}

json request(json options, json more = json::object()) {
    json r = {{"build", base()}, {"options", std::move(options)}};
    r.update(more);
    return r;
}

nlohmann::ordered_json answer(const json& r) { return coverage::upgradeReport(attackData(), r, 1, "1.2.3"); }

std::vector<std::string> places(const nlohmann::ordered_json& set) {
    std::vector<std::string> out;
    for (const auto& o : set.at("options")) out.push_back(o.at("place").get<std::string>());
    return out;
}

} // namespace

TEST_CASE("Coverage upgrades: the sets are those of findUpgradeSets called directly") {
    const std::vector<const char*> lines = {"+30% damage", "+20% additional damage", "+10% Attack and Cast Speed",
                                            "+100% Critical Strike Rating", "+15% additional damage"};
    json options = json::array();
    UpgradeSearch s;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string place = "place " + std::to_string(i);
        options.push_back(option(place.c_str(), lines[i]));
        s.options.push_back({place, lines[i], false, {lines[i]}});
    }
    const GameData data = attackData();
    s.with = [&](const std::vector<int>& in) -> std::optional<json> {
        json b = base();
        for (int i : in) b["extra_lines"].push_back(lines[static_cast<std::size_t>(i)]);
        return b;
    };
    s.without = [](const std::string&) -> std::optional<json> { return base(); };
    s.dps = [&](const json& b, const UpgradeSearch::Look&) { return buildDps(data, b); };
    s.maxChanges = 3;
    s.threads = 1;
    const UpgradeSets direct = findUpgradeSets(s);
    const auto got = answer(request(options));
    REQUIRE_FALSE(direct.sets.empty());
    CHECK(got.at("format") == 1);
    CHECK(got.at("base").at("dps").get<double>() == direct.base);
    CHECK(got.at("stopped") == false);
    CHECK(got.at("sets").at(0).at("dps").get<double>() == direct.sets[0].dps);
    std::vector<int> indexes;
    for (const auto& o : got.at("sets").at(0).at("options")) indexes.push_back(o.at("index").get<int>());
    CHECK(indexes == direct.sets[0].options);
}

TEST_CASE("Coverage upgrades: two changes that each do nothing alone are found together") {
    // The line counts only at Low Life, and nothing else in the build reads Low Life.
    json low = {{"place", "config"}, {"big", true}};
    low["change"] = json::array({patch("add", "/config", json{{"flags", {"low life"}}})});
    const auto got = answer(request({option("Ring 1|a", "+50% additional damage while at Low Life"), low}));
    REQUIRE_FALSE(got.at("sets").empty());
    const auto& best = got.at("sets").at(0);
    CHECK(places(best) == std::vector<std::string>{"Ring 1|a", "config"});
    CHECK(best.at("gain").get<double>() == Approx(0.5));
    for (const auto& o : best.at("options")) CHECK(o.at("alone").get<double>() == Approx(0.0).margin(1e-9));
}

TEST_CASE("Coverage upgrades: a rule throws out the best set") {
    const json options = {gloves("damage", {"+100% additional damage"}),
                          gloves("both", {"+40% additional damage", "+60% Elemental Resistance"})};
    const auto free = answer(request(options));
    CHECK(free.at("sets").at(0).at("options").at(0).at("what") == "damage");
    const auto capped = answer(request(options, {{"rules", {{"elemental_resistance", "capped"}}}}));
    REQUIRE(capped.at("sets").size() == 1);
    CHECK(capped.at("sets").at(0).at("options").at(0).at("what") == "both");
}

TEST_CASE("Coverage upgrades: changes to the same part of the build stay apart") {
    // An affix on the gloves and a whole other pair of gloves: the affix would land on the new pair.
    json affix = {{"place", "Gloves|affix"}, {"lines", {"+30% additional damage"}}};
    affix["change"] = json::array({patch("add", "/items/2/lines/-", "+30% additional damage")});
    json line = {{"place", "Gloves|line"}};
    line["change"] = json::array({patch("replace", "/items/2/lines/0", "+90% damage")});
    const json options = {gloves("damage", {"+100% additional damage"}), affix, line};
    const auto got = answer(request(options));   // named: the loop would read a dead temporary
    for (const auto& set : got.at("sets")) {
        const auto in = places(set);
        CHECK_FALSE((std::ranges::find(in, "Gloves") != in.end() && std::ranges::find(in, "Gloves|line") != in.end()));
    }
}

TEST_CASE("Coverage upgrades: a bad request is refused") {
    const json good = option("a", "+30% damage");
    const auto refused = [](const json& r) { CHECK_THROWS_AS(answer(r), std::exception); };
    refused(5);
    refused(request({good}, {{"colour", 1}}));
    refused(request({{{"place", "a"}, {"line", {"+30% damage"}}}}));
    refused(request({{{"place", "a"}}}));
    json off = {{"place", "a"}}, moved = {{"place", "a"}};
    off["change"] = json::array({patch("replace", "/items/9/name", "x")});
    moved["change"] = json::array({patch("move", "/items", "x")});
    refused(request({off}));
    refused(request({moved}));
    refused(request({good}, {{"rules", {{"mana", 1}}}}));
    refused(request({good}, {{"max_changes", 0}}));
    refused(request({good}, {{"seconds", -1}}));
    refused(request({good}, {{"empty", {{"nowhere", json::array()}}}}));
    refused({{"build", {{"items", 5}}}, {"options", {good}}});
    refused({{"build", json::object()}, {"options", {good}}});
    CHECK_THROWS_AS(coverage::parseUpgradeRequest("not json"), std::exception);
    CHECK_THROWS_AS(coverage::parseUpgradeRequest(std::string(100000, '[') + std::string(100000, ']')), std::exception);
}

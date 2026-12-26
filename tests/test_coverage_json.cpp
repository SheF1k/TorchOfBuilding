// tob_coverage --json (tools/coverage/json_report.h).
#include "build_fixtures.h"
#include "json_report.h"
#include "tob/Defence.h"

#include <limits>

using namespace tob;
using namespace buildtest;

TEST_CASE("Coverage JSON: numbers are the calculation's own, to the last bit") {
    const nlohmann::json build = youga();
    const BuildState b = loadBuild(gameData(), build);
    const SkillDpsResult r = calculateMainSkillDps(b);
    const nlohmann::json j = nlohmann::json::parse(coverage::dumpReport(coverage::buildReport(gameData(), build, "1.2.3")));
    CHECK(j.at("format") == 1);
    CHECK(j.at("version") == "1.2.3");
    CHECK(j.at("mainSkill").at("name") == b.main.name);
    CHECK(j.at("mainSkill").at("dps").get<double>() == r.dps);
    CHECK(j.at("mainSkill").at("hitDps").get<double>() == r.hitDps);
    CHECK(j.at("mainSkill").at("castsPerSecond").get<double>() == r.castsPerSecond);
    CHECK(j.at("fullDps").at("dps").get<double>() == calculateFullDps(gameData(), build, &r).dps);
    CHECK(j.at("defences").at("maxLife").get<double>() == r.defences.maxLife);
    CHECK(j.at("defences").at("ehpPool").get<double>() == r.defences.ehpPool);
    CHECK(j.at("lines").size() == b.lines.size());
}

TEST_CASE("Coverage JSON: line statuses, a player's text, and infinity") {
    nlohmann::json build = attackBuild(false, false);
    const std::string odd = "quote \" back \\ tab \t bell \x07 \xE4\xB8\xAD\xE6\x96\x87";
    const std::string source = "Gear: Gloves: " + odd;
    build["items"].push_back({{"slot", "Gloves"}, {"name", odd},
                              {"lines", {"+10% damage", "no such line", "Minions are immune to Frostbite and Freeze", "bad \xFF byte"}}});
    const GameData data = attackData();
    const std::string out = coverage::dumpReport(coverage::buildReport(data, build, "1.2.3"));
    CHECK(out.find('\n') == std::string::npos);
    const nlohmann::json j = nlohmann::json::parse(out);
    std::map<std::string, nlohmann::json> byLine;
    for (const auto& l : j.at("lines"))
        if (l.at("source") == source) byLine[l.at("line")] = l;
    REQUIRE(byLine.size() == 4);
    CHECK(byLine["+10% damage"].at("status") == "ok");
    CHECK_FALSE(byLine["+10% damage"].contains("reason"));
    CHECK(byLine["no such line"].at("status") == "unsupported");
    CHECK(byLine["no such line"].at("reason") == parseModLine("no such line").error);
    CHECK(byLine["Minions are immune to Frostbite and Freeze"].at("status") == "inert");
    CHECK(j.at("unsupported").get<int>() == 2);

    // A multiplier of 0 damage taken makes the biggest hit infinite; JSON has no number for it.
    build["items"].push_back({{"slot", "Belt"}, {"name", "Test Belt"}, {"lines", {"-100% additional damage taken"}}});
    const nlohmann::json immune = nlohmann::json::parse(coverage::dumpReport(coverage::buildReport(data, build, "1.2.3")));
    CHECK(immune.at("defences").at("ehp").at("physical").at("maxHit") == "inf");
}

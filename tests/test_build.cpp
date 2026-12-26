// Build tests: whole builds against their dummy runs and hand calculations, the character sheet, Full DPS.
// The other areas are in test_build_*.cpp, their helpers in build_fixtures.h. A new test goes in its area's file.
#include "build_fixtures.h"
#include "tob/Defence.h"

#include "../engine/src/FullDps.h"

using namespace tob;
using namespace buildtest;
using Catch::Approx;

TEST_CASE("Youga build: every line parses") {
    BuildState b = loadBuild(gameData(), youga());
    int failures = 0;
    for (const LineReport& l : b.lines) {
        if (l.ok) continue;
        UNSCOPED_INFO(l.source << ": \"" << l.line << "\" -> " << l.error);
        ++failures;
    }
    CHECK(failures == 0);
}

// Regression check. tools/verify/youga_handcalc.py (no blinking) gave 7.941T without Deep Chill's nova, which was in
// the four 60 s dummy runs (7.64-8.37T, 2026-10-22). With the nova firing only on a Frost-Sealed target the engine
// gives 8.36T, inside that range (8.31T until per-% steps counted their fractions, 2026-10-31: the boots' Aura
// Effect). 7.66T since Ailment Termination stopped counting Freeze (owner's dummy runs, 2026-11-08), still inside the
// runs. That setup no longer exists; the dummy-verified build is Lewis's below.
TEST_CASE("Youga build reproduces the verified hand calculation") {
    BuildState b = loadBuild(gameData(), youga());
    SkillDpsResult r = calculateMainSkillDps(b);
    describe(r);

    CHECK(b.main.level == 36);
    CHECK(r.castsPerSecond == Approx(5.515).epsilon(0.005));
    CHECK(r.unfiredBolts == 10);   // 3 bolts x 4 Tangles x (2 later casts + its own) = 36, held at 10; the +24% cap is at 6
    CHECK(r.hitsPerCast == Approx(1.8));
    CHECK(r.tangles == 4);
    CHECK(r.frostbiteRating == 115);
    CHECK(r.critChance == Approx(0.7641).epsilon(0.002));
    CHECK(r.dps == Approx(7.659e12).epsilon(0.005));

    // The 4 Tangles' bolts count too (owner, 2026-10-30): without Multiple Projectiles, 2 x 4 x 3 = 24, held at 10
    // (counting one cast's own bolts only would give 2 x 3 = 6).
    nlohmann::json single = youga();
    for (auto& skill : single["skills"]["active"])
        if (skill["name"] == "Homing Frost Bolt")
            for (auto& sup : skill["supports"])
                if (sup.is_object() && sup.value("name", "") == "Multiple Projectiles") sup = nullptr;
    const SkillDpsResult one = calculateMainSkillDps(loadBuild(gameData(), single));
    CHECK(one.projectiles == 2);
    CHECK(one.unfiredBolts == 10);
}

TEST_CASE("Youga 3 build: every line parses") {
    BuildState b = loadBuild(gameData(), youga3());
    int failures = 0;
    for (const LineReport& l : b.lines) {
        if (l.ok) continue;
        UNSCOPED_INFO(l.source << ": \"" << l.line << "\" -> " << l.error);
        ++failures;
    }
    CHECK(failures == 0);
}

// Two 60 s runs before Deepened Curse replaced Increased Area on Biting Cold read 6.91T and 7.10T (owner, 2026-10-25),
// and the character sheet matched crit, Frostbite Effect, cast speed and penetration. With Deepened Curse the run reads
// 7.16T, 7.46T and 7.36T (mean 7.32T), 6.83T without Precise: Superpower on Thunder Magus (x1.048; engine x1.072) and 4.60T with Thunder Magus off
// (x1.557; engine x1.556, counting Enhanced Mark), 4.78T without Aim (up 100% of the time, owner; engine x1.555) and
// 4.48T without Witch of the Night (x1.596; engine x1.635) and 2.32T with the follower dismissed (x3.08; engine x3.16).
// Against each run the engine reads 3.5-7.5% high (7.70T, 7.18T, 4.95T, 4.95T, 4.64T, 2.44T), about 5% on average with
// no one piece standing out (every shared piece is confirmed). Since curse uptime (2026-10-30): its Preparation (every
// 8 s) keeps Biting Cold up 80% of the time, so the engine reads 6.89T, about 6% under the mean;
// 6.31T (14% under) since Ailment Termination stopped counting Freeze (2026-11-08); 6.41T (12% under) since Warlock's
// Paralysis on Cursed enemies outlasts the curse by its 4 s (2026-12-05). A regression check.
TEST_CASE("Youga 3 build matches its dummy runs") {
    SkillDpsResult r = calculateMainSkillDps(loadBuild(gameData(), youga3()));
    describe(r);
    CHECK(r.castsPerSecond == Approx(4.790).epsilon(0.005));
    CHECK(r.hitsPerCast == Approx(1.8));
    CHECK(r.tangles == 4);
    CHECK(r.frostbiteRating == 120);
    CHECK(r.critChance == Approx(1.0));
    CHECK(r.dps == Approx(6.411e12).epsilon(0.005));
}

TEST_CASE("Character sheet totals match the DPS calculation and list their sources") {
    SkillDpsResult r = calculateMainSkillDps(loadBuild(gameData(), youga3()));
    auto row = [&r](const std::string& name) -> const SheetStat& {
        for (const SheetStat& s : r.sheet)
            if (s.name == name) return s;
        FAIL("no sheet row " << name);
        return r.sheet.front();
    };
    // The same numbers as the Hit breakdown: the generic and Cold Damage Bonus make its +695%, x6.82 crit, and a
    // Frostbite total above the 120 cap.
    CHECK(std::stod(row("Damage Bonus").value) + std::stod(row("Cold Damage Bonus").value) == Approx(695.0).epsilon(0.001));
    CHECK(row("Spell Critical Strike Damage").value == "682%");
    CHECK(row("Spells cast per second").value == "4.79 /s");
    CHECK(std::stod(row("Max Frostbite Rating").value) >= 120);
    // A bonus is the sum of its sources; the additional bonuses' product is the Hit's Additional damage factor.
    double sum = 0.0;
    for (const SheetSource& src : row("Damage Bonus").sources) sum += std::stod(src.value);
    CHECK(sum == Approx(std::stod(row("Damage Bonus").value)).epsilon(0.001));
    const double additional = (1.0 + std::stod(row("Additional Damage Bonus").value) / 100.0) *
                              (1.0 + std::stod(row("Additional Cold Damage").value) / 100.0);
    // The main stats' factor is on the Additional Damage Bonus row, as the game's sheet (owner, 2026-11-22).
    double expected = 1.0;
    for (const DpsFactor& f : r.factors)
        if (f.name == "Additional damage" || f.name.starts_with("Main stats")) expected *= f.value;
    CHECK(additional == Approx(expected).epsilon(0.001));
    CHECK_FALSE(row("Intelligence").sources.empty());
    // Sources in a special bucket name it and add up before multiplying, as the calculation does (the Sheet's
    // per-kind subtotals rely on it: two wands' Tangle Damage Enhancement is x1.94, not x1.5 x 1.44).
    double product = 1.0;
    std::map<std::string, double> buckets;
    bool tangle = false;
    for (const SheetSource& src : row("Additional Damage Bonus").sources) {
        const auto open = src.value.rfind(" (");
        if (open != std::string::npos) {
            buckets[src.value.substr(open)] += std::stod(src.value);
            tangle = tangle || src.value.ends_with("(tangle damage enhancement)");
        } else {
            product *= 1.0 + std::stod(src.value) / 100.0;
        }
    }
    for (const auto& [name, bucketSum] : buckets) product *= 1.0 + bucketSum / 100.0;
    CHECK(tangle);
    CHECK(product == Approx(1.0 + std::stod(row("Additional Damage Bonus").value) / 100.0).epsilon(0.001));
    // Every damage type's rows are listed when they are not 0 (owner, 2026-10-31), not only the skill's own type.
    for (const SheetStat& s : r.sheet) CHECK(s.value != "0%");
}

TEST_CASE("A spell's sheet shows its damage range, whole and by type (2026-11-11)") {
    auto rangeRow = [](const SkillDpsResult& r, const std::string& name) {
        for (const SheetStat& s : r.sheet)
            if (s.name == name) return s.value;
        return std::string("missing");
    };
    const SkillDpsResult plain = skillWith("Test Spark", {});
    const SkillDpsResult doubled = skillWith("Test Spark", {"+100% damage", "-50% additional min damage"});
    CHECK(rangeRow(plain, "Total Spell Damage") == rangeRow(plain, "Lightning Spell Damage"));
    CHECK(rangeRow(plain, "Total Spell Damage") != "missing");
    const DamageRange& a = plain.sheetRanges[index(DamageType::Lightning)];
    const DamageRange& b = doubled.sheetRanges[index(DamageType::Lightning)];
    CHECK(b.min == Approx(a.min));   // x2 increased, x0.5 to the min
    CHECK(b.max == Approx(a.max * 2.0));
    CHECK(rangeRow(plain, "Cold Spell Damage") == "missing");
}

TEST_CASE("Lewis's Youga build: every line parses") {
    BuildState b = loadBuild(gameData(), youga3Lewis());
    int failures = 0;
    for (const LineReport& l : b.lines) {
        if (l.ok) continue;
        UNSCOPED_INFO(l.source << ": \"" << l.line << "\" -> " << l.error);
        ++failures;
    }
    CHECK(failures == 0);
}

// One 63 s run of this setup read 3.47T (owner, 2026-10-25). It matched (3.49T) until Enhanced Mark from Thunder Magus'
// Target Projection reached the main skill; the engine now gives 4.06T (Biting Cold up 99%; 4.00T until Selves effect counted 6.25 steps of
// +2% Cooldown Recovery Speed, 2026-10-31), an open 17% overestimate.
TEST_CASE("Lewis's Youga build against its dummy run") {
    SkillDpsResult r = calculateMainSkillDps(loadBuild(gameData(), youga3Lewis()));
    describe(r);
    CHECK(r.frostbiteRating == 100);   // exactly 100 is Frozen
    CHECK(r.tangles == 4);
    CHECK(r.hitsPerCast == Approx(1.8));
    CHECK(r.dps == Approx(3.722e12).epsilon(0.005));   // 4.06T until Ailment Termination stopped counting Freeze (2026-11-08)
}

// Mia's Sage, second setup (True Flame Immolation with no supports, Secret Origin Unleash, Ishtar): her sheet matches
// row for row and her dummy read 3.86T; the engine gives 3.92T (35% Aura Effect, as her sheet) at 15 casts a second with the Module's Weakness
// Infiltration minion bug. Her hits were 61.3-67.2B and 594.1-648.2B. It read 3.87T until her wand's Lv. 25 Control
// Spell took level bonuses (Lv. 34; owner, 2026-11-03: gear-granted supports gain them, tested in game).
// A regression check: the DPS should not change unasked. (Her first setup, Mia_Sage.json, is no longer pinned.)
TEST_CASE("Mia's second Sage setup against its dummy run") {
    std::ifstream in(std::string(TOB_DATA_DIR) + "/builds/Mia_Sage_2.json");
    const BuildState b = loadBuild(gameData(), nlohmann::json::parse(in));
    int failures = 0;
    for (const LineReport& l : b.lines) {
        if (l.ok) continue;
        UNSCOPED_INFO(l.source << ": \"" << l.line << "\" -> " << l.error);
        ++failures;
    }
    CHECK(failures == 0);
    const SkillDpsResult r = calculateMainSkillDps(b);
    describe(r);
    CHECK(r.dps == Approx(3.920e12).epsilon(0.005));
}

// The wand's Spell Amp Advanced Sequence (alpha feedback 5, Mia): "+120% Spell Amplification Aura" reaches her boots'
// Precise Spell Amplification, so its +40% additional Spell Damage goes from x1.35 Aura Effect (+54%) to x2.55 (+102%).
// The Config tab lists what Mia's calculation reads (alpha feedback 2): her build asks for the damage cap, not for
// other skills' values.
TEST_CASE("Mia's calculation reads only her own Config names") {
    std::ifstream in(std::string(TOB_DATA_DIR) + "/builds/Mia_Sage_2.json");
    const nlohmann::json build = nlohmann::json::parse(in);
    std::set<std::string> read;
    {
        const ConfigReadLog log(read);
        calculateMainSkillDps(loadBuild(gameData(), build));
    }
    CHECK(read.contains("damage cap"));
    for (const char* other : {"ring of blades hits per blade", "terra recast interval", "icy blades hitting the dummy",
                              "beam reaps per second", "exclude Lightning"})
        CHECK_FALSE(read.contains(other));
}

TEST_CASE("Youga build without Biting Cold matches the curse-off prediction") {
    nlohmann::json build = youga();
    auto& active = build["skills"]["active"];
    for (auto it = active.begin(); it != active.end(); ++it) {
        if ((*it)["name"] == "Biting Cold") {
            active.erase(it);
            break;
        }
    }
    SkillDpsResult r = calculateMainSkillDps(loadBuild(gameData(), build));
    describe(r);
    CHECK(r.dps == Approx(3.502e12).epsilon(0.005));   // hand calculation 3.631T, plus Deep Chill's nova while Frost-Sealed,
                                                        // less Freeze in Ailment Termination's count (3.82T until 2026-11-08)
}

TEST_CASE("Extra modifier lines count like any other source") {
    nlohmann::json build = youga();
    const double before = calculateMainSkillDps(loadBuild(gameData(), build)).dps;
    build["extra_lines"] = {"+100% additional damage"};
    const BuildState b = loadBuild(gameData(), build);
    CHECK(calculateMainSkillDps(b).dps == Approx(before * 2));
    CHECK(std::any_of(b.lines.begin(), b.lines.end(), [](const LineReport& l) { return l.source == "Extra modifiers" && l.ok; }));
}

// The Upgrades tab's searches ask for a build's defences and DPS from one load, and can do without the DPS.
TEST_CASE("buildDps shows the build's finished defences, and stops when they are not wanted") {
    for (const char* name : {"Girth_Rosa", "Mia_Sage_2"}) {
        CAPTURE(name);
        std::ifstream in(std::string(TOB_DATA_DIR) + "/builds/" + name + ".json");
        REQUIRE(in);
        const nlohmann::json build = nlohmann::json::parse(in);
        const BuildState state = loadBuild(gameData(), build);
        const Defences alone = calculateMainSkillDps(state).defences;   // as the Main tab shows them
        // What makes them survive more than the lines alone say (Girth_Rosa's Tenacity Blessing stacks) is only known there.
        CHECK(alone.physicalEhp.maxHit > calculateDefences(state).physicalEhp.maxHit * 1.01);
        CHECK(buildDefences(gameData(), build).physicalEhp.maxHit == alone.physicalEhp.maxHit);
        int looks = 0;
        Defences seen;
        const auto look = [&](bool wanted) { return [&, wanted](const Defences& d) { ++looks; seen = d; return wanted; }; };
        CHECK(buildDps(gameData(), build, look(true)) == buildDps(gameData(), build));
        CHECK(looks == 1);
        CHECK(seen.maxLife == alone.maxLife);
        CHECK(seen.maxEnergyShield == alone.maxEnergyShield);
        CHECK(seen.cold.total == alone.cold.total);
        CHECK(seen.physicalEhp.maxHit == alone.physicalEhp.maxHit);
        CHECK(std::isnan(buildDps(gameData(), build, look(false))));
        CHECK(looks == 2);
    }
}

// Full DPS works its skills out side by side (FullDps.cpp): the Config tab must still see what each of them read, and as
// what, as if they had been worked out one after another; the numbers are the ones each skill has alone.
TEST_CASE("Full DPS skills worked out side by side read and give the same as one by one") {
    int several = 0;
    for (const char* name : {"Girth_Rosa", "Funkie_HammerOfAsh", "Legolas_V2", "Killer_Sage_forking", "youga_ultimate_one"}) {
        std::ifstream in(std::string(TOB_DATA_DIR) + "/builds/" + name + ".json");
        if (!in) continue;   // a build kept out of git
        CAPTURE(name);
        const nlohmann::json build = nlohmann::json::parse(in);
        std::set<std::string> read, readAlone;
        std::map<std::string, double> values, valuesAlone;
        FullDpsResult full;
        {
            const ConfigReadLog log(read, &values);
            full = calculateFullDps(gameData(), build);
        }
        CHECK(buildDps(gameData(), build) == full.dps);
        bool again = false;   // a part worked out again with what the others give (pooledMediumEvents) is not the skill's own
        {
            const ConfigReadLog log(readAlone, &valuesAlone);
            for (const FullDpsPart& p : full.parts) {
                nlohmann::json one = build;
                one["skills"]["main"] = p.skill;
                if (!p.main) one["skills"]["real_main"] = build["skills"]["main"];
                const SkillDpsResult r = calculateMainSkillDps(loadBuild(gameData(), one));
                again = again || (full.parts.size() > 1 && (r.mediumEventsShort || r.realmByTrigger));
                if (!r.mediumEventsShort && !r.realmByTrigger) CHECK(r.dps == p.result.dps);
            }
        }
        if (again) continue;
        several += full.parts.size() > 1;
        CHECK(read == readAlone);
        for (const auto& [var, value] : values) {   // by name, so a failure says which
            INFO(var);
            REQUIRE(valuesAlone.contains(var));
            CHECK(value == valuesAlone.at(var));
        }
        CHECK(values.size() == valuesAlone.size());
    }
    CHECK(several >= 1);
}

// The Numbed passes the parts share (FullDps.h): a part that finds one done by another logs what it read all the same, so the
// log does not hang on which part came first (it did on Girth_Rosa, now and then).
TEST_CASE("Shared Numbed passes: a part that finds them done reads the same as one that works them out") {
    std::ifstream in(std::string(TOB_DATA_DIR) + "/builds/Girth_Rosa.json");
    REQUIRE(in);
    const nlohmann::json build = nlohmann::json::parse(in);
    const FullDpsResult full = calculateFullDps(gameData(), build);
    REQUIRE(full.parts.size() > 1);
    auto part = [&](std::size_t i) {
        nlohmann::json one = build;
        one["skills"]["main"] = full.parts[i].skill;
        if (!full.parts[i].main) one["skills"]["real_main"] = build["skills"]["main"];
        ConfigReadLog::Reads reads;
        const ConfigReadLog log(reads);
        loadBuild(gameData(), one);
        return reads;
    };
    for (std::size_t i = 0; i < full.parts.size(); ++i) {
        CAPTURE(full.parts[i].skill);
        const ConfigReadLog::Reads alone = part(i);
        NumbedPasses passes;
        tNumbedPasses = &passes;
        for (std::size_t other = 0; other < full.parts.size(); ++other)
            if (other != i) part(other);
        const std::size_t known = passes.known.size();
        const ConfigReadLog::Reads shared = part(i);
        tNumbedPasses = nullptr;
        REQUIRE(known > 0);
        CHECK(shared.names == alone.names);
        CHECK(shared.values == alone.values);
        CHECK(shared.flags == alone.flags);
    }
}

// A build that cannot be loaded fails the whole as before: the errors of the skills on other threads come back here.
TEST_CASE("A Full DPS skill's error reaches the caller") {
    nlohmann::json b = youga();
    b["skills"]["active"][2] = {{"name", "Ice Lances"}, {"level", "not a number"}, {"full_dps", true}};
    REQUIRE_THROWS(loadBuild(gameData(), b));
    CHECK_THROWS(calculateFullDps(gameData(), b));
    CHECK_THROWS(buildDps(gameData(), b));
}

TEST_CASE("Full DPS: the main skill plus the active skills marked to be included") {
    nlohmann::json b = youga();
    const double main = calculateMainSkillDps(loadBuild(gameData(), b)).dps;
    // Nothing marked: the main skill alone (a flag on the main skill itself changes nothing).
    b["skills"]["active"][0]["full_dps"] = true;
    FullDpsResult alone = calculateFullDps(gameData(), b);
    REQUIRE(alone.parts.size() == 1);
    CHECK(alone.parts[0].main);
    CHECK(alone.dps == Approx(main));
    // Ice Lances in Blink's slot, included: worked out as if it were the main skill, and added.
    b["skills"]["active"][2] = {{"name", "Ice Lances"}, {"supports", nlohmann::json::array()}, {"full_dps", true}};
    const double mainNow = calculateMainSkillDps(loadBuild(gameData(), b)).dps;
    CHECK(mainNow == Approx(main));
    nlohmann::json asMain = b;
    asMain["skills"]["main"] = "Ice Lances";
    const double other = calculateMainSkillDps(loadBuild(gameData(), asMain)).dps;
    FullDpsResult both = calculateFullDps(gameData(), b);
    REQUIRE(both.parts.size() == 2);
    CHECK(both.parts[1].skill == "Ice Lances");
    CHECK(other > 0.0);
    CHECK_FALSE(both.parts[1].main);
    CHECK(both.parts[1].dps == Approx(other));
    CHECK(both.dps == Approx(main + other));
    CHECK(buildDps(gameData(), b) == Approx(main + other));

    // A hand-cast rotation (owner, 2026-12-04): 3 casts of the main skill, then 1 of Ice Lances. Each part's share of the
    // time is its casts x its seconds per cast over the round's; one with no rotation casts stays at its full rate.
    {
        nlohmann::json rot = b;
        rot["skills"]["active"][0]["rotation_casts"] = 3;
        rot["skills"]["active"][2]["rotation_casts"] = 1;
        const FullDpsResult r = calculateFullDps(gameData(), rot);
        REQUIRE(r.parts.size() == 2);
        const double t0 = 3.0 / both.parts[0].result.castsPerSecond, t1 = 1.0 / both.parts[1].result.castsPerSecond;
        CHECK(r.parts[0].rotationShare == Approx(t0 / (t0 + t1)));
        CHECK(r.parts[1].rotationShare == Approx(t1 / (t0 + t1)));
        CHECK(r.dps == Approx(main * t0 / (t0 + t1) + other * t1 / (t0 + t1)));
        rot["skills"]["active"][2].erase("rotation_casts");
        CHECK(calculateFullDps(gameData(), rot).dps == Approx(main + other));
    }

    // "Main Skill" lines stay with the build's main skill (owner, 2026-11-01): the included skill gets neither the
    // level nor the support, while the main skill (worked out as itself) does.
    nlohmann::json ring = {{"slot", "Ring 1"}, {"name", "Test Ring"},
                           {"lines", {"+3 Main Skill Level", "Main Skill is supported by Lv. 20 Spell Amplification"}}};
    nlohmann::json withRing = b;
    withRing["items"].push_back(ring);
    asMain["items"].push_back(ring);
    FullDpsResult ringed = calculateFullDps(gameData(), withRing);
    REQUIRE(ringed.parts.size() == 2);
    CHECK(ringed.parts[0].dps > main);
    CHECK(ringed.parts[1].dps == Approx(other));
    CHECK(calculateMainSkillDps(loadBuild(gameData(), asMain)).dps > other);   // as the real main skill it gets them
}

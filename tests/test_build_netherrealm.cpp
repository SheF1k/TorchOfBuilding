// Netherrealm maps: how the map lines are read, and what they do to a build (tob/Netherrealm.h).
#include "build_fixtures.h"

#include "tob/Netherrealm.h"

using namespace tob;
using namespace buildtest;
using Catch::Approx;
using Kind = MapLine::Kind;

TEST_CASE("Netherrealm: the owner's Singing Sand modifiers (game log, 2026-12-25)") {
    const MapLine cold = readMapLine("-30% additional Cold Damage for you");
    CHECK(cold.kind == Kind::Counted);
    CHECK(cold.lines == std::vector<std::string>{"-30% additional Cold Damage"});
    const MapLine low = readMapLine("At Low Life, you deal -9% additional damage every 3 s. Stacks up to 3 times.");
    CHECK(low.kind == Kind::Counted);
    CHECK(low.lines == std::vector<std::string>{"-27% additional damage when at Low Life"});
    // A monster's own Avoidance is up only some of the time (owner): said, never dropped.
    CHECK(readMapLine("-50% additional Mana Regeneration Speed for you").kind == Kind::Counted);
    CHECK(readMapLine("Rare monsters gain 50% Damage Avoidance Chance for 4 s when entering the Low Life status for the first time.").kind == Kind::NotCounted);
    CHECK(readMapLine("Rare monsters inflict 3 Affliction inflicted per second").lines ==
          std::vector<std::string>{"+100% additional Damage Over Time taken"});
    CHECK(readMapLine("+40% additional Drop Quantity").kind == Kind::NoEffect);
    CHECK(readMapLine("Creation Engines will appear in the stage").kind == Kind::NoEffect);
    CHECK(readMapLine("affix_class|description|1001200000").kind == Kind::Unreadable);
    CHECK(readMapLine("\xE9\xA2\x9D\xE5\xA4\x96 -30%").kind == Kind::Unreadable);   // the game in Chinese
}

TEST_CASE("Netherrealm: Compass and Probe lines") {
    CHECK(readMapLine("In Netherrealm stages, monsters take -30% additional damage").damageFactor == Approx(0.7));
    CHECK(readMapLine("Monsters in the stage +70% additional Max Life").lifeFactor == Approx(1.7));
    CHECK(readMapLine("When defeating Rare monsters, +3% additional Drop Quantity for Normal monsters and -2% additional damage "
                      "dealt by you. Stacks up to 30 time(s)").lines == std::vector<std::string>{"-60% additional damage"});
    // Another part of the map: not every monster's.
    CHECK(readMapLine("Monsters take -45% additional damage in Tartarus in Riot").kind == Kind::NotCounted);
    CHECK(readMapLine("+30% additional Max Life for monsters in the Overrealm").kind == Kind::NotCounted);
}

TEST_CASE("Netherrealm: a map's DPS, kill time and defences against the build in town") {
    const nlohmann::json build = attackBuild(false, false);
    const GameData data = attackData();
    const MapReport r = netherrealmReport(data, build, {86, {"In Netherrealm stages, monsters take -30% additional damage",
                                                              "Monsters in the stage +10% additional Max Life",
                                                              "Monsters in the stage +30% additional Max Life",
                                                              "Rare monsters inflict 3 Affliction inflicted per second",
                                                              "+40% additional Drop Quantity"}});
    REQUIRE(r.town.dps > 0.0);
    CHECK(r.town.dps == Approx(buildDps(data, build)));
    CHECK(r.map.dps == Approx(r.town.dps * 0.7));
    CHECK(r.lifeFactor == Approx(1.1 * 1.3));
    CHECK(r.killTime == Approx(1.1 * 1.3 / 0.7));
    CHECK(r.map.defences.fireEhp.dotEhp == Approx(r.town.defences.fireEhp.dotEhp / 2.0));
    CHECK(r.map.defences.fireEhp.maxHit == Approx(r.town.defences.fireEhp.maxHit));
    REQUIRE(r.rows.size() == 5);
    CHECK(r.rows[0].damage == Approx(-0.3));
    CHECK(r.rows[1].damage == Approx(0.0));
    CHECK(r.rows[3].toughness == Approx(-0.5));
    CHECK(r.rows[4].toughness == Approx(0.0));
}

TEST_CASE("Netherrealm: the map's level replaces the Config's enemy level and accuracy") {
    nlohmann::json build = attackBuild(false, false);
    build["items"].push_back({{"slot", "Chest"}, {"name", "Test Chest"}, {"lines", {"+20000 Armor", "+20000 Evasion"}}});
    build["config"]["vars"]["enemy accuracy"] = 5000;
    const nlohmann::json before = build;
    const GameData data = attackData();
    const MapReport low = netherrealmReport(data, build, {58, {}});
    const MapReport high = netherrealmReport(data, build, {90, {}});
    CHECK(low.map.defences.armorReduction > high.map.defences.armorReduction);
    CHECK(low.map.defences.evadeChance > high.map.defences.evadeChance);
    CHECK(high.map.defences.evadeChance > high.town.defences.evadeChance);
    CHECK(high.map.dps == Approx(high.town.dps));
    CHECK(build == before);
}

TEST_CASE("Netherrealm: every Compass and Probe line that names damage or Life is read or named as not counted") {
    std::ifstream file(std::string(TOB_DATA_DIR) + "/json/netherrealm.json");
    REQUIRE(file.good());
    const nlohmann::json data = nlohmann::json::parse(file);
    REQUIRE(data["timemarks"].size() == 14);
    for (const auto& plane : data["planes"])
        for (const auto& map : plane["maps"]) CHECK(map["levels"].size() == 14);
    int life = 0, taken = 0;
    for (const auto& item : data["items"])
        for (const auto& text : item["lines"]) {
            const MapLine line = readMapLine(text.get<std::string>());
            life += line.lifeFactor != 1.0;
            taken += line.damageFactor != 1.0;
            INFO(line.text);
            if (line.text.find("additional damage") != std::string::npos || line.text.find("Max Life") != std::string::npos)
                CHECK(line.kind != Kind::NoEffect);
        }
    CHECK(life > 70);
    CHECK(taken >= 15);
}

TEST_CASE("Netherrealm: DPS always meets the game's 3T per 6 frames cap, after the map's lines") {
    const GameData& data = gameData();
    std::ifstream file(std::string(TOB_DATA_DIR) + "/builds/Mia_Sage_2.json");
    nlohmann::json build = nlohmann::json::parse(file);
    const MapReport plain = netherrealmReport(data, build, {});
    CHECK(plain.town.uncappedDps == Approx(buildDps(data, build)));
    CHECK(plain.town.dps <= plain.town.uncappedDps * (1.0 + 1e-9));
    // Fifty times the damage: far over the cap, and still over it with 30% less.
    build["extra_lines"].push_back("+4900% additional damage");
    const std::string less = "In Netherrealm stages, monsters take -30% additional damage";
    const MapReport r = netherrealmReport(data, build, {86, {less}});
    INFO(r.town.uncappedDps << " -> " << r.town.dps << ", map " << r.map.uncappedDps << " -> " << r.map.dps);
    CHECK(r.town.uncappedDps > 50e12);
    CHECK(r.town.dps <= 15e12 * (1.0 + 1e-9));
    CHECK(r.map.uncappedDps == Approx(r.town.uncappedDps * 0.7));
    CHECK(r.map.dps > r.town.dps * 0.7);
    CHECK(r.map.dps <= r.town.dps * (1.0 + 1e-9));
    CHECK(r.town.cappedWindows > 0.0);
    // The build's own Config cap changes nothing here: the tab always caps.
    build["config"]["flags"].push_back("damage cap");
    CHECK(netherrealmReport(data, build, {86, {less}}).map.dps == Approx(r.map.dps));
}

TEST_CASE("Netherrealm: every pinned build keeps its defences and its uncapped DPS in town") {
    for (const char* name : {"Girth_Rosa", "Rehan2_FrostSpike"}) {
        INFO(name);
        std::ifstream file(std::string(TOB_DATA_DIR) + "/builds/" + name + ".json");
        REQUIRE(file.good());
        nlohmann::json build = nlohmann::json::parse(file);
        const MapReport r = netherrealmReport(gameData(), build, {});
        CHECK(r.town.uncappedDps == Approx(buildDps(gameData(), build)));
        CHECK(r.town.defences.ehpPool == Approx(calculateMainSkillDps(loadBuild(gameData(), build)).defences.ehpPool));
    }
}

TEST_CASE("Netherrealm: the modifiers of the owner's second and third maps (game log, 2026-12-25)") {
    auto lines = [](const char* text) { return readMapLine(text).lines; };
    using Lines = std::vector<std::string>;
    CHECK(lines("+30% Monster Fire Resistance") == Lines{"+30% Monster Fire Resistance"});
    CHECK(lines("-26% additional player Armor") == Lines{"-26% additional Armor"});
    CHECK(lines("-25% Block Chance for you for 5 s when you block") == Lines{"-25% Attack and Spell Block Chance"});
    CHECK(lines("Upon receiving damage beyond 20% Max Energy Shield recently, you have -12% additional Max Energy Shield. (Can be triggered up to 3 times.)") ==
          Lines{"-36% additional Max Energy Shield"});
    CHECK(lines("When Magic and Rare monsters deal damage to a target, they additionally increase the target's Energy Shield and Life Regain by -2% for 5 s, up to 5 stacks.") ==
          Lines{"-10% Life Regain and Energy Shield Regain"});
    // Not in the calculation: each said.
    for (const char* text : {"-35% additional damage taken for all Non-Elite enemies within 8 m of a Rare monster.",
                             "When Rare monsters hit a target, they reduce the target's Fervor Rating by 50",
                             "Upon receiving damage, Rare monsters have a 50% chance to gain +77% Attack, Cast, and Movement Speed. Interval: 0.2s.",
                             "Some wording no map has shown yet"}) {
        INFO(text);
        CHECK(readMapLine(text).kind == Kind::NotCounted);
    }
    CHECK(readMapLine("").kind == Kind::Unreadable);
}

TEST_CASE("Netherrealm: the owner's second Profound map (game log, 2026-12-25)") {
    const std::string stays = " This effect persists even when you enter the Full Life status again.";
    CHECK(readMapLine("Upon leaving the Full Life status, you deal -23% additional damage for 3 s." + stays).lines == std::vector<std::string>{"-23% additional damage when not at Full Life"});
    CHECK(readMapLine("Upon leaving the Full Life status, you take +25% additional damage for 5 s." + stays).lines == std::vector<std::string>{"+25% additional damage taken when not at Full Life"});
    CHECK(readMapLine("Upon being hit for the first time, Rare monsters additionally restore 30% Max Life within 3 s").extraLife == Approx(0.3));
    nlohmann::json build = attackBuild(false, false);
    build["extra_lines"].push_back("+20% Erosion Resistance");
    const GameData data = attackData();
    const MapReport r = netherrealmReport(data, build, {0, {"+25% Erosion Resistance Penetration for Rare monsters", "+30% additional Fire Damage for monsters"}});
    const Defences &a = r.town.defences, &b = r.map.defences;
    // 25 points off the resistance as it stands, for hits and damage over time; the resistance itself stays.
    const double left = 1.0 - a.erosion.effective / 100.0;
    CHECK(b.erosion.effective == Approx(a.erosion.effective));
    CHECK(b.erosionEhp.maxHit / a.erosionEhp.maxHit == Approx(left / (left + 0.25)));
    CHECK(b.erosionEhp.dotEhp / a.erosionEhp.dotEhp == Approx(left / (left + 0.25)));
    CHECK(b.fireEhp.maxHit / a.fireEhp.maxHit == Approx(1.0 / 1.3));
    CHECK(b.coldEhp.maxHit == Approx(a.coldEhp.maxHit));
}

TEST_CASE("Netherrealm: Low and Full Life and Mana lines go by what the build seals (owner, 2026-12-25)") {
    const GameData data = attackData();
    const std::vector<std::string> map = {
        "Upon leaving the Full Life status, you deal -23% additional damage for 3 s. This effect persists even when you enter the Full Life status again.",
        "Upon leaving the Full Life status, you take +25% additional damage for 5 s. This effect persists even when you enter the Full Life status again.",
        "At Low Life, you deal -9% additional damage every 3 s. Stacks up to 3 times.",
        "At Low Mana, you deal -10% additional damage"};
    // Each line's own damage and toughness, with the seals given.
    auto rows = [&](const std::vector<std::string>& seals) {
        nlohmann::json build = attackBuild(false, false);
        for (const std::string& s : seals) build["extra_lines"].push_back(s);
        std::vector<double> out;
        const MapReport r = netherrealmReport(data, build, {0, map});
        for (const MapReport::Row& row : r.rows) {
            CHECK(row.line.kind == Kind::Counted);
            out.push_back(std::round((row.damage + row.toughness) * 1000.0) / 1000.0);
        }
        return out;
    };
    CHECK(rows({}) == std::vector<double>{0.0, 0.0, 0.0, 0.0});                          // no Life sealed: at Full Life
    CHECK(rows({"Seals 10% Max Life"}) == std::vector<double>{-0.23, -0.2, 0.0, 0.0});   // never at Full Life
    CHECK(rows({"Seals 95% Max Life"}) == std::vector<double>{-0.23, -0.2, -0.27, 0.0});  // always at Low Life
    CHECK(rows({"Seals 95% Max Mana"}) == std::vector<double>{0.0, 0.0, 0.0, -0.1});     // always at Low Mana
}

// tob_coverage and its JSON call a line "not modelled" when no stat of it is on this list.
TEST_CASE("Netherrealm: the immunities that keep a map's ailments off count as modelled") {
    const std::pair<const char*, const char*> kLines[] = {
        {"Immune to Frostbite", "ImmuneToFrostbite"}, {"Immune to Numbed", "ImmuneToNumbed"}, {"Immune to Weaken", "ImmuneToWeaken"},
        {"Immune to Blinding", "ImmuneToBlinding"}, {"Immune to Paralysis", "ImmuneToParalysis"}, {"Immune to Paralysis and Slow", "ImmuneToParalysisAndSlow"},
        {"Immune to Slow", "ImmuneToSlow"}, {"Immune to Ignite", "ImmuneToIgnite"}, {"Immune to curse", "ImmuneToCurses"},
        {"Immune to both Blinding and Weaken", "ImmuneToBlindingAndWeaken"}, {"Immune to Elemental Ailments", "ImmuneToElementalAilments"},
        {"Immune to Ailments", "ImmuneToElementalAilments"}, {"Immune to crowd control effects", "ImmuneToCrowdControl"}};
    for (const auto& [line, stat] : kLines) {
        INFO(line);
        const ParseResult r = parseModLine(line);
        REQUIRE(r.ok);
        REQUIRE(r.mods.size() == 1);
        CHECK(r.mods[0].stat == stat);
        CHECK(isModelledStat(r.mods[0].stat));
    }
}

TEST_CASE("Netherrealm: Numbed at 10 stacks and Weakened are always up, unless the build is immune (owner, 2026-12-25)") {
    const GameData data = attackData();
    const std::vector<std::string> map = {
        "When Magic and Rare monsters are defeated, there is a 100% chance to inflict Numbed on you. Lasts for 5s. -50% additional Numbed Effect for you",
        "Gets Weakened for 8 s if you have moved more than 17 m recently"};
    CHECK(readMapLine(map[0]).lines == std::vector<std::string>{"+25% additional Lightning damage taken"});
    auto run = [&](const std::vector<std::string>& own) {
        nlohmann::json build = attackBuild(false, false);
        for (const std::string& l : own) build["extra_lines"].push_back(l);
        return netherrealmReport(data, build, {0, map});
    };
    const MapReport bare = run({});
    CHECK(bare.map.defences.lightningEhp.maxHit == Approx(bare.town.defences.lightningEhp.maxHit / 1.25));
    CHECK(bare.map.defences.fireEhp.maxHit == Approx(bare.town.defences.fireEhp.maxHit));
    CHECK(bare.rows[1].damage == Approx(-0.1));
    // Which immunity stops which: Numbed is an Elemental Ailment, Weaken crowd control.
    struct Case { const char* line; bool numbed, weakened; };
    for (const Case& c : {Case{"Immune to Numbed", false, true}, Case{"Immune to Elemental Ailments", false, true}, Case{"Immune to Weaken", true, false},
                          Case{"Immune to both Blinding and Weaken", true, false}, Case{"Immune to crowd control effects", true, false},
                          Case{"Immune to Frostbite", true, true}}) {
        INFO(c.line);
        const MapReport r = run({c.line});
        CHECK(r.rows[0].line.lines.empty() == !c.numbed);
        CHECK(r.rows[0].toughness == Approx(c.numbed ? -0.2 : 0.0).margin(1e-9));
        CHECK(r.rows[1].damage == Approx(c.weakened ? -0.1 : 0.0).margin(1e-9));
    }
}

TEST_CASE("Netherrealm: Frosted is always up while clearing, unless the build is immune (owner, 2026-12-25)") {
    const GameData data = attackData();
    auto run = [&](const std::vector<std::string>& own) {
        nlohmann::json build = attackBuild(false, false);
        for (const std::string& l : own) build["extra_lines"].push_back(l);
        return netherrealmReport(data, build, {0, {"When Magic and Rare monsters are defeated, there is a 30% chance to inflict Frosted on you. Lasts for 5s"}}).rows[0];
    };
    CHECK(run({}).damage == Approx(-0.2));
    for (const char* line : {"Immune to Frostbite", "Immune to Elemental Ailments", "Immune to Ailment", "Immune to crowd control effects",
                             "Immune to Frostbite when at Full Life"}) {
        INFO(line);
        const MapReport::Row row = run({line});
        CHECK(row.damage == Approx(0.0).margin(1e-9));
        CHECK(row.line.note == "This build is immune to it");
    }
    // Not these: Freeze is what Frosted turns into, the others are other things; a condition the build does not meet.
    for (const char* line : {"Immune to Freeze", "Immune to Ignite", "Immune to Blinding", "Minions are immune to Frostbite and Freeze",
                             "Immune to Frostbite when at Low Life"}) {
        INFO(line);
        CHECK(run({line}).damage == Approx(-0.2));
    }
}

TEST_CASE("Netherrealm: map affix wordings not met in the owner's log yet") {
    // The numbers are made up: the player's log gives the real ones.
    const std::pair<const char*, const char*> kRead[] = {
        {"-10% additional player damage", "-10% additional damage"},
        {"The player -10% additional Aura Effect", "-10% additional Aura Effect"},
        {"-10% additional Curse Effect against monsters", "-10% additional Curse Effect"},
        {"+10% additional Life Regain and Energy Shield Regain Interval for you", "+10% additional Regain Interval"},
        {"+10% additional monster damage", "+10% additional damage taken"},
        {"-10% Elemental Resistance within 2 s when you receive damage", "-10% Elemental Resistance"},
        {"-10% Erosion Resistance within 5s when you receive damage. Stacks up to 4 times.", "-40% Erosion Resistance"},
        {"Upon entering the Low Energy Shield status for the first time, the player -10% additional Max Energy Shield", "-10% additional Max Energy Shield"},
        {"When Rare monsters hit a target, they additionally increase the target's Life Regain by -2% for 5 s, up to 5 stacks", "-10% Life Regain"},
        {"When Magic and Rare monsters deal damage to a target, they additionally increase the target's Energy Shield and Life Regain Interval by +10% for 4 s", "+10% additional Regain Interval"},
        {"When Magic monsters deal damage to a target, the target additionally -10% Life Regeneration Speed for 6 s", "-10% additional Life Regeneration Speed"},
        {"+10% additional Armor for monsters", "+10% additional monster armor"},
        {"+10% additional Monster Armor", "+10% additional monster armor"},
        {"+10% additional Monster Elemental Resistance", "+10% additional monster elemental resistance"},
        {"-10% additional Armor within 5s when you receive damage.", "-10% additional Armor"},
        {"-10% additional Evasion for you for 2 s when you are hit", "-10% additional Evasion"},
        {"-10% Block Ratio for you for 5 s when you block", "-10% Block Ratio"},
        {"Rare monsters make the target take +10% additional damage for 4 s. Stacks up to 3 times.", "+30% additional damage taken"},
        {"The player takes 30% additional damage when at Low Life", "+30% additional damage taken when at Low Life"},   // the owner's fifth map
        {"The player +10% additional damage taken when at Low Mana", "+10% additional damage taken when at Low Mana"},
        {"Upon entering the Low Life status, you receive +10% additional damage for 5 s", "+10% additional damage taken when at Low Life"},
        {"Upon leaving the Full Life status, you receive +10% additional damage for 5s.", "+10% additional damage taken when not at Full Life"},
    };
    for (const auto& [given, mod] : kRead) {
        INFO(given);
        const MapLine line = readMapLine(given);
        CHECK(line.kind == Kind::Counted);
        CHECK(line.lines == std::vector<std::string>{mod});
    }
    CHECK(readMapLine("+10% additional monster Life").lifeFactor == Approx(1.1));
    CHECK(readMapLine("The stage has 2 more Rare monsters with Cold Blessing").kind == Kind::NoEffect);
    // One monster's own state, your distance or an ailment on you is not guessed at.
    for (const char* given : {"Magic and Rare monsters can fire +3 additional Projectiles", "Magic and Rare monsters reduce the target's Focus Blessing, Agility Blessing, and Tenacity Blessing by 6 stack(s) on hit."}) {
        INFO(given);
        CHECK(readMapLine(given).kind == Kind::NotCounted);
    }
}

TEST_CASE("Netherrealm: every affix of the owner's maps is read, or said not to be") {
    std::ifstream file(std::string(TOB_DATA_DIR) + "/json/map_modifiers_owner.json");
    const nlohmann::json kept = nlohmann::json::parse(file);
    CHECK(kept["modifiers"].size() >= 173);
    int counted = 0;
    for (const auto& m : kept["modifiers"]) {
        INFO(m["text"].get<std::string>());
        const MapLine line = readMapLine(m["text"]);
        CHECK(line.kind != Kind::Unreadable);
        // Only extra monsters do nothing to a build; anything else must not pass for a drop line.
        if (line.kind == Kind::NoEffect) CHECK(line.text.starts_with("The stage has "));
        if (line.kind == Kind::NotCounted) CHECK_FALSE(line.note.empty());
        counted += line.kind == Kind::Counted;
    }
    CHECK(counted >= 135);
}

TEST_CASE("Netherrealm: an affix that only slows Regain is told apart from one that changes nothing") {
    nlohmann::json build = attackBuild(false, false);
    build["extra_lines"].push_back("+10% Life Regain and Energy Shield Regain");
    const MapReport r = netherrealmReport(attackData(), build, {0, {"+29% additional Life Regain and Energy Shield Regain Interval for you",
                                                                    "At Low Life, you deal -9% additional damage every 3 s. Stacks up to 3 times."}});
    CHECK(r.town.defences.lifeRegainInterval == Approx(0.5));
    CHECK(r.map.defences.lifeRegainInterval == Approx(0.645));
    CHECK(r.map.defences.shieldRegainInterval == Approx(0.645));
    CHECK(r.rows[0].other);
    CHECK_FALSE(r.rows[1].other);
    // Nothing to slow on a build with no Regain.
    CHECK_FALSE(netherrealmReport(attackData(), attackBuild(false, false), {0, {"+29% additional Life Regain and Energy Shield Regain Interval for you"}}).rows[0].other);
}

TEST_CASE("Netherrealm: Blind costs all damage and Paralysis has you take more, each with its own immunity (owner, 2026-12-25)") {
    const GameData data = attackData();
    const std::string map = "Rare monsters will be forced to Blink near you when they are within 8m of you; +50% chance for Magic and Rare monsters to inflict Blind and Paralysis for 4 s on hit";
    auto run = [&](const std::vector<std::string>& own, const std::string& line) {
        nlohmann::json build = attackBuild(false, false);
        for (const std::string& l : own) build["extra_lines"].push_back(l);
        return netherrealmReport(data, build, {0, {line}}).rows[0];
    };
    struct Case { const char* line; double damage, toughness; };
    const double less = 1.0 / 1.15 - 1.0;
    for (const Case& c : {Case{"Immune to Ignite", -0.2, less}, Case{"Immune to Blinding", 0.0, less}, Case{"Immune to both Blinding and Weaken", 0.0, less},
                          Case{"Immune to Paralysis", -0.2, 0.0}, Case{"Immune to crowd control effects", 0.0, 0.0}}) {
        INFO(c.line);
        const MapReport::Row row = run({c.line}, map);
        CHECK(row.line.elites);
        CHECK(row.damage == Approx(c.damage).margin(1e-9));
        CHECK(row.toughness == Approx(c.toughness).margin(1e-9));
    }
    CHECK(run({}, "You will be Blinded for 8 s when you have lost 20% of Life or taken damage greater than 20% of the sum of Life and Energy Shield recently").damage == Approx(-0.2));
}

TEST_CASE("Netherrealm: Scorch, Slow and constant Paralysis are always up, unless the build is immune") {
    const GameData data = attackData();
    const std::string scorch = "When Magic and Rare monsters take damage, there is a 100% chance to inflict Scorch on you. Lasts for 5s. Interval: 0.5s";
    const std::string slow = "Rare monsters inflict a stack of Slow effect on targets within 8 m of them for 3 s every 2 s. Stacks up to 3 times.";
    const std::string paralysed = "You are constantly Paralyzed. The Paralysis Effect gains an additional effect: +50% additional Physical Damage taken";
    auto run = [&](const std::string& own, int level = 0) {
        nlohmann::json build = attackBuild(false, false);
        if (!own.empty()) build["extra_lines"].push_back(own);
        return netherrealmReport(data, build, {level, {scorch, slow, paralysed}});
    };
    const MapReport bare = run("");
    CHECK(bare.town.defences.fire.effective - bare.map.defences.fire.effective == Approx(20.0));
    CHECK(bare.town.defences.erosion.effective - bare.map.defences.erosion.effective == Approx(20.0));
    const MapReport deep = run("", 90);   // Deep Space
    CHECK(deep.town.defences.fire.effective - deep.map.defences.fire.effective == Approx(30.0));
    CHECK(bare.rows[1].damage == Approx(-0.18));
    CHECK(bare.rows[1].line.elites);
    CHECK(bare.map.defences.physicalEhp.maxHit == Approx(bare.town.defences.physicalEhp.maxHit / 1.15 / 1.5));
    // Ignite Effect received weakens Scorch, an Ignite; at -100% there is none (owner, 2026-12-25).
    for (const auto& [level, cut] : {std::pair{0, 20.0}, {90, 30.0}}) {
        const MapReport weaker = run("-40% Ignite Effect received", level);
        CHECK(weaker.town.defences.fire.effective - weaker.map.defences.fire.effective == Approx(cut * 0.6));
    }
    CHECK(run("-100% Ignite Effect received").rows[0].line.lines.empty());
    CHECK(run("-100% Ignite Effect received").rows[2].line.lines == bare.rows[2].line.lines);
    struct Case { const char* line; bool scorch, slow, paralysed; };
    for (const Case& c : {Case{"Immune to Ignite", false, true, true}, Case{"Immune to Elemental Ailments", false, true, true}, Case{"Immune to Slow", true, false, true},
                          Case{"Immune to Paralysis", true, true, false}, Case{"Immune to Paralysis and Slow", true, false, false},
                          Case{"Immune to crowd control effects", true, false, false}, Case{"Immune to Frostbite", true, true, true}}) {
        INFO(c.line);
        const MapReport r = run(c.line);
        CHECK(r.rows[0].line.lines.empty() == !c.scorch);
        CHECK(r.rows[1].line.lines.empty() == !c.slow);
        CHECK(r.rows[2].line.lines.empty() == !c.paralysed);
    }
}

TEST_CASE("Netherrealm: what follows from Blind or Paralysis counts while another affix keeps you so") {
    const std::string blinds = "Rare monsters will be forced to Blink near you when they are within 8m of you; +50% chance for Magic and Rare monsters to inflict Blind and Paralysis for 4 s on hit";
    const std::string constant = "You are constantly Paralyzed.";
    const std::string slower = "Upon being Blinded, you gain -46% additional Attack and Cast Speed", weaker = "Upon receiving Paralysis, you deal -46% additional damage";
    auto damage = [&](const std::string& line, const std::string& with, const std::string& own = "") {
        nlohmann::json build = attackBuild(false, false);
        if (!own.empty()) build["extra_lines"].push_back(own);
        return netherrealmReport(attackData(), build, {0, {line, with}}).rows[0].damage;
    };
    CHECK(damage(slower, blinds) == Approx(-0.46));
    CHECK(damage(weaker, blinds) == Approx(-0.46));
    CHECK(damage(weaker, constant) == Approx(-0.46));
    CHECK(damage(slower, constant) == Approx(0.0).margin(1e-9));
    CHECK(damage(slower, "+40% additional Drop Quantity") == Approx(0.0).margin(1e-9));
    CHECK(damage(slower, blinds, "Immune to Blinding") == Approx(0.0).margin(1e-9));
    CHECK(damage(weaker, blinds, "Immune to Blinding") == Approx(-0.46));
}

TEST_CASE("Netherrealm: monsters' crits go up from 5% and 150% (owner, 2026-12-25)") {
    const std::string line = "+5,900 Base Critical Strike Rating and +100% Critical Strike Damage for monsters";
    auto run = [&](const std::string& own) {
        nlohmann::json build = attackBuild(false, false);
        if (!own.empty()) build["extra_lines"].push_back(own);
        return netherrealmReport(attackData(), build, {0, {line}});
    };
    const MapReport r = run("");
    CHECK(r.rows[0].line.kind == Kind::Counted);
    CHECK(r.town.defences.enemyCritChance == Approx(0.05));
    CHECK(r.map.defences.enemyCritChance == Approx(0.64));
    CHECK(r.map.defences.enemyCritMultiplier == Approx(2.5));
    CHECK(r.map.defences.fireEhp.maxHit == Approx(r.town.defences.fireEhp.maxHit));   // a normal hit's
    CHECK(r.rows[0].toughness == Approx(1.025 / 1.96 - 1.0));
    CHECK(run("+100% Critical Strike Damage Mitigation").rows[0].toughness == Approx(0.0).margin(1e-9));
}

TEST_CASE("Netherrealm: monsters' Armor and resistance times more, Unlucky Evasion, Cursed Rare monsters") {
    auto run = [&](const std::string& line, const std::vector<std::string>& own = {}, const std::vector<std::string>& flags = {}) {
        nlohmann::json build = attackBuild(false, false);
        for (const std::string& l : own) build["extra_lines"].push_back(l);
        for (const std::string& f : flags) build["config"]["flags"].push_back(f);
        return netherrealmReport(attackData(), build, {0, {line}});
    };
    CHECK(run("+50% additional Armor for monsters").rows[0].damage < -0.01);
    // Fire damage only feels the elemental one.
    const GameData& data = gameData();
    std::ifstream file(std::string(TOB_DATA_DIR) + "/builds/Mia_Sage_2.json");
    const nlohmann::json mia = nlohmann::json::parse(file);
    CHECK(netherrealmReport(data, mia, {0, {"+50% additional Monster Elemental Resistance"}}).rows[0].damage < -0.01);
    CHECK(netherrealmReport(data, mia, {0, {"+50% additional Monster Erosion Resistance"}}).rows[0].damage == Approx(0.0).margin(1e-9));
    const MapReport evasion = run("When Magic and Rare monsters hit a target, they will give the target Unlucky Evasion for 8 s", {"+20000 Evasion"});
    const double chance = evasion.town.defences.evadeChance;
    REQUIRE(chance > 0.1);
    CHECK(evasion.map.defences.evadeChance == Approx(chance * chance));
    CHECK(evasion.rows[0].other);
    const std::string cursed = "-20% additional damage taken for Cursed Rare monsters";
    CHECK(readMapLine(cursed).elites);
    CHECK(run(cursed).rows[0].damage == Approx(0.0).margin(1e-9));
    CHECK(run(cursed, {}, {"cursed"}).rows[0].damage == Approx(-0.2));
}

TEST_CASE("Netherrealm: attacks from afar go by the Config's distance") {
    auto damage = [&](double metres) {
        nlohmann::json build = attackBuild(false, false);
        if (metres > 0.0) build["config"]["vars"]["metres from the dummy"] = metres;
        return netherrealmReport(attackData(), build, {0, {"Rare monsters take -90% additional damage from attacks dealt from more than 6 m away"}}).rows[0].damage;
    };
    CHECK(damage(0.0) == Approx(0.0).margin(1e-9));
    CHECK(damage(6.0) == Approx(0.0).margin(1e-9));
    CHECK(damage(8.0) == Approx(-0.9));
}

TEST_CASE("Netherrealm: Armor taken by Rare monsters' hits, and what no source gives") {
    CHECK(readMapLine("When Rare monsters hit a target, they reduce the target's Armor by -60% for 4 s").lines == std::vector<std::string>{"-60% additional Armor"});
    for (const char* text : {"When Magic and Rare monsters are defeated, there is a 100% chance to inflict Rot on you. Lasts for 5s"}) {
        INFO(text);
        CHECK(readMapLine(text).kind == Kind::NotCounted);
        CHECK(readMapLine(text).note != "The calculation does not read this wording");
    }
}

TEST_CASE("Netherrealm: Rare monsters under control effects, on a build that uses them") {
    const GameData data = attackData();
    auto damage = [&](const std::vector<std::string>& flags) {
        nlohmann::json build = attackBuild(false, false);
        for (const std::string& f : flags) build["config"]["flags"].push_back(f);
        return netherrealmReport(data, build, {0, {"-35% additional damage taken for Rare monsters affected by control effects"}}).rows[0].damage;
    };
    CHECK(damage({}) == Approx(0.0).margin(1e-9));
    CHECK(damage({"slowed"}) == Approx(-0.35));
    CHECK(damage({"frostbitten"}) == Approx(-0.35));
}

TEST_CASE("Netherrealm: which counted affixes are only Elites' doing") {
    CHECK(readMapLine("Rare monsters inflict 3 Affliction inflicted per second").elites);
    CHECK(readMapLine("+25% Erosion Resistance Penetration for Rare monsters").elites);
    CHECK_FALSE(readMapLine("+30% additional Fire Damage for monsters").elites);
    CHECK_FALSE(readMapLine("When Magic and Rare monsters are defeated, there is a 30% chance to inflict Frosted on you. Lasts for 5s").elites);
    CHECK_FALSE(readMapLine("Rare monsters gain 50% Damage Avoidance Chance for 4 s when entering the Low Life status for the first time.").elites);   // not counted
}

TEST_CASE("Netherrealm: Monster Fire Resistance lowers fire hits only, by the resistance") {
    const GameData& data = gameData();
    std::ifstream file(std::string(TOB_DATA_DIR) + "/builds/Mia_Sage_2.json");
    const nlohmann::json build = nlohmann::json::parse(file);
    const MapReport fire = netherrealmReport(data, build, {0, {"+30% Monster Fire Resistance"}});
    const MapReport erosion = netherrealmReport(data, build, {0, {"+30% Monster Erosion Resistance"}});
    CHECK(fire.rows[0].damage < -0.05);
    CHECK(erosion.rows[0].damage == Approx(0.0));
    CHECK(fire.map.uncappedDps < fire.town.uncappedDps);
}

// Deep Space's constant effects (another player's logs, shared with the owner, 2026-12-25).
namespace {
MapReport onDeepSpace(const std::vector<std::string>& map, const std::string& own = "") {
    nlohmann::json build = attackBuild(false, false);
    if (!own.empty()) build["extra_lines"].push_back(own);
    return netherrealmReport(attackData(), build, {0, map});
}
}

TEST_CASE("Netherrealm: Deep Space keeps you Blinded, Weakened, Paralysed and Slowed") {
    using Lines = std::vector<std::string>;
    CHECK(readMapLine("You are constantly Blinded").lines == Lines{"-20% additional damage"});
    CHECK(readMapLine("You are constantly Weakened. +180% additional crowd control effects received").lines == Lines{"-28% additional damage"});
    CHECK(readMapLine("You are constantly Paralyzed. +120% additional crowd control effects received").lines == Lines{"+33% additional damage taken"});
    // tlidb: 6% a stack, at most 5.
    const Lines most = {"-30% additional Attack and Cast Speed", "-30% additional Movement Speed"};
    CHECK(readMapLine("You are constantly Slowed and always has Max Slow stacks").lines == most);
    CHECK(readMapLine("You are constantly Slowed and gain 1 additional stack every 12s. The Slow Effect gains an additional effect: -3% additional Movement Speed for every stack").lines ==
          Lines{most[0], most[1], "-15% additional Movement Speed"});
    CHECK(onDeepSpace({"You are constantly Blinded"}, "Immune to Blinding").rows[0].line.lines.empty());
    CHECK(onDeepSpace({"You are constantly Slowed and always has Max Slow stacks"}, "Immune to Slow").rows[0].line.lines.empty());
}

TEST_CASE("Netherrealm: Numbed, Paralysis, Slow and Weaken Effect received make them weaker on you") {
    using Lines = std::vector<std::string>;
    const std::string slowed = "You are constantly Slowed and always has Max Slow stacks", weak = "You are constantly Weakened. +180% additional crowd control effects received",
                      paralysed = "You are constantly Paralyzed. The Paralysis Effect gains an additional effect: +50% additional Physical Damage taken",
                      numbed = "When Magic and Rare monsters are defeated, there is a 30% chance to inflict Numbed on you";
    auto lines = [](const std::string& map, const std::string& own) { return onDeepSpace({map}, own).rows[0].line.lines; };
    CHECK(lines(slowed, "-50% Slow Effect received") == Lines{"-15% additional Attack and Cast Speed", "-15% additional Movement Speed"});
    CHECK(lines(weak, "-50% Weaken Effect received") == Lines{"-14% additional damage"});
    CHECK(lines(paralysed, "-40% Paralysis Effect received") == Lines{"+9% additional damage taken", "+30% additional Physical damage taken"});
    CHECK(lines(numbed, "-50% Numbed Effect received") == Lines{"+25% additional Lightning damage taken"});
    // Every crowd control effect, added to an effect's own line (owner, 2026-12-25); Numbed is none.
    const std::string control = "Effects of Control Effects received +(1–50)%";
    CHECK(lines(slowed, control) == Lines{"-45% additional Attack and Cast Speed", "-45% additional Movement Speed"});
    CHECK(lines("You are constantly Blinded", control) == Lines{"-30% additional damage"});
    CHECK(lines(numbed, control) == readMapLine(numbed).lines);
    CHECK(lines(slowed, "-50% Weaken Effect received") == readMapLine(slowed).lines);   // each its own
    nlohmann::json both = attackBuild(false, false);
    both["extra_lines"] = {control, "-50% Slow Effect received"};
    CHECK(netherrealmReport(attackData(), both, {0, {slowed}}).rows[0].line.lines == readMapLine(slowed).lines);
    // The slate's, with both Block Chances at 50%.
    const std::string blocks = "-50% to Paralysis, Weaken, and Slow effects received while Attack and Spell Block Chance is no less than 50%";
    both["extra_lines"] = {blocks, "+50% Attack and Spell Block Chance"};
    CHECK(netherrealmReport(attackData(), both, {0, {slowed}}).rows[0].line.lines == Lines{"-15% additional Attack and Cast Speed", "-15% additional Movement Speed"});
    CHECK(lines(slowed, blocks) == readMapLine(slowed).lines);
    // Crossing the Divine Threshold.
    both["extra_lines"] = {"[Crossing the Divine Threshold] Immune to Crowd Control Effects and Curses while inside the Divine Realm"};
    CHECK_FALSE(netherrealmReport(attackData(), both, {0, {slowed}}).rows[0].line.lines.empty());
    both["config"]["flags"].push_back("inside divine realm");
    CHECK(netherrealmReport(attackData(), both, {0, {slowed}}).rows[0].line.lines.empty());
    for (const auto& [map, own] : {std::pair{slowed, "Slow"}, {weak, "Weaken"}, {paralysed, "Paralysis"}, {numbed, "Numbed"}})
        CHECK(lines(map, "-100% " + std::string(own) + " Effect received").empty());
}

TEST_CASE("Netherrealm: the same effect from two affixes counts once, the stronger") {
    const std::string physical = "You are constantly Paralyzed. The Paralysis Effect gains an additional effect: +50% additional Physical Damage taken";
    const std::string stronger = "You are constantly Paralyzed. +120% additional crowd control effects received";
    const MapReport r = onDeepSpace({physical, stronger});
    CHECK(r.map.defences.fireEhp.maxHit == Approx(r.town.defences.fireEhp.maxHit / 1.33));
    CHECK(r.map.defences.physicalEhp.maxHit == Approx(r.town.defences.physicalEhp.maxHit / 1.33 / 2.1));   // its additional effect stays, 2.2 times
    CHECK(r.rows[0].line.lines == std::vector<std::string>{"+33% additional damage taken", "+110% additional Physical damage taken"});
    CHECK(r.rows[1].line.lines.empty());
    CHECK(onDeepSpace({stronger, physical}).rows[1].line.lines == std::vector<std::string>{"+110% additional Physical damage taken"});
    CHECK(r.rows[1].line.note.ends_with("Another affix here already keeps you Paralysed"));
    // Equal ones: the first counts, in either order.
    const std::string blind = "You are constantly Blinded";
    const std::string hit = "You will be Blinded for 8 s when you have lost 20% of Life or taken damage greater than 20% of the sum of Life and Energy Shield recently";
    for (const std::vector<std::string>& map : {std::vector<std::string>{blind, hit}, std::vector<std::string>{hit, blind}}) {
        const MapReport b = onDeepSpace(map);
        CHECK(b.map.uncappedDps == Approx(b.town.uncappedDps * 0.8));
        CHECK(b.rows[1].damage == Approx(0.0).margin(1e-9));
    }
}

TEST_CASE("Netherrealm: Curses on you, by tlidb's levels") {
    using Lines = std::vector<std::string>;
    const std::string more = "You are constantly Cursed by Lv. 21 Timid and Entangled Pain and receive +80% additional Curse Effect";
    const std::string defence = "You are constantly Cursed by Lv. 21 Timid and Entangled Pain. Curses inflicted on you gain an additional effect: -20% Defense";
    CHECK(readMapLine(more).lines == Lines{"+72% additional Hit Damage taken", "+72% additional Damage Over Time taken"});
    CHECK(readMapLine(defence).lines == Lines{"+40% additional Hit Damage taken", "-20% Defense", "+40% additional Damage Over Time taken", "-20% Defense"});
    const std::string rare = "Rare monsters inflict Lv. 8 Timid and Corruption Curse on targets within 15 m", magic = "Magic monsters inflict Lv. 15 Timid and Corruption Curse on hit";
    CHECK(readMapLine(rare).lines == Lines{"+27% additional Hit Damage taken", "+27% additional Erosion Damage taken"});
    CHECK(readMapLine(rare).elites);
    CHECK_FALSE(readMapLine(magic).elites);
    const MapReport r = onDeepSpace({more, rare});
    CHECK(r.map.defences.fireEhp.maxHit == Approx(r.town.defences.fireEhp.maxHit / 1.72));       // Timid once
    CHECK(r.map.defences.fireEhp.dotEhp == Approx(r.town.defences.fireEhp.dotEhp / 1.72));
    CHECK(r.map.defences.erosionEhp.maxHit == Approx(r.town.defences.erosionEhp.maxHit / 1.72 / 1.27));
    CHECK(onDeepSpace({more}, "Immune to curse").rows[0].line.lines.empty());
    // What the Curses on you do to your damage.
    const std::string each = "Deal -17% additional damage for each Curse effect you have received";
    const std::string upon = "Upon receiving a Curse effect, you deal -12% additional damage every 2 s. Stacks up to 3 times.";
    CHECK(onDeepSpace({each, more}).rows[0].damage == Approx(-0.34));
    CHECK(onDeepSpace({each, more, rare}).rows[0].damage == Approx(-0.51));
    CHECK(onDeepSpace({upon, more}).rows[0].damage == Approx(-0.36));
    CHECK(onDeepSpace({each}).rows[0].damage == Approx(0.0).margin(1e-9));
    CHECK(onDeepSpace({each, more}, "Immune to curse").rows[0].damage == Approx(0.0).margin(1e-9));
    // The levels' numbers are the skill cards'.
    for (const auto& [name, taken] : {std::pair{"Timid", "Hit Damage"}, std::pair{"Entangled Pain", "Damage Over Time"}, std::pair{"Corruption", "Erosion Damage"},
                                      std::pair{"Vulnerability", "Physical Damage"}, std::pair{"Scorch", "Fire Damage"}, std::pair{"Biting Cold", "Cold Damage"},
                                      std::pair{"Electrocute", "Lightning Damage"}})
        for (const int level : {1, 8, 15, 20, 21, 22, 25, 40}) {
            INFO(name << " " << level);
            const nlohmann::json* card = gameData().skill(name);
            REQUIRE(card);
            std::string text;
            for (const auto& l : (*card)["levels"])
                if (l["level"] == level) text = l["text"].dump();
            const MapLine read = readMapLine(std::format("Magic monsters inflict Lv. {} {} and Timid Curse on hit", level, name));
            REQUIRE(read.lines.size() == 2);
            const std::string percent = read.lines[0].substr(1, read.lines[0].find('%'));
            CHECK(read.lines[0] == "+" + percent + " additional " + taken + " taken");
            CHECK(text.find(percent + " additional " + taken) != std::string::npos);
        }
}

TEST_CASE("Netherrealm: Deep Space monsters that take less of all damage") {
    CHECK(readMapLine("-60% additional damage taken by monsters").damageFactor == Approx(0.4));
    const MapLine elites = readMapLine("Elites take -65% additional damage upon taking damage. Lasts for 1s. Stacks up to 1 time");
    CHECK(elites.damageFactor == Approx(0.35));
    CHECK(elites.elites);
    CHECK(readMapLine("You and your Minions deal -6% additional damage when an Elite is defeated. Lasts for 20s. Stacks up to 10 times").damageFactor == Approx(0.4));
}

TEST_CASE("Netherrealm: more crowd control effects received reaches every one on you (owner, 2026-12-25)") {
    using Lines = std::vector<std::string>;
    const std::string weakened = "You are constantly Weakened. +180% additional crowd control effects received";
    const std::string paralysed = "You are constantly Paralyzed. +120% additional crowd control effects received";
    const std::string slowed = "You are constantly Slowed and gain 1 additional stack every 12s. The Slow Effect gains an additional effect: -3% additional Movement Speed for every stack";
    const std::string frosted = "When Magic and Rare monsters are defeated, there is a 30% chance to inflict Frosted on you. Lasts for 5s";
    const std::string numbed = "When Magic and Rare monsters are defeated, there is a 100% chance to inflict Numbed on you. Lasts for 5s";
    const std::string scorched = "When Magic and Rare monsters take damage, there is a 100% chance to inflict Scorch on you. Lasts for 5s. Interval: 0.5s";
    const MapReport r = onDeepSpace({paralysed, "You are constantly Blinded", slowed, frosted, numbed, scorched});
    CHECK(r.rows[0].line.lines == Lines{"+33% additional damage taken"});   // its own once
    CHECK(r.rows[1].line.lines == Lines{"-44% additional damage"});
    CHECK(r.rows[1].line.note.ends_with("Another affix here makes it 2.2 times as strong"));
    CHECK(r.rows[2].line.lines == Lines{"-66% additional Attack and Cast Speed", "-66% additional Movement Speed", "-33% additional Movement Speed"});
    CHECK(r.rows[3].line.lines[0] == "-44% additional Attack and Cast Speed");
    CHECK(r.rows[4].line.lines == readMapLine(numbed).lines);       // an ailment, not crowd control
    CHECK(r.rows[5].line.lines == readMapLine(scorched).lines);
    // Immune to Paralysis: the rest of the line stays.
    const MapReport immune = onDeepSpace({paralysed, "You are constantly Blinded"}, "Immune to Paralysis");
    CHECK(immune.rows[0].line.lines.empty());
    CHECK(immune.rows[1].damage == Approx(-0.44));
    // Both together, never more than all of it.
    const MapReport both = onDeepSpace({paralysed, weakened, slowed});
    CHECK(both.rows[0].line.lines == Lines{"+92.4% additional damage taken"});
    CHECK(both.rows[1].line.lines == Lines{"-61.6% additional damage"});
    CHECK(both.rows[2].line.lines[0] == "-100% additional Attack and Cast Speed");
    CHECK(std::isfinite(both.map.dps));
}

TEST_CASE("Netherrealm: Blessings and Fervor lost by the clock count, those lost to a monster's hit do not (owner, 2026-12-25)") {
    for (const char* text : {"You lose 4 stacks of Blessing every 2 s", "You lose 4 stacks of Tenacity Blessing every 2 s", "-58% Blessing Duration for you",
                             "-60% Tenacity Blessing Duration for you", "Every 3 stack(s) of Tenacity Blessing removes 1 stack(s) of Tenacity Blessing.",
                             "Every 3 stack(s) of Agility Blessing or Focus Blessing removes 2 stack(s) of this blessing.",
                             "Unable to gain Fervor for 1.5 s after losing it",
                             "You lose 12 Blur Rating every second"}) {
        INFO(text);
        CHECK(readMapLine(text).kind == Kind::Counted);
    }
    for (const char* text : {"Rare monsters reduce the target's Focus Blessing, Agility Blessing, and Tenacity Blessing by 3 stack(s) for 5 s on hit",
                             "Magic and Rare monsters capture 5 stack(s) of Focus Blessing, Agility Blessing, and Tenacity Blessing from the target on hit.",
                             "When Rare monsters hit a target, they reduce the target's Fervor Rating by 50"}) {
        INFO(text);
        CHECK(readMapLine(text).kind == Kind::NotCounted);
        CHECK(readMapLine(text).note == "Only when a monster hits you");
    }
    // You keep gaining Rating on a map (owner).
    CHECK(readMapLine("When having at least 70 Fervor Rating, you lose 20 Fervor Rating every second").kind == Kind::NotCounted);
    const MapReport r = onDeepSpace({"You lose 4 stacks of Blessing every 2 s"}, "Gains a stack of Focus Blessing per 2 s while standing still");
    CHECK(r.rows[0].damage == Approx(1.025 / 1.2 - 1.0));
}

TEST_CASE("Netherrealm: Rare monsters that heal once or gain Energy Shield take longer to kill (owner, 2026-12-25)") {
    const std::pair<const char*, double> kLines[] = {
        {"Upon being hit for the first time, Rare monsters additionally restore 90% Max Life within 3 s", 0.9},
        {"Upon entering the Low Life status for the first time, Rare monsters restore 35% Max Life within 2 s", 0.35},
        {"When receiving damage over 40% Max Life within 2 s, Rare monsters restore additional Life equal to 20% Max Life within 1 s. (Can only be triggered once.)", 0.2},
        {"Adds Energy Shield equal to 18% of Life to Magic and Rare monsters", 0.18}, {"Adds Energy Shield equal to 35% of Max Life to Rare monsters", 0.35},
        {"Rare monsters take -40% additional damage for every 40% Energy Shield and Life lost. Takes effect up to 1 time(s)", 0.4}};
    for (const auto& [text, extra] : kLines) {
        INFO(text);
        const MapLine line = readMapLine(text);
        CHECK(line.kind == Kind::Counted);
        CHECK(line.extraLife == Approx(extra));
        CHECK(line.elites);
    }
    // Shares of the same Life add up, on top of the monsters' own extra Life; the DPS stays.
    const MapReport r = onDeepSpace({kLines[1].first, kLines[4].first, "+15% additional monster Life"});
    CHECK(r.lifeFactor == Approx(1.7 * 1.15));
    CHECK(r.killTime == Approx(1.7 * 1.15));
    CHECK(r.map.uncappedDps == Approx(r.town.uncappedDps));
}

TEST_CASE("Netherrealm: what is left out on purpose says why (owner, 2026-12-25)") {
    const std::pair<const char*, const char*> kLines[] = {
        {"Normal and Magic monster gain 46% Damage Avoidance Chance and take +8% additional Damage Over Time", "Only Normal and Magic monsters"},
        {"-35% additional damage taken for all Non-Elite enemies within 8 m of a Rare monster.", "Only Normal and Magic monsters"},
        {"Adds Energy Shield equal to 124% of Max Life to Magic monsters", "Only Normal and Magic monsters"},
        {"Rare monsters gain 3% Damage Avoidance Chance every after taking 1 hits. (Stacks up to 15 times.)", "Up only some of the time"},
        {"Upon receiving Area Hit Damage, Rare monsters gain 30% Damage Avoidance Chance for 5 s. Cooldown: 10 s.", "Up only some of the time"},
        {"Rare monsters have a 50% chance to gain a 5-meter radius protective dome (Enemies outside the dome cannot deal Damage to those inside)", "Only while you stand outside the dome"},
        {"-50% additional damage taken for Full Life Rare monsters", "Only until your first hit"},
        {"+50% Injury Buffer for Rare monsters", "It puts your hits off for 4 s, it does not lower them"},
        {"Rare monsters' next attack cannot be evaded every after 2 s", "Up only some of the time"},
        {"When Rare monsters take damage, there is a 100% chance to inflict Maim on you. Lasts for 5s. Interval: 0.5s", "Physical Damage Over Time, more while you move; how much is not known"},
        {"When Magic and Rare monsters are defeated, there is a 100% chance to inflict Rot on you. Lasts for 5s", "Erosion Damage Over Time that bypasses Energy Shield; how much is not known"},
        {"+20% Attack, Cast, and Movement Speed for monsters", "They hit more often, not harder"}};
    for (const auto& [text, note] : kLines) {
        INFO(text);
        CHECK(readMapLine(text).kind == Kind::NotCounted);
        CHECK(readMapLine(text).note == note);
    }
}

TEST_CASE("Netherrealm: monsters' extra damage to Life or Energy Shield empties that pool faster") {
    auto run = [](const std::string& line, bool shield) {
        nlohmann::json build = attackBuild(false, false);
        if (shield) build["extra_lines"].push_back("+1000 Max Energy Shield");
        return netherrealmReport(attackData(), build, {0, {line}});
    };
    const MapReport life = run("Monsters deal +15% additional damage to Life", false);
    REQUIRE(life.town.defences.maxEnergyShield == Approx(0.0));
    CHECK(life.map.defences.fireEhp.maxHit == Approx(life.town.defences.fireEhp.maxHit / 1.15));
    CHECK(run("Monsters deal +15% additional damage to Energy Shield", false).rows[0].toughness == Approx(0.0).margin(1e-9));
    const MapReport both = run("Monsters deal +15% additional damage to Energy Shield", true);
    const Defences& d = both.town.defences;
    REQUIRE(d.maxEnergyShield > 0.0);
    CHECK(both.map.defences.ehpPool == Approx(d.ehpPool - d.maxEnergyShield + d.maxEnergyShield / 1.15));
    // By the damage the main skill deals: this one attacks.
    CHECK(run("Rare monsters deal +23% additional damage to Life for 4 s when they take Attack Damage", false).rows[0].toughness == Approx(1.0 / 1.23 - 1.0));
    CHECK(run("Rare monsters deal +23% additional damage to Energy Shield for 4 s when they take Spell Damage", true).rows[0].line.lines.empty());
}

TEST_CASE("Netherrealm: Energy Shield Charge and Mana Regeneration lines show among the changes") {
    for (const char* text : {"Player -46% additional Energy Shield Charge Speed", "When Rare monsters hit a target, they additionally increase the target's Energy Shield Charge Speed by -46% for 4 s"}) {
        INFO(text);
        const MapReport r = onDeepSpace({text}, "+1000 Max Energy Shield");
        CHECK(r.map.defences.energyShieldChargeSpeedMultiplier == Approx(0.54));
        CHECK(r.rows[0].other);
        CHECK_FALSE(onDeepSpace({text}).rows[0].other);   // no Energy Shield
    }
    CHECK(readMapLine("When Magic monsters deal damage to a target, the target additionally -23% Energy Shield Charge Speed for 5 s").kind == Kind::Counted);
    CHECK(onDeepSpace({"+58% Energy Shield Charge Interval for you"}, "+1000 Max Energy Shield").map.defences.energyShieldChargeIntervalMultiplier == Approx(1.58));
    const MapReport mana = onDeepSpace({"-50% additional Mana Regeneration Speed for you"}, "+40% Mana Regeneration Speed");
    CHECK(mana.map.defences.manaRegenSpeedMultiplier == Approx(0.7));
    CHECK(mana.rows[0].other);
}

TEST_CASE("Netherrealm: a map's Barrier lines on a build that has one (owner, 2026-12-25)") {
    const char* source = "Gains Barrier every 1s";
    CHECK(onDeepSpace({"-50% Barrier Shield for you"}).rows[0].toughness == Approx(0.0).margin(1e-9));   // no Barrier
    const MapReport half = onDeepSpace({"-50% Barrier Shield for you"}, source);
    CHECK(half.map.defences.barrierShield == Approx(half.town.defences.barrierShield / 2.0));
    CHECK(half.rows[0].toughness < -0.01);
    const MapReport rate = onDeepSpace({"-29% Barrier Absorption Rate for you"}, source);
    CHECK(rate.map.defences.barrierAbsorption == Approx(0.21));
    CHECK(rate.rows[0].other);
}

TEST_CASE("Netherrealm: shorter Damage Over Time on Rare monsters tells only where stacks are not full (owner, 2026-12-25)") {
    const std::string line = "-60% Duration for Damage Over Time effects received by Rare monsters";
    CHECK(readMapLine(line).kind == Kind::Counted);
    CHECK(onDeepSpace({line}).rows[0].damage == Approx(0.0).margin(1e-9));   // no Damage Over Time
    // Wilt: 1.5 s, up to 30 stacks. Few of them: 40% as long is 40% of the stacks.
    auto wilt = [&](const std::string& own) {
        nlohmann::json build = attackBuild(false, false);
        build["extra_lines"].push_back("+100% Wilt Chance");
        build["extra_lines"].push_back("Adds 100 - 100 Base Wilt Damage");
        if (!own.empty()) build["extra_lines"].push_back(own);
        return calculateMainSkillDps(loadBuild(attackData(), build));
    };
    const SkillDpsResult plain = wilt(""), shorter = wilt("-60% additional duration of Damage Over Time on enemies");
    REQUIRE(plain.dps > plain.hitDps);
    CHECK((shorter.dps - shorter.hitDps) == Approx((plain.dps - plain.hitDps) * 0.4));
}

TEST_CASE("Netherrealm: every line left out says why (owner, 2026-12-25)") {
    auto left = [](const char* text, const char* note) {
        INFO(text);
        CHECK(readMapLine(text).kind == Kind::NotCounted);
        CHECK(readMapLine(text).note == note);
    };
    left("In Netherrealm stages, bosses take -50% additional damage", "Only against bosses");
    left("+6.5% additional Drop Quantity for Stage Final Bosses' Hunting Rewards and +5% additional Max Life for every 1 Safari Boss defeated. Stacks up to 15 stack(s)", "Only against bosses");
    left("Rare monsters have a 30% chance to be enhanced: +200% additional Drop Quantity, and -10% additional damage taken", "Only some of the Rare monsters");
    left("-5% additional damage dealt for the player for each Dark Surge Eruption", "It builds up during the map");
    left("In Netherrealm stages, -20% additional damage taken by Vorax-infected monsters", "Only during this activity");
    left("Upon taking Damage Over Time for the first time, Rare monsters gain Life Restoration per Second equal to +20% Max Life for 4 s", "Only for builds that deal Damage Over Time");
    left("Gains 1 stack of Fright for each Manifestation of All-Evils defeated, up to 3 stack(s)", "Only during this activity");   // tlidb: a Vigil effect
    CHECK(readMapLine("In Netherrealm stages, there is a +4% chance for the battle to be skipped for a Plane Anchor").kind == Kind::NoEffect);
    CHECK(readMapLine("In Netherrealm stages, monsters take -50% additional damage").damageFactor == Approx(0.5));

    // No line of a Compass, a Probe or a known affix falls through to a note that says nothing.
    auto told = [](const nlohmann::json& node, const auto& self) -> void {
        if (node.is_string()) {
            const std::string note = readMapLine(node.get<std::string>()).note;
            INFO(node.get<std::string>());
            CHECK(note != "Depends on the monster");
            CHECK(note != "The calculation does not read this wording");
        } else if (node.is_array()) {
            for (const auto& child : node) self(child, self);
        }
    };
    auto stored = [](const char* name) {
        std::ifstream file(std::string(TOB_DATA_DIR) + "/json/" + name);
        return nlohmann::json::parse(file);
    };
    const nlohmann::json items = stored("netherrealm.json"), affixes = stored("map_modifiers_owner.json");
    for (const auto& item : items.at("items")) told(item.at("lines"), told);
    for (const auto& affix : affixes.at("modifiers")) told(affix.at("text"), told);
}

TEST_CASE("Netherrealm: Vengeful Spirit at all its stacks (tlidb: +5% additional damage taken, owner 2026-12-25)") {
    const char* text = "Inflicts a stack of Vengeful Spirit on you when an Elite is defeated, lasting 20s, up to 10 stacks";
    const MapLine line = readMapLine(text);
    CHECK(line.kind == Kind::Counted);
    CHECK(line.lines == std::vector<std::string>{"+50% additional damage taken"});
    CHECK_FALSE(line.elites);   // it stays with you against everything
    const MapReport report = netherrealmReport(attackData(), attackBuild(false, false), {0, {text}});
    CHECK(report.rows[0].damage == Approx(0.0).margin(1e-9));
    REQUIRE(report.town.defences.fireEhp.maxHit > 0.0);
    CHECK(report.map.defences.fireEhp.maxHit == Approx(report.town.defences.fireEhp.maxHit / 1.5));
}

// The smaller defence lines, read whole as written (ModParserRaw.cpp tries these with its own): what keeps ailments, spells
// and blocked damage off you, resistances and pools that follow another value, and values a line fixes. Defence.cpp reads them.
//
// Left inert: what needs an enemy defeated or a fatal hit, and the chance to be spared an
// ailment's damage only (no ailment on you is worked out).

#include "ModParserInternal.h"

#include <initializer_list>
#include <string>
#include <utility>

namespace tob::parser {

namespace {

const std::string kValue = R"(\(?(?:[\d.]+–)?([\d.]+)\)?)";
// A belt's Blending Ritual writes the core talent first: "[Resistance] +1% chance to ...".
const std::string kStart = R"(^(?:\[[^\]]+\] )?)";
const std::string kEnd = R"((?: ?\(max active divinity: \d+\))?\.?$)";

// The patterns start with "^", which kStart replaces.
// One mod whose value is the line's number, signed when the pattern starts with "([+-]?)".
Rule valueRule(const std::string& pattern, const char* stat, ModType type = ModType::Base) {
    return Rule{re(kStart + pattern.substr(1) + kEnd), [=](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                    const std::size_t at = m.size() - 1;
                    const double sign = at > 1 && m[1].str() == "-" ? -1.0 : 1.0;
                    out.push_back(make(stat, type, sign * std::stod(m[at].str())));
                    return true;
                }};
}

Rule flagRule(const std::string& pattern, std::initializer_list<const char*> stats) {
    return Rule{re(kStart + pattern.substr(1) + kEnd), [names = std::vector<std::string>(stats.begin(), stats.end())](const std::smatch&, std::vector<Mod>& out, std::string&) {
                    for (const std::string& stat : names) out.push_back(make(stat, ModType::Flag, 1.0));
                    return true;
                }};
}

// "Immune to Trauma", "Immune to Trauma Damage": shown on the Main tab. "Immune to Ignite" and the Crowd Control ones are
// in ModParser.cpp's table; a Netherrealm map reads them.
void addImmunities(std::vector<Rule>& r) {
    r.push_back(flagRule("^immune to trauma", {"ImmuneToTrauma"}));
    r.push_back(flagRule("^immune to wilt", {"ImmuneToWilt"}));
    r.push_back(flagRule("^immune to freeze", {"ImmuneToFreeze"}));
    r.push_back(flagRule("^immune to taunt", {"ImmuneToTaunt"}));
    r.push_back(flagRule("^immune to trauma damage", {"ImmuneToTraumaDamage"}));
    r.push_back(flagRule("^immune to wilt damage", {"ImmuneToWiltDamage"}));
    r.push_back(flagRule("^immune to ignite damage", {"ImmuneToIgniteDamage"}));
    r.push_back(flagRule("^immune to trauma, wilt, and ignite", {"ImmuneToTrauma", "ImmuneToWilt", "ImmuneToIgnite"}));
    r.push_back(Rule{re(kStart + "immune to freeze while having energy shield" + kEnd), [](const std::smatch&, std::vector<Mod>& out, std::string&) {
                         Mod mod = make("ImmuneToFreeze", ModType::Flag, 1.0);
                         mod.conditions.push_back({{}, false, "max energy shield", 1.0});
                         out.push_back(std::move(mod));
                         return true;
                     }});
}

// Lines that follow the Blessings, the Kismets installed or the attributes.
void addFollowingLines(std::vector<Rule>& r) {
    r.push_back(Rule{re(kStart + kValue + R"(% elemental resistance and erosion resistance for each stack of tenacity blessing\. stacks up to (\d+) time(?:s|\(s\))?)" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         for (const char* stat : {"FireResistance", "ColdResistance", "LightningResistance", "ErosionResistance"}) {
                             Mod mod = make(stat, ModType::Base, std::stod(m[1].str()));
                             mod.per = PerStat{.var = "tenacity blessing", .maxSteps = std::stod(m[2].str())};
                             out.push_back(std::move(mod));
                         }
                         return true;
                     }});
    r.push_back(Rule{re(kStart + kValue + "% life regeneration per second per stack of tenacity blessing owned" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         Mod mod = make("LifeRegenPct", ModType::Base, std::stod(m[1].str()));
                         mod.per = PerStat{.var = "tenacity blessing"};
                         out.push_back(std::move(mod));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + "-" + kValue + R"(% additional life regain interval while having at least (\d+) stack(?:s|\(s\))? of tenacity blessing)" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         Mod mod = make("LifeRegainInterval", ModType::Additional, -std::stod(m[1].str()));
                         mod.conditions.push_back({{}, false, "tenacity blessing", std::stod(m[2].str())});
                         out.push_back(std::move(mod));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + "converts " + kValue + "% of physical damage taken and " + kValue +
                        R"(% of erosion damage taken to random elemental damage for each stack of max focus blessing\. stacks up to (\d+) time(?:s|\(s\))?)" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         for (const auto& [group, at] : {std::pair{"physical>random elemental", 1}, {"erosion>random elemental", 2}}) {
                             Mod mod = make("TakenConversion", ModType::Base, std::stod(m[at].str()));
                             mod.group = group;
                             mod.per = PerStat{.var = "max focus blessing", .maxSteps = std::stod(m[3].str())};
                             out.push_back(std::move(mod));
                         }
                         return true;
                     }});
    // Great Library's other line; the count is LoadContext::pactspiritLines'.
    r.push_back(Rule{re(kStart + "reduces your damage taken by " + kValue + R"(% \(multiplies\) for every unique kismet installed)" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         Mod mod = make("IncomingDamage", ModType::Additional, -std::stod(m[1].str()));
                         mod.per = PerStat{.var = "unique kismets installed", .multiplies = true};
                         out.push_back(std::move(mod));
                         return true;
                     }});
    // Futile Tradeoff.
    r.push_back(Rule{re(kStart + "when the sum of all stats is " + kValue + " or less, -" + kValue + "% additional elemental damage taken" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         Mod mod = make("IncomingDamage", ModType::Additional, -std::stod(m[2].str()));
                         mod.damageTypes = bit(DamageType::Fire) | bit(DamageType::Cold) | bit(DamageType::Lightning);
                         mod.conditions.push_back({{}, true, "sum of all stats", std::stod(m[1].str()) + 1e-6});   // not above it
                         out.push_back(std::move(mod));
                         return true;
                     }});
}

Mod nearby(Mod mod, const std::string& flag, bool negate) {
    mod.conditions.push_back({flag, negate});
    return mod;
}

// What the enemies around you change. The Config says how far the enemy is; it is no Boss and no common enemy unless the
// Config says so (the dummy is an Elite, owner).
void addNearbyLines(std::vector<Rule>& r) {
    r.push_back(Rule{re(kStart + R"(\+?)" + kValue + "% block ratio when there is a boss nearby" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         out.push_back(nearby(make("BlockRatio", ModType::Base, std::stod(m[1].str())), "a boss is nearby", false));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + R"(\+?)" + kValue + "% chance to avoid damage,? when there are (no|common) enemies nearby" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         const bool none = m[2].str() == "no";
                         out.push_back(nearby(make("AvoidDamage", ModType::Base, std::stod(m[1].str())), none ? kNotNearby : "common enemies nearby", false));
                         return true;
                     }});
    // Well Matched. Its bonus shrinks as the enemy gets further (tlidb's Chinese page): the owner thinks whole within
    // 1 m, then slowly down to none, and is fine with it counted whole (2026-12-25), here while the enemy is in Proximity, as its
    // "+40% additional Attack Damage" line is read.
    r.push_back(Rule{re(kStart + "-" + kValue + "% additional damage taken from enemies in proximity, and this damage reduces as the distance from the enemy grows" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         out.push_back(nearby(make("IncomingDamage", ModType::Additional, -std::stod(m[1].str())), kNotInProximity, true));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + R"(\+)" + kValue + "% armor effective rate for non-physical dmg for every nearby sentry within 10 ?m" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         Mod mod = make("ArmorNonPhysicalRate", ModType::Base, std::stod(m[1].str()));
                         mod.per = PerStat{.var = "sentries"};
                         out.push_back(std::move(mod));
                         return true;
                     }});
    // Reverse-Reverse-Reverse Mirror: a monster's Agility Blessing is a player's, +2% additional damage a stack (owner, 2026-12-25; its
    // speed is not counted: how often you are hit is the Config's).
    r.push_back(Rule{re(kStart + R"(\(?-(?:[\d.]+–-)?([\d.]+)\)?% additional damage taken\. nearby enemies have (\d+) additional stack(?:s|\(s\))? of agility blessing)" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         out.push_back(make("IncomingDamage", ModType::Additional, -std::stod(m[1].str())));
                         out.push_back(nearby(make("IncomingDamage", ModType::Additional, 2.0 * std::stod(m[2].str())), kNotNearby, true));
                         return true;
                     }});
}

// What a cast gives for some seconds: "CastEffect" mods, averaged over the casts in load/CastEffects.cpp (its group's words).
void addCastEffects(std::vector<Rule>& r) {
    auto effect = [](const char* stat, ModType type, double value, const std::string& when) {
        Mod mod = make("CastEffect", type, value);
        mod.group = stat + ("|" + when);
        return mod;
    };
    r.push_back(Rule{re(kStart + "-" + kValue + R"(% additional damage taken for ([\d.]+) ?s when casting the supported skill)" + kEnd),   // Inspiring Warcry
                     [=](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         out.push_back(effect("IncomingDamage", ModType::Additional, -std::stod(m[1].str()), m[2].str() + "|holds|own"));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + R"(\+?)" + kValue + R"(% additional evasion\. it drops to 0 gradually within ([\d.]+) ?s)" + kEnd),   // All In
                     [=](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         out.push_back(effect("Evasion", ModType::Additional, std::stod(m[1].str()), m[2].str() + "|fades|own"));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + R"(\+?)" + kValue + "% life regain and shield regain while the supported skill lasts" + kEnd),   // Resurgence
                     [=](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         for (const char* stat : {"LifeRegain", "ShieldRegain"}) out.push_back(effect(stat, ModType::Base, std::stod(m[1].str()), "0|holds|own"));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + "when casting an empower skill, regenerates " + kValue + R"(% life and mana per second\. the effect gradually falls off to 0 within ([\d.]+) ?s)" + kEnd),
                     [=](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         for (const char* stat : {"LifeRegenPct", "ManaRegenPct"}) out.push_back(effect(stat, ModType::Base, std::stod(m[1].str()), m[2].str() + "|fades|empower"));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + R"(doubles life regain and shield regain for ([\d.]+) ?s when casting an empower skill or defensive skill\. interval: ?([\d.]+) ?s)" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {   // Full Load
                         Mod mod = make("RegainDoubledOnCast", ModType::Base, 1.0);
                         mod.group = m[1].str() + "|" + m[2].str();
                         out.push_back(std::move(mod));
                         return true;
                     }});
    r.push_back(flagRule("^energy shield starts to charge immediately", {"ShieldChargeOnCast"}));   // Forced Start
    r.push_back(valueRule("^when casting the supported skill, energy shield cannot be interrupted by damage for ([\\d.]+) ?s", "ShieldChargeFirmOnCast"));
    // Mouth of the Spring. tlidb's Chinese page: "while Spell Burst is charging". ASSUMED: it always is on a build that bursts.
    r.push_back(Rule{re(kStart + "-" + kValue + "% additional damage taken when spell burst charge is activated" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         Mod mod = make("IncomingDamage", ModType::Additional, -std::stod(m[1].str()));
                         mod.conditions.push_back({{}, false, "max spell burst", 1.0});
                         out.push_back(std::move(mod));
                         return true;
                     }});
    // Stoneskin (Defence.cpp setStoneskin). Its share is kept in the group: the skill's uptime scales the amount only.
    r.push_back(valueRule("^" + kValue + " damaged absorbed of damage taken", "StoneskinShield"));
    r.push_back(Rule{re(kStart + "absorbs up to absorb " + kValue + R"(% damage taken\. cannot absorb damage over time)" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         Mod mod = make("StoneskinAbsorption", ModType::Base, 1.0);
                         mod.group = m[1].str();
                         out.push_back(std::move(mod));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + "gains bulwark equal to " + kValue + R"(% of armor and reduces 100% non-true damage taken every ([\d.]+) ?s\. bulwark is refreshed when gained again)" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         Mod mod = make("BulwarkFromArmor", ModType::Base, std::stod(m[1].str()));
                         mod.group = m[2].str();
                         out.push_back(std::move(mod));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + "-" + kValue + "% additional damage taken when without deflection" + kEnd),   // Born in the Breeze
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         out.push_back(make("TakenWithoutDeflection", ModType::Additional, -std::stod(m[1].str())));
                         return true;
                     }});
}

} // namespace

void addDefenceLineRules(std::vector<Rule>& r) {
    addImmunities(r);
    addFollowingLines(r);
    addNearbyLines(r);
    addCastEffects(r);
    // Avoidance. tlidb writes "avoidElemental".
    r.push_back(valueRule(R"(^\+?)" + kValue + "% chance to avoid spell damage", "AvoidSpellDamage"));
    r.push_back(valueRule(R"(^\+?)" + kValue + "% chance to avoid ?elemental ailments", "AvoidElementalAilments"));
    r.push_back(valueRule(R"(^\+?)" + kValue + "% chance to avoid ?elemental ailments for every 1% effective erosion resistance",
                          "AvoidElementalAilmentsPerErosion"));
    r.push_back(valueRule("^has a " + kValue + "% chance to avoid blocked damage", "AvoidBlockedDamage"));
    // Evade and Block.
    r.push_back(valueRule(R"(^([+-]) ?)" + kValue + "% evade upper limit", "MaxEvade"));
    r.push_back(flagRule("^unable to evade", {"CannotEvade"}));
    r.push_back(flagRule("^cannot block attacks", {"CannotBlockAttacks"}));
    r.push_back(valueRule(R"(^\+?)" + kValue + " max deflection stacks?", "MaxDeflection"));
    r.push_back(flagRule("^gains max stacks of deflection on evade", {"DeflectionOnEvade"}));
    r.push_back(valueRule(R"(^\+?)" + kValue + "% defense from shield", "GearDefenseFor:Off Hand", ModType::Increased));
    r.push_back(Rule{re(kStart + R"(\+(\d{1,3}),(\d{3}) (evasion|armor))" + kEnd), [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         out.push_back(make(m[3].str() == "armor" ? "Armor" : "Evasion", ModType::Base, std::stod(m[1].str() + m[2].str())));
                         return true;
                     }});
    // Resistances: One For All, and a keystone's max.
    r.push_back(valueRule("^gains cold and lightning resistance equal to " + kValue + "% of fire resistance", "FireResistanceToColdLightning"));
    r.push_back(valueRule("^" + kValue + "% of the increase/decrease on max fire resistance is also applied to max cold and max lightning resistance",
                          "MaxFireResistanceToColdLightning"));
    // Pools.
    r.push_back(Rule{re(kStart + "adds " + kValue + "% of max mana as energy shield(?:, up to " + kValue + ")?" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         Mod mod = make("ManaToEnergyShield", ModType::Base, std::stod(m[1].str()));
                         if (m[2].matched) mod.group = m[2].str();   // the most this line adds
                         out.push_back(std::move(mod));
                         return true;
                     }});
    r.push_back(Rule{re(kStart + R"(\+?)" + kValue + "% additional max life, max mana,? and max energy shield" + kEnd),
                     [](const std::smatch& m, std::vector<Mod>& out, std::string&) {
                         for (const char* stat : {"MaxLife", "MaxMana", "MaxEnergyShield"})
                             out.push_back(make(stat, ModType::Additional, std::stod(m[1].str())));
                         return true;
                     }});
    r.push_back(flagRule("^your evasion and max energy shield are fixed at 0", {"EvasionFixedZero", "EnergyShieldFixedZero"}));
    r.push_back(valueRule("^your max life is set to " + kValue, "MaxLife", ModType::Override));
}

} // namespace tob::parser

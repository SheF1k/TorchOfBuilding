#pragma once

#include "GameLog.h"

#include <algorithm>
#include <string>
#include <vector>

// Price checks in the game's log (owner's checks, 2026-12-06). Pressing Search in the game's Price Check panel (Auction
// House search) writes the search the game sends:
//
//   [2026.12.06-14.08.22:430][813]TLNetGame: Display: [Game] ----Socket SendMessage STT----XchgSearchPrice----SynId = 589
//   [2026.12.06-14.08.22:430][813]TLNetGame: Display: [Game]
//   +typ3 [25]
//   +filters+1+key [24]
//   |       +2+key [4]
//   |       | +refer [2219]
//   ...
//   [2026.12.06-14.08.22:430][813]TLNetGame: Display: [Game] ----Socket SendMessage End----
//
// Each ticked row of the panel is a filter: key 4 the base's game id (refer), 16 a legendary's, 1 Item Level, 2 Energy,
// 32 Identified, 15 Corroded (1..1 YES; what the panel says, which the player can change), 41 Reflection Item (a Twin
// Reflection copy, same lines: not read), and key 5 one line of the Affix Info tab: refer "<stat>_d1_d2_mt3", the game
// stat id the line gives, one "_dN" per value, mt3 a prefix, mt4 a suffix, mt6 a legendary line ("<legendary>|<stat>..."
// in TLI Companion's table); its params' mins are the line's rolls (a Dark Gaze Scepter's six lines, checked against
// the owner's screenshot). Tiers are not sent; the roll picks them. The stat ids are named through affix_stats.json
// (scraper affix_stats.py, TLI Companion's CC0 affix tables). A base's own lines are fixed (owner), so a search with
// every row ticked holds the whole item but its Blending and TOWER lines (none seen in a search yet).
//
// A Hero Memory's search (typ3 42, the owner's Memory of Progress and its panel, 2026-12-06): key 4 its base
// (71001-71003, Origin, Discipline, Progress), then the panel's rows in order: 20 Rarity (sent with no value), 43 Trait
// Level, 42 Enhancement Level, 58 Has it been Revived, 59 Have the Base Stats been Revived (0..0 for NO), 71 Revival
// Count; its base stat as "<stat>_d1_mt31", its fixed affixes as "_mt32" and its random ones as "_mt33" (an Epic at
// Enhancement Level 20, 2026-12-06). A Divinity Slate's (typ3 87, a Goddess of
// Deception slate): key 1 its level, no shape, and each talent as its stats with the value: refer
// "11649_GetEffectScale[]*16_352214_GetEffectScale[]*16" (two stats, 16 each), no params.
namespace gamelog {

struct PriceCheck {
    std::string time;              // the log's clock (UTC): "2026.12.06-14.08.22"
    long long base = 0;            // item_ids.json "bases" id (key 4)
    long long legendary = 0;       // item_ids.json "legendaries" id (key 16)
    int category = 0;              // typ3: 25 crafted gear, 37 legendary, 42 Hero Memory, 87 Divinity Slate
    int level = 0, energy = 0;
    bool corroded = false;
    int enhancement = 0, traitLevel = 0;   // a memory's Enhancement Level (key 42) and Trait Level (key 43)
    long long skill = 0;           // a follower's Initial Skill (key 70) in a follower search
    int skillSlots = 0;            // a follower's Skill Slot Quantity (key 67)
    long long influence = 0;       // a Nether King slate's effect (key 25: 12009 Tangle on a Banishment)
    bool revived = false, baseRevived = false;   // a memory's "Has it been Revived" (58), "Base Stats been Revived" (59)
    struct Line {
        long long stat = 0;
        std::vector<long long> stats;   // a slate talent's every stat (its first is `stat`); one for other lines
        std::vector<double> values;
        long long ref = 0;         // a Blending line's core talent id ("376079584_31001100_mt35")
        std::vector<long long> bare;   // "a_b" read as stats with no value (Fallen Starlight's "101070016_487289", Immune
                                       // to Wilt), the other reading of a "<stat>_<value>" line
        int part = 0;              // 34-37 a belt's Blending line, 49 a legendary slate's last talent; 3 prefix, 4 suffix, 6 legendary line, 31 memory base stat, 32 fixed and 33 random memory affix, 0 slate
        bool operator==(const Line&) const = default;
    };
    std::vector<Line> lines;
    // The same search (the time aside): the panel searched twice.
    bool sameItem(const PriceCheck& o) const {
        return category == o.category && base == o.base && legendary == o.legendary && level == o.level && energy == o.energy &&
               corroded == o.corroded && influence == o.influence && skill == o.skill && skillSlots == o.skillSlots && enhancement == o.enhancement && traitLevel == o.traitLevel && revived == o.revived && baseRevived == o.baseRevived && lines == o.lines;
    }
    // The same item searched again with more rows ticked: every line of `earlier` is here. The panel searches on its
    // own when it opens (a memory's before Trait and Enhancement Level are ticked; Ralph's Laws' with three of its
    // lines: the owner, 2026-12-06), and the player's search follows.
    bool refines(const PriceCheck& earlier) const {
        if (category != earlier.category || base != earlier.base || legendary != earlier.legendary) return false;
        return std::all_of(earlier.lines.begin(), earlier.lines.end(),
                           [&](const Line& l) { return std::find(lines.begin(), lines.end(), l) != lines.end(); });
    }
};

enum class CheckKind { Gear, Memory, Slate, Tartarus };
CheckKind kindOf(const PriceCheck& check);

// Every price check in the log text, in order. A search still being written (no "SendMessage End" yet) is left out.
std::vector<PriceCheck> priceChecks(const std::string& text);

// A price-checked item as the gear crafter's "craft" block: `slot` is the crafter's slot for its gear type ("Main Hand",
// "Ring", ...), empty with null `craft` when it cannot be read; `notes` are what to check. `data.affixStats` names the
// lines.
Imported importPriceCheck(const PriceCheck& check, const CraftData& data);

// A price-checked Hero Memory as the Hero tab's inventory entry ({"name", "lines", "trait_level_bonus", "memory"}, no
// id); null when it cannot be read. `notes` gets what to check.
nlohmann::json importMemoryCheck(const PriceCheck& check, const CraftData& data, std::vector<std::string>& notes);

// A price-checked Tartarus skill as the Follower tab's skill entry ({"name", "supports", "tempered"}); null when it
// cannot be read. A Tartarus skill's search (typ3 174, Origin 176; the owner's, 2026-12-06): key 4 the skill's game id
// (follower_mods.json "id"), key 14 (2 on the owner's), its mods as "<stat>_d1_d2_mt30" with no values, named through
// affix_stats.json "follower". A follower's Recommendation Letter (typ3 177, 179: key 4 its game id, key 67 its Skill
// Slot Quantity, key 70 its Initial Skill, then that skill's supports) is the Follower tab's follower: {"name", "letter"
// {title, rarity, slots}, "innate" {name, supports}}: 396RNN is a letter of rarity R (2 Magic, 4 Legendary: the owner's;
// 1 Normal and 3 Rare ASSUMED) and type NN (0 Lone Wolf, 2 Witch Rat: the owner's; 1 Mammoth and 3 Lion Queen ASSUMED
// from tlidb's 396010-396013 order), a ULT letter its tlidb id (followers.json "game_id", 396500-396532). Key 67 is
// the Skill Slot Quantity (2 on the Legendary letters, 0 on the Magic one). Another letter gives only its Initial
// Skill, with a note.
nlohmann::json importTartarusCheck(const PriceCheck& check, const CraftData& data, std::vector<std::string>& notes);

// A price-checked Divinity Slate as the Slates tab's slate (kind "god", not on the board); null when it cannot be
// read. The search has no shape: an L for now, with a note. A legendary slate (Fallen Starlight, A Corner of Divinity,
// Pedigree of Gods: typ3 82, key 16 its id, its last talent on key 49) is made as the log import makes it.
nlohmann::json importSlateCheck(const PriceCheck& check, const CraftData& data, std::vector<std::string>& notes);

}  // namespace gamelog

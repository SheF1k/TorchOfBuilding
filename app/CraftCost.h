#pragma once

#include <QDateTime>
#include <QString>

#include <map>
#include <optional>
#include <string>
#include <vector>

// What crafting an affix costs on average, in Flame Elementium (FE), for the Upgrades tab (owner, 2026-12-25).
//   Materials of a try: the owner's screenshots of a Priceless ring (2026-12-25: Basic 1 FE + 10 Precious Ember, Advanced
//   3 FE + 10 Matchless, Ultimate 30 FE + 1 Ultimate) and two-handed weapon (twice that); each try changes only the chosen
//   place, Success Rate 100%. They match TLI Companion's forge-tables (CC0, by tli-toolkit) row for row; the rows for lower
//   item levels are taken from there. Corroded gear cannot be crafted (owner, 2026-12-25; tlidb's Corrosion Craft page
//   still says it can, at twice the materials).
//   Chance of a try to give one affix at one tier: T1 comes first, at a rate for each affix that could come; what is left
//   goes to T2 the same way, then to T3-T7. The owner's screenshots of a Priceless wand's Max Mana (Basic, Affix Details,
//   2026-12-25) fit this at every tier with seven affixes that could come: 1.00%, 3.25%, 3.51%, 3.99%, 2.85%, 0.60%, 0.16%.
//   So do three Ultimate ones on a wand (same day): 5.00%, 13.12%, 11.25%, with five affixes at T1, four at T2, two at T3.
//   And its Intelligence (Advanced, same day): 1.00%, 3.22%, 7.73%, 7.53%, 5.37%, 1.14%, 0.31%, eight at T1 and T2, three below.
//   The rates are from the same tables. At item level 100 those give two for T1: 0.94% and 1.00% (Ultimate: 4.79% and 5%);
//   the game shows the second, so it is used. Whether crafts come at the shown rate is UNVERIFIED, and so are the rates for
//   lower item levels.
//   Prices: TLI Companion's Auction House medians (BuildLinks.h fetchPrices).
struct CraftPrices {
    std::map<int, double> fe;   // game item id -> FE each
    QDateTime asOf;
    bool complete() const;      // every material crafting takes has a price
};

struct CraftJob {
    std::string library;   // "Basic", "Advanced", "Ultimate"
    int tier = 1;          // the tier wanted: 1 or 2
    int rivalsT1 = 1;      // affixes of that library and side the try could give at T1
    int itemLevel = 100;
    bool twoHanded = false;
};

// A material by its game item id: how many, and the FE they cost together.
struct CraftUse {
    int id = 0;
    double count = 0.0;
    double fe = 0.0;
};
QString craftMaterialName(int id);   // "Flame Elementium", "Matchless Ember"

struct CraftEstimate {
    double perTry = 0.0;   // FE
    double chance = 0.0;   // of a try, 0-1
    std::vector<CraftUse> uses;   // of a try
    double tries() const { return 1.0 / chance; }   // on average
    double total() const { return perTry / chance; }
};

// nullopt when it cannot be crafted so, or a material has no price.
std::optional<CraftEstimate> estimateCraft(const CraftJob& job, const CraftPrices& prices);

QString aboutText(double n);   // "~1,400": two figures, as it is an estimate
QString feText(double fe);     // "~1,400 FE"

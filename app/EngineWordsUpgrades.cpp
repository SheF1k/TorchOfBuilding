// Texts of the Upgrades tab: where a change goes, what it is, the parts of a build (EngineWords.h).
#include "EngineWordTables.h"

#include <QtGlobal>

namespace {

const char* const kPlaces[] = {   // places
    QT_TRANSLATE_NOOP("EngineWords", "%1 prefix, %2"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 suffix, %2"),
    QT_TRANSLATE_NOOP("EngineWords", "Support of %1"),
    QT_TRANSLATE_NOOP("EngineWords", "Supports of %1"),
    QT_TRANSLATE_NOOP("EngineWords", "Base Trait memory"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 base stat"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 base stat, %2"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 fixed affix"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 fixed affix, %2"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 random affix"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 random affix, %2"),
    QT_TRANSLATE_NOOP("EngineWords", "Pactspirit, level %1"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 micro node %2"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 medium node %2"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 extra micro slot"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 extra medium slot"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 and %2"),
    QT_TRANSLATE_NOOP("EngineWords", "Core talent of %1"),
    QT_TRANSLATE_NOOP("EngineWords", "Talent page %1"),
    QT_TRANSLATE_NOOP("EngineWords", "Talent page %1: %2"),
};

const char* const kWhatATalentPageChanges[] = {   // what a talent page changes
    QT_TRANSLATE_NOOP("EngineWords", "Rearranged %1"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 point moved"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 points moved"),
    QT_TRANSLATE_NOOP("EngineWords", "Core talents"),
    QT_TRANSLATE_NOOP("EngineWords", "the current tree"),
};

const char* const kThePartsOfABuild[] = {   // the parts of a build
    QT_TRANSLATE_NOOP("EngineWords", "Item"),
    QT_TRANSLATE_NOOP("EngineWords", "Talent page"),
};

const char* const kFates[] = {   // Fates
    QT_TRANSLATE_NOOP("EngineWords", "Kismet"),
    QT_TRANSLATE_NOOP("EngineWords", "Dual Kismet"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 medium node %2 and %3 medium node %4"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 micro node %2 and %3 micro node %4"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 medium node %2 and %3 extra medium slot"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 extra medium slot and %2 medium node %3"),
};

const char* const kCommonAffixesNoItemHas[] = {   // common affixes no item has as written
    QT_TRANSLATE_NOOP("EngineWords", "Critical Strike Rating"),
    QT_TRANSLATE_NOOP("EngineWords", "Elemental Resistance Penetration"),
};

const enginewords::Texts kAll[] = {kPlaces, kWhatATalentPageChanges, kThePartsOfABuild, kFates,
    kCommonAffixesNoItemHas};

} // namespace

std::span<const enginewords::Texts> enginewords::upgradesTexts() { return kAll; }

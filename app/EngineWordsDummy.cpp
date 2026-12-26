// Texts of the Dummy tab: the rows of its timelines (EngineWords.h).
#include "EngineWordTables.h"

#include <QtGlobal>

namespace {

const char* const kRowsOfTheTimelines[] = {   // rows of the timelines
    QT_TRANSLATE_NOOP("EngineWords", "Seething Spirit out"),
    QT_TRANSLATE_NOOP("EngineWords", "Disarmed"),
    QT_TRANSLATE_NOOP("EngineWords", "On crit stacks (%1 s, every %2 s)"),
    QT_TRANSLATE_NOOP("EngineWords", "On crit (%1 s)"),
    QT_TRANSLATE_NOOP("EngineWords", "Buff on cast (%1 s)"),
    QT_TRANSLATE_NOOP("EngineWords", "Timed effect (%1 s)"),
    QT_TRANSLATE_NOOP("EngineWords", "Wilt inflicted recently"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 (%2 Attack Speed)"),
    QT_TRANSLATE_NOOP("EngineWords", "Miraculous Gain: max Blessings"),
    QT_TRANSLATE_NOOP("EngineWords", "Miraculous Gain: God of War's Blessing"),
    QT_TRANSLATE_NOOP("EngineWords", "Miraculous Gain: 10 casts"),
    QT_TRANSLATE_NOOP("EngineWords", "%1 buff stacks"),
    QT_TRANSLATE_NOOP("EngineWords", "Mirrored Shade"),
    QT_TRANSLATE_NOOP("EngineWords", "Self-Destruct"),
    QT_TRANSLATE_NOOP("EngineWords", "Ablaze"),
    QT_TRANSLATE_NOOP("EngineWords", "Ill Will"),
    QT_TRANSLATE_NOOP("EngineWords", "Mountain of Sins"),
};

const enginewords::Texts kAll[] = {kRowsOfTheTimelines};

} // namespace

std::span<const enginewords::Texts> enginewords::dummyTexts() { return kAll; }

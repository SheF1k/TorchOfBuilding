// The window check's dummy area: the Dummy tab and its Advanced Dummy window.
#include "window_check.h"

#include "DummyPage.h"
#include "MainWindow.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEventLoop>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>

// UI test: the Dummy tab (owner, 2026-11-09). Nothing runs until Recount. Instant runs the whole run length at once;
// Live plays the run, Stop recounting freezes it where it is, and it stops by itself at the run length. Once stopped,
// the spread over runs of that length is shown, around the long-run average. Every Recount rolls afresh.
static void checkDummyTab(QWidget& w,const std::function<void(bool, const QString&)>& check, QStringList& lines) {
    auto* page = w.findChild<DummyPage*>();
    QTabWidget* tabs = nullptr;
    for (QTabWidget* t : w.findChildren<QTabWidget*>())
        if (page && t->indexOf(page) >= 0) tabs = t;
    auto* mode = page ? page->findChild<QComboBox*>("dummyMode") : nullptr;
    auto* speed = page ? page->findChild<QComboBox*>("dummySpeed") : nullptr;
    auto* seconds = page ? page->findChild<QSpinBox*>("dummySeconds") : nullptr;
    auto* recount = page ? page->findChild<QPushButton*>("dummyRecount") : nullptr;
    check(page && tabs && mode && speed && seconds && recount, "the Dummy tab and its Recount button exist");
    if (!page || !tabs || !mode || !speed || !seconds || !recount) return;
    auto wait = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    };
    QWidget* was = tabs->currentWidget();
    tabs->setCurrentWidget(page);
    QApplication::processEvents();
    check(page->chartPoints() == 0 && page->rows().isEmpty() && page->meterText().contains("Duration: 00:00:00") &&
              recount->text() == "Recount",
          "the Dummy waits for Recount");
    // A short window (owner, 2026-11-10: a 1080p screen squeezed the meter and the table): the page scrolls, its parts keep
    // their full height. Dev: TOB_DUMMY_SHORT_SHOT=<png> saves the page then.
    {
        const QSize full = w.size();
        w.resize(1280, 760);
        QApplication::processEvents();
        auto* meter = page->findChild<QWidget*>("dummyMeterPanel");
        auto* table = page->findChild<QWidget*>("dummyTable");
        auto* scroll = page->findChild<QWidget*>("dummyScroll");
        // The meter's full height at its width: its row names wrap in a narrow panel.
        const int meterFull = !meter ? 0 : meter->hasHeightForWidth() ? meter->heightForWidth(meter->width()) : meter->sizeHint().height();
        check(meter && table && scroll && meter->height() >= meterFull && table->height() == table->minimumHeight(),
              QString("a short window scrolls the Dummy page, the meter and the table at full height (meter %1 of %2)")
                  .arg(meter ? meter->height() : 0)
                  .arg(meterFull));
        if (const QString shot = qEnvironmentVariable("TOB_DUMMY_SHORT_SHOT"); !shot.isEmpty()) page->grab().save(shot);
        w.resize(full);
        QApplication::processEvents();
    }

    mode->setCurrentText("Instant");
    recount->click();
    const tob::DummyReport& rep = page->report();
    bool filled = page->rows().size() == 3;
    for (const QString& row : page->rows()) filled = filled && !row.contains("||") && !row.endsWith('|');
    for (const QString& row : page->meterText().split(u'\n')) lines << "     Dummy (Instant): " + row;
    for (const QString& row : page->rows()) lines << "     Dummy spread: " + row;
    check(!page->running() && filled && page->chartPoints() == 60 * tob::kDummyFramesPerSecond &&
              page->meterText().contains("Duration: 00:01:00"),
          "Instant runs the whole 60 s at once");
    check(rep.averageDps > 0.0 && std::abs(rep.span.p50 / rep.averageDps - 1.0) < 0.1,
          QString("the Dummy runs read around the long-run average (median %1 of %2)").arg(rep.span.p50).arg(rep.averageDps));
    // Life, Mana and Energy Shield beside the meter; this build's Life holds steady (no Life swing), so it stays full.
    check(page->findChild<QWidget*>("dummyDefences") && page->shownLife() < 0.0 && page->shownMana() < 0.0,
          "the Dummy tab shows the Life and Mana hexagons");
    // Dev: TOB_DUMMY_SHOT=<png> saves the tab after the Instant run (its chart and table filled).
    if (const QString shot = qEnvironmentVariable("TOB_DUMMY_SHOT"); !shot.isEmpty()) page->grab().save(shot);
    // The dummy's damage cap: this build's 4T or so rarely tops 3T in a 0.2 s window, so it reads a little lower.
    if (auto* cap = page->findChild<QCheckBox*>("dummyCap")) {
        cap->setChecked(true);
        recount->click();
        const double capped = page->report().span.p50;
        check(capped > 0.0 && capped <= rep.averageDps * 1.1, QString("the Dummy damage cap runs (median %1)").arg(capped));
        cap->setChecked(false);
        recount->click();
    } else {
        check(false, "the Dummy damage cap box exists");
    }
    // The Advanced Dummy (owner, 2026-11-09): the tab stays as it was; its button opens a window with the same page plus
    // the start (Cold Start: from town, combat buffs build up, so a run reads no more than Pre-buffed) and the timeline.
    auto* more = page->findChild<QPushButton*>("dummyAdvanced");
    auto* tabStart = page->findChild<QComboBox*>("dummyStart");
    auto* tabTimeline = page->findChild<QWidget*>("dummyTimeline");
    check(more && (!tabStart || tabStart->isHidden()) && tabTimeline && tabTimeline->isHidden(),
          "the Dummy tab has no Start box or timeline, and an Advanced Dummy button");
    if (more) more->click();
    QApplication::processEvents();
    auto* advanced = w.findChild<DummyPage*>("advancedDummyPage");
    auto* start = advanced ? advanced->findChild<QComboBox*>("dummyStart") : nullptr;
    auto* advancedRecount = advanced ? advanced->findChild<QPushButton*>("dummyRecount") : nullptr;
    check(advanced && advanced->isVisible() && start && !start->isHidden() && advancedRecount &&
              advanced->findChild<QWidget*>("dummyTable")->isHidden() && advanced->findChild<QWidget*>("dummyDebuffTimeline"),
          "Advanced Dummy opens with its Start box and both timelines, without the spread table");
    if (advanced && start && advancedRecount) {
        advanced->findChild<QComboBox*>("dummyMode")->setCurrentText("Instant");
        advancedRecount->click();
        const double pre = advanced->report().span.p50;
        const int preRows = advanced->timelineRows();
        start->setCurrentText("Cold Start");
        advancedRecount->click();
        const double cold = advanced->report().span.p50;
        lines << QString("     Advanced Dummy Cold Start: median %1 against Pre-buffed %2, timeline rows %3 / %4")
                     .arg(cold).arg(pre).arg(advanced->timelineRows()).arg(preRows);
        check(pre > 0.0 && cold > 0.0 && cold <= pre * 1.03 && advanced->timelineRows() == preRows,
              "Advanced Dummy: Cold Start runs and reads no more than Pre-buffed");
        // Dev: TOB_ADVANCED_SHOT=<png> saves the Advanced Dummy after its Cold Start run.
        if (const QString shot = qEnvironmentVariable("TOB_ADVANCED_SHOT"); !shot.isEmpty()) {
            QCoreApplication::processEvents();
            advanced->grab().save(shot);
        }
        advanced->window()->close();
    }
    const QString first = page->meterText();
    recount->click();
    check(page->meterText() != first, "each Recount rolls a new run");

    mode->setCurrentText("Live");
    speed->setCurrentText("20x");
    recount->click();
    check(page->running() && recount->text() == "Stop recounting" && page->rows().isEmpty(), "Live: Recount starts a run");
    wait(400);
    const int played = page->chartPoints();
    check(page->running() && played > 1 && played < 60 * tob::kDummyFramesPerSecond, "Live: the meter moves as the run plays");
    recount->click();   // Stop recounting
    const int stoppedAt = page->chartPoints();
    const QString frozen = page->meterText();
    wait(200);
    lines << "     Dummy (Live, stopped): " + frozen.split(u'\n').join(", ");
    check(!page->running() && recount->text() == "Recount" && page->chartPoints() == stoppedAt && page->meterText() == frozen &&
              !frozen.contains("Duration: 00:00:00") && page->rows().size() == 3,
          "Live: Stop recounting freezes the run where it is and compares it");
    seconds->setValue(1);
    recount->click();
    wait(400);
    check(!page->running() && page->chartPoints() == tob::kDummyFramesPerSecond, "Live: the run stops by itself at its length");
    seconds->setValue(60);
    speed->setCurrentText("1x");
    tabs->setCurrentWidget(was);
}

void windowcheck::dummy(Run& run) { checkDummyTab(run.w, run.check, run.lines); }

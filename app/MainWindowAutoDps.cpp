// Settings > Auto-update DPS (a user's wish, 2026-12-22): off, an edit leaves the results as they were until Recalculate.
#include "MainWindow.h"

#include "CheckColour.h"
#include "Editors.h"
#include "LoadoutBar.h"
#include "StatRows.h"
#include "Theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QTimer>

void MainWindow::startAutoDps() {
    autoDps_ = QSettings().value("autoUpdateDps", true).toBool();
    auto* key = new QShortcut(QKeySequence(Qt::Key_F5), this);
    connect(key, &QShortcut::activated, this, [this] {
        if (loaded_) updateResults();
    });
}

QWidget* MainWindow::makeStaleBar() {
    staleBar_ = new QWidget;
    staleBar_->setObjectName("staleBar");
    auto* row = new QHBoxLayout(staleBar_);
    row->setContentsMargins(6, 4, 6, 4);
    staleText_ = new QLabel;
    staleText_->setObjectName("staleText");
    staleText_->setWordWrap(true);
    recalcButton_ = new QPushButton(tr("Recalculate"));
    recalcButton_->setObjectName("recalculate");
    recalcButton_->setToolTip(tr("Work the results out for the build as it is now (F5)"));
    connect(recalcButton_, &QPushButton::clicked, this, [this] {
        if (loaded_) updateResults();
    });
    row->addWidget(staleText_, 1);
    row->addWidget(recalcButton_);
    theme::onChange(staleBar_, [this] { showStaleBar(); });
    showStaleBar();
    return staleBar_;
}

void MainWindow::showStaleBar() {
    staleBar_->setVisible(!autoDps_);
    staleText_->setText(resultsStale_ ? tr("Out of date: the build changed") : tr("Auto-update DPS is off"));
    staleText_->setStyleSheet(resultsStale_ ? checkcolour::css() + "; font-weight: bold;" : "color: " + theme::current().muted.name() + ";");
    recalcButton_->setEnabled(resultsStale_);
}

void MainWindow::setAutoDps(bool on) {
    autoDps_ = on;
    QSettings().setValue("autoUpdateDps", on);
    if (on) ensureResults();
    showStaleBar();
}

void MainWindow::showStale(bool stale) {
    if (stale == resultsStale_) return;
    resultsStale_ = stale;
    for (StatRows* rows : {output_, dpsParts_, dpsRows_, defenceStats_}) rows->setDimmed(stale);
    if (stale) {
        // Left out rather than shown wrong: the Energy (no slot locked, none counted in the support picker), the levels with
        // "+X Skill Level" modifiers and the loadouts' DPS.
        if (skillsEditor_) {
            skillsEditor_->setSkillLevels({}, state_.slotNames);
            skillsEditor_->setEnergy(-1.0, 0.0);
        }
        if (loadouts_) loadouts_->setStale();
    }
    showStaleBar();
}

void MainWindow::ensureResults() {
    if (loaded_ && (resultsStale_ || recalcTimer_->isActive())) updateResults();
}

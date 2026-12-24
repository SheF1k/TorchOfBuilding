#include "SettingsDialog.h"

#include "CraftDialog.h"
#include "Effects.h"
#include "Feedback.h"
#include "LinkHandler.h"
#include "Updater.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {

// A theme's window, panel and highlight colours side by side.
QIcon swatch(const theme::Tokens& t) {
    constexpr int w = 42, h = 16;
    QPixmap picture(w * 2, h * 2);
    picture.setDevicePixelRatio(2.0);
    picture.fill(Qt::transparent);
    QPainter p(&picture);
    const QColor parts[] = {t.window, t.panel, t.highlight};
    for (int i = 0; i < 3; ++i) p.fillRect(QRect(i * w / 3, 0, w / 3, h), parts[i]);
    p.setPen(t.borderStrong);
    p.drawRect(QRectF(0.5, 0.5, w - 1, h - 1));
    return QIcon(picture);
}

}  // namespace

SettingsDialog::SettingsDialog(Window window, QWidget* parent) : QDialog(parent), window_(std::move(window)) {
    setObjectName("settingsDialog");
    setWindowTitle("Settings");
    resize(720, 500);
    auto* outer = new QVBoxLayout(this);
    auto* body = new QHBoxLayout;
    names_ = new QListWidget;
    names_->setObjectName("settingsPanes");
    names_->setFixedWidth(150);
    panes_ = new QStackedWidget;
    body->addWidget(names_);
    body->addWidget(panes_, 1);
    outer->addLayout(body, 1);
    connect(names_, &QListWidget::currentRowChanged, panes_, &QStackedWidget::setCurrentIndex);
    addGeneral();
    addTheme();
    addPerformance();
    if (feedback::enabled()) addPrivacy();
    for (int i = 0; i < panes_->count(); ++i)
        static_cast<QVBoxLayout*>(static_cast<QScrollArea*>(panes_->widget(i))->widget()->layout())->addStretch(1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    outer->addWidget(buttons);
    names_->setCurrentRow(0);
    refresh();
}

QVBoxLayout* SettingsDialog::addPane(const QString& name) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(12, 0, 12, 0);
    layout->setSpacing(theme::kSpace);
    auto* scroll = new QScrollArea;
    scroll->setWidget(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    panes_->addWidget(scroll);
    names_->addItem(name);
    names_->item(names_->count() - 1)->setSizeHint(QSize(0, 30));
    return layout;
}

void SettingsDialog::addHeading(QVBoxLayout* pane, const QString& text) {
    if (pane->count() > 0) pane->addSpacing(12);
    auto* label = new QLabel(text);
    theme::onChange(label, [label] {
        label->setStyleSheet("font-weight: 600; font-size: 11pt; color: " + theme::css(theme::current().heading) + ";");
    });
    pane->addWidget(label);
}

void SettingsDialog::addNote(QVBoxLayout* pane, const QString& text, int indent) {
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setContentsMargins(indent, 0, 0, 0);
    theme::onChange(label, [label] { label->setStyleSheet("color: " + theme::css(theme::current().muted) + ";"); });
    pane->addWidget(label);
}

QCheckBox* SettingsDialog::addCheck(QVBoxLayout* pane, const QString& text, const QString& note, const char* name,
                                    std::function<bool()> now, std::function<void(bool)> set) {
    auto* box = new QCheckBox(text);
    box->setObjectName(name);
    connect(box, &QCheckBox::toggled, this, [set = std::move(set)](bool on) { set(on); });
    pane->addWidget(box);
    addNote(pane, note, 24);
    checks_.push_back({box, std::move(now)});
    return box;
}

void SettingsDialog::addGeneral() {
    QVBoxLayout* pane = addPane("General");
    addHeading(pane, "Default roll");
    auto* row = new QHBoxLayout;
    rollSlider_ = new QSlider(Qt::Horizontal);
    rollSlider_->setObjectName("defaultRollSlider");
    rollSlider_->setRange(0, 100);
    rollSlider_->setPageStep(10);
    rollBox_ = new QSpinBox;
    rollBox_->setObjectName("defaultRollBox");
    rollBox_->setRange(0, 100);
    rollBox_->setSuffix("%");
    rollBox_->setMinimumWidth(80);
    row->addWidget(rollSlider_, 1);
    row->addWidget(rollBox_);
    pane->addLayout(row);
    connect(rollSlider_, &QSlider::valueChanged, this, &SettingsDialog::setDefaultRoll);
    connect(rollBox_, &QSpinBox::valueChanged, this, &SettingsDialog::setDefaultRoll);
    addNote(pane, "Where the roll of a newly picked affix starts: 100% is the top of its range, 0% the bottom. It covers gear, "
                  "Hero Memories, supports, Fates and prisms. What is already in a build keeps its rolls.");

    addHeading(pane, "Game folder");
    auto* folderRow = new QHBoxLayout;
    gameFolder_ = new QLabel;
    gameFolder_->setObjectName("settingGameFolder");
    gameFolder_->setWordWrap(true);
    auto* choose = new QPushButton("Choose...");
    choose->setToolTip("Where Torchlight Infinite is installed (or its Saved\\Logs folder, with UE_game.log)");
    connect(choose, &QPushButton::clicked, this, [this] {
        window_.chooseGameFolder();
        showGameFolder();
    });
    folderRow->addWidget(gameFolder_, 1);
    folderRow->addWidget(choose, 0, Qt::AlignTop);
    pane->addLayout(folderRow);
    theme::onChange(gameFolder_, [this] { showGameFolder(); });
    addNote(pane, "Import from game reads the game's log there.");

    addHeading(pane, "Updates and links");
    addCheck(pane, "Check for updates on start", "Once a day, look for a new version on GitHub when TorchOfBuilding starts.",
             "settingCheckUpdates", updater::checkOnStart, updater::setCheckOnStart);
    addCheck(pane, "Open torchofbuilding:// links from websites",
             "Lets buttons such as TLI Companion's \"Open in TorchOfBuilding\" open a build here. Registered for your "
             "Windows user only; off removes it.",
             "settingLinkScheme", linkhandler::registrationWanted, linkhandler::setRegistrationWanted);
}

void SettingsDialog::addTheme() {
    QVBoxLayout* pane = addPane("Theme");
    addHeading(pane, "Theme");
    auto* grid = new QGridLayout;
    themes_ = new QButtonGroup(this);
    int at = 0;
    for (const theme::Tokens& t : theme::all()) {   // Game, the default on a fresh install, first
        auto* button = new QRadioButton(t.name);
        button->setObjectName("theme_" + t.id);
        button->setIcon(swatch(t));
        button->setIconSize(QSize(42, 16));
        themes_->addButton(button);
        grid->addWidget(button, at / 2, at % 2);
        ++at;
        connect(button, &QRadioButton::clicked, this, [this, id = t.id] {
            theme::save(id);
            window_.applyTheme(id, theme::shape());
        });
    }
    pane->addLayout(grid);
    addHeading(pane, "App style");
    shapes_ = new QButtonGroup(this);
    for (const theme::Shape s : {theme::Shape::Soft, theme::Shape::Square}) {
        auto* button = new QRadioButton(theme::shapeName(s));
        button->setObjectName("appStyle_" + theme::shapeId(s));
        shapes_->addButton(button);
        pane->addWidget(button);
        addNote(pane, s == theme::Shape::Soft ? "Rounded shapes: soft corners and pills." : "Sharp, boxy blocks: square corners.", 24);
        connect(button, &QRadioButton::clicked, this, [this, s] {
            theme::saveShape(s);
            window_.applyTheme(theme::current().id, s);
        });
    }
}

void SettingsDialog::addPerformance() {
    QVBoxLayout* pane = addPane("Performance");
    addHeading(pane, "Calculation");
    addCheck(pane, "Auto-update DPS", "Work the results out again after every change. Off, they wait for Recalculate (F5).",
             "settingAutoDps", window_.autoDps, window_.setAutoDps);
    addHeading(pane, "Animations");
    addCheck(pane, "Talent page effects", "Sparks drifting over the Talents tab, as in game.", "settingTalentEffects",
             effects::talentPage, effects::setTalentPage);
    addCheck(pane, "Slate animations", "Drifting nebulae, twinkling stars and moving cells on the slate board. Off shows a still frame.",
             "settingSlateAnimations", effects::slateAnimations, effects::setSlateAnimations);
}

void SettingsDialog::addPrivacy() {
    QVBoxLayout* pane = addPane("Privacy");
    addHeading(pane, "Build sharing");
    addCheck(pane, "Share builds to improve the calculator",
             "When you save or import a build, send it with the affix lines the calculator left out (no game log, no names).",
             "settingShareBuilds", [] { return feedback::consent() == feedback::Consent::Yes; }, feedback::setConsent);
    // The random id uploads carry: a player asking for their uploads to be deleted quotes it (PRIVACY.md).
    addHeading(pane, "Install id");
    auto* row = new QHBoxLayout;
    auto* copy = new QPushButton("Copy my install id");
    auto* copied = new QLabel;
    row->addWidget(copy);
    row->addWidget(copied, 1);
    pane->addLayout(row);
    connect(copy, &QPushButton::clicked, copied, [copied] {
        QGuiApplication::clipboard()->setText(feedback::installId());
        copied->setText("Copied");
    });
    addNote(pane, "The random id your shared builds and reports carry. Quote it to have them deleted.");
}

void SettingsDialog::setDefaultRoll(int percent) {
    const QSignalBlocker quietSlider(rollSlider_), quietBox(rollBox_);
    rollSlider_->setValue(percent);
    rollBox_->setValue(percent);
    if (percent == defaultroll::percent()) return;
    defaultroll::setPercent(percent);
    window_.defaultRollChanged();
}

void SettingsDialog::showGameFolder() {
    const QString log = window_.gameLog();
    gameFolder_->setText(log.isEmpty() ? "Not set" : "Log found: " + QDir::toNativeSeparators(log));
    gameFolder_->setStyleSheet(log.isEmpty() ? "color: " + theme::css(theme::current().error) + ";" : QString());
}

void SettingsDialog::refresh() {
    setDefaultRoll(defaultroll::percent());
    showGameFolder();
    for (const auto& [box, now] : checks_) {
        const QSignalBlocker quiet(box);
        box->setChecked(now());
    }
    if (auto* b = findChild<QRadioButton*>("theme_" + theme::current().id)) b->setChecked(true);
    if (auto* b = findChild<QRadioButton*>("appStyle_" + theme::shapeId(theme::shape()))) b->setChecked(true);
}

void SettingsDialog::showPane(const QString& name) {
    for (int i = 0; i < names_->count(); ++i)
        if (names_->item(i)->text() == name) names_->setCurrentRow(i);
}

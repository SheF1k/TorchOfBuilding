#include "SettingsDialog.h"

#include "BuildFiles.h"
#include "CraftDialog.h"
#include "Effects.h"
#include "Feedback.h"
#include "LinkHandler.h"
#include "Updater.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QScreen>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QUrl>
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
    addBuilds();
    addCrafting();
    addTheme();
    addDummy();
    addPerformance();
    if (feedback::enabled()) addPrivacy();
    for (int i = 0; i < panes_->count(); ++i)
        static_cast<QVBoxLayout*>(static_cast<QScrollArea*>(panes_->widget(i))->widget()->layout())->addStretch(1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto* reset = buttons->addButton("Reset to defaults...", QDialogButtonBox::ResetRole);
    reset->setObjectName("settingsReset");
    connect(reset, &QPushButton::clicked, this, [this] {
        const auto answer = QMessageBox::question(this, "Reset to defaults",
                                                  "Put every setting back to how a fresh install has it?\n\nThis also shows the Summary's sections "
                                                  "as at first and offers a skipped update again. The game folder, your Privacy "
                                                  "choices, your builds and their backups stay.");
        if (answer == QMessageBox::Yes) resetToDefaults();
    });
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

void SettingsDialog::addNamed(QVBoxLayout* pane, const QString& text, QWidget* control) {
    auto* row = new QHBoxLayout;
    auto* label = new QLabel(text);
    label->setMinimumWidth(170);
    control->setMinimumWidth(130);
    row->addWidget(label);
    row->addWidget(control);
    row->addStretch(1);
    pane->addLayout(row);
}

QComboBox* SettingsDialog::addChoice(QVBoxLayout* pane, const QString& text, const char* name,
                                     const std::vector<std::pair<QString, int>>& choices, std::function<int()> now,
                                     std::function<void(int)> set) {
    auto* box = new QComboBox;
    box->setObjectName(name);
    for (const auto& [what, value] : choices) box->addItem(what, value);
    connect(box, &QComboBox::currentIndexChanged, this, [box, set = std::move(set)] { set(box->currentData().toInt()); });
    addNamed(pane, text, box);
    values_.push_back([box, now = std::move(now)] {
        const QSignalBlocker quiet(box);
        box->setCurrentIndex(box->findData(now()));
    });
    return box;
}

QSpinBox* SettingsDialog::addNumber(QVBoxLayout* pane, const QString& text, const char* name, int low, int high,
                                    std::function<int()> now, std::function<void(int)> set) {
    auto* box = new QSpinBox;
    box->setObjectName(name);
    box->setRange(low, high);
    connect(box, &QSpinBox::valueChanged, this, [set = std::move(set)](int value) { set(value); });
    addNamed(pane, text, box);
    values_.push_back([box, now = std::move(now)] {
        const QSignalBlocker quiet(box);
        box->setValue(now());
    });
    return box;
}

void SettingsDialog::addGeneral() {
    QVBoxLayout* pane = addPane("General");
    addHeading(pane, "Start");
    addChoice(pane, "Open the app on", "settingStart", {{"A new build", 0}, {"The last build", 1}}, [] { return prefs::reopenLast() ? 1 : 0; },
              [](int last) { prefs::setReopenLast(last == 1); });
    addNote(pane, "The last build is the one you opened or saved last.");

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
    addCheck(pane, "Watch the game log for price checks and maps",
             "While the app is open, read the items you price-check in game, for Import from Game, and "
             "the Netherrealm map you enter, for the Netherrealm tab. Off, the log is read only when you import your character.",
             "settingWatchLog", prefs::watchGameLog, [this](bool on) {
                 prefs::setWatchGameLog(on);
                 window_.watchChanged();
             });

    addHeading(pane, "Hover cards");
    addCheck(pane, "Show how to reach a card's keywords",
             "Hold Ctrl to keep a hover card open and point at or click its underlined words. The reminder under the card "
             "goes once you have done it.",
             "settingKeywordHint", prefs::keywordHint, prefs::setKeywordHint);

    addHeading(pane, "Updates and links");
    addCheck(pane, "Check for updates on start", "Once a day, look for a new version on GitHub when TorchOfBuilding starts.",
             "settingCheckUpdates", updater::checkOnStart, updater::setCheckOnStart);
    addCheck(pane, "Open torchofbuilding:// links from websites",
             "Lets buttons such as TLI Companion's \"Open in TorchOfBuilding\" open a build here. Registered for your "
             "Windows user only; off removes it.",
             "settingLinkScheme", linkhandler::registrationWanted, linkhandler::setRegistrationWanted);
}

void SettingsDialog::addBuilds() {
    QVBoxLayout* pane = addPane("Builds");
    addHeading(pane, "Builds folder");
    auto* row = new QHBoxLayout;
    buildsFolder_ = new QLabel;
    buildsFolder_->setObjectName("settingBuildsFolder");
    buildsFolder_->setWordWrap(true);
    auto* choose = new QPushButton("Choose...");
    usualFolder_ = new QPushButton("Use default");
    usualFolder_->setObjectName("settingUsualFolder");
    connect(choose, &QPushButton::clicked, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(this, "Builds folder", window_.buildsFolder());
        if (folder.isEmpty()) return;
        prefs::setBuildsFolder(folder);
        showBuildsFolder();
    });
    connect(usualFolder_, &QPushButton::clicked, this, [this] {
        prefs::setBuildsFolder({});
        showBuildsFolder();
    });
    row->addWidget(buildsFolder_, 1);
    row->addWidget(choose, 0, Qt::AlignTop);
    row->addWidget(usualFolder_, 0, Qt::AlignTop);
    pane->addLayout(row);
    theme::onChange(buildsFolder_, [this] { showBuildsFolder(); });
    addNote(pane, "Where Open and Save start for a new build. A build you opened is saved where it is.");

    addHeading(pane, "Autosave");
    addChoice(pane, "Save unsaved changes aside", "settingAutosave",
              {{"Every 15 seconds", 15}, {"Every 30 seconds", 30}, {"Every minute", 60}, {"Every 2 minutes", 120}, {"Every 5 minutes", 300}, {"Every 10 minutes", 600}},
              prefs::autosaveSeconds, [this](int seconds) {
                  prefs::setAutosaveSeconds(seconds);
                  window_.autosaveChanged();
              });
    addNote(pane, "Offered back when the app closed unexpectedly. Your build file changes only when you save.");

    addHeading(pane, "Backups");
    auto* keep = addNumber(pane, "Versions to keep per build", "settingBackups", 0, prefs::kMaxBackups, prefs::backups, prefs::setBackups);
    keep->setSpecialValueText("None");
    addNote(pane, "Saving over a build keeps the version it replaces. File > Open reads a backup as an unsaved build.");
    auto* open = new QPushButton("Open backups folder");
    connect(open, &QPushButton::clicked, this, [] {
        QDir().mkpath(buildfiles::backupsFolder());
        QDesktopServices::openUrl(QUrl::fromLocalFile(buildfiles::backupsFolder()));
    });
    pane->addWidget(open, 0, Qt::AlignLeft);
}

void SettingsDialog::addScale(QVBoxLayout* pane) {
    addHeading(pane, "Interface size");
    std::vector<std::pair<QString, int>> sizes;
    for (int percent : prefs::kScales) sizes.emplace_back(QString("%1%").arg(percent), percent);
    scale_ = addChoice(pane, "Text, pictures and buttons", "settingScale", sizes, prefs::scale, [this](int percent) {
        prefs::setScale(percent);
        showScale();
    });
    addNote(pane, "On top of Windows' own scaling. Applied when the app starts.");
    restart_ = new QWidget;
    auto* row = new QHBoxLayout(restart_);
    row->setContentsMargins(0, 0, 0, 0);
    auto* now = new QPushButton("Restart now");
    now->setObjectName("settingRestart");
    connect(now, &QPushButton::clicked, this, [this] { window_.restart(); });
    row->addWidget(now);
    row->addWidget(new QLabel("Your build comes back as it is, unsaved changes too."), 1);
    pane->addWidget(restart_);
}

void SettingsDialog::addDummy() {
    QVBoxLayout* pane = addPane("Dummy");
    addHeading(pane, "What a dummy run starts with");
    // One value of the group changed: kept, and set on the open Dummy pages.
    auto change = [this](auto member) {
        return [this, member](int value) {
            const prefs::Dummy before = prefs::dummy();
            prefs::Dummy now = before;
            now.*member = static_cast<std::remove_reference_t<decltype(now.*member)>>(value);
            prefs::setDummy(now);
            window_.dummyChanged(before);
        };
    };
    addChoice(pane, "Mode", "settingDummyMode", {{"Live", 0}, {"Instant", 1}}, [] { return prefs::dummy().instant ? 1 : 0; },
              change(&prefs::Dummy::instant));
    addNumber(pane, "Run length", "settingDummySeconds", 1, 3600, [] { return prefs::dummy().seconds; }, change(&prefs::Dummy::seconds))
        ->setSuffix(" s");
    std::vector<std::pair<QString, int>> speeds;
    for (int times : prefs::kDummySpeeds) speeds.emplace_back(QString("%1x").arg(times), times);
    addChoice(pane, "Speed", "settingDummySpeed", speeds, [] { return prefs::dummy().speed; }, change(&prefs::Dummy::speed));
    addNumber(pane, "Runs to compare", "settingDummyRuns", 1, 5000, [] { return prefs::dummy().runs; }, change(&prefs::Dummy::runs));
    addCheck(pane, "Dummy damage cap", "The game's cap: 3T per player in every 0.2 s.", "settingDummyCap", [] { return prefs::dummy().cap; },
             change(&prefs::Dummy::cap));
    addNote(pane, "For the Dummy tab and the Advanced Dummy. What you change there counts until the app closes.");
}

void SettingsDialog::addCrafting() {
    QVBoxLayout* pane = addPane("Crafting");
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
    addScale(pane);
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

void SettingsDialog::showBuildsFolder() {
    const QString own = prefs::buildsFolder(), used = QDir::toNativeSeparators(window_.buildsFolder());
    const bool missing = !own.isEmpty() && !QDir(own).exists();
    buildsFolder_->setText(missing ? "Not found: " + QDir::toNativeSeparators(own) + ". Using " + used : used);
    buildsFolder_->setStyleSheet(missing ? "color: " + theme::css(theme::current().error) + ";" : QString());
    usualFolder_->setEnabled(!own.isEmpty());
}

void SettingsDialog::showScale() {
    restart_->setVisible(prefs::scale() != prefs::runningScale());
    constexpr int kTitle = 32;   // the window's title bar
    const QSize needs = window_.sizeNeeded() + QSize(0, kTitle), room = screen()->availableSize() * (prefs::runningScale() / 100.0);
    auto* items = qobject_cast<QStandardItemModel*>(scale_->model());
    for (int i = 0; items && i < scale_->count(); ++i) {
        const int percent = scale_->itemData(i).toInt();
        const bool fits = percent <= 100 || (needs.width() * percent <= room.width() * 100 && needs.height() * percent <= room.height() * 100);
        items->item(i)->setEnabled(fits);
        items->item(i)->setToolTip(fits ? QString() : "Too big for this screen");
    }
}

void SettingsDialog::resetToDefaults() {
    setDefaultRoll(100);
    QSettings settings;
    for (const char* key : {"theme", "darkMode", "appStyle", "update/skip"}) settings.remove(key);
    window_.applyTheme(theme::saved(), theme::savedShape());
    window_.setAutoDps(true);
    effects::setTalentPage(true);
    effects::setSlateAnimations(true);
    updater::setCheckOnStart(true);
    linkhandler::setRegistrationWanted(true);
    const prefs::Dummy before = prefs::dummy();
    prefs::reset();
    window_.dummyChanged(before);
    window_.autosaveChanged();
    window_.watchChanged();
    window_.resetSummary();
    refresh();
}

void SettingsDialog::refresh() {
    setDefaultRoll(defaultroll::percent());
    showGameFolder();
    showBuildsFolder();
    showScale();
    for (const auto& show : values_) show();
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

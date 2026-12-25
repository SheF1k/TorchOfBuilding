#pragma once
// The Settings window (owner, 2026-12-24): every app setting in one place, a pane each on the left (General, Builds,
// Crafting, Theme, Dummy, Performance, Privacy). Each change applies and is remembered at once, so there is only Close, and Reset to
// defaults for all of them (owner, 2026-12-24). Switches that belong to
// one panel ("Affix DPS %", Details, the Summary's sections) stay on it.
#include "Preferences.h"
#include "Theme.h"

#include <QDialog>

#include <functional>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QVBoxLayout;

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    // What only the main window can do or knows.
    struct Window {
        std::function<void(const QString& theme, theme::Shape shape)> applyTheme;
        std::function<bool()> autoDps;
        std::function<void(bool)> setAutoDps;
        std::function<QString()> gameLog;       // the log found, empty when the game folder is not set
        std::function<void()> chooseGameFolder;
        std::function<void()> defaultRollChanged;
        std::function<QString()> buildsFolder;   // where builds are saved now
        std::function<void()> autosaveChanged, watchChanged;
        std::function<void(const prefs::Dummy& before)> dummyChanged;
        std::function<void()> resetSummary;      // the Summary's folded and hidden sections
        std::function<QSize()> sizeNeeded;       // the smallest the window goes, to offer only sizes the screen has room for
        std::function<void()> restart;
    };
    SettingsDialog(Window window, QWidget* parent);

    void refresh();   // every control as the settings are now (each time it opens)
    void showPane(const QString& name);   // by its name in the list
    // Every setting as in a fresh install, but the game folder and the Privacy pane's: those are answers, not tastes.
    // Also the Summary's sections and a version skipped in the update window.
    void resetToDefaults();

private:
    QVBoxLayout* addPane(const QString& name);
    QCheckBox* addCheck(QVBoxLayout* pane, const QString& text, const QString& note, const char* name,
                        std::function<bool()> now, std::function<void(bool)> set);
    // A name with its control beside it; `now` gives the value to show, a player's change goes to `set`.
    QComboBox* addChoice(QVBoxLayout* pane, const QString& text, const char* name, const std::vector<std::pair<QString, int>>& choices,
                         std::function<int()> now, std::function<void(int)> set);
    QSpinBox* addNumber(QVBoxLayout* pane, const QString& text, const char* name, int low, int high, std::function<int()> now,
                        std::function<void(int)> set);
    void addNamed(QVBoxLayout* pane, const QString& text, QWidget* control);
    void addNote(QVBoxLayout* pane, const QString& text, int indent = 0);
    void addHeading(QVBoxLayout* pane, const QString& text);
    // "Restart now", shown while a setting taken at the start is not the running one.
    QWidget* addRestart(QVBoxLayout* pane, const char* name);
    void addGeneral();
    void addLanguage(QVBoxLayout* pane);
    void addBuilds();
    void addCrafting();
    void addTheme();
    void addScale(QVBoxLayout* pane);
    void addDummy();
    void addPerformance();
    void addPrivacy();
    void setDefaultRoll(int percent);
    void showGameFolder();
    void showBuildsFolder();
    void showScale();
    void showLanguage();

    Window window_;
    QListWidget* names_;
    QStackedWidget* panes_;
    QSlider* rollSlider_ = nullptr;
    QSpinBox* rollBox_ = nullptr;
    QLabel* gameFolder_ = nullptr;
    QLabel* buildsFolder_ = nullptr;
    QPushButton* usualFolder_ = nullptr;
    QComboBox* scale_ = nullptr;
    QWidget* restart_ = nullptr;   // shown while the size picked is not the running one
    QWidget* languageRestart_ = nullptr;
    QButtonGroup* themes_ = nullptr;
    QButtonGroup* shapes_ = nullptr;
    std::vector<std::pair<QCheckBox*, std::function<bool()>>> checks_;
    std::vector<std::function<void()>> values_;   // each shows its control's setting as it is now
};

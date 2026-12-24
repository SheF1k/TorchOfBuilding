#pragma once
// The Settings window (owner, 2026-12-24): every app setting in one place, a pane each on the left (General, Theme,
// Performance, Privacy). Each change applies and is remembered at once, so there is only Close. Switches that belong to
// one panel ("Affix DPS %", Details, the Summary's sections) stay on it.
#include "Theme.h"

#include <QDialog>

#include <functional>

class QButtonGroup;
class QCheckBox;
class QLabel;
class QListWidget;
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
    };
    SettingsDialog(Window window, QWidget* parent);

    void refresh();   // every control as the settings are now (each time it opens)
    void showPane(const QString& name);

private:
    QVBoxLayout* addPane(const QString& name);
    QCheckBox* addCheck(QVBoxLayout* pane, const QString& text, const QString& note, const char* name,
                        std::function<bool()> now, std::function<void(bool)> set);
    void addNote(QVBoxLayout* pane, const QString& text, int indent = 0);
    void addHeading(QVBoxLayout* pane, const QString& text);
    void addGeneral();
    void addTheme();
    void addPerformance();
    void addPrivacy();
    void setDefaultRoll(int percent);
    void showGameFolder();

    Window window_;
    QListWidget* names_;
    QStackedWidget* panes_;
    QSlider* rollSlider_ = nullptr;
    QSpinBox* rollBox_ = nullptr;
    QLabel* gameFolder_ = nullptr;
    QButtonGroup* themes_ = nullptr;
    QButtonGroup* shapes_ = nullptr;
    std::vector<std::pair<QCheckBox*, std::function<bool()>>> checks_;
};

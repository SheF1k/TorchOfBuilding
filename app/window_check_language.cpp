// The window check's language run (Lang.h), a start of its own with TOB_LANG=zh_CN: Settings and the Gear tab have no English
// left but what is known to be (kEnglish and the game lines tlidb's pages do not have, listed in the report), and the build is
// the same as in English.
#include "window_check.h"

#include "Editors.h"
#include "FeedbackCheck.h"
#include "GearView.h"
#include "Lang.h"
#include "MainWindow.h"
#include "SettingsDialog.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFontDatabase>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTabWidget>

#include <set>

namespace {

using windowcheck::Check;

// Names that stay as they are: files, programs, tabs the pilot leaves in English, and units.
QString withoutKnown(QString text) {
    static const QRegularExpression known(
        "<[^>]*>|https?://\\S+|torchofbuilding://|Open in TorchOfBuilding|TorchOfBuilding|Torchlight Infinite|TLI Companion|UE_game\\.log|Saved\\\\Logs|"
        "GitHub|Windows|OLED|DPS|Ctrl|Shift|Delete|F5|\\b\\d+x\\b|\\b\\d+(\\.\\d+)?\\s?[KMBTs]\\b|\\b[LRMO]\\b|English|"
        "Language|draft|issue|\\bID\\b|Custom modifiers|Advanced Dummy|Dummy|"
        "File > Open|Summary|Config|Crafter|Netherrealm|Talents|Import from Game|Recalculate|"
        "\\b[A-Z]:\\\\\\S*(?: \\S+)*");
    return text.remove(known);
}
bool english(const QString& text) {
    static const QRegularExpression word("[A-Za-z]{2,}");
    return withoutKnown(text).contains(word);
}

// What a widget and all in it show or say on hover, but for text the player typed or the build holds.
QStringList textsIn(const QWidget& page) {
    QStringList out;
    for (const QWidget* w : page.findChildren<QWidget*>()) {
        out << w->toolTip();
        if (const auto* label = qobject_cast<const QLabel*>(w)) out << label->text();
        else if (const auto* button = qobject_cast<const QAbstractButton*>(w)) out << button->text();
        else if (const auto* edit = qobject_cast<const QLineEdit*>(w)) out << edit->placeholderText();
        else if (const auto* box = qobject_cast<const QComboBox*>(w))
            for (int i = 0; i < box->count(); ++i) out << box->itemText(i);
        else if (const auto* list = qobject_cast<const QListWidget*>(w))
            for (int i = 0; i < list->count(); ++i) out << list->item(i)->text();
        else if (const auto* group = qobject_cast<const QGroupBox*>(w)) out << group->title();
    }
    out.removeAll(QString());
    out.removeDuplicates();
    return out;
}

void checkPage(const QWidget& page, const QString& what, const Check& check) {
    const QStringList texts = textsIn(page);
    QStringList left;
    for (const QString& t : texts)
        if (english(t)) left << "\"" + t + "\"";
    check(texts.size() > 5 && left.isEmpty(), QString("%1: %2 texts, none in English %3").arg(what).arg(texts.size()).arg(left.join(", ")));
}

void checkLines(const Check& check) {
    QStringList numbers;
    check(lang::key("Adds 12(10-15) - (3–4) Damage", &numbers) == "Adds # - # Damage" && numbers == QStringList({"12(10-15)", "(3–4)"}),
          "a line's rolls and ranges are told from its words");
    check(lang::line("+52 Max Life") != "+52 Max Life" && lang::line("+52 Max Life").contains("+52"), "a rolled line keeps its roll: " + lang::line("+52 Max Life"));
    const QString taken = lang::line("-30% additional damage taken while Energy Shield is active");
    check(taken.contains("-30%") && !english(taken), "a line whose range is below zero is found by its roll: " + taken);
    check(lang::name("Belt") == QString::fromUtf8("腰带"), "gear types have their names");
    check(lang::line("No such line 5") == "No such line 5", "a line without a translation stays as it is");
}

} // namespace

void windowcheck::language(MainWindow& w, const Check& check, QStringList& lines) {
    check(lang::running() == "zh_CN" && !lang::english(), "the app runs in Simplified Chinese");
    checkLines(check);

    // The Settings window.
    setting(w, "settingLanguageRestart");
    auto* dialog = w.findChild<SettingsDialog*>();
    auto* language = dialog ? dialog->findChild<QComboBox*>("settingLanguage") : nullptr;
    auto* restart = dialog ? dialog->findChild<QWidget*>("settingLanguageRestart") : nullptr;
    auto* gear = w.findChild<GearEditor*>();
    check(language && restart && gear, "the language setting and the Gear tab are there");
    if (!language || !restart || !gear) return;
    checkPage(*dialog, "Settings", check);
    check(language->itemText(1).contains("draft") && !language->itemText(0).contains("draft"), "Chinese is marked as a draft: " + language->itemText(1));
    if (auto* suggest = setting(w, "settingSuggestWording")) {
        suggest->click();
        auto* report = dialog->findChild<QDialog*>("translationDialog");
        check(report && report->isVisible(), "Suggest a better translation opens its window");
        if (report) {
            checkPage(*report, "the suggestion window", check);
            checkTranslationReport(*report, check);
            if (const QString shots = qEnvironmentVariable("TOB_LANGUAGE_SHOT"); !shots.isEmpty()) report->setObjectName("translationShot");
            else report->close();
        }
    } else check(false, "Settings has Suggest a better translation");
    language->setCurrentIndex(1);
    check(lang::saved() == "zh_CN" && restart->parentWidget()->isHidden(), "picking the running language asks for no restart");
    language->setCurrentIndex(0);
    check(lang::saved() == "en" && !restart->parentWidget()->isHidden(), "another one is kept and offers a restart");

    // The Gear tab: its own words, then every item's name and card.
    for (QTabWidget* tabs : w.findChildren<QTabWidget*>())
        if (tabs->objectName() == "editTabs")
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i) == "Gear") tabs->setCurrentIndex(i);
    QApplication::processEvents();
    std::set<QString> missing;
    int rows = 0, found = 0, items = 0;
    for (ItemTile* tile : gear->findChildren<ItemTile*>()) {
        if (tile->id() <= 0) continue;
        ++items;
        const ItemCard before = gear->cardFor(tile->id()), after = inLanguage(before);
        for (const QString& t : {after.name, after.typeLine})
            if (english(t)) missing.insert("name: " + t);
        for (const auto& [section, heading] : after.headings)
            if (english(heading)) missing.insert("heading: " + heading);
        for (std::size_t i = 0; i < after.rows.size(); ++i)
            for (const QString& t : {after.rows[i].text, after.rows[i].detailText}) {
                if (t.isEmpty()) continue;
                ++rows;
                if (english(t)) missing.insert(t);
                else ++found;
            }
    }
    checkPage(*gear, "the Gear tab", check);
    for (const QString& m : missing) lines << "     in English: " + m;
    check(items > 0 && found * 100 >= rows * 95, QString("item cards: %1 of %2 rows of %3 items are translated").arg(found).arg(rows).arg(items));

    // Shown in Chinese, kept in English.
    const auto* undo = action(w, "Undo");
    check(undo && !undo->isEnabled() && !w.windowTitle().contains('*'), "showing it changes nothing in the build");
    QStringList labels = gear->inventoryLabels();
    check(!labels.isEmpty() && !labels.join(' ').contains(QRegularExpression("\\p{Han}")), "the build's items keep their English names");
    // The search box finds an item by either language's words.
    if (const auto tiles = gear->findChildren<ItemTile*>(); !tiles.isEmpty()) {
        const int all = gear->inventoryShown();
        gear->searchInventory("+");
        const int both = gear->inventoryShown();
        gear->searchInventory(QString::fromUtf8("伤害"));
        const int chinese = gear->inventoryShown();
        gear->searchInventory("Damage");
        const int en = gear->inventoryShown();
        gear->searchInventory({});
        lines << QString("     inventory: %1 items, %2 with a +, %3 by the Chinese word, %4 by the English one").arg(all).arg(both).arg(chinese).arg(en);
        check(all == 0 || (chinese > 0 && en > 0), "the inventory search takes both languages");
    }

    // Dev: TOB_LANGUAGE_SHOT=<folder> saves the Settings panes, the Gear tab and its cards.
    const QString dir = qEnvironmentVariable("TOB_LANGUAGE_SHOT");
    if (dir.isEmpty()) return;
    // The offscreen platform knows no fonts: the ones the real window has (lang::start).
    const QDir fonts(qEnvironmentVariable("WINDIR") + "/Fonts");
    for (const char* file : {"segoeui.ttf", "msyh.ttc", "msyhbd.ttc"}) QFontDatabase::addApplicationFont(fonts.filePath(file));
    QFont font("Segoe UI", 9);
    font.setFamilies({"Segoe UI", "Microsoft YaHei"});
    QApplication::setFont(font);
    for (QWidget* widget : w.findChildren<QWidget*>()) {   // those that took a font of their own before
        QFont own = widget->font();
        own.setFamilies(font.families());
        widget->setFont(own);
    }
    QApplication::processEvents();
    w.grab().save(QDir(dir).filePath("gear.png"));
    if (auto* popup = gear->findChild<ItemCardPopup*>()) {
        int shot = 0;
        for (ItemTile* tile : gear->findChildren<ItemTile*>()) {
            if (tile->id() <= 0) continue;
            popup->setDetails(++shot % 2 == 0);
            emit tile->hovered();
            QApplication::processEvents();
            popup->grab().save(QDir(dir).filePath(QString("card_%1.png").arg(shot)));
        }
        popup->hide();
    }
    auto* panes = dialog->findChild<QListWidget*>("settingsPanes");
    dialog->show();
    for (int i = 0; i < panes->count(); ++i) {
        panes->setCurrentRow(i);
        QApplication::processEvents();
        dialog->grab().save(QDir(dir).filePath(QString("settings_%1.png").arg(i + 1)));
    }
    if (auto* report = dialog->findChild<QDialog*>("translationShot")) {
        report->grab().save(QDir(dir).filePath("suggest.png"));
        report->close();
    }
    dialog->close();
}

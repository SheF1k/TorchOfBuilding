#pragma once
// "Suggest a better translation" (owner, 2026-12-25): the app's words in other languages are drafts (Lang.h), and players
// who speak the language correct them. A suggestion is sent as a report of the kind "translation" (Feedback.h): a public
// GitHub issue, only when Send is pressed.
#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;

class TranslationReport : public QDialog {
    Q_OBJECT

public:
    explicit TranslationReport(QWidget* parent = nullptr);

private:
    void send();

    QLineEdit* shown_;    // the text as the app has it now
    QLineEdit* better_;
    QLineEdit* why_;
    QLabel* status_;
    QPushButton* send_;
};

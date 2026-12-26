#include "TranslationReport.h"

#include "Feedback.h"
#include "Lang.h"
#include "Theme.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <nlohmann/json.hpp>

TranslationReport::TranslationReport(QWidget* parent) : QDialog(parent) {
    setObjectName("translationDialog");
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Suggest a better translation"));
    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("The app's own words are a draft: labels, buttons and messages. Item names and affixes come from the "
                                "game.\n\nThis opens a public issue on GitHub with what you write below, the app's version and your "
                                "Windows version. Leave out anything private."));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto* form = new QFormLayout;
    const auto row = [&](const QString& name, const char* id, const QString& hint) {
        auto* edit = new QLineEdit;
        edit->setObjectName(id);
        edit->setPlaceholderText(hint);
        edit->setMaxLength(500);
        form->addRow(name, edit);
        return edit;
    };
    shown_ = row(tr("Text now"), "translationShown", tr("The text as the app shows it"));
    better_ = row(tr("Better wording"), "translationBetter", tr("How it should read"));
    why_ = row(tr("Note (optional)"), "translationWhy", tr("Why, or where you saw it"));
    layout->addLayout(form);
    status_ = new QLabel;
    status_->setObjectName("translationStatus");
    status_->setWordWrap(true);
    status_->setOpenExternalLinks(true);
    layout->addWidget(status_);
    layout->addStretch(1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    send_ = buttons->addButton(tr("Send"), QDialogButtonBox::ActionRole);
    send_->setObjectName("translationSend");
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(send_, &QPushButton::clicked, this, &TranslationReport::send);
    const auto update = [this] { send_->setEnabled(!shown_->text().trimmed().isEmpty() && !better_->text().trimmed().isEmpty()); };
    connect(shown_, &QLineEdit::textChanged, this, update);
    connect(better_, &QLineEdit::textChanged, this, update);
    update();
    resize(560, 320);
}

// The issue is read by the maintainers: its own words are English, whatever the app speaks.
void TranslationReport::send() {
    feedback::Report report;
    const QString shown = shown_->text().simplified(), why = why_->text().simplified();
    report.title = lang::running() + " wording: " + (shown.size() > 80 ? shown.left(79) + QChar(0x2026) : shown);
    report.description = "Language: " + lang::running() + "\nText now: " + shown + "\nBetter: " + better_->text().simplified() +
                         (why.isEmpty() ? QString() : "\nNote: " + why);
    nlohmann::json body = feedback::reportPayload(report);
    body["kind"] = "translation";
    send_->setEnabled(false);
    status_->setText(tr("Sending..."));
    feedback::post(this, "/v1/report", body, [this](bool ok, const nlohmann::json& reply, const QString& error) {
        if (!ok) {
            status_->setText("<span style='color:" + theme::css(theme::current().error) + "'>" + tr("Not sent: %1").arg(error.toHtmlEscaped()) + "</span>");
            send_->setEnabled(true);
            return;
        }
        const QString issue = reply.contains("issue") && reply["issue"].is_string() ? QString::fromStdString(reply["issue"].get<std::string>()) : QString();
        status_->setText(tr("Sent, thank you. You can suggest another one.") + " <a href='" + issue.toHtmlEscaped() + "'>GitHub</a>");
        for (QLineEdit* edit : {shown_, better_, why_}) edit->clear();   // ready for the next; Send waits for it
        shown_->setFocus();
    });
}

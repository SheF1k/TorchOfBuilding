#include "Feedback.h"
#include "Theme.h"
#include "Wording.h"

#include <QCoreApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFormLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QSysInfo>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <nlohmann/json.hpp>

#ifndef TOB_VERSION
#define TOB_VERSION "dev"
#endif
#ifndef TOB_FEEDBACK_URL
#define TOB_FEEDBACK_URL ""
#endif

namespace feedback {

namespace {

constexpr const char* kPrivacyUrl = "https://github.com/tlidpscalc/TorchOfBuilding/blob/main/PRIVACY.md";
constexpr const char* kIssuesUrl = "https://github.com/tlidpscalc/TorchOfBuilding/issues";

std::string utf8(const QString& s) { return s.toStdString(); }

QNetworkAccessManager& network() {
    static QNetworkAccessManager* manager = new QNetworkAccessManager;   // lives as long as the app
    return *manager;
}

// The Worker takes PNGs up to 4 MB: a very large window is scaled down until it fits.
QByteArray screenshotPng(QWidget* of) {
    QImage image = of->grab().toImage();
    for (int i = 0; i < 4; ++i) {
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        if (bytes.size() < 3'500'000) return bytes;
        image = image.scaledToWidth(image.width() * 3 / 4, Qt::SmoothTransformation);
    }
    return {};
}

} // namespace

QString endpoint() {
    QString url = qEnvironmentVariable("TOB_FEEDBACK_URL");
    if (url.isEmpty()) url = QString::fromUtf8(TOB_FEEDBACK_URL);
    while (url.endsWith('/')) url.chop(1);
    return url;
}

bool enabled() { return !endpoint().isEmpty(); }

QString installId() {
    QSettings settings;
    QString id = settings.value("feedback/installId").toString();
    if (QUuid::fromString(id).isNull()) {
        id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        settings.setValue("feedback/installId", id);
    }
    return id;
}

void resetInstallId() { QSettings().remove("feedback/installId"); }

Consent consent() {
    const QString v = QSettings().value("feedback/shareBuilds").toString();
    return v == "yes" ? Consent::Yes : v == "no" ? Consent::No : Consent::Unasked;
}

void setConsent(bool yes) { QSettings().setValue("feedback/shareBuilds", yes ? "yes" : "no"); }

void post(QObject* context, const QString& path, const nlohmann::json& body, Done done) {
    QNetworkRequest request(QUrl(endpoint() + path));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader, QString("TorchOfBuilding/" TOB_VERSION));
    request.setTransferTimeout(30'000);
    QNetworkReply* reply = network().post(request, QByteArray::fromStdString(body.dump()));
    QPointer<QObject> alive(context);
    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, alive, done = std::move(done)] {
        reply->deleteLater();
        if (!alive) return;
        const QByteArray bytes = reply->readAll();
        const nlohmann::json json = nlohmann::json::parse(bytes.toStdString(), nullptr, false);
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::NoError && status >= 200 && status < 300)
            return done(true, json.is_discarded() ? nlohmann::json::object() : json, {});
        QString error = json.is_object() && json.contains("error") && json["error"].is_string()
                            ? QString::fromStdString(json["error"].get<std::string>())
                            : reply->errorString();
        if (status) error = QString("%1 (HTTP %2)").arg(error).arg(status);
        done(false, nlohmann::json::object(), wording::capital(error));
    });
}

nlohmann::json reportPayload(const Report& report) {
    nlohmann::json body = {
        {"installId", utf8(installId())},
        {"app", TOB_VERSION},
        {"os", utf8(QSysInfo::prettyProductName())},
        {"kind", report.crash ? "crash" : "bug"},
        {"title", utf8(report.title.trimmed())},
        {"description", utf8(report.description.trimmed())},
        {"expected", utf8(report.expected.trimmed())},
        {"dps", utf8(report.dps)},
    };
    if (report.build) body["build"] = *report.build;
    if (!report.screenshotPng.isEmpty()) body["screenshot"] = report.screenshotPng.toBase64().toStdString();
    return body;
}

nlohmann::json buildPayload(const BuildUpload& upload) {
    nlohmann::json unsupported = nlohmann::json::array(), notes = nlohmann::json::array();
    for (const QString& l : upload.unsupported) unsupported.push_back(utf8(l));
    for (const QString& n : upload.logNotes) notes.push_back(utf8(n));
    nlohmann::json body = {
        {"installId", utf8(installId())},
        {"app", TOB_VERSION},
        {"build", upload.build ? *upload.build : nlohmann::json::object()},
        {"dps", upload.dps},
        {"hero", utf8(upload.hero)},
        {"skill", utf8(upload.skill)},
        {"unsupported", unsupported},
    };
    if (!notes.empty() || (upload.gameSheet && !upload.gameSheet->empty())) {
        body["log"] = {{"notes", notes}};
        if (upload.gameSheet && !upload.gameSheet->empty()) body["log"]["sheet"] = *upload.gameSheet;
    }
    return body;
}

void shareBuild(QObject* context, const BuildUpload& upload) {
    if (!enabled() || consent() != Consent::Yes || !upload.build) return;
    post(context, "/v1/builds", buildPayload(upload), [](bool, const nlohmann::json&, const QString&) {});
}

bool finishUploads(int ms) {
    auto idle = [] {
        for (const QNetworkReply* reply : network().findChildren<QNetworkReply*>())
            if (reply->isRunning()) return false;
        return true;
    };
    if (idle()) return true;
    QElapsedTimer clock;
    clock.start();
    QEventLoop loop;
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
        if (idle() || clock.elapsed() >= ms) loop.quit();
    });
    tick.start(20);
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    return idle();
}

bool askConsent(QWidget* parent) {
    QMessageBox box(parent);
    box.setWindowTitle(QCoreApplication::translate("Feedback", "Help improve TorchOfBuilding"));
    box.setTextFormat(Qt::RichText);
    box.setText(
        QCoreApplication::translate("Feedback", "<p>May TorchOfBuilding send your builds when you save them, to show which affixes players use that the "
        "calculator cannot read yet?</p>"
        "<p>It sends the build file, its DPS, the affix lines it left out and, after <i>Import from game</i>, the items "
        "it could not read and your in-game sheet's numbers. It never sends your game log, your name or your "
        "character's name; uploads carry only a random id made on this PC.</p>"
        "<p>You can change this any time under <i>Settings</i>. <a href='%1'>Privacy</a></p>").arg(kPrivacyUrl));
    box.setTextInteractionFlags(Qt::TextBrowserInteraction);
    QPushButton* yes = box.addButton(QCoreApplication::translate("Feedback", "Share builds"), QMessageBox::AcceptRole);
    box.addButton(QCoreApplication::translate("Feedback", "No thanks"), QMessageBox::RejectRole);
    box.exec();
    const bool shared = box.clickedButton() == yes;
    setConsent(shared);
    return shared;
}

void openReportDialog(QWidget* parent, QWidget* screenshotOf, const nlohmann::json* build, const QString& dps, bool crash) {
    // The picture is taken before the dialog opens, so it shows the window, not the dialog.
    const QByteArray shot = screenshotOf ? screenshotPng(screenshotOf) : QByteArray();
    auto* dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("reportDialog");
    dialog->setWindowTitle(crash ? QCoreApplication::translate("Feedback", "Report a crash") : QCoreApplication::translate("Feedback", "Report a bug"));
    auto* layout = new QVBoxLayout(dialog);
    auto* intro = new QLabel(
        QString(crash ? QCoreApplication::translate("Feedback", "<p>TorchOfBuilding closed unexpectedly last time. What were you doing when it happened?</p>") : "") +
        QCoreApplication::translate("Feedback", "<p>This opens a <b>public</b> issue on <a href='%1'>GitHub</a> with what you write below, the "
        "app's version and your Windows version. Leave out anything private. "
        "<a href='%2'>Privacy</a></p>").arg(kIssuesUrl, kPrivacyUrl));
    intro->setWordWrap(true);
    intro->setOpenExternalLinks(true);
    layout->addWidget(intro);

    auto* form = new QFormLayout;
    auto* title = new QLineEdit;
    title->setObjectName("reportTitle");
    title->setPlaceholderText(crash ? QCoreApplication::translate("Feedback", "Crashed when ...") : QCoreApplication::translate("Feedback", "E.g. Gale Slash DPS too high with Thunder Manipulator"));
    title->setMaxLength(120);
    auto* text = new QPlainTextEdit;
    text->setObjectName("reportText");
    text->setPlaceholderText(QCoreApplication::translate("Feedback", "What happened, and how to make it happen again"));
    auto* expected = new QLineEdit;
    expected->setObjectName("reportExpected");
    expected->setPlaceholderText(QCoreApplication::translate("Feedback", "E.g. the in-game dummy read 6.1T, or the sheet's Crit Chance is 71%"));
    form->addRow(QCoreApplication::translate("Feedback", "Title"), title);
    form->addRow(QCoreApplication::translate("Feedback", "What happened"), text);
    form->addRow(QCoreApplication::translate("Feedback", "Expected"), expected);
    layout->addLayout(form);

    auto* withBuild = new QCheckBox(QCoreApplication::translate("Feedback", "Attach this build (it will be public)"));
    withBuild->setObjectName("reportBuild");
    withBuild->setChecked(build != nullptr);
    withBuild->setEnabled(build != nullptr);
    auto* withShot = new QCheckBox(QCoreApplication::translate("Feedback", "Attach a picture of the window"));
    withShot->setObjectName("reportShot");
    withShot->setChecked(!shot.isEmpty());
    withShot->setEnabled(!shot.isEmpty());
    layout->addWidget(withBuild);
    layout->addWidget(withShot);
    auto* status = new QLabel;
    status->setObjectName("reportStatus");
    status->setWordWrap(true);
    status->setOpenExternalLinks(true);
    layout->addWidget(status);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QPushButton* send = buttons->button(QDialogButtonBox::Ok);
    send->setText(QCoreApplication::translate("Feedback", "Send"));
    send->setObjectName("reportSend");
    layout->addWidget(buttons);
    auto update = [=] { send->setEnabled(!title->text().trimmed().isEmpty() && !text->toPlainText().trimmed().isEmpty()); };
    QObject::connect(title, &QLineEdit::textChanged, dialog, update);
    QObject::connect(text, &QPlainTextEdit::textChanged, dialog, update);
    update();
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    // The build is copied now: the player may keep editing while the report is on its way.
    const nlohmann::json buildCopy = build ? *build : nlohmann::json();
    QObject::connect(send, &QPushButton::clicked, dialog, [=] {
        Report report;
        report.crash = crash;
        report.title = title->text();
        report.description = text->toPlainText();
        report.expected = expected->text();
        report.dps = dps;
        if (withBuild->isChecked() && !buildCopy.is_null()) report.build = &buildCopy;
        if (withShot->isChecked()) report.screenshotPng = shot;
        send->setEnabled(false);
        status->setText(QCoreApplication::translate("Feedback", "Sending..."));
        post(dialog, "/v1/report", reportPayload(report), [=](bool ok, const nlohmann::json& reply, const QString& error) {
            if (!ok) {
                status->setText("<span style='color:" + theme::css(theme::current().error) + "'>" + QCoreApplication::translate("Feedback", "Not sent: %1").arg(error.toHtmlEscaped()) + "</span>");
                send->setEnabled(true);
                return;
            }
            const QString issue = reply.contains("issue") && reply["issue"].is_string()
                                      ? QString::fromStdString(reply["issue"].get<std::string>()) : QString();
            status->setText(QCoreApplication::translate("Feedback", "Sent, thank you. <a href='%1'>Follow it on GitHub</a>").arg(issue.toHtmlEscaped()));
            send->hide();
            buttons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("Feedback", "Close"));
        });
    });
    dialog->resize(620, 460);
    dialog->show();
}

bool lastRunCrashed() { return QSettings().value("session/running", false).toBool(); }

void markRunning(bool running) {
    QSettings settings;
    settings.setValue("session/running", running);
    settings.sync();
}

} // namespace feedback

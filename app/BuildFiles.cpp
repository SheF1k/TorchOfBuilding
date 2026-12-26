#include "BuildFiles.h"

#include "Preferences.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace buildfiles {

bool write(const QString& path, const QByteArray& text, QString* error) {
    QSaveFile out(path);
    const bool ok = out.open(QIODevice::WriteOnly | QIODevice::Text) && out.write(text) == text.size() && out.commit();
    if (!ok && error) *error = out.errorString();
    return ok;
}

QString backupsFolder() { return QDir(prefs::dataFolder()).filePath("backups"); }

QString backupsFolderOf(const QString& path) {
    // Two builds of one name in different folders are kept apart by a few digits of the whole path's hash.
    const QFileInfo file(path);
    const QByteArray hash = QCryptographicHash::hash(file.absoluteFilePath().toLower().toUtf8(), QCryptographicHash::Sha1).toHex().left(6);
    return QDir(backupsFolder()).filePath(file.completeBaseName() + " (" + QString::fromLatin1(hash) + ")");
}

bool isBackup(const QString& path) {
    return QFileInfo(path).absoluteFilePath().startsWith(QDir(backupsFolder()).absolutePath() + "/", Qt::CaseInsensitive);
}

bool backUp(const QString& path, const QByteArray& text, int keep) {
    if (keep <= 0) return true;
    QFile old(path);
    if (!old.exists()) return true;
    if (!old.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    if (old.readAll() == text) return true;
    old.close();
    const QDir folder(backupsFolderOf(path));
    if (!folder.mkpath(".")) return false;
    // Named by when that version was replaced, so the names sort by age; milliseconds keep two quick saves apart.
    const QString name = QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss-zzz") + ".json";
    if (!QFile::copy(path, folder.filePath(name))) return false;
    QStringList kept = folder.entryList({"*.json"}, QDir::Files, QDir::Name);
    while (kept.size() > keep) QFile::remove(folder.filePath(kept.takeFirst()));
    return true;
}

}  // namespace buildfiles

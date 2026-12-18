#include "launcher.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

QString entryPath(const QString &dataDirectory) {
    return dataDirectory + "/applications/secops.desktop";
}

QString iconPath(const QString &dataDirectory) {
    return dataDirectory + "/icons/hicolor/scalable/apps/secops.svg";
}

QString write(const QString &path, const QByteArray &content) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return QString("Could not create %1").arg(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit())
        return QString("Could not write %1: %2").arg(path, file.errorString());
    return {};
}

// A value in a desktop entry keeps its backslashes by doubling them.
QString escaped(QString value) {
    return value.replace('\\', "\\\\");
}

} // namespace

QString Launcher::program() {
    // The AppImage runtime names the file it was started from; the binary
    // inside it lives in a mount that is gone when the app closes.
    const QString image = qEnvironmentVariable("APPIMAGE");
    if (!image.isEmpty() && QFileInfo(image).isFile())
        return QFileInfo(image).absoluteFilePath();
    return QCoreApplication::applicationFilePath();
}

QString Launcher::dataDirectory() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
}

QString Launcher::quoted(const QString &path) {
    // The entry format's own field codes start with a percent sign.
    QString text = path;
    text.replace('%', "%%");
    static const QRegularExpression plain("^[A-Za-z0-9/._+@:,=%-]+$");
    if (plain.match(text).hasMatch())
        return text;
    // Inside double quotes, these four are written with a backslash.
    text.replace('\\', "\\\\").replace('"', "\\\"").replace('`', "\\`").replace('$', "\\$");
    return '"' + text + '"';
}

QString Launcher::install(const QString &dataDirectory, const QString &program) {
    if (dataDirectory.isEmpty())
        return "There is no data directory to install into";
    // A path with a line break cannot be written into an entry at all.
    if (program.contains('\n') || program.contains('\r') || !QFileInfo(program).isAbsolute())
        return QString("Cannot make a launcher entry for %1").arg(program);

    QFile packaged(":/secops.desktop");
    QFile icon(":/secops.svg");
    if (!packaged.open(QIODevice::ReadOnly) || !icon.open(QIODevice::ReadOnly))
        return "This build carries no launcher entry";

    // The packaged entry, running this file instead of a secops on PATH.
    QStringList lines;
    for (const QString &line : QString::fromUtf8(packaged.readAll()).split('\n', Qt::SkipEmptyParts)) {
        if (line.startsWith("Exec=")) {
            lines << "TryExec=" + escaped(program);
            lines << "Exec=" + escaped(quoted(program));
        } else if (!line.startsWith("TryExec=")) {
            lines << line;
        }
    }
    if (const QString problem = write(entryPath(dataDirectory), lines.join('\n').toUtf8() + '\n'); !problem.isEmpty())
        return problem;
    return write(iconPath(dataDirectory), icon.readAll());
}

QString Launcher::uninstall(const QString &dataDirectory) {
    for (const QString &path : {entryPath(dataDirectory), iconPath(dataDirectory)}) {
        if (QFileInfo::exists(path) && !QFile::remove(path))
            return QString("Could not remove %1").arg(path);
    }
    return {};
}

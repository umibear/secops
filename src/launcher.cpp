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

QString servicePath(const QString &dataDirectory) {
    return dataDirectory + "/systemd/user/secops-fetch.service";
}

QString timerPath(const QString &dataDirectory) {
    return dataDirectory + "/systemd/user/secops-fetch.timer";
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

QString Launcher::image() {
    // The AppImage runtime names the file it was started from; the binary
    // inside it lives in a mount that is gone when the app closes.
    const QString image = qEnvironmentVariable("APPIMAGE");
    if (!image.isEmpty() && QFileInfo(image).isFile())
        return QFileInfo(image).absoluteFilePath();
    return {};
}

QString Launcher::program() {
    const QString image = Launcher::image();
    return image.isEmpty() ? QCoreApplication::applicationFilePath() : image;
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

QString Launcher::unitQuoted(const QString &path) {
    // systemd reads a percent sign and a dollar as its own, and both are
    // written twice to mean themselves.
    QString text = path;
    text.replace('\\', "\\\\").replace('"', "\\\"").replace('%', "%%").replace('$', "$$");
    return '"' + text + '"';
}

QString Launcher::keptImage(const QString &dataDirectory) {
    return dataDirectory + "/secops/SecOps.AppImage";
}

QString Launcher::keep(const QString &dataDirectory, const QString &image) {
    if (dataDirectory.isEmpty())
        return "There is no data directory to install into";
    const QString target = keptImage(dataDirectory);
    // Run from the launcher, it is the copy already.
    if (QFileInfo(image).canonicalFilePath() == QFileInfo(target).canonicalFilePath())
        return {};
    QFile source(image);
    if (!source.open(QIODevice::ReadOnly))
        return QString("Could not read %1: %2").arg(image, source.errorString());
    if (!QDir().mkpath(QFileInfo(target).absolutePath()))
        return QString("Could not create %1").arg(QFileInfo(target).absolutePath());
    // Written beside the old copy and renamed over it, so that a launcher
    // never finds half a file, and a copy that is running keeps its own.
    QSaveFile copy(target);
    copy.setDirectWriteFallback(false);
    if (!copy.open(QIODevice::WriteOnly))
        return QString("Could not write %1: %2").arg(target, copy.errorString());
    while (!source.atEnd()) {
        const QByteArray chunk = source.read(1 << 20);
        if (source.error() != QFileDevice::NoError || copy.write(chunk) != chunk.size()) {
            copy.cancelWriting();
            return QString("Could not copy %1 to %2").arg(image, target);
        }
    }
    const auto executable = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                            | QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther
                            | QFileDevice::ExeOther;
    if (!copy.setPermissions(executable) || !copy.commit())
        return QString("Could not write %1: %2").arg(target, copy.errorString());
    return {};
}

QString Launcher::install(const QString &dataDirectory, const QString &program) {
    if (dataDirectory.isEmpty())
        return "There is no data directory to install into";
    // A path with a line break cannot be written into an entry at all.
    if (program.contains('\n') || program.contains('\r') || !QFileInfo(program).isAbsolute())
        return QString("Cannot make a launcher entry for %1").arg(program);

    QFile packaged(":/secops.desktop");
    QFile icon(":/secops.svg");
    QFile service(":/secops-fetch.service.in");
    QFile timer(":/secops-fetch.timer");
    if (!packaged.open(QIODevice::ReadOnly) || !icon.open(QIODevice::ReadOnly) || !service.open(QIODevice::ReadOnly)
        || !timer.open(QIODevice::ReadOnly))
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
    if (const QString problem = write(iconPath(dataDirectory), icon.readAll()); !problem.isEmpty())
        return problem;
    // The background fetch, running this file too. It is the user's to turn on.
    const QByteArray unit = QString::fromUtf8(service.readAll()).replace("@SECOPS_EXEC@", unitQuoted(program)).toUtf8();
    if (const QString problem = write(servicePath(dataDirectory), unit); !problem.isEmpty())
        return problem;
    return write(timerPath(dataDirectory), timer.readAll());
}

QString Launcher::uninstall(const QString &dataDirectory) {
    for (const QString &path : {entryPath(dataDirectory), iconPath(dataDirectory), servicePath(dataDirectory),
                                timerPath(dataDirectory), keptImage(dataDirectory)}) {
        if (QFileInfo::exists(path) && !QFile::remove(path))
            return QString("Could not remove %1").arg(path);
    }
    return {};
}

QString Launcher::installed(const QString &dataDirectory) {
    QFile entry(entryPath(dataDirectory));
    if (!entry.open(QIODevice::ReadOnly))
        return {};
    for (const QString &line : QString::fromUtf8(entry.readAll()).split('\n', Qt::SkipEmptyParts)) {
        if (line.startsWith("TryExec="))
            return line.mid(8).replace("\\\\", "\\");
    }
    return {};
}

bool Launcher::runsThisImage(const QString &dataDirectory) {
    const QString image = Launcher::image();
    return !image.isEmpty() && installed(dataDirectory) == image;
}

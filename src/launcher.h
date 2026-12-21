#pragma once

#include <QString>

// Puts SecOps in the app launcher for someone who runs it from a file, an
// AppImage most of all: a desktop entry and the icon under the user's own data
// directory, where every desktop's launcher looks, and the units of the
// background fetch where systemd looks, for the user to turn on. A package
// does this itself.
namespace Launcher {

// The AppImage this was started from, or nothing when it was not one.
QString image();
// What a launcher should run: the AppImage this was started from, and the
// binary itself when there is none.
QString program();
// The user's data directory, ~/.local/share unless XDG_DATA_HOME says otherwise.
QString dataDirectory();
// A path as the Exec line of a desktop entry wants it.
QString quoted(const QString &path);
// A path as the ExecStart line of a systemd unit wants it.
QString unitQuoted(const QString &path);

// Where --install keeps its own copy of an AppImage, so that the launcher does
// not depend on where the download was left.
QString keptImage(const QString &dataDirectory);

// All three return what went wrong, or nothing when it went well.
// Copies the AppImage to keptImage(), replacing an older copy whole; nothing
// to do when it is that copy already.
QString keep(const QString &dataDirectory, const QString &image);
QString install(const QString &dataDirectory, const QString &program);
// Takes out the entry, the icon, the units and the kept copy.
QString uninstall(const QString &dataDirectory);

// The file the launcher entry install() wrote runs, or nothing when there is
// no such entry.
QString installed(const QString &dataDirectory);
// Whether the launcher runs the AppImage this was started from. A newer one
// arrives as a file of its own, and the launcher keeps to the old one until
// --install is run from the new.
bool runsThisImage(const QString &dataDirectory);

} // namespace Launcher

#pragma once

#include <QString>

// Puts SecOps in the app launcher for someone who runs it from a file, an
// AppImage most of all: a desktop entry and the icon under the user's own data
// directory, where every desktop's launcher looks, and the units of the
// background fetch where systemd looks, for the user to turn on. A package
// does this itself.
namespace Launcher {

// What a launcher should run: the AppImage this was started from, and the
// binary itself when there is none.
QString program();
// The user's data directory, ~/.local/share unless XDG_DATA_HOME says otherwise.
QString dataDirectory();
// A path as the Exec line of a desktop entry wants it.
QString quoted(const QString &path);
// A path as the ExecStart line of a systemd unit wants it.
QString unitQuoted(const QString &path);

// Both return what went wrong, or nothing when it went well.
QString install(const QString &dataDirectory, const QString &program);
QString uninstall(const QString &dataDirectory);

// The file the launcher entry install() wrote runs, or nothing when there is
// no such entry.
QString installed(const QString &dataDirectory);
// Whether the launcher runs the AppImage this was started from. A newer one
// arrives as a file of its own, and the launcher keeps to the old one until
// --install is run from the new.
bool runsThisImage(const QString &dataDirectory);

} // namespace Launcher

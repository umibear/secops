#pragma once

#include <QString>

// Puts SecOps in the app launcher for someone who runs it from a file, an
// AppImage most of all: a desktop entry and the icon under the user's own data
// directory, where every desktop's launcher looks. A package does this itself.
namespace Launcher {

// What a launcher should run: the AppImage this was started from, and the
// binary itself when there is none.
QString program();
// The user's data directory, ~/.local/share unless XDG_DATA_HOME says otherwise.
QString dataDirectory();
// A path as the Exec line of a desktop entry wants it.
QString quoted(const QString &path);

// Both return what went wrong, or nothing when it went well.
QString install(const QString &dataDirectory, const QString &program);
QString uninstall(const QString &dataDirectory);

} // namespace Launcher

#pragma once

#include <QObject>
#include <QSize>
#include <QVariantMap>
#include <QWindow>

#include "store.h"

class QQuickWindow;

// Remembers how the window was left, so it comes back that way: its size,
// whether it filled the screen, the pane the keyboard was in, and which pane
// its third column showed. A tiling
// compositor sizes the window itself and is not argued with.
class WindowState : public QObject {
    Q_OBJECT

public:
    // What Main.qml is loaded with: nothing on a first run, which leaves the
    // window its own defaults.
    static QVariantMap initial(const Store *store);

    WindowState(Store *store, QQuickWindow *window, QObject *parent = nullptr);
    // Writes it down. The app does so as it quits.
    void save();

private:
    void look();

    Store *m_store;
    QQuickWindow *m_window;
    // The size it had while neither maximized nor full screen, and how it
    // was last shown: both are gone by the time a closed window is asked.
    QSize m_size;
    QWindow::Visibility m_shown = QWindow::Windowed;
};

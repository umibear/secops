#include "windowstate.h"

#include <QQuickWindow>

namespace {

const QStringList panes{"news", "vulns", "kev", "intel", "ctf"};
// The ones that share the third column of a wide window.
const QStringList sides{"kev", "intel", "ctf"};

// A size worth opening at: no smaller than the window allows, and not one a
// damaged store made up.
bool sensible(const QSize &size) {
    return size.width() >= 640 && size.height() >= 460 && size.width() <= 16384 && size.height() <= 16384;
}

} // namespace

QVariantMap WindowState::initial(const Store *store) {
    QVariantMap properties;
    const QStringList size = store->value("window:size").split('x');
    if (size.size() == 2 && sensible(QSize(size[0].toInt(), size[1].toInt()))) {
        properties.insert("width", size[0].toInt());
        properties.insert("height", size[1].toInt());
    }
    if (store->value("window:maximized") == "1")
        properties.insert("visibility", QWindow::Maximized);
    // The third column first: opening on one of its panes says so again.
    const QString side = store->value("window:side");
    if (sides.contains(side))
        properties.insert("side", side);
    const QString pane = store->value("window:pane");
    if (panes.contains(pane))
        properties.insert("pane", pane);
    return properties;
}

WindowState::WindowState(Store *store, QQuickWindow *window, QObject *parent)
    : QObject(parent), m_store(store), m_window(window) {
    connect(window, &QWindow::visibilityChanged, this, &WindowState::look);
    connect(window, &QWindow::widthChanged, this, &WindowState::look);
    connect(window, &QWindow::heightChanged, this, &WindowState::look);
    look();
}

void WindowState::look() {
    const QWindow::Visibility shown = m_window->visibility();
    if (shown == QWindow::Hidden || shown == QWindow::Minimized)
        return;
    m_shown = shown;
    if (shown == QWindow::Windowed)
        m_size = m_window->size();
}

void WindowState::save() {
    if (sensible(m_size))
        m_store->setValue("window:size", QString("%1x%2").arg(m_size.width()).arg(m_size.height()));
    m_store->setValue("window:maximized", m_shown == QWindow::Maximized ? "1" : "0");
    const QString pane = m_window->property("pane").toString();
    if (panes.contains(pane))
        m_store->setValue("window:pane", pane);
    const QString side = m_window->property("side").toString();
    if (sides.contains(side))
        m_store->setValue("window:side", side);
}

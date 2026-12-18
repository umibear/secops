#include "background.h"

#include <QDateTime>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include "announcer.h"
#include "backend.h"

namespace {

// For reading the store through a Backend that is never to fetch.
class NoTransport : public Transport {
public:
    void get(const Request &, Done done) override {
        Response none;
        none.error = "offline";
        done(none);
    }
};

Clock orNow(Clock clock) {
    return clock ? clock : Clock([] { return QDateTime::currentSecsSinceEpoch(); });
}

} // namespace

QString Background::lockPath() {
    return QFileInfo(Store::defaultPath()).absolutePath() + "/secops.lock";
}

QStringList Background::fetch(Store *store, Transport *transport, Notices *notices, Clock clock) {
    Fetcher fetcher(store, transport, orNow(std::move(clock)));
    fetcher.setEcosystems(store->list("ecosystems", Fetcher::defaultEcosystems()));
    Announcer announcer(store, &fetcher);
    announcer.setNotices(notices);

    QEventLoop loop;
    QObject::connect(&fetcher, &Fetcher::busyChanged, &loop, [&] {
        if (!fetcher.busy())
            loop.quit();
    });
    fetcher.fetchDue();
    // Nothing due, or a network that answered at once, leaves nothing to wait for.
    if (fetcher.busy())
        loop.exec();
    return fetcher.problems();
}

QByteArray Background::status(Store *store, Clock clock) {
    NoTransport network;
    Backend backend(store, &network, orNow(std::move(clock)));
    const QJsonObject status{
        {"level", backend.infocon()},
        {"headlines", backend.unreadNews()},
        {"advisories", backend.unreadVulns()},
        {"exploited", backend.unreadKev()},
        {"watched", backend.watched()},
    };
    return QJsonDocument(status).toJson(QJsonDocument::Compact);
}

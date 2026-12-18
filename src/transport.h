#pragma once

#include <QByteArray>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPair>
#include <QString>
#include <QUrl>
#include <functional>

struct Request {
    QUrl url;
    QList<QPair<QByteArray, QByteArray>> headers;
    int timeoutMs = 30000;
};

struct Response {
    int status = 0;  // the HTTP status, or 0 when there was no answer at all
    QString error;   // why there was none
    QByteArray body;
    QByteArray etag;
    QByteArray lastModified;
};

// How a request reaches the network. Tests put recorded answers behind it, so
// nothing under test ever leaves the machine.
class Transport {
public:
    using Done = std::function<void(const Response &)>;
    virtual ~Transport() = default;
    // Calls `done` once, now or later, on the calling thread.
    virtual void get(const Request &request, Done done) = 0;
};

// The real one: HTTPS through Qt, one user agent, no cookies, and a limit on
// how much a server may send.
class NetworkTransport : public QObject, public Transport {
    Q_OBJECT

public:
    explicit NetworkTransport(QObject *parent = nullptr);
    void get(const Request &request, Done done) override;

    // No source sends more than CISA's two megabytes.
    static constexpr qint64 maxBody = 16 * 1024 * 1024;

private:
    QNetworkAccessManager m_manager;
};

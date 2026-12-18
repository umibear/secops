#include "transport.h"

#include <QCoreApplication>
#include <QNetworkReply>
#include <QNetworkRequest>

NetworkTransport::NetworkTransport(QObject *parent) : QObject(parent) {}

void NetworkTransport::get(const Request &request, Done done) {
    QNetworkRequest wire(request.url);
    // Says what is asking and where to find who makes it, which SANS ISC
    // asks of its clients; CTFtime turns away a client that names nothing.
    wire.setHeader(QNetworkRequest::UserAgentHeader,
                   "secops/" + QCoreApplication::applicationVersion() + " (+https://github.com/umibear/secops)");
    wire.setTransferTimeout(request.timeoutMs);
    wire.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    wire.setMaximumRedirectsAllowed(5);
    // Nothing here is signed in to anything, so no cookie is kept or sent.
    wire.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    wire.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    for (const auto &header : request.headers)
        wire.setRawHeader(header.first, header.second);

    QNetworkReply *reply = m_manager.get(wire);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > maxBody) {
            reply->setProperty("tooLarge", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        Response response;
        response.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->property("tooLarge").toBool()) {
            response.status = 0;
            response.error = tr("the answer was too large");
        } else if (reply->error() != QNetworkReply::NoError && response.status < 400) {
            // No answer, or one that stopped half way: a part of a body is not one.
            response.status = 0;
            response.error = reply->errorString();
        } else {
            response.body = reply->readAll();
            response.etag = reply->rawHeader("ETag");
            response.lastModified = reply->rawHeader("Last-Modified");
        }
        reply->deleteLater();
        done(response);
    });
}

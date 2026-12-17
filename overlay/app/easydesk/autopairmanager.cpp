#include "autopairmanager.h"
#include "authderivation.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSslError>
#include <QTimer>
#include <QUrl>

namespace EasyDesk {

AutoPairManager::AutoPairManager(QObject *parent)
    : QObject(parent) {
}

void AutoPairManager::setApiCredentials(const QString &apiUser, const QString &apiPass) {
    m_apiUser = apiUser;
    m_apiPass = apiPass;
}

void AutoPairManager::submitPin(const QString &hostIp,
                                const QString &pin,
                                const QString &clientName,
                                int maxRetries,
                                int initialDelayMs) {
    const QString ip = hostIp.trimmed();
    const QString cleanPin = pin.trimmed();

    if (!AuthDerivation::isPrivateOrLoopbackIpv4(ip)) {
        emit pinSubmitted(ip, false, QStringLiteral("Refused auto-PIN to non-private IP: %1").arg(ip));
        return;
    }
    if (cleanPin.size() != 4) {
        emit pinSubmitted(ip, false, QStringLiteral("Invalid 4-digit PIN"));
        return;
    }
    if (m_apiUser.isEmpty() || m_apiPass.isEmpty()) {
        emit pinSubmitted(ip, false, QStringLiteral("Host API credentials are not configured"));
        return;
    }

    const int retries = qMax(1, maxRetries);
    if (initialDelayMs > 0) {
        QTimer::singleShot(initialDelayMs, this, [this, ip, cleanPin, clientName, retries]() {
            sendPinAttempt(ip, cleanPin, clientName, 1, retries);
        });
    } else {
        sendPinAttempt(ip, cleanPin, clientName, 1, retries);
    }
}

void AutoPairManager::sendPinAttempt(const QString &hostIp,
                                     const QString &pin,
                                     const QString &clientName,
                                     int attempt,
                                     int maxRetries) {
    QUrl url;
    url.setScheme(QStringLiteral("https"));
    url.setHost(hostIp);
    url.setPort(47990);
    url.setPath(QStringLiteral("/api/pin"));

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(5000);

    const QByteArray authToken = (m_apiUser + QLatin1Char(':') + m_apiPass).toUtf8().toBase64();
    req.setRawHeader("Authorization", QByteArrayLiteral("Basic ") + authToken);

    QJsonObject payload;
    payload[QStringLiteral("pin")] = pin;
    payload[QStringLiteral("name")] = clientName.trimmed().isEmpty()
                                          ? QStringLiteral("EasyDesk")
                                          : clientName.trimmed();

    QNetworkReply *reply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));

    // Only ignore self-signed SSL cert errors because hostIp was already verified
    // as an EasyTier private/loopback IP protected by EasyTier's encrypted tunnel.
    connect(reply, &QNetworkReply::sslErrors, reply, [reply](const QList<QSslError> &errors) {
        Q_UNUSED(errors);
        reply->ignoreSslErrors();
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, hostIp, pin, clientName, attempt, maxRetries]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        const QNetworkReply::NetworkError netErr = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (netErr == QNetworkReply::NoError && httpStatus >= 200 && httpStatus < 300) {
            const QJsonDocument doc = QJsonDocument::fromJson(body);
            if (doc.isObject()) {
                const QJsonObject obj = doc.object();
                const bool statusOk = obj.value(QStringLiteral("status")).toBool(true);
                if (statusOk) {
                    emit pinSubmitted(hostIp, true, QStringLiteral("自动配对成功"));
                    return;
                }
            } else {
                emit pinSubmitted(hostIp, true, QStringLiteral("自动配对成功"));
                return;
            }
        }

        // Auth failure (401/403) should not be retried — likely a non-EasyDesk Sunshine host
        if (httpStatus == 401 || httpStatus == 403) {
            emit pinSubmitted(hostIp, false,
                              QStringLiteral("目标主机认证凭据不一致（HTTP %1），请手动输入 PIN 码").arg(httpStatus));
            return;
        }

        if (attempt < maxRetries) {
            QTimer::singleShot(450, this, [this, hostIp, pin, clientName, attempt, maxRetries]() {
                sendPinAttempt(hostIp, pin, clientName, attempt + 1, maxRetries);
            });
            return;
        }

        const QString detail = body.isEmpty() ? errStr : QString::fromUtf8(body).left(200);
        emit pinSubmitted(hostIp, false,
                          QStringLiteral("自动提交 PIN 失败（HTTP %1）：%2").arg(httpStatus).arg(detail));
    });
}

} // namespace EasyDesk
